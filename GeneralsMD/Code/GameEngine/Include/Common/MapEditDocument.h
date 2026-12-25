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

// FILE: MapEditDocument.h ////////////////////////////////////////////////////////////////////////
//
// A .map file held open for editing.  It keeps the file as the chunks it is made of and rewrites only
// the ones an edit touches, so scripts, sides, lighting and anything it does not know come back out
// byte for byte.  It reads no engine global, so the tests run it on bytes alone.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __MAPEDITDOCUMENT_H_
#define __MAPEDITDOCUMENT_H_

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

#include <vector>

class MapEditDocument
{
public:
	/// cells a side of the playable ground: the generator's own least and most (RandomMapGenerator.h)
	enum { MIN_CELLS = 64, MAX_CELLS = 1600 };
	/// the seats of the largest shipped maps
	enum { MAX_STARTS = 8 };

	MapEditDocument( void );

	/** Take an uncompressed map's bytes.  FALSE, and the document unchanged, when they are not a map
		this class can edit: a damaged file, or one of the first two formats with their finer cells. */
	Bool load( const std::vector<char> &bytes );
	void save( std::vector<char> &bytesOut ) const;

	/// a flat map of one ground with no start on it
	Bool createFlat( Int cellsX, Int cellsY );

	Int getCellsX( void ) const { return m_width - 2 * m_border; }
	Int getCellsY( void ) const { return m_height - 2 * m_border; }

	/** Grow or shrink the playable ground evenly on every side.  New ground carries on the edge's height
		and texture; what stands beyond a smaller map's height map goes, and a start is moved in to the
		edge.  shiftOut is how far everything that stayed has moved, in world units. */
	Bool resize( Int cellsX, Int cellsY, Coord2D *shiftOut );

	/// the starts from Player_1_Start up, without a gap, in world units
	const std::vector<Coord2D> &getStarts( void ) const { return m_starts; }
	/** Move a start, or add the next one (index is the count).  The base areas the computer's scripts
		ask about go with it.  FALSE past MAX_STARTS or off the playable ground. */
	Bool setStart( Int index, const Coord2D &at );
	/// Take a start away; the ones after it move down a number
	Bool removeStart( Int index );

	/// forget the name a shipped map's string table gives it, so a copy shows its own file name
	void clearDisplayName( void );

private:
	struct Name
	{
		AsciiString text;
		UnsignedInt id;
	};
	struct Chunk
	{
		UnsignedInt id;
		UnsignedShort version;
		std::vector<char> body;
	};

	UnsignedInt idFor( const char *name );
	const char *nameOf( UnsignedInt id ) const;
	Int findChunk( const char *name ) const;
	void readSize( const Chunk &heights );
	void readStarts( void );
	void keepStartsOnMap( void );
	void addStartObject( Int index, const Coord2D &at );
	Int findStartObject( Int index ) const;
	Bool isNamedWaypoint( const Chunk &object, const char *name ) const;
	void renameWaypoint( Chunk &object, const char *name );
	void splitChunks( const std::vector<char> &body, size_t from, std::vector<Chunk> &chunksOut ) const;
	static void joinChunks( const std::vector<Chunk> &chunks, std::vector<char> &bodyOut );
	void resizeHeights( Chunk &chunk, Int width, Int height, Int offsetX, Int offsetY ) const;
	void resizeTiles( Chunk &chunk, Int width, Int height, Int offsetX, Int offsetY ) const;
	void resizeObjects( const Coord2D &shift, Int width, Int height );
	void flattenGround( void );

	std::vector<Name> m_names;				///< the file's table of chunk and dictionary names, in its order
	std::vector<Chunk> m_chunks;			///< every top chunk but the two below
	std::vector<Chunk> m_objects;			///< the chunks inside ObjectsList
	Int m_width, m_height, m_border;	///< of the height map, border included, in cells
	std::vector<Coord2D> m_starts;
};

#endif // __MAPEDITDOCUMENT_H_
