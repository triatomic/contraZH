#include "PreRTS.h"

#include "GameClient/GenOnlineMotd.h"

#include "Common/GOUIColors.h"
#include "GameClient/GenOnlineChatWrap.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "WW3D2/render2dsentence.h"

namespace
{

struct RoleName
{
	const wchar_t *name;
	GOUIColorRole role;
	Color fallback;
};

// The fallbacks are the Zero Hour values of GOUIColors.ini, the Generals theme sets its own.
const RoleName s_roles[] =
{
	{ L"text", GOUICOLOR_TEXT, GameMakeColor(255, 255, 255, 255) },
	{ L"muted", GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255) },
	{ L"dim", GOUICOLOR_DISABLED, GameMakeColor(133, 137, 197, 255) },
	{ L"notice", GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255) },
	{ L"error", GOUICOLOR_ERROR, GameMakeColor(255, 94, 94, 255) },
	{ L"success", GOUICOLOR_SUCCESS, GameMakeColor(95, 211, 138, 255) },
	{ L"admin", GOUICOLOR_ADMIN, GameMakeColor(0, 162, 232, 255) },
	{ L"mention", GOUICOLOR_MENTION, GameMakeColor(255, 136, 0, 255) },
	{ L"link", GOUICOLOR_TOOLTIP_BORDER, GameMakeColor(98, 109, 250, 255) },
};

const Int MaxColorDepth = 8;
const Int MaxUrlLength = 512;

AsciiString asciiOf(const UnicodeString &text)
{
	AsciiString out;
	for (Int i = 0; i < text.getLength(); ++i)
		out.concat((Char)text.getCharAt(i));
	return out;
}

Int hexValue(WideChar c)
{
	if (c >= L'0' && c <= L'9')
		return c - L'0';
	if (c >= L'a' && c <= L'f')
		return c - L'a' + 10;
	if (c >= L'A' && c <= L'F')
		return c - L'A' + 10;
	return -1;
}

// The value of the hex digits at text[at], or -1 when one of the count characters is no hex digit.
Int readHex(const UnicodeString &text, Int at, Int count)
{
	if (at + count > text.getLength())
		return -1;
	Int value = 0;
	for (Int i = 0; i < count; ++i)
	{
		const Int digit = hexValue(text.getCharAt(at + i));
		if (digit < 0)
			return -1;
		value = value * 16 + digit;
	}
	return value;
}

Bool roleColor(const UnicodeString &name, Color *color)
{
	for (const RoleName &role : s_roles)
	{
		if (name.compareNoCase(role.name) == 0)
		{
			*color = GOUIColor(role.role, role.fallback);
			return TRUE;
		}
	}
	if (name.getLength() == 7 && name.getCharAt(0) == L'#')
	{
		const Int rgb = readHex(name, 1, 6);
		if (rgb >= 0)
		{
			*color = GameMakeColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
			return TRUE;
		}
	}
	return FALSE;
}

// Builds a row from runs of text, writing span markers only where the colour or the style changes.
class RowBuilder
{
public:
	explicit RowBuilder(Bool heading) : m_heading(heading) {}

	void text(WideChar c)
	{
		const Bool hasColor = m_depth > 0;
		const Color color = hasColor ? m_colors[m_depth - 1] : 0;
		const Bool bold = m_heading || m_bold;
		if (!m_started || hasColor != m_shownHasColor || color != m_shownColor || bold != m_shownBold)
		{
			if (m_started)
				m_out.concat((WideChar)SENTENCE_SPAN_RESET);
			if (hasColor)
			{
				UnsignedByte r, g, b, a;
				GameGetColorComponents(color, &r, &g, &b, &a);
				m_out.concat((WideChar)SENTENCE_SPAN_COLOR);
				m_out.concat((WideChar)(SENTENCE_SPAN_CHANNEL + r));
				m_out.concat((WideChar)(SENTENCE_SPAN_CHANNEL + g));
				m_out.concat((WideChar)(SENTENCE_SPAN_CHANNEL + b));
			}
			if (bold)
			{
				m_out.concat((WideChar)SENTENCE_SPAN_STYLE);
				m_out.concat((WideChar)(SENTENCE_SPAN_CHANNEL + SENTENCE_STYLE_BOLD));
			}
			m_started = TRUE;
			m_shownHasColor = hasColor;
			m_shownColor = color;
			m_shownBold = bold;
		}
		m_out.concat(c);
		m_plain.concat(c);
	}

