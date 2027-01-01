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

// FILE: UnitStageLayout.h ////////////////////////////////////////////////////////////////////////
//
// The land the online screens' unit travels over, as far as it needs no device: which building,
// tree or wreck comes by next and where, how the ground rises, and what an hour, a climate and a
// weather make of the light.  W3DModelPreview.cpp draws it.  A place on the way is how far along
// it lies and how far across; what the unit has travelled goes past it.  Client only: its dice are
// its own, seeded off the wall clock.
//
// A building stands still, and the eye goes round it instead: the same way bent into a ring about it
// (StageWay::layRound).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _UNITSTAGELAYOUT_H_
#define _UNITSTAGELAYOUT_H_

#include <algorithm>
#include <math.h>
#include <vector>
#include "Lib/BaseType.h"

enum StageClimate { STAGE_DESERT, STAGE_GRASS, STAGE_SNOW, STAGE_CLIMATES };
enum StageBase { STAGE_CHINA, STAGE_GLA, STAGE_AMERICA, STAGE_BASES };
enum StageWeather { STAGE_CLEAR, STAGE_OVERCAST, STAGE_SANDSTORM, STAGE_RAIN, STAGE_SNOWFALL, STAGE_WEATHERS };
enum StageHour { STAGE_DUSK, STAGE_NIGHT, STAGE_DAWN, STAGE_DAY, STAGE_HOURS };

/// the stage's own throws, the same for the same seed
struct StageDice
{
	UnsignedInt state;
	explicit StageDice( UnsignedInt seed ) : state( seed * 2654435761u | 1u ) {}
	/// 0 up to 1
	Real roll( void )
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return (Real)( state >> 8 ) / 16777216.0f;
	}
	Real between( Real low, Real high ) { return low + ( high - low ) * roll(); }
	Int below( Int count ) { return std::min( (Int)( roll() * count ), count - 1 ); }
	Bool chance( Real share ) { return roll() < share; }
};

// What may stand by the way ==========================================================================

enum StagePool
{
	STAGE_BIG, STAGE_SMALL,															///< the unit's own base: its buildings, its defences
	STAGE_HOUSE, STAGE_HALL, STAGE_TOWER, STAGE_FENCE,
	STAGE_TREE, STAGE_SHRUB, STAGE_TUFT, STAGE_STONE, STAGE_ROCK, STAGE_CRAG,
	STAGE_LAMP, STAGE_POLE, STAGE_SANDBAG, STAGE_WRECK,
	STAGE_POOLS
};

/// where a kind may stand: a climate, or a side's base in any
enum
{
	IN_DESERT = 1 << STAGE_DESERT, IN_GRASS = 1 << STAGE_GRASS, IN_SNOW = 1 << STAGE_SNOW, IN_ANY = IN_DESERT | IN_GRASS | IN_SNOW,
	BY_CHINA = 8 << STAGE_CHINA, BY_GLA = 8 << STAGE_GLA, BY_AMERICA = 8 << STAGE_AMERICA
};

struct StageKind
{
	const char *name;			///< a template's, or a model's where no template is needed: one without states of its own
	Int pool;
	Int where;
};

/* No unit is among them and none may be: the one on the stage is alone.  Of the wrecks only what is dead at a
	 glance: a burnt tank and a Humvee's hull keep the outline of a live one, the Comanche's its team colour. */
