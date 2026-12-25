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

// FILE: MapEditDocument.cpp //////////////////////////////////////////////////////////////////////
//
// The map file as chunks (MapEditDocument.h).  The layouts written here are the ones
// WorldHeightMapData.cpp, WorldHeightMap.cpp and PolygonTrigger.cpp read.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/Dict.h"
#include "Common/Errors.h"
#include "Common/MapEditDocument.h"
#include "Common/MapObject.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/RandomMapGenerator.h"

#include <math.h>
#include <string>

namespace
{

const char MAP_TAG[ 4 ] = { 'C', 'k', 'M', 'p' };
const Int CHUNK_HEADER = 10;							///< id, version, size
const Real CLIFF_RISE = 9.8f;							///< PATHFIND_CLIFF_SLOPE_LIMIT_F (WorldHeightMapData.cpp)
const Int FLAT_HEIGHT = 16;								///< WorldBuilder's new map, ten world units up
const Int OBJECT_NAME_AT = 20;						///< an object's name follows its place, angle and flags
const Int OBJECT_FLAGS_AT = 16;
const Real START_FROM_EDGE = 10.0f * MAP_XY_FACTOR;	///< how far in from the edge a smaller map keeps a start
const Int PERIMETER_SIDES = 16;
/// a new start's base areas, the generator's radii in cells (RandomMapGenerator.cpp, writePolygonTriggers)
const char *const PERIMETER_NAMES[] = { "InnerPerimeter", "OuterPerimeter" };
const Real PERIMETER_CELLS[] = { 30.0f, 55.0f };
const Int PERIMETERS = 2;

typedef std::vector<char> Bytes;

/// reads along a run of bytes and throws at the first read past its end
class Reader
{
public:
	Reader( const Bytes &bytes, size_t at = 0 ) : m_bytes( bytes ), m_at( at ) { }

	void take( void *out, size_t count )
	{
		need( count );
		if( count > 0 )
			memcpy( out, &m_bytes[ m_at ], count );
		m_at += count;
	}
	void skip( size_t count ) { need( count ); m_at += count; }
	Int integer( void ) { Int value; take( &value, sizeof( value ) ); return value; }
	Real real( void ) { Real value; take( &value, sizeof( value ) ); return value; }
	UnsignedShort word( void ) { UnsignedShort value; take( &value, sizeof( value ) ); return value; }
	UnsignedByte byte( void ) { UnsignedByte value; take( &value, sizeof( value ) ); return value; }
	std::string text( size_t length )
	{
		std::string value( length, '\0' );
		take( length > 0 ? &value[ 0 ] : NULL, length );
		return value;
	}
	std::string text( void ) { return text( word() ); }
	Bytes run( size_t count )
	{
		need( count );
		Bytes value( m_bytes.begin() + m_at, m_bytes.begin() + m_at + count );
		m_at += count;
		return value;
	}
	Bytes rest( void ) { return run( left() ); }
	size_t at( void ) const { return m_at; }
	size_t left( void ) const { return m_bytes.size() - m_at; }

private:
	void need( size_t count ) const
	{
		if( m_at > m_bytes.size() || count > m_bytes.size() - m_at )
			throw ERROR_CORRUPT_FILE_FORMAT;
	}

	const Bytes &m_bytes;
	size_t m_at;
};

void put( Bytes &out, const void *data, size_t count )
{
	const char *from = (const char *)data;
	out.insert( out.end(), from, from + count );
}
void putInt( Bytes &out, Int value ) { put( out, &value, sizeof( value ) ); }
void putReal( Bytes &out, Real value ) { put( out, &value, sizeof( value ) ); }
void putWord( Bytes &out, UnsignedShort value ) { put( out, &value, sizeof( value ) ); }
void putByte( Bytes &out, UnsignedByte value ) { put( out, &value, sizeof( value ) ); }
void putText( Bytes &out, const std::string &value )
{
	putWord( out, (UnsignedShort)value.size() );
	put( out, value.data(), value.size() );
}
void putRun( Bytes &out, const Bytes &value ) { out.insert( out.end(), value.begin(), value.end() ); }

Int clampInt( Int value, Int least, Int most ) { return value < least ? least : value > most ? most : value; }
Int wrap( Int value, Int size ) { const Int rest = value % size; return rest < 0 ? rest + size : rest; }

/// one pair of a dictionary: where it starts, where its value starts and where it ends
struct Pair
{
	UnsignedInt key;
	Dict::DataType type;
	size_t from, value, to;
};

void readPairs( const Bytes &body, size_t dictAt, std::vector<Pair> &pairsOut )
{
	Reader in( body, dictAt );
	pairsOut.resize( in.word() );
	for( size_t i = 0; i < pairsOut.size(); ++i )
	{
		Pair &pair = pairsOut[ i ];
		pair.from = in.at();
		const UnsignedInt keyAndType = (UnsignedInt)in.integer();
		pair.key = keyAndType >> 8;
		pair.type = (Dict::DataType)( keyAndType & 0xff );
		pair.value = in.at();
		switch( pair.type )
		{
			case Dict::DICT_BOOL: in.skip( 1 ); break;
			case Dict::DICT_INT:
			case Dict::DICT_REAL: in.skip( 4 ); break;
			case Dict::DICT_ASCIISTRING: in.skip( in.word() ); break;
			case Dict::DICT_UNICODESTRING: in.skip( 2 * (size_t)in.word() ); break;
			default: throw ERROR_CORRUPT_FILE_FORMAT;
		}
		pair.to = in.at();
	}
}

/// where an object's dictionary starts
size_t dictOf( const Bytes &object )
{
	Reader in( object, OBJECT_NAME_AT );
	in.text();
	return in.at();
}

struct Heights
{
	Int width, height, border;
	std::vector<ICoord2D> boundaries;
	Bytes cells;