	// A link without an address of its own opens its text when that text is a web address.
	Bool pushColor(Color color, Bool link, Bool linkOpensText = FALSE)
	{
		if (m_depth == MaxColorDepth)
			return FALSE;
		m_links[m_depth] = link;
		m_linkStarts[m_depth] = m_plain.getLength();
		m_linkOpensText[m_depth] = linkOpensText;
		m_colors[m_depth++] = color;
		return TRUE;
	}

	// A closing tag only closes the latest open tag of its own kind, [/c] a colour and [/link] a link.
	Bool popColor(Bool link)
	{
		if (m_depth == 0 || m_links[m_depth - 1] != link)
			return FALSE;
		--m_depth;
		if (m_linkOpensText[m_depth])
		{
			UnicodeString shown;
			for (Int i = m_linkStarts[m_depth]; i < m_plain.getLength(); ++i)
				shown.concat(m_plain.getCharAt(i));
			if (GenOnlineMotdLinkUrl(shown) && m_url.isEmpty())
			{
				m_url = asciiOf(shown);
				m_urlStart = m_linkStarts[m_depth];
				m_urlEnd = m_plain.getLength();
			}
		}
		else if (m_depth == m_urlDepth)
		{
			m_urlEnd = m_plain.getLength();
			m_urlDepth = -1;
		}
		return TRUE;
	}

	// The first link with a web address of the row is the one a click opens, and only its text takes the click.
	void offerUrl(const UnicodeString &url)
	{
		if (!m_url.isEmpty() || m_depth == 0)
			return;
		m_url = asciiOf(url);
		m_urlDepth = m_depth - 1;
		m_urlStart = m_linkStarts[m_urlDepth];
	}

	const AsciiString &url() const { return m_url; }
	Int urlStart() const { return m_urlStart; }
	// A link left open runs to the end of the row.
	Int urlEnd() const { return m_urlDepth >= 0 ? m_plain.getLength() : m_urlEnd; }

	Bool setBold(Bool bold)
	{
		if (bold == m_bold)
			return FALSE;
		m_bold = bold;
		return TRUE;
	}

	const UnicodeString &result() const { return m_out; }

private:
	UnicodeString m_out;
	UnicodeString m_plain;
	AsciiString m_url;
	Color m_colors[MaxColorDepth] = {};
	Bool m_links[MaxColorDepth] = {};
	Int m_linkStarts[MaxColorDepth] = {};
	Bool m_linkOpensText[MaxColorDepth] = {};
	Int m_urlStart = 0;
	Int m_urlEnd = 0;
	Int m_urlDepth = -1;
	Int m_depth = 0;
	Bool m_heading;
	Bool m_bold = FALSE;
	Bool m_started = FALSE;
	Bool m_shownHasColor = FALSE;
	Color m_shownColor = 0;
	Bool m_shownBold = FALSE;
};

// True when the line starts with the text case-insensitively.
Bool startsWithNoCase(const UnicodeString &line, const WideChar *text)
{
	const Int length = (Int)wcslen(text);
	if (line.getLength() < length)
		return FALSE;
	UnicodeString head;
	for (Int i = 0; i < length; ++i)
		head.concat(line.getCharAt(i));
	return head.compareNoCase(text) == 0;
}