const StageKind STAGE_KINDS[] =
{
	{ "ChinaWarFactory", STAGE_BIG, BY_CHINA }, { "ChinaCommandCenter", STAGE_BIG, BY_CHINA }, { "ChinaPowerPlant", STAGE_BIG, BY_CHINA },
	{ "ChinaSupplyCenter", STAGE_BIG, BY_CHINA }, { "ChinaPropagandaCenter", STAGE_BIG, BY_CHINA }, { "ChinaBarracks", STAGE_BIG, BY_CHINA },
	{ "ChinaGattlingCannon", STAGE_SMALL, BY_CHINA }, { "ChinaBunker", STAGE_SMALL, BY_CHINA }, { "ChinaSpeakerTower", STAGE_SMALL, BY_CHINA },
	{ "GLAArmsDealer", STAGE_BIG, BY_GLA }, { "GLAPalace", STAGE_BIG, BY_GLA }, { "GLACommandCenter", STAGE_BIG, BY_GLA },
	{ "GLABlackMarket", STAGE_BIG, BY_GLA }, { "GLASupplyStash", STAGE_BIG, BY_GLA }, { "GLABarracks", STAGE_BIG, BY_GLA },
	{ "GLAStingerSite", STAGE_SMALL, BY_GLA }, { "GLATunnelNetwork", STAGE_SMALL, BY_GLA },
	{ "AmericaWarFactory", STAGE_BIG, BY_AMERICA }, { "AmericaCommandCenter", STAGE_BIG, BY_AMERICA }, { "AmericaPowerPlant", STAGE_BIG, BY_AMERICA },
	{ "AmericaStrategyCenter", STAGE_BIG, BY_AMERICA }, { "AmericaSupplyCenter", STAGE_BIG, BY_AMERICA }, { "AmericaBarracks", STAGE_BIG, BY_AMERICA },
	{ "AmericaPatriotBattery", STAGE_SMALL, BY_AMERICA }, { "AmericaFireBase", STAGE_SMALL, BY_AMERICA },

	{ "MogadishuHouse02", STAGE_HOUSE, IN_DESERT }, { "MogadishuHouse05", STAGE_HOUSE, IN_DESERT }, { "MogadishuHouse01", STAGE_HOUSE, IN_DESERT },
	{ "StanSmallRetail02", STAGE_HOUSE, IN_DESERT }, { "MogadishuArchedHouse", STAGE_HOUSE, IN_DESERT }, { "MogadishuDome", STAGE_HOUSE, IN_DESERT },
	{ "MogadishuHouse04", STAGE_HOUSE, IN_DESERT },
	{ "StanTownHall02", STAGE_HALL, IN_DESERT }, { "MogadishuHouse03", STAGE_HALL, IN_DESERT }, { "MogadishuHouse07", STAGE_HALL, IN_DESERT },
	{ "StanWatchTowerTall", STAGE_TOWER, IN_DESERT }, { "TechOilDerrick", STAGE_TOWER, IN_DESERT },
	{ "PTPalm01", STAGE_TREE, IN_DESERT }, { "PTPalm02", STAGE_TREE, IN_DESERT }, { "PTPalm03", STAGE_TREE, IN_DESERT },
	{ "PTPalm04", STAGE_TREE, IN_DESERT }, { "PMJoshua", STAGE_TREE, IN_DESERT },
	{ "PMDsrtBrGr2", STAGE_SHRUB, IN_DESERT }, { "PTBush10", STAGE_SHRUB, IN_DESERT }, { "PMPrklyPr", STAGE_SHRUB, IN_DESERT },
	{ "PMYaka", STAGE_SHRUB, IN_DESERT }, { "PTBush10", STAGE_TUFT, IN_DESERT }, { "PMDsrtBrGr2", STAGE_TUFT, IN_DESERT },
	{ "PMRocks01b", STAGE_STONE, IN_DESERT }, { "PMRocks01b", STAGE_ROCK, IN_DESERT }, { "PMRocks02b", STAGE_ROCK, IN_DESERT },
	{ "PMRocks04", STAGE_ROCK, IN_DESERT }, { "PRG09", STAGE_CRAG, IN_DESERT }, { "PRG05", STAGE_CRAG, IN_DESERT }, { "PRG14", STAGE_CRAG, IN_DESERT },
	{ "PMWallStn2", STAGE_FENCE, IN_DESERT },

	{ "FarmHouse", STAGE_HOUSE, IN_GRASS }, { "BarnCoop", STAGE_HOUSE, IN_GRASS }, { "BarnShed", STAGE_HOUSE, IN_GRASS | IN_SNOW },
	{ "GermanCotage01", STAGE_HOUSE, IN_GRASS }, { "GermanTownHouse1", STAGE_HOUSE, IN_GRASS | IN_SNOW }, { "GermanTownHouse2", STAGE_HOUSE, IN_GRASS },
	{ "GermanTownHall", STAGE_HALL, IN_GRASS }, { "GermanWindMill01", STAGE_HALL, IN_GRASS }, { "PMHayStack", STAGE_HALL, IN_GRASS },
	{ "PMWTRTWR", STAGE_TOWER, IN_GRASS },
	{ "PTXOAK01", STAGE_TREE, IN_GRASS }, { "PTXOAK02", STAGE_TREE, IN_GRASS }, { "PTXOAK05", STAGE_TREE, IN_GRASS },
	{ "PTXBIRCH01", STAGE_TREE, IN_GRASS }, { "PTXMAPLE01", STAGE_TREE, IN_GRASS }, { "PTXPINE03", STAGE_TREE, IN_GRASS },
	{ "PTXPINE04", STAGE_TREE, IN_GRASS },
	{ "PTBush06", STAGE_SHRUB, IN_GRASS }, { "PTBush10", STAGE_SHRUB, IN_GRASS },
	{ "PTBush06", STAGE_TUFT, IN_GRASS }, { "PTBush10", STAGE_TUFT, IN_GRASS },
	{ "PMRocks02", STAGE_STONE, IN_GRASS }, { "PMlclusters", STAGE_ROCK, IN_GRASS }, { "PMmcluster", STAGE_ROCK, IN_GRASS },
	{ "pmcluster", STAGE_ROCK, IN_GRASS }, { "PMWTRTWR", STAGE_CRAG, IN_GRASS }, { "FarmHouse", STAGE_CRAG, IN_GRASS },
	{ "PMWalPckt1", STAGE_FENCE, IN_GRASS }, { "PMWallWd1", STAGE_FENCE, IN_GRASS },

	{ "Chalet", STAGE_HOUSE, IN_SNOW }, { "Chalet2", STAGE_HOUSE, IN_SNOW }, { "Shack", STAGE_HOUSE, IN_SNOW }, { "QuonsetHut01", STAGE_HOUSE, IN_SNOW },
	{ "SovietRadioBuilding", STAGE_HALL, IN_SNOW }, { "SovietBuilding", STAGE_HALL, IN_SNOW }, { "GuardTower", STAGE_TOWER, IN_SNOW },
	{ "PTXPine06", STAGE_TREE, IN_SNOW }, { "PTXPine07", STAGE_TREE, IN_SNOW }, { "PTXPine08", STAGE_TREE, IN_SNOW },
	{ "PTPine01_s", STAGE_TREE, IN_SNOW }, { "PTPine04_s", STAGE_TREE, IN_SNOW }, { "PTSpruce01_s", STAGE_TREE, IN_SNOW },
	{ "PTBush13", STAGE_SHRUB, IN_SNOW }, { "PTBush14", STAGE_SHRUB, IN_SNOW }, { "PTBush14", STAGE_TUFT, IN_SNOW },
	{ "PMmscluster", STAGE_STONE, IN_SNOW }, { "PMlsclusters", STAGE_ROCK, IN_SNOW }, { "PMmscluster", STAGE_ROCK, IN_SNOW },
	{ "pmsscluster", STAGE_ROCK, IN_SNOW }, { "GuardTower", STAGE_CRAG, IN_SNOW }, { "QuonsetHut01", STAGE_CRAG, IN_SNOW },
	{ "PMWallWd1_S", STAGE_FENCE, IN_SNOW },

	{ "PMStrtLamp", STAGE_LAMP, IN_ANY }, { "PATtelpost", STAGE_POLE, IN_ANY }, { "CBSandBW1", STAGE_SANDBAG, IN_ANY },
	{ "PMBrntTrk", STAGE_WRECK, IN_ANY }, { "PMBariJunk1_D", STAGE_WRECK, IN_ANY }, { "UVTECHTRCK_d1", STAGE_WRECK, IN_ANY },
	{ "UVTECHJEEP_d1", STAGE_WRECK, IN_ANY }, { "UVToxinTrk_d1", STAGE_WRECK, IN_ANY }, { "NVSSupplyTK_D1", STAGE_WRECK, IN_ANY },
	{ "UVBmbTruk_d1", STAGE_WRECK, IN_ANY }, { "AVChinook_D1", STAGE_WRECK, IN_ANY },
};
const Int STAGE_KIND_COUNT = sizeof( STAGE_KINDS ) / sizeof( STAGE_KINDS[ 0 ] );
/// how many of a pool one visit loads, and how many of them before its first picture: the rest come in as it goes
const Int STAGE_POOL_MOST[ STAGE_POOLS ] = { 6, 3, 5, 2, 1, 2, 4, 3, 2, 1, 2, 2, 1, 1, 1, 4 };
const Int STAGE_POOL_FIRST[ STAGE_POOLS ] = { 3, 1, 3, 1, 1, 2, 4, 3, 2, 1, 2, 2, 1, 1, 1, 1 };

/// the kinds of one visit, drawn from what its climate and its side's base have; first the ones its first picture needs
inline std::vector< Int > UnitStage_kinds( Int climate, Int base, StageDice &dice, size_t *first )
{
	std::vector< Int > kinds, later;
	for( Int pool = 0; pool < STAGE_POOLS; ++pool )
	{
		std::vector< Int > left;
		for( Int kind = 0; kind < STAGE_KIND_COUNT; ++kind )
			if( STAGE_KINDS[ kind ].pool == pool && ( STAGE_KINDS[ kind ].where & ( 1 << climate | 8 << base ) ) )
				left.push_back( kind );
		for( Int taken = 0; taken < STAGE_POOL_MOST[ pool ] && !left.empty(); ++taken )
		{
			const Int drawn = dice.below( (Int)left.size() );
			( taken < STAGE_POOL_FIRST[ pool ] ? kinds : later ).push_back( left[ drawn ] );
			left.erase( left.begin() + drawn );
		}
	}
	*first = kinds.size();
	kinds.insert( kinds.end(), later.begin(), later.end() );
	return kinds;
}

const Int STAGE_MODEL_MOST = 65535;		///< an index has 16 bits, and so has a buffer's count of them

/// whether one joined model may hold that much: a buffer made for more indices than its count can say comes out
/// short, and filling it writes past its end
inline Bool UnitStage_fitsOneModel( Int vertices, Int triangles, Int passes )
{
	return vertices <= STAGE_MODEL_MOST && 3 * triangles * passes <= STAGE_MODEL_MOST;
}

// The lie of the land ================================================================================

