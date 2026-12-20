#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/Color.h"

// One row of the message of the day: the text with sentence span markers and the colour the row is drawn with.
struct GenOnlineMotdRow
{
	UnicodeString text;
	Color color;
	// The image the row shows, empty for a text row.
	AsciiString imageId;
	// Where the text or an image narrower than the panel sits: below 0 left, 0 centred, above 0 right.
	// Text sits at the left and an image in the middle unless the line names a side.
	Int align = -1;
	// The web address the first link of the row opens on a click, empty when the row has no link.
	AsciiString linkUrl;
	// The characters of the shown text, span markers left out, that the link covers and that take the click.
	Int linkStart = 0;
	Int linkEnd = 0;
};

// Reads one line of message of the day markup. The markup is plain text with these additions:
// a line "# Heading" is a bold heading in the notice colour, "\#" at the start shows a "#";
// a line "\AARRGGBB..." takes that colour and "\\" at the start shows one backslash (the retail format);
// [c=role]...[/c] colours text with a GOUIColors role or [c=#RRGGBB] with any colour, [b]...[/b] is bold,
// [link]...[/link] is a link colour and "[[" shows a "[". A closing tag closes only an open tag of its kind,
// so a stray closing tag, an unknown tag and a tag without "]" show as written. The portal preview mirrors these rules.
// Span marker characters in the line are removed, so a line can only colour itself through the markup.
// [link=https://...]...[/link] opens the address on a click and [link]https://...[/link] opens the address it shows.
// The first such link of a line is the one a click on its text opens, any other link only colours.
// A line that starts with [left], [center] or [right] sits there, a matching [/left], [/center] or [/right] may end it,
// and the tag comes before a heading or colour code. Elsewhere in a line these tags show as written.
GenOnlineMotdRow GenOnlineMotdLine(const UnicodeString &line, Color defaultColor);

// True when the address is a web address the game opens: https, at most 512 printable characters, no characters that
// need quoting, a host and no user name before the host.
Bool GenOnlineMotdLinkUrl(const UnicodeString &url);

// The most image lines one message of the day shows, later ones show as written.
const Int GENONLINE_MOTD_MAX_IMAGES = 4;

// True when the line is exactly [img=<32 lowercase hex characters>] after trimming, and then gives that id.
// [img=<id> left], [img=<id> center] and [img=<id> right] set the alignment, which is centred without one.
Bool GenOnlineMotdImageLine(const UnicodeString &line, AsciiString &id, Int *align = nullptr);

// Splits the message of the day into rows, one per line. An image line is a blank row that carries its image id.
void GenOnlineMotdRows(const AsciiString &utf8, Color defaultColor, std::vector<GenOnlineMotdRow> &rows);