// Removes a leading [left], [center] or [right] and its closing tag at the end of the line and gives the side, -1 left without one.
Int takeLineAlign(UnicodeString &line)
{
	static const struct { const WideChar *open; const WideChar *close; Int align; } sides[] =
	{
		{ L"[left]", L"[/left]", -1 },
		{ L"[center]", L"[/center]", 0 },
		{ L"[right]", L"[/right]", 1 },
	};
	for (const auto &side : sides)
	{
		if (!startsWithNoCase(line, side.open))
			continue;
		const Int openLength = (Int)wcslen(side.open);
		const Int closeLength = (Int)wcslen(side.close);
		Int end = line.getLength();
		if (end - openLength >= closeLength)
		{
			UnicodeString tail;
			for (Int i = end - closeLength; i < end; ++i)
				tail.concat(line.getCharAt(i));
			if (tail.compareNoCase(side.close) == 0)
				end -= closeLength;
		}
		UnicodeString rest;
		for (Int i = openLength; i < end; ++i)
			rest.concat(line.getCharAt(i));
		rest.trim();
		line = rest;
		return side.align;
	}
	return -1;
}

// Applies the tag that starts at text[at] and returns its length, or 0 when it is no known tag.
Int applyTag(const UnicodeString &text, Int at, RowBuilder &row)
{
	Int end = at + 1;
	while (end < text.getLength() && text.getCharAt(end) != L']')
		++end;
	if (end >= text.getLength())
		return 0;
	UnicodeString tag;
	for (Int i = at + 1; i < end; ++i)
		tag.concat(text.getCharAt(i));
	const Int length = end - at + 1;

	Color color;
	if (tag.getLength() > 2 && (tag.getCharAt(0) == L'c' || tag.getCharAt(0) == L'C') && tag.getCharAt(1) == L'=')
	{
		UnicodeString name;
		for (Int i = 2; i < tag.getLength(); ++i)
			name.concat(tag.getCharAt(i));
		return roleColor(name, &color) && row.pushColor(color, FALSE) ? length : 0;
	}
	if (tag.compareNoCase(L"/c") == 0)
		return row.popColor(FALSE) ? length : 0;
	if (tag.compareNoCase(L"link") == 0)
		return roleColor(UnicodeString(L"link"), &color) && row.pushColor(color, TRUE, TRUE) ? length : 0;
	UnicodeString head;
	UnicodeString url;
	for (Int i = 0; i < tag.getLength(); ++i)
		(i < 5 ? head : url).concat(tag.getCharAt(i));
	if (head.compareNoCase(L"link=") == 0 && !url.isEmpty())
	{
		if (!GenOnlineMotdLinkUrl(url) || !roleColor(UnicodeString(L"link"), &color) || !row.pushColor(color, TRUE))
			return 0;
		row.offerUrl(url);
		return length;
	}
	if (tag.compareNoCase(L"/link") == 0)
		return row.popColor(TRUE) ? length : 0;
	if (tag.compareNoCase(L"b") == 0)
		return row.setBold(TRUE) ? length : 0;
	if (tag.compareNoCase(L"/b") == 0)
		return row.setBold(FALSE) ? length : 0;
	return 0;
}

} // namespace

GenOnlineMotdRow GenOnlineMotdLine(const UnicodeString &rawLine, Color defaultColor)
{
	UnicodeString line = GenOnlineStripSpans(rawLine);
	line.trimEnd(L'\r');
	line.trim();

	GenOnlineMotdRow row;
	row.color = defaultColor;
	row.align = takeLineAlign(line);
	if (line.isEmpty())
	{
		row.text = L" ";
		return row;
	}

	Int start = 0;
	Bool heading = FALSE;
	const WideChar first = line.getCharAt(0);
	const WideChar second = line.getLength() > 1 ? line.getCharAt(1) : 0;
	if (first == L'\\' && (second == L'\\' || second == L'#'))
	{
		start = 1;
	}
	else if (first == L'\\' && line.getLength() > 9)
	{
		const Int alpha = readHex(line, 1, 2);
		const Int rgb = readHex(line, 3, 6);
		if (alpha >= 0 && rgb >= 0)
		{
			row.color = GameMakeColor((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, alpha);
			start = 9;
		}
	}
	else if (first == L'#' && second == L' ')
	{
		heading = TRUE;
		row.color = GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255));
		start = 2;
	}

	RowBuilder builder(heading);
	for (Int i = start; i < line.getLength(); ++i)
	{
		const WideChar c = line.getCharAt(i);
		if (c == L'[')
		{
			if (i + 1 < line.getLength() && line.getCharAt(i + 1) == L'[')
			{
				builder.text(L'[');
				++i;
				continue;
			}
			const Int length = applyTag(line, i, builder);
			if (length > 0)
			{
				i += length - 1;
				continue;
			}
		}
		builder.text(c);
	}
	row.text = builder.result().isEmpty() ? UnicodeString(L" ") : builder.result();
	row.linkUrl = builder.url();
	if (!row.linkUrl.isEmpty())
	{
		row.linkStart = builder.urlStart();
		row.linkEnd = builder.urlEnd();
	}
	return row;
}