/// next to level on the way itself, rolling away from it
struct StageLand
{
	Real phase[ 6 ];
	Real rolls;
	Real clearing;										///< how far round nought it is level, for a building to stand on; 0 along a way
	StageLand( Int climate, StageDice &dice ) : clearing( 0.0f )
	{
		static const Real ROLLS[ STAGE_CLIMATES ] = { 1.25f, 1.0f, 1.1f };
		rolls = ROLLS[ climate ];
		for( Int i = 0; i < 6; ++i )
			phase[ i ] = dice.between( 0.0f, 6.283f );
	}
	Real height( double along, Real across ) const
	{
		const Real EDGE = 60.0f, RISES_OVER = 420.0f;
		const Real off = clearing > 0.0f ? hypotf( (Real)along, across ) - clearing : fabsf( across + 20.0f ) - 60.0f;
		const Real level = clearing > 0.0f ? std::min( std::max( off / EDGE, 0.0f ), 1.0f ) : 1.0f;
		const Real near1 = level * ( 1.6f * wave( along, 95.0, phase[ 0 ] ) + 0.8f * wave( along, 41.0, phase[ 1 ] - across / 160.0f ) );
		const Real aside = std::min( std::max( off / RISES_OVER, 0.0f ), 1.0f );
		if( aside == 0.0f )
			return near1;
		const Real hills = 17.0f * wave( along, 260.0, phase[ 2 ] - across / 300.0f ) + 9.0f * wave( along, 130.0, phase[ 3 ] + across / 170.0f ) + 5.0f;
		return near1 * ( 1.0f - aside ) + hills * aside * rolls;
	}
	/// broad patches in the ground's colour
	Real tint( double along, Real across ) const
	{
		return 0.97f + 0.07f * wave( along, 210.0, phase[ 4 ] ) * sinf( across / 170.0f + phase[ 5 ] ) + 0.05f * wave( along, 61.0, phase[ 1 ] + across / 73.0f );
	}
private:
	/// a sine that long: the turns are counted in double, since a page may stay open for hours
	static Real wave( double along, double length, Real from )
	{
		const double turns = along / ( length * 6.283185307 );
		return sinf( (Real)( ( turns - floor( turns ) ) * 6.283185307 ) + from );
	}
};

// What comes by ======================================================================================

/// how the way lies in the picture: where a thing comes in past its left edge, and leaves past its right
struct StageSight
{
	Real back[ 2 ], right[ 2 ];				///< of one unit on along the way passed, and of one across it
	Real eye[ 2 ];										///< from where the way is laid out
	Real edge;												///< of depth, a little past the picture's edge
	StageSight( Real turn, Real eyeX, Real eyeY, Real halfWide ) : edge( halfWide )
	{
		back[ 0 ] = -cosf( turn );
		back[ 1 ] = -sinf( turn );
		right[ 0 ] = back[ 1 ];
		right[ 1 ] = -back[ 0 ];
		eye[ 0 ] = eyeX;
		eye[ 1 ] = eyeY;
	}
	/// how far behind the unit (before it, under nought) a thing still is wholly past the left edge
	Real comesIn( Real across, Real reach ) const
	{
		return ( -edge * ( across * right[ 1 ] - eye[ 1 ] ) - reach * 1.07f - across * right[ 0 ] + eye[ 0 ] ) / ( back[ 0 ] + edge * back[ 1 ] );
	}
	Bool isPastRight( Real x, Real y, Real reach ) const
	{
		return x - eye[ 0 ] > edge * ( y - eye[ 1 ] ) + reach * 1.07f;
	}
};

/// one kind of the visit as the layout sees it: how far its walls reach from its middle, as it was loaded
struct StageStock
{
	Int pool;
	Real reach;
};

struct StageThing
{
	Int stock;												///< the visit's kind
	Bool foreground;									///< in the lane laid out by the unit's own size: along is on its own odometer
	double along;
	Real across, turn, scale, reach;
	Real nose, side;									///< how it lies tipped over, radians: a wreck never stands as if it were parked
};

/* The way itself, laid as it is travelled: a stretch of base, village, wood, open country or an old battlefield
	 after another, never the same twice running, and along each lane one thing after the next.  Nothing stands in
	 another, whichever lane it is in, and a building or a wreck never within sight of its twin. */
class StageWay
{
public:
	StageWay( Int climate, UnsignedInt seed ) : m_climate( climate ), m_dice( seed ), m_begun( FALSE ) {}
	/// one more kind that may stand by it from now on, its stock's number the count of those before it
	void add( const StageStock &stock )
	{
		m_pools[ stock.pool ].push_back( (Int)m_stock.size() );
		m_stock.push_back( stock );
	}
	/// what has come up to the picture's edge since the last call; the first lays all in sight, back to behind.
	/// The foreground goes by its own odometer: it is laid out nearer to a small unit, so more of it goes by
	std::vector< StageThing > lay( double travelled, double foregroundTravelled, const StageSight &sight, Real behind );
	/** All that stands round a building at once, along and across its places from the building's middle: the way
		* bent into a ring that far off, which the eye goes round on, and low growth on the clearing between.
		* Nothing tall stands inside the ring, where it would come between the two. */
	std::vector< StageThing > layRound( Real clearing, Real eyeAway );
	/// all that was laid is out of sight at once: the next call lays another country
	void leave( void )
	{
		m_parts.clear();
		m_taken.clear();
		m_standing.clear();
		m_begun = FALSE;
	}

private:
	enum Stretch { BASE, VILLAGE, WOOD, OPEN, BATTLE, STRETCHES };
	enum Lane { FOREGROUND, VERGE, BESIDE, MIDDLE, BEYOND, FARTHEST, SCRUB, LANES };
	enum { NOTHING = -1, TREES = -2, FENCE = -3 };		///< picks beside a stock's own number
	struct Part { Int stretch; double to; };
	struct Taken { double along; Real across, reach; };
	struct Standing { Int stock; double along; };
	struct Pick { Int stock; Real reach; };

	std::vector< StageStock > m_stock;
	std::vector< Int > m_pools[ STAGE_POOLS ];
	Int m_climate;
	StageDice m_dice;
	std::vector< Part > m_parts;
	std::vector< Taken > m_taken;
	std::vector< Standing > m_standing;
	double m_next[ LANES ];
	Bool m_begun;
	std::vector< StageThing > m_laid;

	Int stretchAt( double along );
	Pick any( Int pool );
	Pick fresh( Int first, Int second, double along );
	Pick pick( Int lane, double along );
	Bool claim( double along, Real across, Real reach );
	void put( Int stock, double along, Real across, Real turn, Real scale, Bool foreground = FALSE );
	void layLane( Int lane, double to );
	void layPicked( Int lane, const Pick &picked, double along, Real across );
	static Pick picked( Int stock, Real reach ) { Pick it = { stock, reach }; return it; }
};

// every lane's own strip, from the way and from one thing to the next
struct StageLane
{
	Real low, high, waitLow, waitHigh;
};
const StageLane STAGE_LANES[] =
{
	{ 22.0f, 46.0f, 28.0f, 75.0f },					// small and near: it says how fast they go
	{ -46.0f, -46.0f, 150.0f, 150.0f },			// the verge's posts, at a steady pace
	{ -90.0f, -76.0f, 14.0f, 60.0f },
	{ -225.0f, -178.0f, 12.0f, 45.0f },
	{ -460.0f, -375.0f, 15.0f, 70.0f },
	{ -760.0f, -620.0f, 40.0f, 160.0f },
	{ -60.0f, -30.0f, 25.0f, 90.0f },				// scrub where the verge is still free
};
const Real STAGE_APART = 450.0f;					///< along the way, between two of the same building or wreck
const Real STAGE_ASKEW = 1.12f;						///< a building stands a few degrees off the road: its corners reach that much past its half side
const Real STAGE_CROWN = 0.75f;						///< of a tree's reach: twigs may meet, trunks and walls may not
const Real STAGE_MOST_REACH = 150.0f;			///< of anything laid
const Real STAGE_FACING = -117.0f * 0.01745329f;		///< along the road

