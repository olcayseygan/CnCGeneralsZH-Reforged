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

// Arabic, typed by a player (chat, names, lobby text) or the game's own words in Arabic, made drawable by a
// renderer that draws one character at a time (GitHub #321). Arabic letters change shape with their
// neighbours and the line reads right to left; GDI's per-character ExtTextOutW and the FreeType rasteriser
// do neither, so a typed word came out as isolated letters in the wrong order. Each letter is swapped for
// its joined form from the Unicode presentation forms, which Arial carries,
// lam and alef become their ligature, and a line holding Arabic is laid out right to left with Latin words
// and numbers kept left to right inside it.
//
// A right-to-left paragraph is broken into lines before it is put in drawing order (breakLine), so its first
// words stand on its first line. An edit box keeps a right-to-left line's newest letters, at its left, in
// view and puts the caret there; the composing text of an input method is still drawn after it.
#pragma once
#ifndef LIB_ARABICTEXT_H
#define LIB_ARABICTEXT_H

#include "Lib/WideChar.h"
#include <vector>

namespace ArabicText
{

enum JoiningType
{
	JOINS_NONE,		///< a hamza: never joins
	JOINS_RIGHT,	///< alef, dal, reh, waw: joins the letter before it only, two forms
	JOINS_DUAL,		///< beh, seen, lam: joins on both sides, four forms
	JOINS_CAUSING,	///< the tatweel: joins both sides and has no forms of its own
};

struct LetterForms
{
	WideChar letter;
	WideChar isolated;	///< the final, initial and medial forms follow it in that order
	JoiningType joining;
};

/// U+0621 to U+064A and the Persian and Urdu letters every Arabic keyboard layout types
static const LetterForms THE_LETTER_FORMS[] =
{
	{ 0x0621, 0xFE80, JOINS_NONE },  { 0x0622, 0xFE81, JOINS_RIGHT }, { 0x0623, 0xFE83, JOINS_RIGHT },
	{ 0x0624, 0xFE85, JOINS_RIGHT }, { 0x0625, 0xFE87, JOINS_RIGHT }, { 0x0626, 0xFE89, JOINS_DUAL },
	{ 0x0627, 0xFE8D, JOINS_RIGHT }, { 0x0628, 0xFE8F, JOINS_DUAL },  { 0x0629, 0xFE93, JOINS_RIGHT },
	{ 0x062A, 0xFE95, JOINS_DUAL },  { 0x062B, 0xFE99, JOINS_DUAL },  { 0x062C, 0xFE9D, JOINS_DUAL },
	{ 0x062D, 0xFEA1, JOINS_DUAL },  { 0x062E, 0xFEA5, JOINS_DUAL },  { 0x062F, 0xFEA9, JOINS_RIGHT },
	{ 0x0630, 0xFEAB, JOINS_RIGHT }, { 0x0631, 0xFEAD, JOINS_RIGHT }, { 0x0632, 0xFEAF, JOINS_RIGHT },
	{ 0x0633, 0xFEB1, JOINS_DUAL },  { 0x0634, 0xFEB5, JOINS_DUAL },  { 0x0635, 0xFEB9, JOINS_DUAL },
	{ 0x0636, 0xFEBD, JOINS_DUAL },  { 0x0637, 0xFEC1, JOINS_DUAL },  { 0x0638, 0xFEC5, JOINS_DUAL },
	{ 0x0639, 0xFEC9, JOINS_DUAL },  { 0x063A, 0xFECD, JOINS_DUAL },  { 0x0640, 0x0640, JOINS_CAUSING },
	{ 0x0641, 0xFED1, JOINS_DUAL },  { 0x0642, 0xFED5, JOINS_DUAL },  { 0x0643, 0xFED9, JOINS_DUAL },
	{ 0x0644, 0xFEDD, JOINS_DUAL },  { 0x0645, 0xFEE1, JOINS_DUAL },  { 0x0646, 0xFEE5, JOINS_DUAL },
	{ 0x0647, 0xFEE9, JOINS_DUAL },  { 0x0648, 0xFEED, JOINS_RIGHT }, { 0x0649, 0xFEEF, JOINS_RIGHT },
	{ 0x064A, 0xFEF1, JOINS_DUAL },
	{ 0x067E, 0xFB56, JOINS_DUAL },  { 0x0686, 0xFB7A, JOINS_DUAL },  { 0x0698, 0xFB8A, JOINS_RIGHT },
	{ 0x06A9, 0xFB8E, JOINS_DUAL },  { 0x06AF, 0xFB92, JOINS_DUAL },  { 0x06CC, 0xFBFC, JOINS_DUAL },
};

enum
{
	FORM_ISOLATED = 0, FORM_FINAL = 1, FORM_INITIAL = 2, FORM_MEDIAL = 3,
	LETTER_LAM = 0x0644,
	HALF_SPACE = 0x200C,	///< Persian's zero width non-joiner: parts two letters that would join, draws nothing
	LAM_ALEF_COUNT = 4,
	LETTER_COUNT = sizeof( THE_LETTER_FORMS ) / sizeof( THE_LETTER_FORMS[ 0 ] ),
};

/// the alef that follows a lam, and the isolated lam-alef ligature it makes; the final form is one past it
static const WideChar THE_LAM_ALEFS[ LAM_ALEF_COUNT ][ 2 ] =
{
	{ 0x0622, 0xFEF5 }, { 0x0623, 0xFEF7 }, { 0x0625, 0xFEF9 }, { 0x0627, 0xFEFB },
};

inline const LetterForms *formsOf( WideChar ch )
{
	for( int i = 0; i < LETTER_COUNT; ++i )
		if( THE_LETTER_FORMS[ i ].letter == ch )
			return &THE_LETTER_FORMS[ i ];
	return 0;
}

/// a vowel mark or other combining sign, which a joining letter looks through
inline bool isTransparent( WideChar ch )
{
	return ( ch >= 0x064B && ch <= 0x065F ) || ch == 0x0670 || ( ch >= 0x06D6 && ch <= 0x06ED );
}

/// Arabic-Indic and Persian digits: written inside right-to-left text, read left to right
inline bool isArabicDigit( WideChar ch )
{
	return ( ch >= 0x0660 && ch <= 0x0669 ) || ( ch >= 0x06F0 && ch <= 0x06F9 );
}

inline bool isRightToLeft( WideChar ch )
{
	if( isArabicDigit( ch ) )
		return false;
	return ( ch >= 0x0590 && ch <= 0x08FF ) || ( ch >= 0xFB1D && ch <= 0xFDFF ) || ( ch >= 0xFE70 && ch <= 0xFEFF );
}

/// a character that keeps its own left-to-right order inside a right-to-left line: Latin, digits, Arabic digits
inline bool isLeftToRight( WideChar ch )
{
	if( isArabicDigit( ch ) )
		return true;
	if( isRightToLeft( ch ) || ch == HALF_SPACE )
		return false;
	return ( ch >= '0' && ch <= '9' ) || ( ch >= 'A' && ch <= 'Z' ) || ( ch >= 'a' && ch <= 'z' ) || ch >= 0x00C0;
}

/// does this text hold anything the two passes below would change
inline bool needsPreparing( const WideChar *text )
{
	for( ; *text != 0; ++text )
		if( isRightToLeft( *text ) )
			return true;
	return false;
}

inline WideChar mirrored( WideChar ch )
{
	switch( ch )
	{
		case '(': return ')';
		case ')': return '(';
		case '[': return ']';
		case ']': return '[';
		case '{': return '}';
		case '}': return '{';
		case '<': return '>';
		case '>': return '<';
		case 0x00AB: return 0x00BB;	// the double angle quotation marks
		case 0x00BB: return 0x00AB;
		default: return ch;
	}
}

/// the joining type of the nearest letter before index, past vowel marks; JOINS_NONE at the line's start
inline JoiningType joiningBefore( const WideChar *line, int index )
{
	for( int i = index - 1; i >= 0; --i )
		if( !isTransparent( line[ i ] ) )
		{
			const LetterForms *forms = formsOf( line[ i ] );
			return forms ? forms->joining : JOINS_NONE;
		}
	return JOINS_NONE;
}

/// the nearest letter after index, past vowel marks, or -1
inline int letterAfter( const WideChar *line, int length, int index )
{
	for( int i = index + 1; i < length; ++i )
		if( !isTransparent( line[ i ] ) )
			return i;
	return -1;
}

/** One line's letters in their joined forms, in logical order. Returns the length written to out, which
	* holds length characters at most: a lam-alef is one character where the line had two. Vowel marks are left
	* out, as print leaves most of them out: drawn one at a time, each comes on a dotted circle of its own. */
inline int shapeLine( const WideChar *line, int length, WideChar *out )
{
	int written = 0;
	for( int i = 0; i < length; ++i )
	{
		const WideChar ch = line[ i ];
		if( isTransparent( ch ) || ch == HALF_SPACE )
			continue;
		const LetterForms *forms = formsOf( ch );
		if( forms == 0 || forms->joining == JOINS_CAUSING )
		{
			out[ written++ ] = ch;
			continue;
		}

		const JoiningType before = joiningBefore( line, i );
		const bool joinsBefore = forms->joining != JOINS_NONE && ( before == JOINS_DUAL || before == JOINS_CAUSING );
		const int next = letterAfter( line, length, i );

		if( ch == LETTER_LAM && next >= 0 )
		{
			int lamAlef = 0;
			for( int k = 0; k < LAM_ALEF_COUNT && lamAlef == 0; ++k )
				if( THE_LAM_ALEFS[ k ][ 0 ] == line[ next ] )
					lamAlef = THE_LAM_ALEFS[ k ][ 1 ];
			if( lamAlef != 0 )
			{
				out[ written++ ] = (WideChar)( joinsBefore ? lamAlef + FORM_FINAL : lamAlef );
				i = next;
				continue;
			}
		}

		const LetterForms *nextForms = next >= 0 ? formsOf( line[ next ] ) : 0;
		const bool joinsAfter = ( forms->joining == JOINS_DUAL ) && nextForms != 0 && nextForms->joining != JOINS_NONE;
		int form = FORM_ISOLATED;
		if( joinsBefore && joinsAfter )
			form = FORM_MEDIAL;
		else if( joinsBefore )
			form = FORM_FINAL;
		else if( joinsAfter )
			form = FORM_INITIAL;
		out[ written++ ] = (WideChar)( forms->isolated + form );
	}
	return written;
}

inline bool isStrong( WideChar ch )
{
	return isLeftToRight( ch ) || isRightToLeft( ch );
}

/// reverse line[ start .. end ] and the directions beside it
inline void reverseRun( WideChar *line, bool *leftToRight, int start, int end )
{
	for( ; start < end; ++start, --end )
	{
		const WideChar ch = line[ start ];
		line[ start ] = line[ end ];
		line[ end ] = ch;
		const bool direction = leftToRight[ start ];
		leftToRight[ start ] = leftToRight[ end ];
		leftToRight[ end ] = direction;
	}
}

/// the game's own words are Arabic: every line holding Arabic reads right to left, whatever Latin names it carries
inline bool &interfaceReadsRightToLeft()
{
	static bool rightToLeft = false;
	return rightToLeft;
}

/** Does a line read right to left as a whole. In an Arabic interface one Arabic letter is enough: a mode's
	* Latin name has more letters than the Arabic word beside it. In any other the letters vote, digits left
	* out, and a leading "[name]" does not, since the game writes chat as "[sender] message" and an Arabic name
	* must not turn an English message round; a tie goes to the first letter, as the Unicode bidi rules would
	* decide it.
	* ponytail: a vote, not the rules' first strong letter; a line mixing two long sentences can pick the
	* other side. Explicit direction marks would settle it if players ever need them. */
inline bool readsRightToLeft( const WideChar *line, int length )
{
	if( interfaceReadsRightToLeft() )
	{
		for( int i = 0; i < length; ++i )
			if( isRightToLeft( line[ i ] ) )
				return true;
		return false;
	}
	int start = 0;
	if( length > 0 && line[ 0 ] == '[' )
		for( int i = 1; i < length; ++i )
			if( line[ i ] == ']' )
			{
				start = i + 1;
				break;
			}
	int rightToLeftLetters = 0, leftToRightLetters = 0;
	for( int i = start; i < length; ++i )
	{
		const WideChar ch = line[ i ];
		if( isRightToLeft( ch ) )
			++rightToLeftLetters;
		else if( isLeftToRight( ch ) && !isArabicDigit( ch ) && !( ch >= '0' && ch <= '9' ) )
			++leftToRightLetters;
	}
	if( rightToLeftLetters != leftToRightLetters )
		return rightToLeftLetters > leftToRightLetters;
	for( int i = 0; i < length; ++i )
		if( isStrong( line[ i ] ) )
			return isRightToLeft( line[ i ] );
	return true;
}

inline bool isDigit( WideChar ch )
{
	return ( ch >= '0' && ch <= '9' ) || isArabicDigit( ch );
}

/// a sign written against a number, "-5", "+25", "$500" or "55%", which reads left to right with it
inline bool belongsToNumber( const WideChar *line, int length, int index )
{
	const WideChar ch = line[ index ];
	const bool digitAfter = index + 1 < length && isDigit( line[ index + 1 ] );
	const bool digitBefore = index > 0 && isDigit( line[ index - 1 ] );
	if( ch == '+' || ch == '-' || ch == '$' )
		return digitAfter && !digitBefore && ( index == 0 || !isRightToLeft( line[ index - 1 ] ) );
	return ch == '%' && digitBefore;
}

/// the "[" of a clan's tag before a Latin name, "[IRON] Name": its "]" stands inside the Latin run, so it opens it
inline bool opensLatinRun( const WideChar *line, int length, int index )
{
	if( line[ index ] != '[' )
		return false;
	int i = index + 1;
	for( ; i < length && line[ i ] != ']'; ++i )
		if( isRightToLeft( line[ i ] ) )
			return false;
	while( i < length && !isStrong( line[ i ] ) )
		++i;
	return i < length && !isRightToLeft( line[ i ] );
}

/** One shaped line put into drawing order, left to right on the screen. A line that reads right to left
	* (baseRightToLeft) is reversed whole and then every run of Latin or digits, with the spaces between its words,
	* put back the right way round; a line that starts in Latin ("Player X has been defeated" with an
	* Arabic name for X) keeps its order and reverses only its Arabic runs. A space or a sign between two
	* letters of one direction takes theirs, anywhere else the line's. In place. */
inline void reorderLine( WideChar *line, int length, bool baseRightToLeft )
{
	bool leftToRight[ 1024 ];
	if( length > (int)( sizeof( leftToRight ) / sizeof( leftToRight[ 0 ] ) ) )
		return;
	for( int i = 0; i < length; ++i )
	{
		if( isStrong( line[ i ] ) || belongsToNumber( line, length, i ) || opensLatinRun( line, length, i ) )
		{
			leftToRight[ i ] = !isRightToLeft( line[ i ] );
			continue;
		}
		int before = i - 1, after = i + 1;
		while( before >= 0 && !isStrong( line[ before ] ) )
			--before;
		while( after < length && !isStrong( line[ after ] ) )
			++after;
		const bool beforeRightToLeft = before >= 0 ? isRightToLeft( line[ before ] ) : baseRightToLeft;
		const bool afterRightToLeft = after < length ? isRightToLeft( line[ after ] ) : baseRightToLeft;
		leftToRight[ i ] = !( beforeRightToLeft == afterRightToLeft ? beforeRightToLeft : baseRightToLeft );
		if( !leftToRight[ i ] )
			line[ i ] = mirrored( line[ i ] );
	}

	if( baseRightToLeft )
		reverseRun( line, leftToRight, 0, length - 1 );
	for( int start = 0; start < length; )
	{
		// the runs still the wrong way round: Latin in a reversed line, Arabic in a line left as it was
		if( leftToRight[ start ] != baseRightToLeft )
		{
			++start;
			continue;
		}
		int end = start;
		while( end + 1 < length && leftToRight[ end + 1 ] == baseRightToLeft )
			++end;
		reverseRun( line, leftToRight, start, end );
		start = end + 1;
	}
}

/** A shaped line, still in reading order, broken where Render2DSentenceClass would break it: a space whose
	* next word would reach wrapWidth becomes a line break. Returns the end of the piece that begins at start,
	* which is a line break's index or length. */
template< class WidthOf >
inline int breakLine( WideChar *line, int length, int start, float wrapWidth, const WidthOf &widthOf )
{
	float lineWidth = 0.0f;
	for( int i = start; i < length; ++i )
	{
		if( line[ i ] == ' ' )
		{
			float wordWidth = widthOf( ' ' );
			for( int k = i + 1; k < length && line[ k ] > ' '; ++k )
				wordWidth += widthOf( line[ k ] );
			if( lineWidth + wordWidth >= wrapWidth )
			{
				line[ i ] = '\n';
				return i;
			}
		}
		lineWidth += widthOf( line[ i ] );
	}
	return length;
}

/** text made drawable, line by line, into out, which holds capacity characters with its terminator.
	* A line without right-to-left characters is copied as it is, and one that reads left to right is left for the
	* renderer to wrap. wrapWidth 0 breaks nothing; widthOf gives a drawn character's width. Spaces a line starts
	* with stay at its left, where the lobby draws a player's badges over them. lineReadsRightToLeft gets one
	* entry for every line written, but for an empty last one. */
template< class WidthOf >
inline void prepareWrapped( const WideChar *text, WideChar *out, int capacity, float wrapWidth, const WidthOf &widthOf,
	std::vector<bool> *lineReadsRightToLeft = 0 )
{
	int written = 0;
	while( *text != 0 && written < capacity - 1 )
	{
		int length = 0;
		while( text[ length ] != 0 && text[ length ] != '\n' )
			++length;
		if( length > capacity - 1 - written )
			length = capacity - 1 - written;

		bool rightToLeft = false;
		for( int i = 0; i < length && !rightToLeft; ++i )
			rightToLeft = isRightToLeft( text[ i ] );
		if( rightToLeft )
		{
			WideChar *line = out + written;
			const int shaped = shapeLine( text, length, line );
			const bool baseRightToLeft = readsRightToLeft( line, shaped );
			for( int start = 0, end = -1; end < shaped; start = end + 1 )
			{
				end = baseRightToLeft && wrapWidth > 0.0f ? breakLine( line, shaped, start, wrapWidth, widthOf ) : shaped;
				while( start < end && line[ start ] == ' ' )
					++start;
				reorderLine( line + start, end - start, baseRightToLeft );
				if( lineReadsRightToLeft )
					lineReadsRightToLeft->push_back( baseRightToLeft );
			}
			written += shaped;
		}
		else
		{
			for( int i = 0; i < length; ++i )
				out[ written++ ] = text[ i ];
			if( lineReadsRightToLeft )
				lineReadsRightToLeft->push_back( false );
		}

		text += length;
		if( *text == '\n' && written < capacity - 1 )
		{
			out[ written++ ] = '\n';
			++text;
		}
	}
	out[ written ] = 0;
}

struct NoWidth
{
	float operator()( WideChar ) const { return 0.0f; }
};

/// text made drawable without breaking any line
inline void prepare( const WideChar *text, WideChar *out, int capacity )
{
	prepareWrapped( text, out, capacity, 0.0f, NoWidth() );
}

}	// namespace ArabicText

#endif	// LIB_ARABICTEXT_H