Bool GenOnlineMotdLinkUrl(const UnicodeString &url)
{
	const WideChar *const scheme = L"https://";
	const Int schemeLength = 8;
	if (url.getLength() <= schemeLength || url.getLength() > MaxUrlLength)
		return FALSE;
	for (Int i = 0; i < schemeLength; ++i)
	{
		WideChar c = url.getCharAt(i);
		if (c >= L'A' && c <= L'Z')
			c = c - L'A' + L'a';
		if (c != scheme[i])
			return FALSE;
	}
	Bool inHost = TRUE;
	Int hostLength = 0;
	for (Int i = schemeLength; i < url.getLength(); ++i)
	{
		const WideChar c = url.getCharAt(i);
		if (c < 0x21 || c > 0x7E || wcschr(L"\"<>\\^`{|}[]", c) != nullptr)
			return FALSE;
		if (c == L'/' || c == L'?' || c == L'#')
			inHost = FALSE;
		else if (inHost && c == L'@')
			return FALSE;
		else if (inHost)
			++hostLength;
	}
	return hostLength > 0;
}

Bool GenOnlineMotdImageLine(const UnicodeString &rawLine, AsciiString &id, Int *align)
{
	UnicodeString line = GenOnlineStripSpans(rawLine);
	line.trimEnd(L'\r');
	line.trim();
	const Int prefix = 5;
	const Int idLength = 32;
	Int lineAlign = 0;
	const WideChar *option = line.getLength() > prefix + idLength ? line.str() + prefix + idLength : L"";
	if (wcscmp(option, L" left]") == 0)
		lineAlign = -1;
	else if (wcscmp(option, L" right]") == 0)
		lineAlign = 1;
	else if (wcscmp(option, L"]") != 0 && wcscmp(option, L" center]") != 0)
		return FALSE;
	if (wcsncmp(line.str(), L"[img=", prefix) != 0)
		return FALSE;
	AsciiString found;
	for (Int i = prefix; i < prefix + idLength; ++i)
	{
		const WideChar c = line.getCharAt(i);
		if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f')))
			return FALSE;
		found.concat((Char)c);
	}
	id = found;
	if (align != nullptr)
		*align = lineAlign;
	return TRUE;
}

void GenOnlineMotdRows(const AsciiString &utf8, Color defaultColor, std::vector<GenOnlineMotdRow> &rows)
{
	// Every newline ends a row, so an empty line is a blank row as in the portal preview.
	std::vector<AsciiString> lines(1);
	for (const char *c = utf8.str(); *c != 0; ++c)
	{
		if (*c == '\n')
			lines.emplace_back();
		else
			lines.back().concat(*c);
	}
	Int images = 0;
	for (const AsciiString &line : lines)
	{
		const UnicodeString wide(MultiByteToWideCharSingleLine(line.str()).c_str());
		AsciiString id;
		Int align = 0;
		if (images < GENONLINE_MOTD_MAX_IMAGES && GenOnlineMotdImageLine(wide, id, &align))
		{
			++images;
			GenOnlineMotdRow row;
			row.text = L" ";
			row.color = defaultColor;
			row.imageId = id;
			row.align = align;
			rows.push_back(row);
			continue;
		}
		rows.push_back(GenOnlineMotdLine(wide, defaultColor));
	}
}