inline Int StageWay::stretchAt( double along )
{
	static const Real WEIGHT[ STRETCHES ] = { 3.0f, 2.4f, 2.0f, 1.6f, 1.0f };
	static const Real SHORTEST[ STRETCHES ] = { 420.0f, 320.0f, 220.0f, 200.0f, 200.0f };
	static const Real LONGEST[ STRETCHES ] = { 620.0f, 480.0f, 380.0f, 320.0f, 300.0f };
	while( m_parts.empty() || m_parts.back().to <= along )
	{
		const Int last = m_parts.empty() ? NOTHING : m_parts.back().stretch;
		Real whole = 0.0f;
		for( Int s = 0; s < STRETCHES; ++s )
			whole += s == last ? 0.0f : WEIGHT[ s ];
		Real left = m_dice.between( 0.0f, whole );
		Int stretch = last == 0 ? 1 : 0;
		for( Int s = 0; s < STRETCHES; ++s )
		{
			if( s == last )
				continue;
			stretch = s;
			left -= WEIGHT[ s ];
			if( left < 0.0f )
				break;
		}
		Part part = { stretch, ( m_parts.empty() ? along : m_parts.back().to ) + m_dice.between( SHORTEST[ stretch ], LONGEST[ stretch ] ) };
		m_parts.push_back( part );
	}
	size_t i = 0;
	while( m_parts[ i ].to <= along )
		++i;
	return m_parts[ i ].stretch;
}

inline StageWay::Pick StageWay::any( Int pool )
{
	if( m_pools[ pool ].empty() )
		return picked( NOTHING, 0.0f );
	const Int stock = m_pools[ pool ][ m_dice.below( (Int)m_pools[ pool ].size() ) ];
	return picked( stock, m_stock[ stock ].reach );
}

/// one of two pools whose twin does not stand near; none when all of them do, and the place stays open ground
inline StageWay::Pick StageWay::fresh( Int first, Int second, double along )
{
	std::vector< Int > left;
	for( size_t i = 0; i < m_stock.size(); ++i )
	{
		if( m_stock[ i ].pool != first && m_stock[ i ].pool != second )
			continue;
		Bool near1 = FALSE;
		for( size_t s = 0; s < m_standing.size() && !near1; ++s )
			near1 = m_standing[ s ].stock == (Int)i && fabs( m_standing[ s ].along - along - m_stock[ i ].reach ) < STAGE_APART;
		if( !near1 )
			left.push_back( (Int)i );
	}
	if( left.empty() )
		return picked( NOTHING, 0.0f );
	const Int stock = left[ m_dice.below( (Int)left.size() ) ];
	return picked( stock, m_stock[ stock ].reach );
}

inline StageWay::Pick StageWay::pick( Int lane, double along )
{
	// how open country leans in each climate: to trees, then to stones
	static const Real TREES_SHARE[ STAGE_CLIMATES ] = { 0.45f, 0.40f, 0.35f };
	static const Real STONES_SHARE[ STAGE_CLIMATES ] = { 0.35f, 0.20f, 0.25f };
	const Pick nothing = picked( NOTHING, 0.0f );
	const Int stretch = stretchAt( along );
	if( lane == BESIDE )
	{
		if( stretch == BASE )
			return m_dice.chance( 0.45f ) ? fresh( STAGE_SMALL, STAGE_SMALL, along ) : m_dice.chance( 0.4f ) ? any( STAGE_SANDBAG ) : nothing;
		if( stretch == VILLAGE )
			return m_dice.chance( 0.45f ) ? picked( FENCE, 45.0f ) : m_dice.chance( 0.6f ) ? any( STAGE_TREE )
				: m_dice.chance( 0.2f ) ? fresh( STAGE_WRECK, STAGE_WRECK, along ) : nothing;
		if( stretch == BATTLE )
			return m_dice.chance( 0.75f ) ? fresh( STAGE_WRECK, STAGE_WRECK, along ) : any( STAGE_ROCK );
		if( stretch == WOOD )
			return picked( TREES, 26.0f );
		return m_dice.chance( TREES_SHARE[ m_climate ] ) ? any( STAGE_TREE ) : m_dice.chance( STONES_SHARE[ m_climate ] ) ? any( STAGE_ROCK ) : nothing;
	}
	if( lane == MIDDLE )
	{
		if( stretch == BASE )
			return fresh( STAGE_BIG, STAGE_BIG, along );
		if( stretch == VILLAGE )
			return fresh( STAGE_HOUSE, STAGE_HOUSE, along );
		if( stretch == WOOD )
			return picked( TREES, 45.0f );
		return m_dice.chance( TREES_SHARE[ m_climate ] ) ? picked( TREES, 30.0f ) : m_dice.chance( 0.6f ) ? any( STAGE_ROCK ) : nothing;
	}
	if( lane == BEYOND )
	{
		if( stretch == BASE )
			return m_dice.chance( 0.7f ) ? fresh( STAGE_BIG, STAGE_BIG, along ) : fresh( STAGE_TOWER, STAGE_TOWER, along );
		if( stretch == VILLAGE )
			return m_dice.chance( 0.5f ) ? fresh( STAGE_HALL, STAGE_TOWER, along ) : fresh( STAGE_HOUSE, STAGE_HOUSE, along );
		if( stretch == WOOD )
			return picked( TREES, 60.0f );
		return m_dice.chance( 0.4f ) ? fresh( STAGE_CRAG, STAGE_CRAG, along ) : picked( TREES, 45.0f );
	}
	return m_dice.chance( 0.35f ) ? fresh( STAGE_CRAG, STAGE_CRAG, along ) : picked( TREES, 70.0f );
}

/// takes this ground when nothing of any lane stands on it
inline Bool StageWay::claim( double along, Real across, Real reach )
{
	for( size_t i = 0; i < m_taken.size(); ++i )
	{
		const Real both = reach + m_taken[ i ].reach;
		if( fabs( along - m_taken[ i ].along ) < both && fabsf( across - m_taken[ i ].across ) < both )
			return FALSE;
	}
	const Taken taken = { along, across, reach };
	m_taken.push_back( taken );
	return TRUE;
}

inline void StageWay::put( Int stock, double along, Real across, Real turn, Real scale, Bool foreground )
{
	StageThing thing = { stock, foreground, along, across, turn, scale, m_stock[ stock ].reach * scale, 0.0f, 0.0f };
	if( m_stock[ stock ].pool == STAGE_WRECK )
	{
		thing.nose = 0.10f;
		thing.side = 0.24f;
	}
	m_laid.push_back( thing );
}

