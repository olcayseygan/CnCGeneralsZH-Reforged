// See TreeGust.h.  Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#include "PreRTS.h"

#include <algorithm>
#include <vector>

#include "Common/INI.h"
#include "GameClient/TreeGust.h"
#include "GameLogic/GameLogic.h"

static const Real DRAWN_BACK = 0.7f;	///< of the lean outwards, what the air rushing back in makes

struct BlowingGust
{
	TreeGust gust;
	Coord3D middle;
	UnsignedInt began;
};
static std::vector<BlowingGust> s_blowing;

static const FieldParse s_fields[] =
{
	{ "Reach",		INI::parsePositiveNonZeroReal,	NULL, offsetof( TreeGust, reach ) },
	{ "Speed",		INI::parsePositiveNonZeroReal,	NULL, offsetof( TreeGust, speed ) },
	{ "Lean",			INI::parsePositiveNonZeroReal,	NULL, offsetof( TreeGust, lean ) },
	{ "Outwards",	INI::parsePositiveNonZeroReal,	NULL, offsetof( TreeGust, outwards ) },
	{ "Inwards",	INI::parsePositiveNonZeroReal,	NULL, offsetof( TreeGust, inwards ) },
	{ NULL, NULL, NULL, 0 }
};
const FieldParse *const THE_TREE_GUST_FIELDS = s_fields;

TreeGust::TreeGust( void ) : reach(400.0f), speed(300.0f), lean(0.3f), outwards(0.8f), inwards(1.2f)
{
}

Real TreeGust::leanAt( Real distance, Real seconds ) const
{
	const Real sinceReached = seconds - distance / speed;
	if( distance >= reach || sinceReached < 0.0f || sinceReached >= outwards + inwards )
		return 0.0f;
	const Real weakened = lean * ( 1.0f - distance / reach );
	return sinceReached < outwards ? weakened : -DRAWN_BACK * weakened;
}

static Real secondsSince( UnsignedInt began, UnsignedInt frame )
{
	return (Real)( frame - began ) * SECONDS_PER_LOGICFRAME_REAL;
}

void TreeGust_blow( const TreeGust &gust, const Coord3D &middle )
{
	const BlowingGust blowing = { gust, middle, TheGameLogic->getFrame() };
	s_blowing.push_back( blowing );
}

Bool TreeGust_isBlowing( UnsignedInt frame )
{
	s_blowing.erase( std::remove_if( s_blowing.begin(), s_blowing.end(), [frame]( const BlowingGust &blowing )
	{
		const TreeGust &gust = blowing.gust;
		return secondsSince( blowing.began, frame ) > gust.reach / gust.speed + gust.outwards + gust.inwards;
	} ), s_blowing.end() );
	return !s_blowing.empty();
}

Coord2D TreeGust_leanOf( Real x, Real y, UnsignedInt frame )
{
	Coord2D lean = { 0.0f, 0.0f };
	for( const BlowingGust &blowing : s_blowing )
	{
		const Real acrossX = x - blowing.middle.x, acrossY = y - blowing.middle.y;
		const Real distance = sqrtf( acrossX * acrossX + acrossY * acrossY );
		if( distance <= 0.0f )
			continue;
		const Real share = blowing.gust.leanAt( distance, secondsSince( blowing.began, frame ) ) / distance;
		lean.x += share * acrossX;
		lean.y += share * acrossY;
	}
	return lean;
}

void TreeGust_clear( void )
{
	s_blowing.clear();
}
