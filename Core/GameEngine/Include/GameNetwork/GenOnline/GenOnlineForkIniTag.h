#pragma once

// The lobby name tag of Allow INI differences, on plain strings so the standalone test in contraZH-tests compiles this file.

#include <cctype>
#include <string>

#define FORK_INI_TAG "[INI]"

enum { FORK_INI_TAG_LENGTH = sizeof(FORK_INI_TAG) - 1 };

// The length of the name in front of the tag and its blanks, or -1 without a tag
template <class Char>
int ForkIniTagNameLength(const Char *name, int length)
{
	while (length > 0 && name[length - 1] == ' ')
	{
		--length;
	}
	if (length < FORK_INI_TAG_LENGTH)
	{
		return -1;
	}
	for (int i = 0; i < FORK_INI_TAG_LENGTH; ++i)
	{
		const Char c = name[length - FORK_INI_TAG_LENGTH + i];
		if (c != (Char)tolower(FORK_INI_TAG[i]) && c != (Char)toupper(FORK_INI_TAG[i]))
		{
			return -1;
		}
	}
	length -= FORK_INI_TAG_LENGTH;
	while (length > 0 && name[length - 1] == ' ')
	{
		--length;
	}
	return length;
}

// The name without its tag, or with one tag when allow is set. A tagged name is cut to nameLimit characters when the limit has room for the tag.
template <class Char>
std::basic_string<Char> ForkIniTagApply(const std::basic_string<Char> &name, bool allow, int nameLimit)
{
	const int length = ForkIniTagNameLength(name.c_str(), (int)name.size());
	std::basic_string<Char> tagged = length < 0 ? name : name.substr(0, length);
	if (!allow)
	{
		return tagged;
	}

	size_t blanks = 0;
	while (blanks < tagged.size() && tagged[blanks] == ' ')
	{
		++blanks;
	}
	tagged.erase(0, blanks);

	const int room = nameLimit - (FORK_INI_TAG_LENGTH + 1);
	if (room > 0 && (int)tagged.size() > room)
	{
		tagged.resize(room);
	}
	while (!tagged.empty() && tagged[tagged.size() - 1] == ' ')
	{
		tagged.erase(tagged.size() - 1);
	}

	tagged += (Char)' ';
	for (int i = 0; i < FORK_INI_TAG_LENGTH; ++i)
	{
		tagged += (Char)FORK_INI_TAG[i];
	}
	return tagged;
}