inline void StageWay::layPicked( Int lane, const Pick &picked, double along, Real across )
{
	const Real FULL_TURN = 6.283f, QUARTER = 1.5708f;
	if( picked.stock == TREES )
	{
		for( Int i = 0; i < std::max( 2, (Int)( picked.reach / 9.0f ) ); ++i )
		{
			const Pick tree = any( STAGE_TREE );
			const double at = along + m_dice.between( -picked.reach, picked.reach );
			const Real aside = across + m_dice.between( -picked.reach, picked.reach ) * 0.6f;
			const Real scale = m_dice.between( 0.85f, 1.25f );
			if( tree.stock != NOTHING && claim( at, aside, tree.reach * scale * STAGE_CROWN ) )
				put( tree.stock, at, aside, m_dice.between( 0.0f, FULL_TURN ), scale );
		}
		return;
	}
	if( picked.stock == FENCE )
	{
		const Real PIECE = 30.0f;
		const Pick piece = any( STAGE_FENCE );
		for( Int i = 0; piece.stock != NOTHING && i < (Int)( 2.0f * picked.reach / PIECE ); ++i )
		{
			const double at = along - picked.reach + PIECE * ( i + 0.5f );
			if( m_dice.chance( 0.85f ) && claim( at, across, 0.5f * PIECE - 0.1f ) )
				put( piece.stock, at, across, STAGE_FACING + m_dice.between( -0.035f, 0.035f ), 1.0f );
		}
		return;
	}
	const Int pool = m_stock[ picked.stock ].pool;
	const Bool grown = pool == STAGE_ROCK || pool == STAGE_CRAG || pool == STAGE_TREE;		// a wall has the size it was built in
	const Real scale = grown ? m_dice.between( 0.8f, 1.3f ) : 1.0f;
	const Real MOST_BACK = 60.0f, STEP_BACK = 15.0f;
	Real back = 0.0f;
	while( !claim( along, across - back, picked.reach * scale * STAGE_ASKEW ) )
	{
		back += STEP_BACK;
		if( back > MOST_BACK )
			return;
	}
	static const Int QUARTERS[] = { 0, 1, 1, 2 };
	const Real turn = grown || pool == STAGE_WRECK ? m_dice.between( 0.0f, FULL_TURN )
		: STAGE_FACING + QUARTER * QUARTERS[ m_dice.below( 4 ) ] + m_dice.between( -0.157f, 0.157f );
	put( picked.stock, along, across - back, turn, scale );
	const Standing standing = { picked.stock, along };
	m_standing.push_back( standing );
}

/// a lane from where it ends to there
inline void StageWay::layLane( Int lane, double to )
{
	const StageLane &strip = STAGE_LANES[ lane ];
	double &next = m_next[ lane ];
	while( next < to )
	{
		const Real across = m_dice.between( strip.low, strip.high );
		const Real wait = m_dice.between( strip.waitLow, strip.waitHigh );
		if( lane == FOREGROUND )
		{
			const Bool tuft = m_dice.chance( 0.55f );
			const Pick low = any( tuft ? STAGE_TUFT : STAGE_STONE );
			if( low.stock != NOTHING )
				put( low.stock, next, across, m_dice.between( 0.0f, 6.283f ), tuft ? m_dice.between( 0.22f, 0.38f ) : m_dice.between( 0.10f, 0.20f ), TRUE );
		}
		else if( lane == VERGE )
		{
			const Real POST = 9.0f;
			const Int stretch = stretchAt( next );
			const Bool lamp = stretch == BASE || stretch == VILLAGE;
			const Pick post = any( lamp ? STAGE_LAMP : STAGE_POLE );
			if( post.stock != NOTHING && claim( next, across, POST ) )
				put( post.stock, next, across, STAGE_FACING + ( lamp ? 1.5708f : 0.0f ), 1.0f );
		}
		else if( lane == SCRUB )
		{
			const Pick shrub = any( STAGE_SHRUB );
			const Real scale = m_dice.between( 0.7f, 1.1f );
			if( shrub.stock != NOTHING && claim( next, across, shrub.reach * scale ) )
				put( shrub.stock, next, across, m_dice.between( 0.0f, 6.283f ), scale );
		}
		else
		{
			const Pick found = pick( lane, next );
			if( found.stock == NOTHING )
			{
				next += wait + 25.0f;
				continue;
			}
			layPicked( lane, found, next + found.reach, across );
			next += 2.0f * found.reach;
		}
		next += wait;
	}
}

inline std::vector< StageThing > StageWay::lay( double travelled, double foregroundTravelled, const StageSight &sight, Real behind )
{
	m_laid.clear();
	if( !m_begun )
	{
		m_begun = TRUE;
		stretchAt( travelled - behind );
		for( Int lane = 0; lane < LANES; ++lane )
			m_next[ lane ] = ( lane == FOREGROUND ? foregroundTravelled : travelled ) - behind + m_dice.between( 0.0f, 100.0f );
	}
	// what is gone from sight no longer stands in anything's way
	const double gone = travelled - behind - STAGE_APART;
	while( m_parts.size() > 1 && m_parts.front().to < gone )
		m_parts.erase( m_parts.begin() );
	m_taken.erase( std::remove_if( m_taken.begin(), m_taken.end(), [gone]( const Taken &it ) { return it.along < gone; } ), m_taken.end() );
	m_standing.erase( std::remove_if( m_standing.begin(), m_standing.end(), [gone]( const Standing &it ) { return it.along < gone; } ), m_standing.end() );
	const Real FOREGROUND_REACH = 10.0f;
	layLane( FOREGROUND, foregroundTravelled - sight.comesIn( STAGE_LANES[ FOREGROUND ].high, FOREGROUND_REACH ) );
	for( Int lane = FOREGROUND + 1; lane < LANES; ++lane )
		layLane( lane, travelled - sight.comesIn( STAGE_LANES[ lane ].high, STAGE_MOST_REACH ) );
	return m_laid;
}

inline std::vector< StageThing > StageWay::layRound( Real clearing, Real eyeAway )
{
	const Real FULL_TURN = 6.2831853f, QUARTER = 1.5707963f;
	leave();
	m_laid.clear();
	if( eyeAway <= 0.0f )
		return m_laid;
	const double round = FULL_TURN * eyeAway;
	for( Int lane = VERGE; lane < LANES; ++lane )
	{
		m_next[ lane ] = m_dice.between( 0.0f, 100.0f );
		layLane( lane, round );
	}
	// Take the ground again after the bend, including where the two ends meet.
	m_taken.clear();
	size_t kept = 0;
	for( size_t i = 0; i < m_laid.size(); ++i )
	{
		StageThing &thing = m_laid[ i ];
		const Real bearing = (Real)( thing.along / eyeAway ), away = eyeAway - thing.across;
		thing.along = away * cosf( bearing );
		thing.across = away * sinf( bearing );
		thing.turn += bearing + QUARTER;
		if( away > clearing + thing.reach && claim( thing.along, thing.across, thing.reach ) )
			m_laid[ kept++ ] = thing;
	}
	m_laid.resize( kept );

	const Int LAMPS = 4;
	const Real INWARD = 3.1415927f;
	const Pick lamp = any( STAGE_LAMP );
	for( Int i = 0; i < LAMPS && lamp.stock != NOTHING; ++i )
	{
		const Real bearing = QUARTER * ( i + 0.5f ), away = std::max( eyeAway, clearing ) + lamp.reach + 1.0f;
		const Real along = away * cosf( bearing ), across = away * sinf( bearing );
		if( claim( along, across, lamp.reach ) )
			put( lamp.stock, along, across, STAGE_FACING + bearing + INWARD, 1.0f );
	}
	static const struct { Int pool; Real smallest, largest; } LOW[] =
	{
		{ STAGE_TUFT, 0.35f, 0.7f }, { STAGE_SHRUB, 0.5f, 0.9f }, { STAGE_TUFT, 0.3f, 0.6f }, { STAGE_STONE, 0.25f, 0.6f }, { STAGE_SANDBAG, 1.0f, 1.0f },
	};
	const Int KINDS = sizeof( LOW ) / sizeof( LOW[ 0 ] );
	const Real BEFORE_EYE = 0.72f, ONE_FOR = 2600.0f;		// of the way out to the eye; units of ground to each
	const Real from = clearing + 16.0f, to = std::max( BEFORE_EYE * eyeAway, from );
	const Int count = (Int)( 0.5f * FULL_TURN * ( to * to - from * from ) / ONE_FOR );
	for( Int i = 0; i < count; ++i )
	{
		const Int kind = m_dice.below( KINDS );
		const Pick low = any( LOW[ kind ].pool );
		const Real scale = m_dice.between( LOW[ kind ].smallest, LOW[ kind ].largest );
		const Real away = sqrtf( m_dice.between( from * from, to * to ) ), bearing = m_dice.between( 0.0f, FULL_TURN );
		const Real along = away * cosf( bearing ), across = away * sinf( bearing );
		if( low.stock != NOTHING && away > clearing + low.reach * scale && claim( along, across, low.reach * scale ) )
			put( low.stock, along, across, m_dice.between( 0.0f, FULL_TURN ), scale );
	}
	return m_laid;
}

