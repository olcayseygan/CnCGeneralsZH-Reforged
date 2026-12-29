// See SecondDawn.h.  Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#include "PreRTS.h"

#include "Common/INI.h"
#include "GameClient/BoardPaint.h"
#include "GameClient/Display.h"
#include "GameClient/SecondDawn.h"
#include "GameLogic/DayNightCycle.h"
#include "GameLogic/GameLogic.h"

using UIStyle::through;

static SecondDawn s_dawn;
static UnsignedInt s_began;
static Bool s_isOn = FALSE;
static Real s_from;				///< what there was when it began
static Real s_share = 0.0f;

static const FieldParse s_fields[] =
{
	{ "Rise",	INI::parsePositiveNonZeroReal,	NULL, offsetof( SecondDawn, rise ) },
	{ "Stay",	INI::parsePositiveNonZeroReal,	NULL, offsetof( SecondDawn, stay ) },
	{ "Fall",	INI::parsePositiveNonZeroReal,	NULL, offsetof( SecondDawn, fall ) },
	{ NULL, NULL, NULL, 0 }
};
const FieldParse *const THE_SECOND_DAWN_FIELDS = s_fields;

SecondDawn::SecondDawn( void ) : rise(0.7f), stay(2.5f), fall(3.5f)
{
}

Real SecondDawn::shareAt( Real seconds, Real from ) const
{
	const Real risen = from + ( 1.0f - from ) * BoardMotion::smooth( through( seconds, 0.0f, rise ) );
	return risen * ( 1.0f - BoardMotion::smooth( through( seconds, rise + stay, fall ) ) );
}

void SecondDawn_begin( const SecondDawn &dawn )
{
	s_dawn = dawn;
	s_began = TheGameLogic->getFrame();
	s_from = s_share;
	s_isOn = TRUE;
}

void SecondDawn_update( void )
{
	if( !s_isOn )
		return;
	const Real seconds = ( TheGameLogic->getFrame() - s_began ) * SECONDS_PER_LOGICFRAME_REAL;
	s_isOn = seconds < s_dawn.rise + s_dawn.stay + s_dawn.fall;
	s_share = s_isOn ? s_dawn.shareAt( seconds, s_from ) : 0.0f;
	DayNight_setGlow( s_share );
}

void SecondDawn_draw( void )
{
	struct Band { Real down, strength; };		// shares of the picture's height and of the whole glow
	static const Band BANDS[] = { { 0.0f, 1.0f }, { 0.1f, 0.62f }, { 0.24f, 0.26f }, { 0.46f, 0.0f } };
	static const Real STRONGEST = 0.5f;
	if( s_share <= 0.0f )
		return;
	const Real right = (Real)TheDisplay->getWidth(), tall = (Real)TheDisplay->getHeight();
	const auto corner = [ & ]( Real x, const Band &band )
	{
		const Display::ImageCorner made = { x, band.down * tall, 0.0f, 0.0f, GameMakeColor( 255, 124, 34, REAL_TO_INT( 255 * STRONGEST * band.strength * s_share ) ) };
		return made;
	};
	std::vector<Display::ImageCorner> corners;
	for( size_t band = 1; band < ARRAY_SIZE( BANDS ); ++band )
	{
		const Band &over = BANDS[ band - 1 ], &under = BANDS[ band ];
		for( const Display::ImageCorner &each : { corner( 0.0f, over ), corner( right, over ), corner( right, under ),
			corner( 0.0f, over ), corner( right, under ), corner( 0.0f, under ) } )
			corners.push_back( each );
	}
	TheDisplay->drawImageTriangles( NULL, corners );
}

void SecondDawn_clear( void )
{
	s_isOn = FALSE;
	s_share = 0.0f;
}
