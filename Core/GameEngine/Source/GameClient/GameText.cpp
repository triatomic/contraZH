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

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright(C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: GameText.cpp
//
// Created:   11/07/01
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GameText.h"
#include "Common/Language.h"
#include "Common/Registry.h"
#include "GameClient/LanguageFilter.h"
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#endif
#include "Common/Debug.h"
#include "Common/UnicodeString.h"
#include "Common/AsciiString.h"
#include "Common/GlobalData.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/version.h"

#if defined(RTS_ZEROHOUR)
#include <windows.h>
#endif




//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------

#if defined(RTS_DEBUG)
Bool g_useStringFile = TRUE;
#endif


//----------------------------------------------------------------------------
//         Defines
//----------------------------------------------------------------------------

#define CSF_ID ( ('C'<<24) | ('S'<<16) | ('F'<<8) | (' ') )
#define CSF_LABEL ( ('L'<<24) | ('B'<<16) | ('L'<<8) | (' ') )
#define CSF_STRING ( ('S'<<24) | ('T'<<16) | ('R'<<8) | (' ') )
#define CSF_STRINGWITHWAVE ( ('S'<<24) | ('T'<<16) | ('R'<<8) | ('W') )
#define CSF_VERSION 3

#if !defined(GENONLINE)
#define STRING_FILE 0
#define CSF_FILE 1
#endif
#define MAX_UITEXT_LENGTH (10*1024)
//----------------------------------------------------------------------------
//         Private Types
//----------------------------------------------------------------------------

//===============================
// StringInfo
//===============================

struct StringInfo
{
	AsciiString			label;
	UnicodeString		text;
	AsciiString			speech;
};

struct StringLookUp
{
	AsciiString		*label;
	StringInfo		*info;
};

#if defined(GENONLINE)
typedef std::vector<StringInfo> StringInfoVec;
typedef std::set<AsciiString, rts::less_than_nocase<AsciiString> > LabelSet;

// Name order, .str before .csf of the same name.
struct StringFileOrder
{
	Bool operator()( const AsciiString& a, const AsciiString& b ) const
	{
		const char *extA = a.reverseFind( '.' );
		const char *extB = b.reverseFind( '.' );
		const Int lenA = extA ? (Int)(extA - a.str()) : a.getLength();
		const Int lenB = extB ? (Int)(extB - b.str()) : b.getLength();
		const Int cmp = _strnicmp( a.str(), b.str(), lenA < lenB ? lenA : lenB );
		if ( cmp != 0 )
			return cmp < 0;
		if ( lenA != lenB )
			return lenA < lenB;
		return extA && extB && stricmp( extA, ".str" ) == 0 && stricmp( extB, ".str" ) != 0;
	}
};
typedef std::set<AsciiString, StringFileOrder> StringFileList;

#endif
//===============================
// CSFHeader
//===============================

struct CSFHeader
{
	Int id;
	Int version;
	Int num_labels;
	Int num_strings;
	Int skip;
	Int langid;

};

//===============================
// struct NoString
//===============================

struct NoString
{
	struct NoString *next;
	UnicodeString text;
};


//===============================
// GameTextManager
//===============================

class GameTextManager : public GameTextInterface
{
	public:

		GameTextManager();
		virtual ~GameTextManager() override;

		virtual void					init() override;						///< Initializes the text system
		virtual void					deinit();					///< Shuts down the text system
		virtual void					update() override {};			///< update text manager
		virtual void					reset() override;					///< Resets the text system
    	virtual void                    reloadMapStrings(const AsciiString& filename);  // Adriane/Deathscythe

		virtual UnicodeString fetch( const Char *label, Bool *exists = nullptr ) override;		///< Returns the associated labeled unicode text
		virtual UnicodeString fetch( AsciiString label, Bool *exists = nullptr ) override;		///< Returns the associated labeled unicode text
		virtual UnicodeString fetchFormat( const Char *label, ... ) override;
		virtual UnicodeString fetchOrSubstitute( const Char *label, const WideChar *substituteText ) override;
		virtual UnicodeString fetchOrSubstituteFormat( const Char *label, const WideChar *substituteFormat, ... ) override;
		virtual UnicodeString fetchOrSubstituteFormatVA( const Char *label, const WideChar *substituteFormat, va_list args ) override;

		virtual AsciiStringVec& getStringsWithLabelPrefix(AsciiString label) override;

		virtual void					initMapStringFile( const AsciiString& filename ) override;

	protected:

		Int							m_textCount;
		Int							m_maxLabelLen;
		Char						m_buffer[MAX_UITEXT_LENGTH];
		Char						m_buffer2[MAX_UITEXT_LENGTH];
		Char						m_buffer3[MAX_UITEXT_LENGTH];
		WideChar				m_tbuffer[MAX_UITEXT_LENGTH*2];

		StringInfo			*m_stringInfo;
		StringLookUp		*m_stringLUT;
		Bool						m_initialized;
#if defined(RTS_DEBUG)
		Bool						m_jabberWockie;
		Bool						m_munkee;
#endif
		NoString				*m_noStringList;
		Int							m_useStringFile;
		LanguageID			m_language;
		UnicodeString		m_failed;

		StringInfo			*m_mapStringInfo;
		StringLookUp		*m_mapStringLUT;
		Int							m_mapTextCount;

		/// m_asciiStringVec will be altered every time that getStringsWithLabelPrefix is called,
		/// so don't simply store a pointer to it.
		AsciiStringVec			m_asciiStringVec;

		void						stripSpaces ( WideChar *string );
		void						removeLeadingAndTrailing ( Char *m_buffer );
#if defined(GENONLINE)
		Bool						readToEndOfQuote( File *file, Char *in, Char *out, Char *wavefile, Int maxBufLen );
#else
		void						readToEndOfQuote( File *file, Char *in, Char *out, Char *wavefile, Int maxBufLen );
#endif
		void						reverseWord ( Char *file, Char *lp );
		void						translateCopy( WideChar *outbuf, Char *inbuf, Int codePage );
#if defined(GENONLINE)
		Bool						getCSFInfo( const Char *filename, LanguageID& language );
		Bool						parseCSF( const Char *filename, StringInfoVec& out, Bool strictCounts );
		Bool						parseStringFile( const char *filename, StringInfoVec& out, Bool isMapFile, Bool optional );
#else
		Bool						getStringCount( const Char *filename, Int& textCount );
		Bool						getCSFInfo ( const Char *filename );
		Bool						parseCSF(  const Char *filename );
		Bool						parseStringFile( const char *filename );
		Bool						parseMapStringFile( const char *filename );
#endif
		Bool						readLine( char *buffer, Int max, File *file, Int *codePage = nullptr );
		Int							readChar( File *file );
#if defined(GENONLINE)

		void						collectStringFiles( const AsciiString& directory, StringFileList& files );
		Bool						mergeStringFile( const AsciiString& filename, StringInfoVec& merged, LabelSet& labels, Bool optional = FALSE );
#endif
};

static int __cdecl			compareLUT ( const void *,  const void*);
//----------------------------------------------------------------------------
//         Private Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------

GameTextInterface *TheGameText = nullptr;

//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------

//============================================================================
// CreateGameTextInterface
//============================================================================

GameTextInterface* CreateGameTextInterface()
{
	return NEW GameTextManager;
}


//============================================================================
// GameTextManager::GameTextManager
//============================================================================

GameTextManager::GameTextManager()
:	m_textCount(0),
	m_maxLabelLen(0),
	m_stringInfo(nullptr),
	m_stringLUT(nullptr),
	m_initialized(FALSE),
	m_noStringList(nullptr),
#if defined(RTS_DEBUG)
	m_jabberWockie(FALSE),
	m_munkee(FALSE),
	m_useStringFile(g_useStringFile),
#else
	m_useStringFile(TRUE),
#endif
	m_mapStringInfo(nullptr),
	m_mapStringLUT(nullptr),
	m_failed(L"***FATAL*** String Manager failed to initialize properly")
{
	for(Int i=0; i < MAX_UITEXT_LENGTH; i++)
	{
		m_buffer[i] = 0;
		m_buffer2[i] = 0;
		m_buffer3[i] = 0;
	}
}

//============================================================================
// GameTextManager::~GameTextManager
//============================================================================

GameTextManager::~GameTextManager()
{
	deinit();
}

//============================================================================
// GameTextManager::init
//============================================================================

extern const Char *g_strFile;
extern const Char *g_csfFile;

void GameTextManager::init()
{
	AsciiString csfFile;
	csfFile.format(g_csfFile, GetRegistryLanguage().str());
#if !defined(GENONLINE)
	Int format;
#endif

	if ( m_initialized )
	{
		return;
	}

	m_initialized = TRUE;

	m_maxLabelLen = 0;
#if defined(RTS_DEBUG)
	if(TheGlobalData)
	{
		m_jabberWockie = TheGlobalData->m_jabberOn;
		m_munkee = 	TheGlobalData->m_munkeeOn;
	}
#endif

#if defined(GENONLINE)
	// TheSuperHackers @feature arcticdolphin 27/09/2026 Load every *.str and *.csf in data\<Language>\ and data\ before the string file. The first file to define a label wins.
	StringInfoVec merged;
	LabelSet labels;

	AsciiString languageDir;
	languageDir.format( "data\\%s\\", GetRegistryLanguage().str() );
	StringFileList languageFiles, neutralFiles;
	collectStringFiles( languageDir, languageFiles );
	collectStringFiles( "data\\", neutralFiles );
	languageFiles.erase( csfFile );
	neutralFiles.erase( AsciiString( g_strFile ) );

	StringFileList::const_iterator it;
	for ( it = languageFiles.begin(); it != languageFiles.end(); ++it )
#else
	if ( m_useStringFile && getStringCount( g_strFile, m_textCount ) )
#endif
	{
#if defined(GENONLINE)
		mergeStringFile( *it, merged, labels, TRUE );
#else
		format = STRING_FILE;
#endif
	}
#if defined(GENONLINE)
	for ( it = neutralFiles.begin(); it != neutralFiles.end(); ++it )
#else
	else if ( getCSFInfo ( csfFile.str() ) )
#endif
	{
#if defined(GENONLINE)
		mergeStringFile( *it, merged, labels, TRUE );
#else
		format = CSF_FILE;
#endif
	}
#if defined(GENONLINE)

	// Generals.str replaces generals.csf if it loads.
	if ( !m_useStringFile || !mergeStringFile( AsciiString( g_strFile ), merged, labels ) )
#else
	else
#endif
	{
#if defined(GENONLINE)
		if ( !getCSFInfo( csfFile.str(), m_language ) || !mergeStringFile( csfFile, merged, labels ) )
		{
			return;
		}
#else
		return;
#endif
	}

#if defined(GENONLINE)
	m_textCount = (Int)merged.size();

#endif
	if( m_textCount == 0 )
	{
		return;
	}

	//Allocate StringInfo Array

	m_stringInfo = NEW StringInfo[m_textCount];

	if( m_stringInfo == nullptr )
	{
		deinit();
		return;
	}

#if defined(GENONLINE)
	std::copy( merged.begin(), merged.end(), m_stringInfo );
#else
	if ( format == STRING_FILE )
	{
		if( parseStringFile( g_strFile ) == FALSE )
		{
			deinit();
			return;
		}
	}
	else
	{
		if ( !parseCSF ( csfFile.str() ) )
		{
			deinit();
			return;
		}
	}
#endif

	m_stringLUT = NEW StringLookUp[m_textCount];

	StringLookUp *lut = m_stringLUT;
	StringInfo *info = m_stringInfo;

	for ( Int i = 0; i < m_textCount; i++ )
	{
		lut->info = info;
		lut->label = &info->label;
		lut++;
		info++;
	}

	qsort( m_stringLUT, m_textCount, sizeof(StringLookUp), compareLUT  );

}

#if defined(GENONLINE)
void GameTextManager::collectStringFiles( const AsciiString& directory, StringFileList& files )
{
	FilenameList found;
	TheFileSystem->getFileListInDirectory( directory, "*.str", found, FALSE );
	TheFileSystem->getFileListInDirectory( directory, "*.csf", found, FALSE );
	files.insert( found.begin(), found.end() );
}

Bool GameTextManager::mergeStringFile( const AsciiString& filename, StringInfoVec& merged, LabelSet& labels, Bool optional )
{
	const char *ext = filename.reverseFind('.');
	Bool isStr = ext && stricmp( ext, ".str" ) == 0;

	if ( !TheFileSystem->doesFileExist( filename.str() ) )
	{
		DEBUG_LOG(("GameText: String file '%s' not found", filename.str()));
		return FALSE;
	}

	StringInfoVec parsed;
	Bool ok = isStr ? parseStringFile( filename.str(), parsed, FALSE, optional )
					: parseCSF( filename.str(), parsed, optional );

	if ( !ok )
	{
		DEBUG_LOG(("GameText: Failed to parse string file '%s', skipping", filename.str()));
		return FALSE;
	}

	Int skippedCount = 0;
	for ( StringInfoVec::const_iterator it = parsed.begin(); it != parsed.end(); ++it )
	{
		if ( !labels.insert( it->label ).second )
		{
			skippedCount++;
			continue;
		}
		merged.push_back( *it );
	}

	DEBUG_LOG(("GameText: Loaded string file '%s' (%d entries, %d already defined)", filename.str(), (Int)parsed.size(), skippedCount));
	return TRUE;
}

#endif
//============================================================================
// GameTextManager::deinit
//============================================================================

void GameTextManager::deinit()
{

	delete [] m_stringInfo;
	m_stringInfo = nullptr;

	delete [] m_stringLUT;
	m_stringLUT = nullptr;

	m_textCount = 0;

	NoString *noString = m_noStringList;

	DEBUG_LOG_RAW(("\n"));
	DEBUG_LOG(("*** Missing strings ***"));
	while ( noString )
	{
		DEBUG_LOG(("*** %ls ***", noString->text.str()));
		NoString *next = noString->next;
		delete noString;
		noString = next;
	}
	DEBUG_LOG(("*** End missing strings ***"));
	DEBUG_LOG_RAW(("\n"));

	m_noStringList = nullptr;

	m_initialized = FALSE;
}

//============================================================================
// GameTextManager::reset
//============================================================================

void GameTextManager::reset()
{
	delete [] m_mapStringInfo;
	m_mapStringInfo = nullptr;

	delete [] m_mapStringLUT;
	m_mapStringLUT = nullptr;
}


//============================================================================
// GameTextManager::stripSpaces
//============================================================================

void GameTextManager::stripSpaces ( WideChar *string )
{
	WideChar *str, *ptr;
	WideChar ch, last = 0;
	Int skipall = TRUE;

	str = ptr = string;

	while ( (ch = *ptr++) != 0 )
	{
		if ( ch == ' '  )
		{
			if ( last == ' ' || skipall )
			{
				continue;
			}
		}

		if ( ch == '\n' || ch == '\t' )
		{
				// remove last space
				if ( last == ' ' )
				{
					str--;
				}

				skipall = TRUE;		// skip all spaces
				last = *str++ = ch;
				continue;
		}

		last = *str++ = ch;
		skipall = FALSE;
	}

	if ( last == ' ' )
	{
		str--;
	}

	*str = 0;
}

//============================================================================
// GameTextManager::removeLeadingAndTrailing
//============================================================================

void GameTextManager::removeLeadingAndTrailing ( Char *buffer )
{
	Char *first, *ptr;
	Char ch;

	ptr = first = buffer;

	while ( (ch = *first) != 0 && iswspace ( ch ))
	{
			first++;
	}

	while ( (*ptr++ = *first++) != 0 );

	ptr -= 2;

	while ( (ptr > buffer) && (ch = *ptr) != 0 && iswspace ( ch ) )
	{
		ptr--;
	}

	ptr++;
	*ptr = 0;
}

//============================================================================
// GameTextManager::readToEndOfQuote
//============================================================================

#if defined(GENONLINE)
Bool GameTextManager::readToEndOfQuote( File *file, Char *in, Char *out, Char *wavefile, Int maxBufLen )
#else
void GameTextManager::readToEndOfQuote( File *file, Char *in, Char *out, Char *wavefile, Int maxBufLen )
#endif
{
	Int slash = FALSE;
	Int state = 0;
	Int line_start = FALSE;
	Int ch;
	Int ccount = 0;
	Int len = 0;
	Int done = FALSE;
#if defined(GENONLINE)
	Bool closed = FALSE;
	// Room for the 'e' suffix and the terminator.
	const Int maxWaveLen = maxBufLen - 2;
#endif

#if defined(GENONLINE)
	while ( maxBufLen > 1 )
#else
	while ( maxBufLen )
#endif
	{
		// get next Char

		if ( in )
		{
			if ( (ch = (UnsignedByte)*in++) == 0 )
			{
				in = nullptr; // have exhausted the input m_buffer
				ch = readChar ( file );
			}
		}
		else
		{
			ch = readChar ( file );
		}

		if ( ch == EOF )
		{
#if defined(GENONLINE)
			*out = 0;
			*wavefile = 0;
			return FALSE;
#else
			break;
#endif
		}

		if ( ch == '\n' )
		{
			line_start = TRUE;
			slash = FALSE;
			ccount = 0;
			ch = ' ';
		}
		else if ( ch == '\\' && !slash)
		{
			slash = TRUE;
		}
		else if ( ch == '\\' && slash)
		{
			slash = FALSE;
		}
		else if ( ch == '"' && !slash )
		{
#if defined(GENONLINE)
			closed = TRUE;
#endif
			break; // done
		}
		else
		{
			slash = FALSE;
		}

		if ( iswspace ( (Char)ch ))
		{
			ch = ' ';
		}

		*out++ = (Char)ch;
		maxBufLen--;
	}

	*out = 0;

#if defined(GENONLINE)
	if ( !closed )
	{
		*wavefile = 0;
		return FALSE;
	}

#endif
	while ( !done )
	{
		// get next Char

		if ( in )
		{
			if ( (ch = (UnsignedByte)*in++) == 0 )
			{
				in = nullptr; // have exhausted the input m_buffer
				ch = readChar ( file );
			}
		}
		else
		{
			ch = readChar ( file );
		}

		if ( ch == '\n' || ch == EOF )
		{
			break;
		}

		switch ( state )
		{

			case 0:
				if ( iswspace ( (Char)ch ) || ch == '=' )
				{
					break;
				}

				state = 1;
				FALLTHROUGH;
			case 1:
				if ( ( ch >= 'a' && ch <= 'z') || ( ch >= 'A' && ch <='Z') || (ch >= '0' && ch <= '9') || ch == '_' )
				{
#if defined(GENONLINE)
					if ( len >= maxWaveLen )
					{
						*wavefile = 0;
						return FALSE;
					}
#endif
					*wavefile++ = (Char)ch;
					len++;
					break;
				}
				state = 2;
				FALLTHROUGH;
			case 2:
				break;
		}
	}

	*wavefile = 0;

	if ( len )
	{
		if ( ( ch = *(wavefile-1)) >= '0' && ch <= '9' )
		{
			*wavefile++ = 'e';
			*wavefile = 0;
		}
	}

#if defined(GENONLINE)
	return TRUE;
#endif
}


//============================================================================
// GameTextManager::reverseWord
//============================================================================

void GameTextManager::reverseWord ( Char *file, Char *lp )
{
	Int first = TRUE;
	Char f, l;
	Bool ok = TRUE;

	while ( ok )
	{
		if ( file >= lp )
		{
			return;
		}

		f = *file;
		l = *lp;

		if ( first )
		{
			if ( f >= 'A' && f <= 'Z' )
			{
				if ( l >= 'a' && l <= 'z' )
				{
					f = (f - 'A') + 'a';
					l = (l - 'a') + 'A';
				}
			}

			first = FALSE;
		}

		*lp-- = f;
		*file++ = l;

	}

}

//============================================================================
// GameTextManager::translateCopy
//============================================================================

void GameTextManager::translateCopy( WideChar *outbuf, Char *inbuf, Int codePage )
{
	Int slash = FALSE;

#if defined(RTS_DEBUG)
	if ( m_jabberWockie )
	{
		static Char buffer[MAX_UITEXT_LENGTH*2];
		Char *firstLetter = nullptr, *lastLetter;
		Char *b = buffer;
		Int formatWord = FALSE;
		Char ch;

		while ( (ch = *inbuf++) != 0 )
		{
			if ( ! (( ch >= 'a' && ch <= 'z') || ( ch >= 'A' && ch <= 'Z' )))
			{
				if ( firstLetter )
				{
					if ( !formatWord )
					{
						lastLetter = b-1;
						reverseWord ( firstLetter, lastLetter );
					}
					firstLetter = nullptr;
					formatWord = FALSE;
				}
				*b++ = ch;
				if ( ch == '\\' )
				{
					*b++ = *inbuf++;
				}
				if ( ch == '%' )
				{
					while ( (ch = *inbuf++) != 0 && !( (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
					{
						*b++ = ch;
					}
					*b++ = ch;
				}
			}
			else
			{
				if ( !firstLetter )
				{
					firstLetter = b;
				}

				*b++ = ch;

			}
		}

		if ( firstLetter )
		{
			lastLetter = b-1;
			reverseWord ( firstLetter, lastLetter );
		}

		*b++ = 0;
		inbuf = buffer;
	}
	else if( m_munkee )
	{
		wcscpy(outbuf, L"Munkee");
		return;
	}
#endif

	Char *text = inbuf;
	Char *decoded = text;

	while( *inbuf != '\0' )
	{
		if( slash == TRUE )
		{
			slash = FALSE;

			switch( *inbuf )
			{
				// in case end of string is reached
				// should never happen!!!
				case '\0':
					return;

				case '\\':
					*decoded++ = '\\';
					break;

				case '\'':
					*decoded++ = '\'';
					break;

				case '\"':
					*decoded++ = '\"';
					break;

				case '\?':
					*decoded++ = '\?';
					break;

				case 't':
					*decoded++ = '\t';
					break;

				case 'n':
					*decoded++ = '\n';
					break;

				default:
					*decoded++ = *inbuf;
					break;
			}
		}
		else if( *inbuf != '\\' )
		{
			*decoded++ = *inbuf;
		}
		else
		{
			slash = TRUE;
		}

		inbuf++;
	}
	*decoded = 0;

#if defined(RTS_ZEROHOUR)
	if ( codePage && MultiByteToWideChar( codePage, 0, text, -1, outbuf, MAX_UITEXT_LENGTH*2 ) )
	{
		return;
	}
#endif

	while ( *text )
	{
		*outbuf++ = *text++ & 0x00FF;
	}
	*outbuf = 0;
}

#if !defined(GENONLINE)
//============================================================================
// GameTextManager::getStringCount
//============================================================================

Bool GameTextManager::getStringCount( const char *filename, Int& textCount )
{
	Bool ok = TRUE;
	Int codePage = -1;

	textCount = 0;

	File *file;
	file = TheFileSystem->openFile(filename, File::READ | File::TEXT);
	DEBUG_LOG(("Looking in %s for string file", filename));

	if ( file == nullptr )
	{
		return FALSE;
	}

	while(ok)
	{
		if( !readLine( m_buffer, sizeof( m_buffer) -1, file, &codePage ) )
			break;
		removeLeadingAndTrailing ( m_buffer );

		if( m_buffer[0] == '"' )
		{
				Int len = strlen(m_buffer);
				m_buffer[ len ] = '\n';
				m_buffer[ len+1] = 0;
			readToEndOfQuote( file, &m_buffer[1], m_buffer2, m_buffer3, MAX_UITEXT_LENGTH );
		}
		else if( stricmp( m_buffer, "END") == 0 )
		{
			textCount++;
		}
	}

	textCount += 500;
	file->close();
	file = nullptr;
	return TRUE;
}

#endif
//============================================================================
// GameTextManager::getCSFInfo
//============================================================================

#if defined(GENONLINE)
Bool GameTextManager::getCSFInfo( const Char *filename, LanguageID& language )
#else
Bool GameTextManager::getCSFInfo ( const Char *filename )
#endif
{
	CSFHeader header;
	Bool ok = FALSE;
	File *file = TheFileSystem->openFile(filename, File::READ | File::BINARY);
	DEBUG_LOG(("Looking in %s for compiled string file", filename));

	if ( file != nullptr )
	{
		if ( file->read( &header, sizeof ( header )) == sizeof ( header ) )
		{
			if ( header.id == CSF_ID )
			{
#if !defined(GENONLINE)
				m_textCount = header.num_labels;

#endif
				if ( header.version >= 2 )
				{
#if defined(GENONLINE)
					language = (LanguageID) header.langid;
#else
					m_language = (LanguageID) header.langid;
#endif
				}
				else
				{
#if defined(GENONLINE)
					language = LANGUAGE_ID_US;
#else
					m_language = LANGUAGE_ID_US;
#endif
				}

				ok = TRUE;
			}
		}

		file->close();
		file = nullptr;
	}

	return ok;
}

//============================================================================
// GameTextManager::parseCSF
//============================================================================

#if defined(GENONLINE)
Bool GameTextManager::parseCSF( const Char *filename, StringInfoVec& out, Bool strictCounts )
#else
Bool GameTextManager::parseCSF( const Char *filename )
#endif
{
	File *file;
	Int id;
	Int len;
	Int listCount = 0;
#if defined(GENONLINE)
	Int stringCount = 0;
#endif
	Bool ok = FALSE;
#if defined(GENONLINE)
	Bool headerCountsValid;
#endif
	CSFHeader header;

	file = TheFileSystem->openFile(filename, File::READ | File::BINARY);

	if ( file == nullptr )
	{
		return FALSE;
	}

	if (  file->read ( &header, sizeof ( CSFHeader)) != sizeof ( CSFHeader) )
	{
#if defined(GENONLINE)
		goto quit;
#else
		return FALSE;
#endif
	}

#if defined(GENONLINE)
	// A label record is at least 12 bytes.
	headerCountsValid = header.num_labels >= 0 && header.num_labels <= file->size() / 12 && header.num_strings >= 0;

	// The game's own string file only needs readable records, because the original game never checked the header counts.
	if ( header.id != CSF_ID || ( strictCounts && !headerCountsValid ) )
#else
	while( file->read ( &id, sizeof (id)) == sizeof ( id) )
#endif
	{
#if defined(GENONLINE)
		goto quit;
	}

	if ( headerCountsValid )
	{
		out.reserve( header.num_labels );
	}

	while ( TRUE )
	{
		Int bytesRead = file->read( &id, sizeof(id) );
		if ( bytesRead == 0 )
			break;
		if ( bytesRead != sizeof(id) )
			goto quit;
#endif
		Int num;
		Int num_strings;
#if defined(GENONLINE)
		StringInfo info;
#endif

		if ( id != CSF_LABEL )
		{
			goto quit;
		}

#if defined(GENONLINE)
		if ( file->read ( &num_strings, sizeof ( Int ) ) != (Int)(sizeof ( Int )) ||
			num_strings < 0 || ( strictCounts && num_strings > header.num_strings - stringCount ) )
		{
			goto quit;
		}
#else
		file->read ( &num_strings, sizeof ( Int ));
#endif

#if defined(GENONLINE)
		if ( file->read ( &len, sizeof ( Int ) ) != (Int)(sizeof ( Int )) )
		{
			goto quit;
		}

		if ( len < 0 || len >= MAX_UITEXT_LENGTH )
		{
			goto quit;
		}
#else
		file->read ( &len, sizeof ( Int ) );
#endif

		if ( len )
		{
#if defined(GENONLINE)
			if ( file->read ( m_buffer, len ) != (Int)(len) )
			{
				goto quit;
			}
#else
			file->read ( m_buffer, len );
#endif
		}

		m_buffer[len] = 0;

#if defined(GENONLINE)
		info.label = m_buffer;
#else
		m_stringInfo[listCount].label = m_buffer;

#endif

		if ( len > m_maxLabelLen )
		{
			m_maxLabelLen = len;
		}

		num = 0;

		while ( num < num_strings )
		{
#if defined(GENONLINE)
			if ( file->read ( &id, sizeof ( Int ) ) != (Int)(sizeof ( Int )) )
			{
				goto quit;
			}
#else
		 	file->read ( &id, sizeof ( Int ) );
#endif

			if ( id != CSF_STRING && id != CSF_STRINGWITHWAVE )
			{
				goto quit;
			}

#if defined(GENONLINE)
			if ( file->read ( &len, sizeof ( Int ) ) != (Int)(sizeof ( Int )) )
			{
				goto quit;
			}

			if ( len < 0 || len >= MAX_UITEXT_LENGTH*2 )
			{
				goto quit;
			}
#else
		 	file->read ( &len, sizeof ( Int ) );
#endif

			if ( len )
			{
#if defined(GENONLINE)
#ifdef _WIN32
				if ( file->read ( m_tbuffer, len*sizeof(WideChar) ) != (Int)(len*sizeof(WideChar)) )
				{
					goto quit;
				}
#else
				for (Int i = 0; i < len; ++i)
				{
					UnsignedShort ch = 0;
					if (file->read(&ch, sizeof(ch)) != (Int)sizeof(ch))
					{
						goto quit;
					}
					m_tbuffer[i] = static_cast<WideChar>(ch);
				}
#endif
#else
				file->read ( m_tbuffer, len*sizeof(WideChar) );
#endif
			}

			if ( num == 0 )
			{
				// only use the first string found
				m_tbuffer[len] = 0;

				{
					WideChar *ptr;

					ptr = m_tbuffer;

					while ( *ptr )
					{
#if defined(GENONLINE)
#ifdef _WIN32
						*ptr = ~*ptr;
#else
						*ptr = static_cast<WideChar>(static_cast<UnsignedShort>(~static_cast<UnsignedShort>(*ptr)));
#endif
#else
						*ptr = ~*ptr;
#endif
						ptr++;
					}
				}

				stripSpaces ( m_tbuffer );
#if defined(GENONLINE)
				info.text = m_tbuffer;
#else
				m_stringInfo[listCount].text = m_tbuffer;
#endif
			}

			if ( id == CSF_STRINGWITHWAVE )
			{
#if defined(GENONLINE)
				if ( file->read ( &len, sizeof ( Int ) ) != (Int)(sizeof ( Int )) )
				{
					goto quit;
				}
				if ( len < 0 || len >= MAX_UITEXT_LENGTH )
				{
					goto quit;
				}
#else
			 	file->read ( &len, sizeof ( Int ) );
#endif
				if ( len )
				{
#if defined(GENONLINE)
					if ( file->read ( m_buffer, len ) != (Int)(len) )
					{
						goto quit;
					}
#else
					file->read ( m_buffer, len );
#endif
				}
				m_buffer[len] = 0;

				if ( num == 0 && len )
				{
					// only use the first string found
#if defined(GENONLINE)
					info.speech = m_buffer;
#else
					m_stringInfo[listCount].speech = m_buffer;
#endif
				}

			}

			num++;
		}

#if defined(GENONLINE)
		out.push_back( info );
#endif
		listCount++;
#if defined(GENONLINE)
		stringCount += num_strings;
#endif
	}

	ok = TRUE;
#if defined(GENONLINE)
	if ( listCount != (Int)header.num_labels || stringCount != header.num_strings )
	{
		DEBUG_LOG(("GameText: '%s' header says %d labels and %d strings, file has %d and %d",
			filename, (Int)header.num_labels, (Int)header.num_strings, listCount, stringCount));
		ok = !strictCounts;
	}
#endif

quit:

	file->close();
	file = nullptr;

	return ok;
}


//============================================================================
// GameTextManager::parseStringFile
//============================================================================

#if defined(GENONLINE)
Bool GameTextManager::parseStringFile( const char *filename, StringInfoVec& out, Bool isMapFile, Bool optional )
#else
Bool GameTextManager::parseStringFile( const char *filename )
#endif
{
#if !defined(GENONLINE)
	Int listCount = 0;
#endif
	Bool ok = TRUE;
	Int codePage = -1;
#if defined(GENONLINE)
	LabelSet mapLabels;
#endif

	File *file = TheFileSystem->openFile(filename, File::READ | File::TEXT);

	if ( file == nullptr )
	{
		return FALSE;
	}

	while( ok )
	{
		Int len;
#if defined(GENONLINE)
		StringInfo info;

		if( !readLine( m_buffer, sizeof(m_buffer)-1, file, &codePage ))
#else
		if( !readLine( m_buffer, MAX_UITEXT_LENGTH, file, &codePage ))
#endif
		{
			break;
		}

#if defined(GENONLINE)
		if ( strlen( m_buffer ) >= sizeof(m_buffer)-1 )
		{
			ok = FALSE;
			goto quit;
		}

#endif
		removeLeadingAndTrailing ( m_buffer );

		if( ( *(unsigned short *)m_buffer == 0x2F2F) || !m_buffer[0])			//	0x2F2F is Hex for //
			continue;

#if defined(GENONLINE)
		// Map strings bypass mergeStringFile, which handles duplicates for global strings.
		if ( isMapFile && mapLabels.find( m_buffer ) != mapLabels.end() )
#else
		// make sure label is unique

		for ( Int i = 0; i < listCount; i++ )
#endif
		{
#if defined(GENONLINE)
			DEBUG_CRASH ( ("String label '%s' multiply defined!", m_buffer ));
#else
			if ( stricmp ( m_stringInfo[i].label.str(), m_buffer ) == 0)
			{
				DEBUG_CRASH ( ("String label '%s' multiply defined!", m_buffer ));
			}
#endif
		}

#if defined(GENONLINE)
		info.label = m_buffer;
#else
		m_stringInfo[listCount].label = m_buffer;
#endif
		len = strlen ( m_buffer );


		if ( len > m_maxLabelLen )
		{
			m_maxLabelLen = len;
		}

		Bool readString = FALSE;
		while( ok )
		{
#if defined(GENONLINE)
			if (!readLine ( m_buffer, sizeof(m_buffer)-2, file ))
			{
				if ( !optional )
				{
					DEBUG_CRASH (("Unexpected end of string file"));
				}
				ok = FALSE;
				goto quit;
			}

			if ( strlen( m_buffer ) >= sizeof(m_buffer)-2 )
#else
			if (!readLine ( m_buffer, sizeof(m_buffer)-1, file ))
#endif
			{
#if !defined(GENONLINE)
				DEBUG_CRASH (("Unexpected end of string file"));
#endif
				ok = FALSE;
				goto quit;
			}

			removeLeadingAndTrailing ( m_buffer );

			if( m_buffer[0] == '"' )
			{
				len = strlen(m_buffer);
				m_buffer[ len ] = '\n';
				m_buffer[ len+1] = 0;
#if defined(GENONLINE)
				if ( !readToEndOfQuote( file, &m_buffer[1], m_buffer2, m_buffer3, MAX_UITEXT_LENGTH ) )
				{
					ok = FALSE;
					goto quit;
				}
#else
				readToEndOfQuote( file, &m_buffer[1], m_buffer2, m_buffer3, MAX_UITEXT_LENGTH );

#endif

				if ( readString )
				{
#if defined(GENONLINE)
					if ( optional )
					{
						ok = FALSE;
						goto quit;
					}
					DEBUG_CRASH ( ("String label '%s' has more than one string defined!", info.label.str()));
#else
					// only one string per label allows
						DEBUG_CRASH ( ("String label '%s' has more than one string defined!", m_stringInfo[listCount].label.str()));
#endif
				}
				else
				{
					// Copy string into new home
					translateCopy( m_tbuffer, m_buffer2, codePage );
					stripSpaces ( m_tbuffer );

#if defined(GENONLINE)
					UnicodeString text = UnicodeString(m_tbuffer);
					// GenOnline @feature arcticdolphin 28/11/2026 Map strings follow the chat filter option of the player.
					if ( isMapFile )
						FilterInboundChat(text, false);

					info.text = text;
					info.speech = m_buffer3;
#else
					m_stringInfo[listCount].text = m_tbuffer ;
					m_stringInfo[listCount].speech = m_buffer3;
#endif
					readString = TRUE;
				}
			}
			else if ( stricmp ( m_buffer, "END" ) == 0)
			{
				break;
			}
		}

#if defined(GENONLINE)
		if ( !readString )
		{
			DEBUG_LOG(("String label '%s' has no string, skipping", info.label.str()));
			continue;
		}

		if ( isMapFile )
			mapLabels.insert( info.label );
		out.push_back( info );
#else
		listCount++;
#endif
	}

quit:

	file->close();
	file = nullptr;

	return ok;
}

//============================================================================
// GameTextManager::initMapStringFile
//============================================================================

void GameTextManager::initMapStringFile( const AsciiString& filename )
{
#if defined(GENONLINE)
	StringInfoVec parsed;
	if ( !parseStringFile( filename.str(), parsed, TRUE, FALSE ) )
	{
		parsed.clear();
	}
#else
	m_mapTextCount = 0;
	getStringCount( filename.str(), m_mapTextCount );
#endif

#if defined(GENONLINE)
	m_mapTextCount = (Int)parsed.size();
#endif
	m_mapStringInfo = NEW StringInfo[m_mapTextCount];
#if defined(GENONLINE)
	std::copy( parsed.begin(), parsed.end(), m_mapStringInfo );
#else

	parseMapStringFile( filename.str() );
#endif

	m_mapStringLUT = NEW StringLookUp[m_mapTextCount];

	StringLookUp *lut = m_mapStringLUT;
	StringInfo *info = m_mapStringInfo;

	for ( Int i = 0; i < m_mapTextCount; i++ )
	{
		lut->info = info;
		lut->label = &info->label;
		lut++;
		info++;
	}

	qsort( m_mapStringLUT, m_mapTextCount, sizeof(StringLookUp), compareLUT  );
}

#if !defined(GENONLINE)
//============================================================================
// GameTextManager::parseMapStringFile
//============================================================================

Bool GameTextManager::parseMapStringFile( const char *filename )
{
	Int listCount = 0;
	Bool ok = TRUE;
	Int codePage = -1;

	File *file;

	file = TheFileSystem->openFile(filename, File::READ | File::TEXT);
	if ( file == nullptr )
	{
		return FALSE;
	}

	while( ok )
	{
		Int len;
		if( !readLine( m_buffer, MAX_UITEXT_LENGTH, file, &codePage ))
		{
			break;
		}

		removeLeadingAndTrailing ( m_buffer );

		if( ( *(unsigned short *)m_buffer == 0x2F2F) || !m_buffer[0])			//	0x2F2F is Hex for //
			continue;

		// make sure label is unique

		for ( Int i = 0; i < listCount; i++ )
		{
			if ( stricmp ( m_mapStringInfo[i].label.str(), m_buffer ) == 0)
			{
				DEBUG_CRASH ( ("String label '%s' multiply defined!", m_buffer ));
			}
		}

		m_mapStringInfo[listCount].label = m_buffer;
		len = strlen ( m_buffer );


		if ( len > m_maxLabelLen )
		{
			m_maxLabelLen = len;
		}

		Bool readString = FALSE;
		while( ok )
		{
			if (!readLine ( m_buffer, sizeof(m_buffer)-1, file ))
			{
				DEBUG_CRASH (("Unexpected end of string file"));
				ok = FALSE;
				goto quit;
			}

			removeLeadingAndTrailing ( m_buffer );

			if( m_buffer[0] == '"' )
			{
				len = strlen(m_buffer);
				m_buffer[ len ] = '\n';
				m_buffer[ len+1] = 0;
				readToEndOfQuote( file, &m_buffer[1], m_buffer2, m_buffer3, MAX_UITEXT_LENGTH );


				if ( readString )
				{
					// only one string per label allowed
						DEBUG_CRASH ( ("String label '%s' has more than one string defined!", m_stringInfo[listCount].label.str()));
				}
				else
				{
					// Copy string into new home
					translateCopy( m_tbuffer, m_buffer2, codePage );
					stripSpaces ( m_tbuffer );

					UnicodeString text = UnicodeString(m_tbuffer);
					if (TheLanguageFilter)
						TheLanguageFilter->filterLine(text);

					m_mapStringInfo[listCount].text = text;
					m_mapStringInfo[listCount].speech = m_buffer3;
					readString = TRUE;
				}
			}
			else if ( stricmp ( m_buffer, "END" ) == 0)
			{
				break;
			}
		}

		listCount++;
	}

quit:

	file->close();
	file = nullptr;

	return ok;
}
#endif

//============================================================================
// *GameTextManager::fetch
//============================================================================

UnicodeString GameTextManager::fetch( const Char *label, Bool *exists )
{
	DEBUG_ASSERTCRASH ( m_initialized, ("String Manager has not been m_initialized") );

	if( m_stringInfo == nullptr )
	{
		if( exists )
			*exists = FALSE;
		return m_failed;
	}

	StringLookUp *lookUp;
	StringLookUp key;
	AsciiString lb;
	lb = label;
	key.info = nullptr;
	key.label = &lb;

	lookUp = (StringLookUp *) bsearch( &key, (void*) m_stringLUT, m_textCount, sizeof(StringLookUp), compareLUT );

	if ( lookUp == nullptr && m_mapStringLUT && m_mapTextCount )
	{
		lookUp = (StringLookUp *) bsearch( &key, (void*) m_mapStringLUT, m_mapTextCount, sizeof(StringLookUp), compareLUT );
	}

	if( lookUp == nullptr )
	{

		// string not found
		if( exists )
			*exists = FALSE;

		// See if we already have the missing string
		UnicodeString missingString;
		missingString.format(L"MISSING: '%hs'", label);

		NoString *noString = m_noStringList;

		while ( noString )
		{
			if (noString->text == missingString)
				return missingString;

			noString = noString->next;
		}

		//DEBUG_LOG(("*** MISSING:'%s' ***", label));
		// Remember file could have been altered at this point.
		noString = NEW NoString;
		noString->text = missingString;
		noString->next = m_noStringList;
		m_noStringList = noString;
		return noString->text;
	}
	if( exists )
		*exists = TRUE;
	return lookUp->info->text;
}

//============================================================================
// *GameTextManager::fetch
//============================================================================

UnicodeString GameTextManager::fetch( AsciiString label, Bool *exists )
{
	return fetch(label.str(), exists);
}

//============================================================================
// *GameTextManager::fetchFormat
//============================================================================

UnicodeString GameTextManager::fetchFormat( const Char *label, ... )
{
	Bool exists;
	UnicodeString str = fetch(label, &exists);
	if (exists)
	{
		UnicodeString strFormat;

		va_list args;
		va_start(args, label);
		strFormat.format_va(str.str(), args);
		va_end(args);

		str = strFormat;
	}
	return str;
}

//============================================================================
// GameTextManager::fetchOrSubstitute
//============================================================================

UnicodeString GameTextManager::fetchOrSubstitute( const Char *label, const WideChar *substituteText )
{
	Bool exists;
	UnicodeString str = fetch(label, &exists);
	if (!exists)
		str = substituteText;
	return str;
}

//============================================================================
// GameTextManager::fetchOrSubstituteFormat
//============================================================================

UnicodeString GameTextManager::fetchOrSubstituteFormat( const Char *label, const WideChar *substituteFormat, ... )
{
	va_list args;
	va_start(args, substituteFormat);
	UnicodeString str = fetchOrSubstituteFormatVA(label, substituteFormat, args);
	va_end(args);

	return str;
}

//============================================================================
// GameTextManager::fetchOrSubstituteFormatVA
//============================================================================

UnicodeString GameTextManager::fetchOrSubstituteFormatVA( const Char *label, const WideChar *substituteFormat, va_list args )
{
	Bool exists;
	UnicodeString str = fetch(label, &exists);
	if (exists)
	{
		UnicodeString strFormat;
#if defined(GENONLINE)
		// GenOnline @bugfix arcticdolphin 04/12/2026 Format the fetched text, the empty result string gave blank labels.
		strFormat.format_va(str.str(), args);
#else
		strFormat.format_va(strFormat.str(), args);
#endif
		str = strFormat;
	}
	else
	{
		str.format_va(substituteFormat, args);
	}

	return str;
}

//============================================================================
// GameTextManager::getStringsWithLabelPrefix
//============================================================================

AsciiStringVec& GameTextManager::getStringsWithLabelPrefix(AsciiString label)
{
	m_asciiStringVec.clear();
	if (m_stringLUT) {
		for (int i = 0; i < m_textCount; ++i) {
			if (strstr(m_stringLUT[i].label->str(), label.str()) == m_stringLUT[i].label->str()) {
				m_asciiStringVec.push_back(*m_stringLUT[i].label);
			}
		}
	}
	if (m_mapStringLUT) {
		for (int i = 0; i < m_mapTextCount; ++i) {
			if (strstr(m_mapStringLUT[i].label->str(), label.str()) == m_mapStringLUT[i].label->str()) {
				m_asciiStringVec.push_back(*m_mapStringLUT[i].label);
			}
		}
	}
	return m_asciiStringVec;
}

//============================================================================
// GameTextManager::readLine
//============================================================================

Bool	GameTextManager::readLine( char *buffer, Int max, File *file, Int *codePage )
{
#if defined(RTS_ZEROHOUR)
	Char *line = buffer;
#endif
	Bool ok = FALSE;

	while ( max && file->read( buffer, 1 ) == 1 )
	{
		ok = TRUE;

		if ( *buffer == '\n' )
		{
			break;
		}

		buffer++;
		max--;
	}

	*buffer = 0;

#if defined(RTS_ZEROHOUR)
	if ( codePage && *codePage == -1 && ok )
	{
		*codePage = 0;
		if ( strncmp( line, "\xEF\xBB\xBF", 3 ) == 0 )
		{
			*codePage = CP_UTF8;
			memmove( line, line + 3, strlen( line + 3 ) + 1 );
		}
		else if ( strcmp( line, "// encoding: utf-8" ) == 0 || strcmp( line, "// encoding: utf-8\r" ) == 0 )
		{
			*codePage = CP_UTF8;
		}
		else if ( strcmp( line, "// encoding: windows-1251" ) == 0 || strcmp( line, "// encoding: windows-1251\r" ) == 0 )
		{
			*codePage = 1251;
		}
	}
#endif
	return ok;
}

//============================================================================
// GameTextManager::readChar
//============================================================================

Int	GameTextManager::readChar( File *file )
{
	UnsignedByte ch;

	if ( file->read( &ch, 1 ) == 1 )
	{
		return ch;
	}

	return EOF;
}

//============================================================================
// compareLUT
//============================================================================

static int __cdecl compareLUT ( const void *i1,  const void*i2)
{
	StringLookUp *lut1 = (StringLookUp*) i1;
	StringLookUp *lut2 = (StringLookUp*) i2;

	return stricmp( lut1->label->str(), lut2->label->str());
}

//============================================================================
// GameTextManager::reloadthefuckingstringlist -- used by the worldbuilder (Adriane/Deathscythe)
//============================================================================
void GameTextManager::reloadMapStrings(const AsciiString& filename)
{
    // Clear current map strings
    reset();

    // Re-init from the given map file
    initMapStringFile(filename);
}