// The hour, the climate and the weather ==============================================================

/// everything that makes a look, all of it plain numbers so that two looks can be crossed
struct StageLook
{
	Real sun[ 3 ], sunFrom[ 3 ], fill[ 3 ], fillFrom[ 3 ], edge[ 3 ], edgeFrom[ 3 ], ambient[ 3 ];
	Real haze[ 3 ], hazeNear, hazeFar;
	Real shadow;											///< the share of the light the sun's shadow takes
	Real sky[ 3 ];										///< the sheet's tint
	Real glow[ 3 ], glowHeight;				///< along the horizon, and how far up it goes, of the picture's height
	Real ridge[ 3 ], ridgeHeight;
	Real ground[ 3 ];									///< the ground sheet's tint
	Real dust[ 3 ], dustCover, dustHigh;		///< off the tracks: its colour, how thick, and how far up it rises
	Real night;												///< how much of a lamp's light shows
	Real lit[ 3 ];										///< what all of it comes to on level ground
};

/// the game's own sky over it: where on the sheet the horizon is, how much of it stands over it, and its middle
struct StageSky
{
	const char *sheet;
	Real horizon, band, middle;
};

/// what is up at a moment: one look, or one going over into the next
struct StageMoment
{
	StageLook look;
	StageSky sky, nextSky;
	Real share;												///< of the next sky
	Int hour;
};

const Real STAGE_HOUR_HOLDS = 90.0f;			///< seconds a designed look stands
const Real STAGE_HOUR_CROSSES = 60.0f;		///< and goes over into the next

inline Real stageGrey( const Real colour[ 3 ] )
{
	return 0.3f * colour[ 0 ] + 0.59f * colour[ 1 ] + 0.11f * colour[ 2 ];
}

inline void stageScale( Real colour[ 3 ], Real red, Real green, Real blue, Real most = 1.0f )
{
	colour[ 0 ] = std::min( colour[ 0 ] * red, most );
	colour[ 1 ] = std::min( colour[ 1 ] * green, most );
	colour[ 2 ] = std::min( colour[ 2 ] * blue, most );
}

inline void stageMix( Real colour[ 3 ], Real red, Real green, Real blue, Real share )
{
	colour[ 0 ] += ( red - colour[ 0 ] ) * share;
	colour[ 1 ] += ( green - colour[ 1 ] ) * share;
	colour[ 2 ] += ( blue - colour[ 2 ] ) * share;
}