	void read( const Bytes &body, Int version )
	{
		Reader in( body );
		width = in.integer();
		height = in.integer();
		if( width < 2 || width > K_MAX_HEIGHT_MAP_SIDE || height < 2 || height > K_MAX_HEIGHT_MAP_SIDE )
			throw ERROR_CORRUPT_FILE_FORMAT;
		border = version >= K_HEIGHT_MAP_VERSION_3 ? in.integer() : 0;
		if( border < 0 || 2 * border >= width || 2 * border >= height )
			throw ERROR_CORRUPT_FILE_FORMAT;
		boundaries.clear();
		if( version >= K_HEIGHT_MAP_VERSION_4 )
		{
			const Int count = in.integer();
			if( count < 0 || (size_t)count > in.left() / ( 2 * sizeof( Int ) ) )
				throw ERROR_CORRUPT_FILE_FORMAT;
			for( Int i = 0; i < count; ++i )
			{
				ICoord2D boundary;
				boundary.x = in.integer();
				boundary.y = in.integer();
				boundaries.push_back( boundary );
			}
		}
		if( in.integer() != width * height )
			throw ERROR_CORRUPT_FILE_FORMAT;
		cells = in.run( width * height );
	}

	void write( Bytes &body ) const
	{
		body.clear();
		putInt( body, width );
		putInt( body, height );
		putInt( body, border );
		putInt( body, (Int)boundaries.size() );
		for( size_t i = 0; i < boundaries.size(); ++i )
		{
			putInt( body, boundaries[ i ].x );
			putInt( body, boundaries[ i ].y );
		}
		putInt( body, (Int)cells.size() );
		putRun( body, cells );
	}

	Int at( Int x, Int y ) const { return (UnsignedByte)cells[ x + y * width ]; }

	/// WorldHeightMapData::setCellCliffFlagFromHeights
	Bool isCliff( Int x, Int y ) const
	{
		if( x >= width - 1 || y >= height - 1 )
			return FALSE;
		const Int corners[] = { at( x, y ), at( x + 1, y ), at( x, y + 1 ), at( x + 1, y + 1 ) };
		Int least = corners[ 0 ], most = corners[ 0 ];
		for( Int i = 1; i < 4; ++i )
		{
			least = min( least, corners[ i ] );
			most = max( most, corners[ i ] );
		}
		return most * MAP_HEIGHT_SCALE - least * MAP_HEIGHT_SCALE > CLIFF_RISE;
	}
};

struct TextureClass { Int first, count, width; };

/// the per-cell arrays at the head of BlendTileData, and the texture tables after them as they came
struct Tiles
{
	std::vector<Short> tile, blend, extraBlend, cliffInfo;
	Bytes cliffBits;												///< empty before version 7, whose readers work them out
	Bytes tables;

	static Int cliffRow( Int width ) { return ( width + 7 ) / 8; }

	void read( const Bytes &body, Int version, Int width, Int height )
	{
		Reader in( body );
		const Int size = width * height;
		if( in.integer() != size )
			throw ERROR_CORRUPT_FILE_FORMAT;
		readShorts( in, tile, size );
		readShorts( in, blend, size );
		if( version >= K_BLEND_TILE_VERSION_6 )
			readShorts( in, extraBlend, size );
		if( version >= K_BLEND_TILE_VERSION_5 )
			readShorts( in, cliffInfo, size );
		if( version >= K_BLEND_TILE_VERSION_7 )
		{
			// version 7 wrote its rows a byte short on most widths
			const Int row = version == K_BLEND_TILE_VERSION_7 ? ( width + 1 ) / 8 : cliffRow( width );
			cliffBits.assign( cliffRow( width ) * height, 0 );
			for( Int y = 0; y < height; ++y )
				if( row > 0 )
					in.take( &cliffBits[ y * cliffRow( width ) ], row );
		}
		tables = in.rest();
	}

	void write( Bytes &body ) const
	{
		body.clear();
		putInt( body, (Int)tile.size() );
		const std::vector<Short> *arrays[] = { &tile, &blend, &extraBlend, &cliffInfo };
		for( Int i = 0; i < 4; ++i )
			if( !arrays[ i ]->empty() )
				put( body, &( *arrays[ i ] )[ 0 ], arrays[ i ]->size() * sizeof( Short ) );
		putRun( body, cliffBits );
		putRun( body, tables );
	}

