/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: QuotedPrintable.cpp /////////////////////////////////////////////////////////
// Author: Matt Campbell, February 2002
// Description: Quoted-printable encode/decode
////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/QuotedPrintable.h"

#define MAGIC_CHAR '_'

// takes an integer and returns an ASCII representation
static char intToHexDigit(int num)
{
	if (num<0 || num >15) return '\0';
	if (num<10)
	{
		return '0' + num;
	}
	return 'A' + (num-10);
}

// convert an ASCII representation of a hex digit into the digit itself
static int hexDigitToInt(char c)
{
	if (c <= '9' && c >= '0') return (c - '0');
	if (c <= 'f' && c >= 'a') return (c - 'a' + 10);
	if (c <= 'F' && c >= 'A') return (c - 'A' + 10);
	return 0;
}

// Convert unicode strings into ascii quoted-printable strings
AsciiString UnicodeStringToQuotedPrintable(UnicodeString original)
{
#if defined(GENONLINE)
	// GenOnline @fix bobtista 06/12/2026 The retail bound of 1021 can write 6 bytes and a terminator past it, so the buffer has room for them.
	static char dest[1028];
	const WideChar *src = original.str();
#else
	static char dest[1024];
	const unsigned char *src = reinterpret_cast<const unsigned char *>(original.str());
#endif
	int i=0;
#if defined(GENONLINE)
	while ( *src != 0 && i<1021 )
#else
	while ( !(src[0]=='\0' && src[1]=='\0') && i<1021 )
#endif
	{
#if defined(GENONLINE)
		const unsigned char bytes[2] = { (unsigned char)((*src)&0xff), (unsigned char)(((*src)>>8)&0xff) };
		for (int b=0; b<2; ++b)
#else
		if (!isalnum(*src))
#endif
		{
#if defined(GENONLINE)
			if (!isalnum(bytes[b]))
			{
				dest[i++] = MAGIC_CHAR;
				dest[i++] = intToHexDigit(bytes[b]>>4);
				dest[i++] = intToHexDigit(bytes[b]&0xf);
			}
			else
			{
				dest[i++] = bytes[b];
			}
#else
			dest[i++] = MAGIC_CHAR;
			dest[i++] = intToHexDigit((*src)>>4);
			dest[i++] = intToHexDigit((*src)&0xf);
		}
		else
		{
			dest[i++] = *src;
		}
		src ++;
		if (!isalnum(*src))
		{
			dest[i++] = MAGIC_CHAR;
			dest[i++] = intToHexDigit((*src)>>4);
			dest[i++] = intToHexDigit((*src)&0xf);
		}
		else
		{
			dest[i++] = *src;
#endif
		}
		src ++;
	}
	dest[i] = '\0';

	return dest;
}

// Convert ascii strings into ascii quoted-printable strings
AsciiString AsciiStringToQuotedPrintable(AsciiString original)
{
	static char dest[1024];
	const unsigned char *src = reinterpret_cast<const unsigned char *>(original.str());
	int i=0;
	while ( src[0]!='\0' && i<1021 )
	{
		if (!isalnum(*src))
		{
			dest[i++] = MAGIC_CHAR;
			dest[i++] = intToHexDigit((*src)>>4);
			dest[i++] = intToHexDigit((*src)&0xf);
		}
		else
		{
			dest[i++] = *src;
		}
		src ++;
	}
	dest[i] = '\0';

	return dest;
}

// Convert ascii quoted-printable strings into unicode strings
UnicodeString QuotedPrintableToUnicodeString(AsciiString original)
{
	static WideChar dest[1024];
#if defined(GENONLINE)
	int di=0;
#else
	int i=0;
#endif

#if !defined(GENONLINE)
	unsigned char *c = reinterpret_cast<unsigned char *>(dest);
#endif
	const unsigned char *src = reinterpret_cast<const unsigned char *>(original.str());

#if defined(GENONLINE)
	unsigned char lowByte=0;
	Bool haveLow=FALSE;
	while (*src && di<1023)
#else
	while (*src && i<1023)
#endif
	{
#if defined(GENONLINE)
		unsigned char value;
#endif
		if (*src == MAGIC_CHAR)
		{
			if (src[1] == '\0')
			{
				// string ends with MAGIC_CHAR
				break;
			}
#if defined(GENONLINE)
			value = hexDigitToInt(src[1]);
#else
			*c = hexDigitToInt(src[1]);
#endif
			src++;
			if (src[1] != '\0')
			{
#if defined(GENONLINE)
				value = (value<<4) | hexDigitToInt(src[1]);
#else
				*c = *c<<4;
				*c = *c | hexDigitToInt(src[1]);
#endif
				src++;
			}
		}
		else
		{
#if defined(GENONLINE)
			value = *src;
#else
			*c = *src;
#endif
		}
		src++;
#if defined(GENONLINE)

		if (!haveLow)
		{
			lowByte = value;
			haveLow = TRUE;
		}
		else
		{
			dest[di++] = (WideChar)(lowByte | (value << 8));
			haveLow = FALSE;
		}
#else
		c++;
#endif
	}

#if defined(GENONLINE)
	if (haveLow && di<1023)
#else
	// Fixup odd-length strings
	if ((c-(unsigned char *)dest)%2)
#endif
	{
#if defined(GENONLINE)
		dest[di++] = (WideChar)lowByte;
#else
		// OK
	}
	else
	{
		*c = '\0';
		c++;
#endif
	}

#if defined(GENONLINE)
	dest[di] = 0;
#else
	*c = 0;
#endif

	return dest;
}

// Convert ascii quoted-printable strings into ascii strings
AsciiString QuotedPrintableToAsciiString(AsciiString original)
{
	static char dest[1024];
	int i=0;

	unsigned char *c = reinterpret_cast<unsigned char *>(dest);
	const unsigned char *src = reinterpret_cast<const unsigned char *>(original.str());

	while (*src && i<1023)
	{
		if (*src == MAGIC_CHAR)
		{
			if (src[1] == '\0')
			{
				// string ends with MAGIC_CHAR
				break;
			}
			*c = hexDigitToInt(src[1]);
			src++;
			if (src[1] != '\0')
			{
				*c = *c<<4;
				*c = *c | hexDigitToInt(src[1]);
				src++;
			}
		}
		else
		{
			*c = *src;
		}
		src++;
		c++;
	}

	*c = 0;

	return dest;
}