/// one of the four designed hours over a climate, under a weather
inline StageLook UnitStage_look( Int climate, Int weather, Int hour, StageSky *sky )
{
	static const StageLook HOURS[ STAGE_HOURS ] =
	{
		{ { 1.90f, 1.15f, 0.45f }, { 130, 105, 58 }, { 0.74f, 0.71f, 0.68f }, { -50, -120, 95 }, { 0.16f, 0.22f, 0.40f }, { -110, -50, 46 },
			{ 0.42f, 0.44f, 0.50f }, { 0.357f, 0.318f, 0.349f }, 120, 900, 0.52f, { 1.0f, 0.839f, 0.702f }, { 0.678f, 0.467f, 0.322f }, 0.34f,
			{ 0.416f, 0.353f, 0.384f }, 0, { 1, 1, 1 }, { 1, 1, 1 }, 0, 0, 0 },
		{ { 0.66f, 0.78f, 1.05f }, { -95, 80, 120 }, { 0.27f, 0.32f, 0.46f }, { 40, -120, 80 }, { 0.44f, 0.31f, 0.16f }, { 120, 60, 18 },
			{ 0.17f, 0.20f, 0.31f }, { 0.114f, 0.149f, 0.227f }, 110, 820, 0.42f, { 1.30f, 1.42f, 1.56f }, { 0.169f, 0.227f, 0.345f }, 0.40f,
			{ 0.110f, 0.145f, 0.251f }, 0, { 1, 1, 1 }, { 1, 1, 1 }, 0, 0, 1 },
		{ { 1.50f, 1.14f, 0.80f }, { -130, 92, 46 }, { 0.44f, 0.55f, 0.75f }, { -20, -120, 90 }, { 0.34f, 0.27f, 0.30f }, { 120, 40, 50 },
			{ 0.35f, 0.42f, 0.56f }, { 0.615f, 0.545f, 0.560f }, 110, 1050, 0.44f, { 0.706f, 0.737f, 0.863f }, { 0.902f, 0.745f, 0.620f }, 0.30f,
			{ 0.470f, 0.425f, 0.490f }, 0, { 1, 1, 1 }, { 1, 1, 1 }, 0, 0, 0 },
		{ { 1.18f, 1.10f, 0.94f }, { -70, -62, 150 }, { 0.30f, 0.34f, 0.42f }, { 60, -120, 60 }, { 0.30f, 0.32f, 0.36f }, { 80, 120, 60 },
			{ 0.40f, 0.44f, 0.52f }, { 0.620f, 0.675f, 0.745f }, 160, 1350, 0.52f, { 0.784f, 0.824f, 0.863f }, { 0.706f, 0.769f, 0.839f }, 0.26f,
			{ 0.510f, 0.588f, 0.667f }, 0, { 1, 1, 1 }, { 1, 1, 1 }, 0, 0, 0 },
	};
	static const StageSky SKIES[ STAGE_HOURS ] =
	{
		{ "tsdusky_n.tga", 0.522f, 0.36f, 0.46f }, { "tsmoon_n.tga", 0.52f, 0.40f, 0.55f },
		{ "tsmorningn.tga", 0.52f, 0.44f, 0.62f }, { "tsmidday_n.tga", 0.52f, 0.42f, 0.40f },
	};
	// what a climate does: its haze leans to the land's colour, and its ground is held to what the unit stands out from
	struct Climate
	{
		Real ground[ STAGE_HOURS ][ 3 ], haze[ 3 ], ridge[ 3 ], ridgeHeight, land[ 3 ], dustCover, dustHigh;
	};
	static const Climate CLIMATES[ STAGE_CLIMATES ] =
	{
		{ { { 0.97f, 0.96f, 0.97f }, { 0.58f, 0.65f, 0.96f }, { 0.82f, 0.80f, 0.86f }, { 0.95f, 0.94f, 0.92f } },
			{ 1.06f, 1.0f, 0.92f }, { 1.05f, 0.98f, 0.92f }, 0.060f, { 0.808f, 0.690f, 0.549f }, 0.62f, 1.0f },
		{ { { 1.12f, 0.94f, 0.78f }, { 0.70f, 0.82f, 1.10f }, { 0.94f, 0.94f, 1.0f }, { 1.06f, 1.05f, 1.0f } },
			{ 0.97f, 1.0f, 0.99f }, { 0.94f, 1.04f, 0.92f }, 0.050f, { 0.588f, 0.525f, 0.408f }, 0.30f, 0.6f },
		{ { { 0.98f, 0.87f, 0.85f }, { 0.46f, 0.54f, 0.70f }, { 0.86f, 0.86f, 0.94f }, { 0.97f, 0.99f, 1.02f } },
			{ 0.99f, 1.01f, 1.04f }, { 1.0f, 1.0f, 1.03f }, 0.105f, { 0.871f, 0.894f, 0.933f }, 0.60f, 0.7f },
	};
	const Climate &lean = CLIMATES[ climate ];
	StageLook look = HOURS[ hour ];
	*sky = SKIES[ hour ];
	stageScale( look.ground, lean.ground[ hour ][ 0 ], lean.ground[ hour ][ 1 ], lean.ground[ hour ][ 2 ], 2.0f );
	stageScale( look.haze, lean.haze[ 0 ], lean.haze[ 1 ], lean.haze[ 2 ] );
	stageScale( look.ridge, lean.ridge[ 0 ], lean.ridge[ 1 ], lean.ridge[ 2 ] );
	const Bool seesFar = weather == STAGE_CLEAR || weather == STAGE_OVERCAST;
	look.ridgeHeight = seesFar ? lean.ridgeHeight : 0.0f;

	const Bool clouded = weather == STAGE_OVERCAST || weather == STAGE_RAIN || weather == STAGE_SNOWFALL;
	if( clouded )
	{
		const Real dim = weather == STAGE_OVERCAST ? 0.92f : weather == STAGE_RAIN ? 0.80f : 0.96f;
		look.hazeNear = weather == STAGE_OVERCAST ? 110.0f : weather == STAGE_RAIN ? 60.0f : 40.0f;
		look.hazeFar = weather == STAGE_OVERCAST ? 800.0f : weather == STAGE_RAIN ? 560.0f : 480.0f;
		const Real level = stageGrey( look.haze ) * ( weather == STAGE_SNOWFALL ? 1.0f : 0.86f );
		stageMix( look.haze, level * 0.95f, level, level * 1.07f, 0.75f );
		// the sun is spread over the whole sky: a third of it left as a soft key
		const Real spread = stageGrey( look.sun );
		static const Real OVERHEAD[ 3 ] = { 0.96f, 1.0f, 1.08f };
		for( Int c = 0; c < 3; ++c )
			look.ambient[ c ] = std::min( ( look.ambient[ c ] + spread * 0.17f * OVERHEAD[ c ] ) * dim, 1.0f );
		stageMix( look.sun, spread, spread, spread, 0.7f );
		stageScale( look.sun, 0.36f * dim, 0.36f * dim, 0.36f * dim );
		stageScale( look.fill, dim * 1.05f, dim * 1.05f, dim * 1.05f );
		look.shadow = 0.22f;
		if( weather == STAGE_RAIN )		// wet ground is darker
			stageScale( look.ground, 0.70f, 0.70f, 0.70f, 2.0f );
		const StageSky dull = { weather == STAGE_RAIN ? "tsrain_n.tga" : "tsavalanch_n.tga", 0.515f, 0.30f, 0.5f };
		*sky = dull;
		const Real pale = weather == STAGE_RAIN ? level / 0.27f * 0.8f : level / 0.72f;
		look.sky[ 0 ] = pale * ( weather == STAGE_RAIN ? 1.0f : 0.95f );
		look.sky[ 1 ] = pale * ( weather == STAGE_RAIN ? 1.0f : 1.04f );
		look.sky[ 2 ] = pale * ( weather == STAGE_RAIN ? 1.0f : 1.12f );
		stageMix( look.glow, look.haze[ 0 ], look.haze[ 1 ], look.haze[ 2 ], 1.0f );
		look.glowHeight = weather == STAGE_SNOWFALL ? 0.9f : 0.5f;		// or a far house stands pale before a dark sky
		stageMix( look.ridge, look.haze[ 0 ] * 0.86f, look.haze[ 1 ] * 0.86f, look.haze[ 2 ] * 0.86f, 1.0f );
		const Real plain = stageGrey( look.ground );
		stageMix( look.ground, plain * 0.98f, plain, plain * 1.03f, 0.65f );
	}
	else if( weather == STAGE_SANDSTORM )
	{
		const Real level = stageGrey( look.haze );
		const Real sand[ 3 ] = { std::min( level * 1.22f, 1.0f ), std::min( level * 0.98f, 1.0f ), std::min( level * 0.70f, 1.0f ) };
		stageScale( look.sun, 0.55f * 1.1f, 0.55f * 0.95f, 0.55f * 0.7f, 2.0f );
		static const Real WARM[ 3 ] = { 1.12f, 0.98f, 0.76f };
		for( Int c = 0; c < 3; ++c )
		{
			look.ambient[ c ] = std::min( ( look.ambient[ c ] + 0.10f ) * WARM[ c ], 1.0f );
			look.haze[ c ] = look.glow[ c ] = sand[ c ];
			look.sky[ c ] = 0.9f * sand[ c ];
		}
		look.hazeNear = 30.0f;
		look.hazeFar = 430.0f;
		look.shadow = 0.30f;
		look.glowHeight = 0.95f;
	}

	// the dust off the tracks is the lit land's own, a little paler
	const Real *const lights[] = { look.sun, look.fill, look.edge };
	const Real *const from[] = { look.sunFrom, look.fillFrom, look.edgeFrom };
	for( Int c = 0; c < 3; ++c )
	{
		look.lit[ c ] = look.ambient[ c ];
		for( Int l = 0; l < 3; ++l )
			look.lit[ c ] += lights[ l ][ c ] * from[ l ][ 2 ] / sqrtf( from[ l ][ 0 ] * from[ l ][ 0 ] + from[ l ][ 1 ] * from[ l ][ 1 ] + from[ l ][ 2 ] * from[ l ][ 2 ] );
		look.lit[ c ] = std::min( look.lit[ c ], 1.0f );
		look.dust[ c ] = std::min( lean.land[ c ] * look.ground[ c ] * look.lit[ c ] * 1.1f, 1.0f );
	}
	look.dustCover = lean.dustCover;
	look.dustHigh = lean.dustHigh;
	if( weather == STAGE_RAIN )			// its dust lies: a little spray instead
	{
		stageMix( look.dust, look.haze[ 0 ], look.haze[ 1 ], look.haze[ 2 ], 1.0f );
		look.dustCover = 0.22f;
		look.dustHigh = 0.45f;
	}
	return look;
}

/// one look going over into another; the sun swings round over the horizon, its shadow out while it does
inline StageLook UnitStage_crossed( const StageLook &from, const StageLook &to, Real share )
{
	StageLook mixed;
	const Real *a = from.sun, *b = to.sun;
	Real *out = mixed.sun;
	for( size_t i = 0; i < sizeof( StageLook ) / sizeof( Real ); ++i )
		out[ i ] = a[ i ] + ( b[ i ] - a[ i ] ) * share;
	const Real PI_ONE = 3.14159265f;
	Real round = atan2f( to.sunFrom[ 1 ], to.sunFrom[ 0 ] ) - atan2f( from.sunFrom[ 1 ], from.sunFrom[ 0 ] );
	round += round > PI_ONE ? -2.0f * PI_ONE : round < -PI_ONE ? 2.0f * PI_ONE : 0.0f;
	const Real bearing = atan2f( from.sunFrom[ 1 ], from.sunFrom[ 0 ] ) + round * share;
	const Real upFrom = atan2f( from.sunFrom[ 2 ], hypotf( from.sunFrom[ 0 ], from.sunFrom[ 1 ] ) );
	const Real upTo = atan2f( to.sunFrom[ 2 ], hypotf( to.sunFrom[ 0 ], to.sunFrom[ 1 ] ) );
	const Real up = upFrom + ( upTo - upFrom ) * share;
	mixed.sunFrom[ 0 ] = cosf( bearing ) * cosf( up );
	mixed.sunFrom[ 1 ] = sinf( bearing ) * cosf( up );
	mixed.sunFrom[ 2 ] = sinf( up );
	mixed.shadow *= fabsf( 1.0f - 2.0f * share );
	return mixed;
}