	void readClasses( Int version, std::vector<TextureClass> &classesOut ) const
	{
		Reader in( tables );
		in.skip( version >= K_BLEND_TILE_VERSION_5 ? 3 * sizeof( Int ) : 2 * sizeof( Int ) );
		const Int count = in.integer();
		classesOut.clear();
		for( Int i = 0; i < count; ++i )
		{
			TextureClass texture;
			texture.first = in.integer();
			texture.count = in.integer();
			texture.width = in.integer();
			in.integer();
			in.text();
			classesOut.push_back( texture );
		}
	}

private:
	static void readShorts( Reader &in, std::vector<Short> &out, Int size )
	{
		out.resize( size );
		in.take( &out[ 0 ], size * sizeof( Short ) );
	}
};

/** The tile that carries a cell's ground on dx, dy cells away.  A texture is width tiles across and a
	tile two cells, and the low two bits of a tile index say which quarter of the tile the cell shows. */
Short tileAlong( Short tile, Int dx, Int dy, const std::vector<TextureClass> &classes )
{
	const Int source = tile >> 2;
	for( size_t i = 0; i < classes.size(); ++i )
	{
		const TextureClass &texture = classes[ i ];
		if( texture.width < 1 || source < texture.first || source >= texture.first + texture.width * texture.width )
			continue;
		const Int cells = 2 * texture.width, place = source - texture.first;
		const Int x = wrap( place % texture.width * 2 + ( tile & 1 ) + dx, cells );
		const Int y = wrap( place / texture.width * 2 + ( tile >> 1 & 1 ) + dy, cells );
		return (Short)( ( texture.first + x / 2 + texture.width * ( y / 2 ) ) * 4 + 2 * ( y & 1 ) + ( x & 1 ) );
	}
	return tile;
}

struct Trigger
{
	std::string name, layer;
	Int id;
	UnsignedByte isWater, isRiver;
	Int riverStart;
	std::vector<ICoord3D> points;
};

void readTriggers( const Bytes &body, Int version, std::vector<Trigger> &triggersOut )
{
	Reader in( body );
	const Int count = in.integer();
	triggersOut.clear();
	for( Int i = 0; i < count; ++i )
	{
		Trigger trigger;
		trigger.name = in.text();
		if( version >= K_TRIGGERS_VERSION_4 )
			trigger.layer = in.text();
		trigger.id = in.integer();
		trigger.isWater = version >= K_TRIGGERS_VERSION_2 ? in.byte() : 0;
		trigger.isRiver = version >= K_TRIGGERS_VERSION_3 ? in.byte() : 0;
		trigger.riverStart = version >= K_TRIGGERS_VERSION_3 ? in.integer() : 0;
		const Int points = in.integer();
		if( points < 0 || (size_t)points > in.left() / sizeof( ICoord3D ) )
			throw ERROR_CORRUPT_FILE_FORMAT;
		trigger.points.resize( points );
		if( points > 0 )
			in.take( &trigger.points[ 0 ], points * sizeof( ICoord3D ) );
		triggersOut.push_back( trigger );
	}
}

void writeTriggers( const std::vector<Trigger> &triggers, Bytes &body )
{
	body.clear();
	putInt( body, (Int)triggers.size() );
	for( size_t i = 0; i < triggers.size(); ++i )
	{
		const Trigger &trigger = triggers[ i ];
		putText( body, trigger.name );
		putText( body, trigger.layer );
		putInt( body, trigger.id );
		putByte( body, trigger.isWater );
		putByte( body, trigger.isRiver );
		putInt( body, trigger.riverStart );
		putInt( body, (Int)trigger.points.size() );
		if( !trigger.points.empty() )
			put( body, &trigger.points[ 0 ], trigger.points.size() * sizeof( ICoord3D ) );
	}
}

Int rounded( Real value ) { return (Int)floorf( value + 0.5f ); }

void shiftTrigger( Trigger &trigger, const Coord2D &by )
{
	for( size_t i = 0; i < trigger.points.size(); ++i )
	{
		trigger.points[ i ].x += rounded( by.x );
		trigger.points[ i ].y += rounded( by.y );
	}
}

std::string numbered( const char *pattern, Int number )
{
	char text[ 64 ];
	snprintf( text, sizeof( text ), pattern, number );
	return text;
}
std::string startName( Int index ) { return numbered( "Player_%d_Start", index + 1 ); }
std::string perimeterName( Int which, Int index ) { return PERIMETER_NAMES[ which ] + numbered( "%d", index + 1 ); }

Trigger makePerimeter( Int which, Int index, const Coord2D &at, Int id )
{
	Trigger trigger;
	trigger.name = perimeterName( which, index );
	trigger.id = id;
	trigger.isWater = trigger.isRiver = 0;
	trigger.riverStart = 0;
	for( Int i = 0; i < PERIMETER_SIDES; ++i )
	{
		const Real angle = 2.0f * PI * i / PERIMETER_SIDES;
		ICoord3D point;
		point.x = rounded( at.x + PERIMETER_CELLS[ which ] * MAP_XY_FACTOR * Cos( angle ) );
		point.y = rounded( at.y + PERIMETER_CELLS[ which ] * MAP_XY_FACTOR * Sin( angle ) );
		point.z = 0;
		trigger.points.push_back( point );
	}
	return trigger;
}

/// a start's base areas moved with it, or made when it is new
void moveBaseAreas( std::vector<Trigger> &triggers, Int index, const Coord2D &from, const Coord2D &to, Bool isNew )
{
	Coord2D by;
	by.x = to.x - from.x;
	by.y = to.y - from.y;
	for( Int which = 0; which < PERIMETERS; ++which )
	{
		Bool isThere = FALSE;
		Int nextID = 1;
		for( size_t i = 0; i < triggers.size(); ++i )
		{
			nextID = max( nextID, triggers[ i ].id + 1 );
			if( triggers[ i ].name != perimeterName( which, index ) )
				continue;
			isThere = TRUE;
			if( isNew )
				triggers[ i ] = makePerimeter( which, index, to, triggers[ i ].id );
			else
				shiftTrigger( triggers[ i ], by );
		}
		if( !isThere )
			triggers.push_back( makePerimeter( which, index, to, nextID ) );
	}
}

/// a start's base areas gone, and the later starts' down a number with them
void dropBaseAreas( std::vector<Trigger> &triggers, Int index, Int starts )
{
	std::vector<Trigger> kept;
	for( size_t i = 0; i < triggers.size(); ++i )
	{
		Bool isDropped = FALSE;
		for( Int which = 0; which < PERIMETERS && !isDropped; ++which )
		{
			isDropped = triggers[ i ].name == perimeterName( which, index );
			for( Int later = index + 1; later < starts; ++later )
				if( triggers[ i ].name == perimeterName( which, later ) )
				{
					triggers[ i ].name = perimeterName( which, later - 1 );
					break;
				}
		}
		if( !isDropped )
			kept.push_back( triggers[ i ] );
	}
	triggers.swap( kept );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
MapEditDocument::MapEditDocument( void ) : m_width( 0 ), m_height( 0 ), m_border( 0 )
{
}

//-------------------------------------------------------------------------------------------------
// The names and the chunks.
//-------------------------------------------------------------------------------------------------

UnsignedInt MapEditDocument::idFor( const char *name )
{
	UnsignedInt next = 1;
	for( size_t i = 0; i < m_names.size(); ++i )
	{
		if( m_names[ i ].text.compare( name ) == 0 )
			return m_names[ i ].id;
		next = max( next, m_names[ i ].id + 1 );
	}
	Name added;
	added.text = name;
	added.id = next;
	m_names.push_back( added );
	return next;
}

const char *MapEditDocument::nameOf( UnsignedInt id ) const
{
	for( size_t i = 0; i < m_names.size(); ++i )
		if( m_names[ i ].id == id )
			return m_names[ i ].text.str();
	return "";
}

Int MapEditDocument::findChunk( const char *name ) const
{
	for( size_t i = 0; i < m_chunks.size(); ++i )
		if( strcmp( nameOf( m_chunks[ i ].id ), name ) == 0 )
			return (Int)i;
	return -1;
}

void MapEditDocument::splitChunks( const std::vector<char> &body, size_t from, std::vector<Chunk> &chunksOut ) const
{
	Reader in( body, from );
	chunksOut.clear();
	while( in.left() >= (size_t)CHUNK_HEADER )
	{
		Chunk chunk;
		chunk.id = (UnsignedInt)in.integer();
		chunk.version = in.word();
		const Int size = in.integer();
		if( size < 0 )
			throw ERROR_CORRUPT_FILE_FORMAT;
		chunk.body = in.run( size );
		chunksOut.push_back( chunk );
	}
}

void MapEditDocument::joinChunks( const std::vector<Chunk> &chunks, std::vector<char> &bodyOut )
{
	for( size_t i = 0; i < chunks.size(); ++i )
	{
		putInt( bodyOut, (Int)chunks[ i ].id );
		putWord( bodyOut, chunks[ i ].version );
		putInt( bodyOut, (Int)chunks[ i ].body.size() );
		putRun( bodyOut, chunks[ i ].body );
	}
}

//-------------------------------------------------------------------------------------------------
Bool MapEditDocument::load( const std::vector<char> &bytes )
{
	MapEditDocument read;
	try
	{
		Reader in( bytes );
		if( in.text( sizeof( MAP_TAG ) ) != std::string( MAP_TAG, sizeof( MAP_TAG ) ) )
			return FALSE;
		const Int names = in.integer();
		for( Int i = 0; i < names; ++i )
		{
			Name name;
			name.text = in.text( in.byte() ).c_str();
			name.id = (UnsignedInt)in.integer();
			read.m_names.push_back( name );
		}
		read.splitChunks( bytes, in.at(), read.m_chunks );

		const Int heights = read.findChunk( "HeightMapData" ), tiles = read.findChunk( "BlendTileData" );
		if( heights < 0 || tiles < 0 || read.m_chunks[ heights ].version < K_HEIGHT_MAP_VERSION_2
				|| read.m_chunks[ tiles ].version < K_BLEND_TILE_VERSION_2 )
			return FALSE;
		read.readSize( read.m_chunks[ heights ] );
		// read once here, so a damaged file is refused before anything is edited
		Tiles checkedTiles;
		std::vector<TextureClass> checkedClasses;
		checkedTiles.read( read.m_chunks[ tiles ].body, read.m_chunks[ tiles ].version, read.m_width, read.m_height );
		checkedTiles.readClasses( read.m_chunks[ tiles ].version, checkedClasses );
		const Int areas = read.findChunk( "PolygonTriggers" );
		if( areas >= 0 && read.m_chunks[ areas ].version >= K_TRIGGERS_VERSION_2 )
		{
			std::vector<Trigger> checkedTriggers;
			readTriggers( read.m_chunks[ areas ].body, read.m_chunks[ areas ].version, checkedTriggers );
		}

		const Int objects = read.findChunk( "ObjectsList" );
		if( objects >= 0 )
			read.splitChunks( read.m_chunks[ objects ].body, 0, read.m_objects );
		read.readStarts();
	}
	catch( ErrorCode )
	{
		return FALSE;
	}
	*this = read;
	return TRUE;
}

void MapEditDocument::save( std::vector<char> &bytesOut ) const
{
	bytesOut.clear();
	put( bytesOut, MAP_TAG, sizeof( MAP_TAG ) );
	putInt( bytesOut, (Int)m_names.size() );
	for( size_t i = 0; i < m_names.size(); ++i )
	{
		putByte( bytesOut, (UnsignedByte)m_names[ i ].text.getLength() );
		put( bytesOut, m_names[ i ].text.str(), m_names[ i ].text.getLength() );
		putInt( bytesOut, (Int)m_names[ i ].id );
	}
	std::vector<Chunk> chunks = m_chunks;
	const Int objects = findChunk( "ObjectsList" );
	if( objects >= 0 )
	{
		chunks[ objects ].body.clear();
		joinChunks( m_objects, chunks[ objects ].body );
	}
	joinChunks( chunks, bytesOut );
}

void MapEditDocument::readSize( const Chunk &chunk )
{
	Heights heights;
	heights.read( chunk.body, chunk.version );
	m_width = heights.width;
	m_height = heights.height;
	m_border = heights.border;
}

//-------------------------------------------------------------------------------------------------
Bool MapEditDocument::createFlat( Int cellsX, Int cellsY )
{
	// the generator's smallest map brings the sides, the light and the texture tables a skirmish map needs
	RandomMapSettings settings;
	settings.m_seed = 1;
	settings.m_playableCells = RandomMapGenerator::MIN_CELLS;
	settings.m_theme = 1;
	std::vector<char> bytes;
	RandomMapGenerator::generate( settings, bytes );
	MapEditDocument flat;
	if( !flat.load( bytes ) )
		return FALSE;
	flat.flattenGround();
	if( !flat.resize( cellsX, cellsY, NULL ) )
		return FALSE;
	*this = flat;
	return TRUE;
}

void MapEditDocument::flattenGround( void )
{
	m_objects.clear();
	m_starts.clear();
	const char *const emptied[] = { "PolygonTriggers", "WaypointsList" };
	for( Int i = 0; i < 2; ++i )
	{
		const Int chunk = findChunk( emptied[ i ] );
		if( chunk < 0 )
			continue;
		m_chunks[ chunk ].body.clear();
		putInt( m_chunks[ chunk ].body, 0 );
	}

	Chunk &ground = m_chunks[ findChunk( "HeightMapData" ) ];
	Heights heights;
	heights.read( ground.body, ground.version );
	heights.cells.assign( heights.cells.size(), (char)FLAT_HEIGHT );
	heights.write( ground.body );
	ground.version = K_HEIGHT_MAP_VERSION_4;

	Chunk &paint = m_chunks[ findChunk( "BlendTileData" ) ];
	Tiles tiles;
	std::vector<TextureClass> classes;
	tiles.read( paint.body, paint.version, m_width, m_height );
	tiles.readClasses( paint.version, classes );
	for( Int y = 0; y < m_height; ++y )
		for( Int x = 0; x < m_width; ++x )
			tiles.tile[ x + y * m_width ] = tileAlong( (Short)( classes[ 0 ].first * 4 ), x, y, classes );
	tiles.blend.assign( tiles.blend.size(), 0 );
	tiles.extraBlend.assign( tiles.extraBlend.size(), 0 );
	tiles.cliffInfo.assign( tiles.cliffInfo.size(), 0 );
	tiles.cliffBits.assign( tiles.cliffBits.size(), 0 );
	tiles.write( paint.body );
}

//-------------------------------------------------------------------------------------------------
// The size.
//-------------------------------------------------------------------------------------------------

Bool MapEditDocument::resize( Int cellsX, Int cellsY, Coord2D *shiftOut )
{
	if( cellsX < MIN_CELLS || cellsX > MAX_CELLS || cellsY < MIN_CELLS || cellsY > MAX_CELLS )
		return FALSE;
	const Int width = cellsX + 2 * m_border, height = cellsY + 2 * m_border;
	// halved by hand towards nought, so growing and shrinking back by the same count lands where it began
	const Int offsetX = ( width - m_width ) / 2, offsetY = ( height - m_height ) / 2;
	Coord2D shift;
	shift.x = offsetX * MAP_XY_FACTOR;
	shift.y = offsetY * MAP_XY_FACTOR;

	// the tiles are laid on the old heights' size and take their cliffs from the new heights
	Chunk paint = m_chunks[ findChunk( "BlendTileData" ) ];
	resizeHeights( m_chunks[ findChunk( "HeightMapData" ) ], width, height, offsetX, offsetY );
	resizeTiles( paint, width, height, offsetX, offsetY );
	m_chunks[ findChunk( "BlendTileData" ) ] = paint;
	resizeObjects( shift, width, height );
	m_width = width;
	m_height = height;

	const Int areas = findChunk( "PolygonTriggers" );
	if( areas >= 0 && m_chunks[ areas ].version >= K_TRIGGERS_VERSION_2 )
	{
		std::vector<Trigger> triggers;
		readTriggers( m_chunks[ areas ].body, m_chunks[ areas ].version, triggers );
		for( size_t i = 0; i < triggers.size(); ++i )
			shiftTrigger( triggers[ i ], shift );
		writeTriggers( triggers, m_chunks[ areas ].body );
		m_chunks[ areas ].version = K_TRIGGERS_VERSION_4;
	}
	readStarts();
	keepStartsOnMap();
	if( shiftOut )
		*shiftOut = shift;
	return TRUE;
}

void MapEditDocument::resizeHeights( Chunk &chunk, Int width, Int height, Int offsetX, Int offsetY ) const
{
	Heights old;
	old.read( chunk.body, chunk.version );
	Heights heights;
	heights.width = width;
	heights.height = height;
	heights.border = m_border;
	heights.cells.resize( width * height );
	for( Int y = 0; y < height; ++y )
		for( Int x = 0; x < width; ++x )
			heights.cells[ x + y * width ] = (char)old.at( clampInt( x - offsetX, 0, m_width - 1 ), clampInt( y - offsetY, 0, m_height - 1 ) );

	// the first boundary is the one a match plays on; a mission's others stay as they are, inside the map
	ICoord2D whole;
	whole.x = width - 2 * m_border;
	whole.y = height - 2 * m_border;
	heights.boundaries = old.boundaries;
	if( heights.boundaries.empty() )
		heights.boundaries.push_back( whole );
	heights.boundaries[ 0 ] = whole;
	for( size_t i = 1; i < heights.boundaries.size(); ++i )
	{
		heights.boundaries[ i ].x = min( heights.boundaries[ i ].x, whole.x );
		heights.boundaries[ i ].y = min( heights.boundaries[ i ].y, whole.y );
	}
	heights.write( chunk.body );
	chunk.version = K_HEIGHT_MAP_VERSION_4;
}

void MapEditDocument::resizeTiles( Chunk &chunk, Int width, Int height, Int offsetX, Int offsetY ) const
{
	Heights heights;
	const Chunk &ground = m_chunks[ findChunk( "HeightMapData" ) ];
	heights.read( ground.body, ground.version );
	Tiles old, tiles;
	std::vector<TextureClass> classes;
	old.read( chunk.body, chunk.version, m_width, m_height );
	old.readClasses( chunk.version, classes );
	const Int size = width * height;
	tiles.tables = old.tables;
	tiles.tile.resize( size );
	tiles.blend.resize( size );
	tiles.extraBlend.resize( old.extraBlend.empty() ? 0 : size );
	tiles.cliffInfo.resize( old.cliffInfo.empty() ? 0 : size );
	tiles.cliffBits.resize( old.cliffBits.empty() ? 0 : Tiles::cliffRow( width ) * height );
	for( Int y = 0; y < height; ++y )
		for( Int x = 0; x < width; ++x )
		{
			// a height map has one cell fewer each way than it has heights
			const Int wantedX = x - offsetX, wantedY = y - offsetY;
			const Int fromX = clampInt( wantedX, 0, m_width - 2 ), fromY = clampInt( wantedY, 0, m_height - 2 );
			const Int from = fromX + fromY * m_width, to = x + y * width;
			const Bool isOld = fromX == wantedX && fromY == wantedY;
			tiles.tile[ to ] = isOld ? old.tile[ from ] : tileAlong( old.tile[ from ], wantedX - fromX, wantedY - fromY, classes );
			tiles.blend[ to ] = isOld ? old.blend[ from ] : 0;
			if( !tiles.extraBlend.empty() )
				tiles.extraBlend[ to ] = isOld ? old.extraBlend[ from ] : 0;
			if( !tiles.cliffInfo.empty() )
				tiles.cliffInfo[ to ] = isOld ? old.cliffInfo[ from ] : 0;
			if( tiles.cliffBits.empty() )
				continue;
			const Bool isCliff = isOld ? ( old.cliffBits[ fromY * Tiles::cliffRow( m_width ) + fromX / 8 ] >> ( fromX & 7 ) & 1 ) != 0
				: heights.isCliff( x, y );
			if( isCliff )
				tiles.cliffBits[ y * Tiles::cliffRow( width ) + x / 8 ] |= (char)( 1 << ( x & 7 ) );
		}
	tiles.write( chunk.body );
	if( chunk.version == K_BLEND_TILE_VERSION_7 )
		chunk.version = K_BLEND_TILE_VERSION_8;
}

/** Everything placed on the map moved with the ground.  A tree or a building past a smaller map's last
	height goes; a waypoint stays, since a script or a path may name it, and so does a road or a bridge
	with either end still on. */
void MapEditDocument::resizeObjects( const Coord2D &shift, Int width, Int height )
{
	const Real left = -m_border * MAP_XY_FACTOR;
	const Real right = ( width - m_border - 1 ) * MAP_XY_FACTOR, top = ( height - m_border - 1 ) * MAP_XY_FACTOR;
	const UnsignedInt pointFlags = FLAG_ROAD_FLAGS | FLAG_BRIDGE_FLAGS;
	std::vector<Chunk> kept;
	for( size_t i = 0; i < m_objects.size(); )
	{
		const size_t first = i;
		Bool isOn = FALSE, isPoint = FALSE;
		do
		{
			Bytes &body = m_objects[ i ].body;
			Reader in( body );
			Real at[ 2 ];
			in.take( at, sizeof( at ) );
			at[ 0 ] += shift.x;
			at[ 1 ] += shift.y;
			memcpy( &body[ 0 ], at, sizeof( at ) );
			isOn = isOn || ( at[ 0 ] >= left && at[ 0 ] <= right && at[ 1 ] >= left && at[ 1 ] <= top )
				|| strstr( Reader( body, OBJECT_NAME_AT ).text().c_str(), "Waypoint" ) != NULL;
			const Bool wasPoint = isPoint;
			isPoint = !wasPoint && ( (UnsignedInt)Reader( body, OBJECT_FLAGS_AT ).integer() & pointFlags ) != 0;
			++i;
		}
		while( isPoint && i < m_objects.size() && ( (UnsignedInt)Reader( m_objects[ i ].body, OBJECT_FLAGS_AT ).integer() & pointFlags ) != 0 );
		if( isOn )
			kept.insert( kept.end(), m_objects.begin() + first, m_objects.begin() + i );
	}
	m_objects.swap( kept );
}

//-------------------------------------------------------------------------------------------------
// The starts.
//-------------------------------------------------------------------------------------------------

Bool MapEditDocument::isNamedWaypoint( const Chunk &object, const char *name ) const
{
	if( object.version < K_OBJECTS_VERSION_2 )
		return FALSE;
	std::vector<Pair> pairs;
	readPairs( object.body, dictOf( object.body ), pairs );
	for( size_t i = 0; i < pairs.size(); ++i )
		if( pairs[ i ].type == Dict::DICT_ASCIISTRING && strcmp( nameOf( pairs[ i ].key ), "waypointName" ) == 0 )
			return Reader( object.body, pairs[ i ].value ).text() == name;
	return FALSE;
}

void MapEditDocument::renameWaypoint( Chunk &object, const char *name )
{
	std::vector<Pair> pairs;
	readPairs( object.body, dictOf( object.body ), pairs );
	for( size_t i = 0; i < pairs.size(); ++i )
	{
		if( pairs[ i ].type != Dict::DICT_ASCIISTRING || strcmp( nameOf( pairs[ i ].key ), "waypointName" ) != 0 )
			continue;
		Bytes renamed( object.body.begin(), object.body.begin() + pairs[ i ].value );
		putText( renamed, name );
		renamed.insert( renamed.end(), object.body.begin() + pairs[ i ].to, object.body.end() );
		object.body.swap( renamed );
		return;
	}
}

Int MapEditDocument::findStartObject( Int index ) const
{
	const std::string name = startName( index );
	for( size_t i = 0; i < m_objects.size(); ++i )
		if( isNamedWaypoint( m_objects[ i ], name.c_str() ) )
			return (Int)i;
	return -1;
}

void MapEditDocument::readStarts( void )
{
	m_starts.clear();
	for( Int object = findStartObject( 0 ); object >= 0; object = findStartObject( (Int)m_starts.size() ) )
	{
		Coord2D at;
		Reader in( m_objects[ object ].body );
		at.x = in.real();
		at.y = in.real();
		m_starts.push_back( at );
	}
}

void MapEditDocument::keepStartsOnMap( void )
{
	const Real right = getCellsX() * MAP_XY_FACTOR, top = getCellsY() * MAP_XY_FACTOR;
	for( size_t i = 0; i < m_starts.size(); ++i )
	{
		const Coord2D at = m_starts[ i ];
		if( at.x >= 0.0f && at.y >= 0.0f && at.x <= right && at.y <= top )
			continue;
		Coord2D inside;
		inside.x = min( max( at.x, START_FROM_EDGE ), right - START_FROM_EDGE );
		inside.y = min( max( at.y, START_FROM_EDGE ), top - START_FROM_EDGE );
		setStart( (Int)i, inside );
	}
}

Bool MapEditDocument::setStart( Int index, const Coord2D &at )
{
	const Int count = (Int)m_starts.size();
	if( index < 0 || index > count || ( index == count && count >= MAX_STARTS )
			|| at.x < 0.0f || at.y < 0.0f || at.x > getCellsX() * MAP_XY_FACTOR || at.y > getCellsY() * MAP_XY_FACTOR )
		return FALSE;

	const Bool isNew = index == count;
	const Coord2D from = isNew ? at : m_starts[ index ];
	if( isNew )
	{
		addStartObject( index, at );
		m_starts.push_back( at );
	}
	else
	{
		memcpy( &m_objects[ findStartObject( index ) ].body[ 0 ], &at, sizeof( at ) );
		m_starts[ index ] = at;
	}

	Int areas = findChunk( "PolygonTriggers" );
	if( areas < 0 )
	{
		Chunk chunk;
		chunk.id = idFor( "PolygonTriggers" );
		chunk.version = K_TRIGGERS_VERSION_4;
		putInt( chunk.body, 0 );
		m_chunks.push_back( chunk );
		areas = (Int)m_chunks.size() - 1;
	}
	// the first trigger format gets a sea of its own from the reader, which a rewrite would lose
	if( m_chunks[ areas ].version < K_TRIGGERS_VERSION_2 )
		return TRUE;
	std::vector<Trigger> triggers;
	readTriggers( m_chunks[ areas ].body, m_chunks[ areas ].version, triggers );
	moveBaseAreas( triggers, index, from, at, isNew );
	writeTriggers( triggers, m_chunks[ areas ].body );
	m_chunks[ areas ].version = K_TRIGGERS_VERSION_4;
	return TRUE;
}

Bool MapEditDocument::removeStart( Int index )
{
	const Int count = (Int)m_starts.size();
	if( index < 0 || index >= count )
		return FALSE;
	m_objects.erase( m_objects.begin() + findStartObject( index ) );
	for( Int later = index + 1; later < count; ++later )
		renameWaypoint( m_objects[ findStartObject( later ) ], startName( later - 1 ).c_str() );
	m_starts.erase( m_starts.begin() + index );

	const Int areas = findChunk( "PolygonTriggers" );
	if( areas < 0 || m_chunks[ areas ].version < K_TRIGGERS_VERSION_2 )
		return TRUE;
	std::vector<Trigger> triggers;
	readTriggers( m_chunks[ areas ].body, m_chunks[ areas ].version, triggers );
	dropBaseAreas( triggers, index, count );
	writeTriggers( triggers, m_chunks[ areas ].body );
	m_chunks[ areas ].version = K_TRIGGERS_VERSION_4;
	return TRUE;
}

/// a waypoint as the generator writes one (RandomMapGenerator.cpp, writeWaypoint)
void MapEditDocument::addStartObject( Int index, const Coord2D &at )
{
	if( findChunk( "ObjectsList" ) < 0 )
	{
		Chunk list;
		list.id = idFor( "ObjectsList" );
		list.version = K_OBJECTS_VERSION_3;
		m_chunks.push_back( list );
	}
	const UnsignedInt waypointKey = idFor( "waypointID" );
	Int waypointID = 1;
	for( size_t i = 0; i < m_objects.size(); ++i )
	{
		if( m_objects[ i ].version < K_OBJECTS_VERSION_2 )
			continue;
		std::vector<Pair> pairs;
		readPairs( m_objects[ i ].body, dictOf( m_objects[ i ].body ), pairs );
		for( size_t k = 0; k < pairs.size(); ++k )
			if( pairs[ k ].key == waypointKey && pairs[ k ].type == Dict::DICT_INT )
				waypointID = max( waypointID, Reader( m_objects[ i ].body, pairs[ k ].value ).integer() + 1 );
	}

	const std::string name = startName( index );
	const struct { const char *key; const std::string value; } words[] = { { "originalOwner", "team" }, { "uniqueID", name },
		{ "objectLayer", "Start Points" }, { "waypointName", name } };
	const Int wordCount = sizeof( words ) / sizeof( words[ 0 ] );
	Chunk object;
	object.id = idFor( "Object" );
	object.version = K_OBJECTS_VERSION_3;
	putReal( object.body, at.x );
	putReal( object.body, at.y );
	putReal( object.body, 0.0f );
	putReal( object.body, 0.0f );
	putInt( object.body, 0 );
	putText( object.body, "*Waypoints/Waypoint" );
	putWord( object.body, (UnsignedShort)( wordCount + 1 ) );
	for( Int i = 0; i < wordCount; ++i )
	{
		putInt( object.body, (Int)( idFor( words[ i ].key ) << 8 | Dict::DICT_ASCIISTRING ) );
		putText( object.body, words[ i ].value );
	}
	putInt( object.body, (Int)( waypointKey << 8 | Dict::DICT_INT ) );
	putInt( object.body, waypointID );
	m_objects.push_back( object );
}

//-------------------------------------------------------------------------------------------------
void MapEditDocument::clearDisplayName( void )
{
	const Int world = findChunk( "WorldInfo" );
	if( world < 0 )
		return;
	Bytes &body = m_chunks[ world ].body;
	std::vector<Pair> pairs;
	readPairs( body, 0, pairs );
	for( size_t i = 0; i < pairs.size(); ++i )
	{
		if( strcmp( nameOf( pairs[ i ].key ), "mapName" ) != 0 )
			continue;
		const UnsignedShort left = (UnsignedShort)( pairs.size() - 1 );
		body.erase( body.begin() + pairs[ i ].from, body.begin() + pairs[ i ].to );
		memcpy( &body[ 0 ], &left, sizeof( left ) );
		return;
	}
}