/// the look that many seconds into the day, which begins with the dusk
inline StageMoment UnitStage_moment( Int climate, Int weather, double daySeconds )
{
	const double whole = STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES;
	const double hours = daySeconds / whole;
	StageMoment moment;
	moment.hour = (Int)( (Int64)hours % STAGE_HOURS );
	const Real into = (Real)( ( hours - floor( hours ) ) * whole );
	Real share = std::max( into - STAGE_HOUR_HOLDS, 0.0f ) / STAGE_HOUR_CROSSES;
	share = share * share * ( 3.0f - 2.0f * share );
	moment.look = UnitStage_look( climate, weather, moment.hour, &moment.sky );
	moment.nextSky = moment.sky;
	moment.share = share;
	if( share > 0.0f )
		moment.look = UnitStage_crossed( moment.look, UnitStage_look( climate, weather, ( moment.hour + 1 ) % STAGE_HOURS, &moment.nextSky ), share );
	return moment;
}

/// the weathers a climate has: clear for half the visits, one of the others for the rest
inline Int UnitStage_weather( Int climate, StageDice &dice )
{
	static const Int OTHERS[ STAGE_CLIMATES ][ 2 ] = { { STAGE_OVERCAST, STAGE_SANDSTORM }, { STAGE_OVERCAST, STAGE_RAIN }, { STAGE_OVERCAST, STAGE_SNOWFALL } };
	return dice.chance( 0.5f ) ? STAGE_CLEAR : OTHERS[ climate ][ dice.below( 2 ) ];
}

/// the hour whose light is the nearer one at that moment
inline Int UnitStage_hour( double daySeconds )
{
	return (Int)( (Int64)( ( daySeconds + 0.5 * STAGE_HOUR_CROSSES ) / ( STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES ) ) % STAGE_HOURS );
}

/// the hour some seconds ago, or the one the visit opened in where that is not as long ago
inline Int UnitStage_hourBefore( double daySeconds, double seconds, double secondsOpen )
{
	return UnitStage_hour( std::max( daySeconds - std::min( seconds, secondsOpen ), 0.0 ) );
}

// How high it flies ==================================================================================

const Real STAGE_FLIES_LOW = 75.0f;				///< over the land, clear of its roofs,
const Real STAGE_FLIES_AMONG = 540.0f;		///< in the clouds
const Real STAGE_FLIES_OVER = 830.0f;			///< and over the sea of them
const Real STAGE_LAND_GONE = 230.0f;			///< from there up the mist hides the last roof the picture still has at its foot
const Real STAGE_CLIMB_SECONDS = 20.0f;		///< from one of the three to the next
const Real STAGE_CLIMB_MOST = 1.5f * ( STAGE_FLIES_AMONG - STAGE_FLIES_LOW ) / STAGE_CLIMB_SECONDS;	///< units a second
const Real STAGE_ROUND_MOST = 1000.0f;		///< seconds into its round a visit may begin

/// where an aircraft is between the land and the sky; what drives is at nought
struct StageFlight
{
	Real height;											///< over the land
	Real climbs;											///< units a second
	Real veil;												///< how much of what lies behind it the cloud it is in hides
	Real above;												///< how much of the weather lies under it, and how much of the clouds' sea shows
	Bool seesLand( void ) const { return height < STAGE_LAND_GONE; }
};

inline Real stageEase( Real from, Real to, Real at )
{
	const Real share = std::min( std::max( ( at - from ) / ( to - from ), 0.0f ), 1.0f );
	return share * share * ( 3.0f - 2.0f * share );
}

inline StageFlight UnitStage_flightAt( Real height, Real climbs )
{
	const Real MIST_FROM = 130.0f, THICK_TO = 280.0f, CLEAR_FROM = 620.0f, SEA_FROM = 320.0f;
	const StageFlight flight = { height, climbs, stageEase( MIST_FROM, STAGE_LAND_GONE, height ) * ( 1.0f - stageEase( THICK_TO, CLEAR_FROM, height ) ),
		stageEase( STAGE_LAND_GONE, SEA_FROM, height ) };
	return flight;
}

/// that many seconds into its round, which begins low: a while at each height, then slowly on to the next
inline StageFlight UnitStage_flight( double seconds )
{
	struct Leg { Real height, holds; };
	static const Leg LEGS[] = { { STAGE_FLIES_LOW, 45.0f }, { STAGE_FLIES_AMONG, 30.0f }, { STAGE_FLIES_OVER, 55.0f }, { STAGE_FLIES_AMONG, 30.0f } };
	const Int COUNT = sizeof( LEGS ) / sizeof( LEGS[ 0 ] );
	double round = 0.0;
	for( Int leg = 0; leg < COUNT; ++leg )
		round += LEGS[ leg ].holds + STAGE_CLIMB_SECONDS;
	Real into = (Real)fmod( seconds, round );
	Int leg = 0;
	while( into >= LEGS[ leg ].holds + STAGE_CLIMB_SECONDS && leg + 1 < COUNT )
		into -= LEGS[ leg++ ].holds + STAGE_CLIMB_SECONDS;
	const Real up = LEGS[ ( leg + 1 ) % COUNT ].height - LEGS[ leg ].height;
	const Real share = std::max( into - LEGS[ leg ].holds, 0.0f ) / STAGE_CLIMB_SECONDS;
	return UnitStage_flightAt( LEGS[ leg ].height + up * stageEase( 0.0f, 1.0f, share ), up * 6.0f * share * ( 1.0f - share ) / STAGE_CLIMB_SECONDS );
}

/// what is up round it: under the clouds the climate's weather, over them always the hour's clear sky
inline StageMoment UnitStage_flownMoment( Int climate, Int weather, double daySeconds, const StageFlight &flight )
{
	StageMoment moment = UnitStage_moment( climate, weather, daySeconds );
	if( flight.above > 0.0f )
	{
		// the sheet, its tint and the horizon's light change at once: here the cloud hides all of them
		StageMoment clear = UnitStage_moment( climate, STAGE_CLEAR, daySeconds );
		const StageLook look = UnitStage_crossed( moment.look, clear.look, flight.above );
		moment.sky = clear.sky;
		moment.nextSky = clear.nextSky;
		moment.look = look;
		std::copy( clear.look.sky, clear.look.sky + 3, moment.look.sky );
		std::copy( clear.look.glow, clear.look.glow + 3, moment.look.glow );
		moment.look.glowHeight = clear.look.glowHeight;
	}
	const Real MIST_NEAR = 60.0f, MIST_FAR = 330.0f;
	moment.look.hazeNear += ( MIST_NEAR - moment.look.hazeNear ) * flight.veil;
	moment.look.hazeFar += ( MIST_FAR - moment.look.hazeFar ) * flight.veil;
	return moment;
}

#endif // _UNITSTAGELAYOUT_H_
