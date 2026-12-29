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
// FILE: MatchBoard.cpp ///////////////////////////////////////////////////////////////////////////
// The board a match loads behind (MatchBoard.h).  Every place is on the 1920 by 1080 board, every second on the board's
// own clock, which a hitch in the load holds back.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/MatchBoard.h"
#include "GameClient/TankSkin.h"

using namespace BoardMotion;
using UIStyle::settling;
using UIStyle::through;

static const Color WHITE = GameMakeColor( 255, 255, 255, 255 ), BLACK = GameMakeColor( 0, 0, 0, 255 );
static const Color NIGHT = GameMakeColor( 4, 6, 20, 255 );				///< what everything fades to
static const Color BLUE_SIDE = GameMakeColor( 63, 125, 255, 255 ), RED_SIDE = GameMakeColor( 255, 74, 53, 255 );
static const Color SUN = GameMakeColor( 255, 176, 102, 255 ), BLADE = GameMakeColor( 255, 235, 200, 255 );
static const Color PALE = GameMakeColor( 214, 220, 240, 240 );		///< a second line under a name
static const Color BAR_GROUND = GameMakeColor( 255, 255, 255, 40 ), BAR_FILL = GameMakeColor( 223, 230, 255, 255 );
static const Color DANGER = GameMakeColor( 255, 81, 64, 255 );
static const Real MIDDLE = 960.0f, FLOOR = 1080.0f;
static const Real BEYOND = 4000.0f;						///< past every screen's edge
static const Real DOORS_BACK = MATCH_BOARD_SHUT - MATCH_BOARD_CLOSE;		///< how long the doors take to shut
static const Real LETTER_FALLS = 0.16f;

static const Image *imageOf( const AsciiString &name ) { return TheMappedImageCollection->findImageByName( name ); }

static void play( const char *name )
{
	AudioEventRTS sound( name );
	TheAudio->addAudioEvent( &sound );
	TheAudio->update();			// nothing else updates it while a match loads
}

/// 0 to 1, always the same for the same seed
static Real scattered( Int seed )
{
	const Real wave = sinf( seed * 12.9898f ) * 43758.547f;
	return wave - floorf( wave );
}

const Image *MatchBoard_wordPicture( const char *name, Bool isFlash )
{
	static const char *const ENDINGS[ TEXT_LANGUAGE_COUNT ] = { "_en", "_tr", "_de", "_uk", "_ru", "_fr", "_ar", "_fa" };
	const char *flash = isFlash ? "Flash" : "";
	AsciiString picture;
	picture.format( "%s%s%s", name, ENDINGS[ TheGlobalData->m_textLanguage ], flash );
	if (const Image *image = imageOf( picture ))
		return image;
	picture.format( "%s%s", name, flash );
	return imageOf( picture );
}

//-------------------------------------------------------------------------------------------------
// The generals' pictures.
//-------------------------------------------------------------------------------------------------
struct GeneralHead
{
	const char *army;
	Real middle, top, chin;		///< in the picture's own pixels
	Int column, row;					///< of the small heads' sheet, negative without one there
};
static const GeneralHead HEADS[] =
{
	{ "Neutral", 551.0f, 24.0f, 600.0f, -1, -1 },
	{ "America", 524.8f, 0.0f, 627.2f, 0, 0 },
	{ "AmericaAirForceGeneral", 568.3f, 25.6f, 670.7f, 1, 0 },
	{ "AmericaLaserGeneral", 542.7f, 56.3f, 614.4f, 2, 0 },
	{ "AmericaSuperWeaponGeneral", 486.4f, 25.6f, 542.7f, 3, 0 },
	{ "BossGeneral", 499.2f, 46.1f, 704.0f, 0, 1 },
	{ "China", 532.5f, 0.0f, 593.9f, 1, 1 },
	{ "ChinaInfantryGeneral", 481.3f, 71.7f, 640.0f, 2, 1 },
	{ "ChinaNukeGeneral", 499.2f, 46.1f, 640.0f, 3, 1 },
	{ "ChinaTankGeneral", 481.3f, 122.9f, 678.4f, 0, 2 },
	{ "GLA", 473.6f, 0.0f, 568.3f, 1, 2 },
	{ "GLADemolitionGeneral", 312.3f, 64.0f, 614.4f, 2, 2 },
	{ "GLAStealthGeneral", 404.5f, 30.7f, 568.3f, 3, 2 },
	{ "GLAToxinGeneral", 486.4f, 89.6f, 652.8f, 0, 3 },
	{ "Turkiye", 550.4f, 0.0f, 640.0f, 1, 3 },
};
static const Real GENERAL_SIDE = 1024.0f;
enum { SHEET_ACROSS = 4 };
static const Real CELL_SIDE = 512.0f, CELL_MIDDLE = 256.0f, CELL_TOP = 24.0f, CELL_HEAD = 230.0f;

static const GeneralHead &headOf( const AsciiString &general )
{
	for (size_t i = 1; i < sizeof( HEADS ) / sizeof( HEADS[ 0 ] ); ++i)
		if (general.compare( HEADS[ i ].army ) == 0)
			return HEADS[ i ];
	return HEADS[ 0 ];
}

static const Image *generalPicture( const GeneralHead &head, const char *light )
{
	AsciiString name;
	name.format( "MatchGeneral%s%s", head.army, light );
	return imageOf( name );
}

/// where the whole picture goes when its head stands there, from the hat's top to the chin
static BoardBox generalBox( const GeneralHead &head, Real middle, Real hatTop, Real tall )
{
	const Real size = tall / ( head.chin - head.top );
	const Real left = middle - head.middle * size, top = hatTop - head.top * size;
	return boardBox( left, top, left + GENERAL_SIDE * size, top + GENERAL_SIDE * size );
}

//-------------------------------------------------------------------------------------------------
// The board's clock and what it is told.
//-------------------------------------------------------------------------------------------------
MatchBoard::MatchBoard( const MatchBoardMatch &match ) : m_match( match ), m_hasCards( FALSE ), m_clock( 0.0f ), m_stageAt( -1.0f ),
	m_readyAt( -1.0f ), m_gapAtReady( 0.0f ), m_share( 0.0f )
{
	std::vector< MatchBoardSeat > seats;
	for (size_t i = 0; i < m_match.players.size(); ++i)
	{
		const MatchBoardSeat seat = { m_match.players[ i ].team, m_match.players[ i ].isLocal };
		seats.push_back( seat );
		m_doneAt.push_back( m_match.players[ i ].percent >= 100 ? 0.0f : -1.0f );
	}
	MatchBoard_layout( seats, m_match.isFreeForAll, m_spots, m_match.kind );
	for (size_t i = 0; i < m_spots.size(); ++i)
	{
		const MatchBoardSpot &spot = m_spots[ i ];
		m_hasCards = m_hasCards || !spot.bust;
		if (spot.group >= (Int)m_teams.size())
			m_teams.resize( spot.group + 1 );
		if (m_match.kind != MATCH_BOARD_FLAG)
			m_teams[ spot.group ].push_back( spot.seat );
		else
			for (size_t p = 0; p < m_match.players.size(); ++p)
				if (m_match.players[ p ].team == m_match.players[ spot.seat ].team)
					m_teams[ spot.group ].push_back( (Int)p );
	}
}

void MatchBoard::setPercent( Int player, Int percent )
{
	m_match.players[ player ].percent = percent;
	if (percent < 100 || m_doneAt[ player ] >= 0.0f)
		return;
	m_doneAt[ player ] = m_clock;
	if (m_clock >= MATCH_BOARD_PLATES)
		play( "MatchBoardReady" );
}

void MatchBoard::setFoot( const UnicodeString &tip, const UnicodeString &label, Real share )
{
	m_tip = tip;
	m_label = label;
	m_share = share;
}

void MatchBoard::everyoneIsReady( void )
{
	if (m_readyAt >= 0.0f)
		return;
	m_gapAtReady = gap();
	m_readyAt = m_clock;
	play( "MatchBoardEveryoneReady" );
}

Real MatchBoard::gap( void ) const
{
	if (m_stageAt < 0.0f)
		return 0.0f;
	if (m_readyAt >= 0.0f)
		return min( m_gapAtReady, MatchBoard_closingGap( ( m_clock - m_readyAt ) / DOORS_BACK ) );
	return MatchBoard_openingGap( ( m_clock - m_stageAt ) / MATCH_BOARD_DOORS );
}

Bool MatchBoard::isDone( void ) const
{
	return m_readyAt >= 0.0f && m_clock - m_readyAt >= MATCH_BOARD_HOLD + ( m_stageAt < 0.0f ? 0.0f : DOORS_BACK );
}

void MatchBoard::cues( Real before )
{
	static const struct { Real at; const char *sound; } CUES[] =
	{
		{ 0.02f, "MatchBoardOpens" }, { 0.24f, "MatchBoardTile" }, { 0.38f, "MatchBoardTile" }, { 0.52f, "MatchBoardTile" },
		{ 0.66f, "MatchBoardTile" }, { 0.80f, "MatchBoardTile" }, { 0.94f, "MatchBoardTile" }, { MATCH_BOARD_PINS, "MatchBoardSpots" },
		{ MATCH_BOARD_SHUT, "MatchBoardDoors" }, { 2.95f, "MatchBoardCards" }, { MATCH_BOARD_V, "MatchBoardLetter" },
		{ MATCH_BOARD_S, "MatchBoardLastLetter" }
	};
	for (size_t i = 0; i < sizeof( CUES ) / sizeof( CUES[ 0 ] ); ++i)
		if (before < CUES[ i ].at && m_clock >= CUES[ i ].at)
			play( CUES[ i ].sound );
}

void MatchBoard::advance( Real seconds )
{
	const Real before = m_clock;
	m_clock = MatchBoard_advance( m_clock, seconds );
	cues( before );
	if (m_match.hasStage && m_stageAt < 0.0f && m_readyAt < 0.0f && m_clock >= MATCH_BOARD_STAGE)
		m_stageAt = m_clock;
}

//-------------------------------------------------------------------------------------------------
// Pieces.
//-------------------------------------------------------------------------------------------------
Color MatchBoard::sideColor( const MatchBoardSpot &spot ) const
{
	const MatchBoardPlayer &player = m_match.players[ spot.seat ];
	if (isMany())
		return m_match.teamColors[ player.team ];
	return spot.side < 0 ? player.color : spot.side ? RED_SIDE : BLUE_SIDE;
}

BoardShape MatchBoard::half( Int side ) const
{
	BoardShape shape = BoardShape_card( side ? MIDDLE : -BEYOND, m_paint.screen().top, MIDDLE + BEYOND, m_paint.screen().height(), WHITE, WHITE );
	return shape;
}

Real MatchBoard::turnOf( Int spot ) const { return MatchBoard_turn( m_spots, spot, m_clock, m_readyAt, m_match.kind ); }

/// sparks thrown from a point since that long ago, falling and going out
void MatchBoard::drawSparks( Real x, Real y, Real since, Int count, Real reach )
{
	static const Real LIFE = 0.9f, FALL = 700.0f, LONG = 0.02f, THICK = 4.0f, TAU = 6.2831853f;
	if (since <= 0.0f || since >= LIFE)
		return;
	for (Int i = 0; i < count; ++i)
	{
		const Int seed = i * 3 + count;
		const Real away = TAU * scattered( seed ), speed = reach * ( 0.25f + 0.75f * scattered( seed + 1 ) );
		const Real life = LIFE * ( 0.4f + 0.6f * scattered( seed + 2 ) );
		if (since >= life)
			continue;
		const Real across = cosf( away ) * speed, down = sinf( away ) * speed * 0.6f;
		const Real atX = x + across * since, atY = y + down * since + FALL * since * since / 2;
		const Color color = mixed( BLACK, mixed( WHITE, SUN, scattered( seed + 1 ) ), 1.0f - since / life );
		m_paint.line( atX, atY, atX - across * LONG, atY - ( down + FALL * since ) * LONG, THICK, color, Display::DRAW_IMAGE_ADDITIVE );
	}
}

/// a picture of light along the board's slant
static void lightAlong( const BoardPaint &paint, const char *name, Real u, Real wide, Real share )
{
	const Color color = mixed( BLACK, BLADE, min( share, 1.0f ) );
	const Image *light = imageOf( name );
	if (light && share > 0.0f)
		paint.shape( light, BoardShape_card( u - wide / 2, paint.screen().top, wide, paint.screen().height(), color, color ),
			Display::DRAW_IMAGE_ADDITIVE );
}

/// how hard VS still shines from its landing
static Real landingLight( Real clock )
{
	static const Real CALMS = 3.2f, BEFORE = 0.04f;
	return clock < MATCH_BOARD_V - BEFORE ? 0.0f
		: through( clock, MATCH_BOARD_V - BEFORE, MATCH_BOARD_S - MATCH_BOARD_V + BEFORE ) * expf( -CALMS * max( 0.0f, clock - MATCH_BOARD_S ) );
}

//-------------------------------------------------------------------------------------------------
// The ground the players stand on.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawSky( void )
{
	static const Real SKY_WIDE = 2040.0f, SKY_TALL = 1160.0f, DRIFT = 2.2f, DRIFT_MOST = 24.0f, EDGE = 620.0f, EDGE_DARK = 0.62f;
	static const struct { const char *name; Real top, wide, tall, speed, strength, from; } CLOUDS[] =
	{
		{ "MatchCloud2", 470.0f, 1700.0f, 330.0f, 26.0f, 0.40f, 300.0f },
		{ "MatchCloud1", 60.0f, 1900.0f, 420.0f, 14.0f, 0.20f, 900.0f },
		{ "MatchCloud2", 250.0f, 1500.0f, 300.0f, 21.0f, 0.22f, 100.0f }
	};
	const BoardBox &screen = m_paint.screen();
	const Real size = max( 1.0f, max( ( screen.width() + 2 * DRIFT_MOST ) / SKY_WIDE, screen.height() / SKY_TALL ) );
	const Bool isMode = m_match.mode.isNotEmpty(), isTwo = m_teams.size() == 2;
	for (Int side = 0; side < 2; ++side)
	{
		const BoardShape within = half( side );
		const Real toward = side ? 1.0f : -1.0f;
		AsciiString sky;
		sky.format( "%s%s%s", isMode ? "MatchMode" : "MatchSky", m_match.mode.str(), !isTwo ? "Neutral" : side ? "Red" : "Blue" );
		const Real drift = toward * min( DRIFT_MOST, max( 0.0f, m_clock - MATCH_BOARD_SHUT ) * DRIFT );
		m_paint.picture( imageOf( sky ), boardAround( MIDDLE + drift, FLOOR / 2, SKY_WIDE * size, SKY_TALL * size ), WHITE,
			Display::DRAW_IMAGE_ALPHA, &within );
		for (size_t c = 0; c < sizeof( CLOUDS ) / sizeof( CLOUDS[ 0 ] ); ++c)
		{
			const Real lap = screen.width() + CLOUDS[ c ].wide;
			for (Int copy = 0; copy < 2; ++copy)
			{
				Real x = fmodf( toward * m_clock * CLOUDS[ c ].speed + CLOUDS[ c ].from + copy * lap / 2, lap );
				x += ( x < 0.0f ? lap : 0.0f ) + screen.left - CLOUDS[ c ].wide;
				m_paint.picture( imageOf( CLOUDS[ c ].name ), boardBox( x, CLOUDS[ c ].top, x + CLOUDS[ c ].wide, CLOUDS[ c ].top + CLOUDS[ c ].tall ),
					faded( WHITE, CLOUDS[ c ].strength * ( isMode ? 0.5f : 1.0f ) ), Display::DRAW_IMAGE_ALPHA, &within );
			}
		}
	}
	const Color dark = faded( NIGHT, EDGE_DARK ), clear = faded( NIGHT, 0.0f );
	m_paint.fadeAcross( boardBox( screen.left, screen.top, screen.left + EDGE, screen.bottom ), dark, clear );
	m_paint.fadeAcross( boardBox( screen.right - EDGE, screen.top, screen.right, screen.bottom ), clear, dark );

	if (!isMany())
		return;
	static const Real TOP_TINT = 0.42f, MIDDLE_TINT = 0.20f, FOOT_TINT = 0.05f;
	const Int teams = (Int)m_teams.size();
	for (Int t = 0; t < teams; ++t)
	{
		const Color color = m_match.teamColors[ m_match.players[ m_teams[ t ][ 0 ] ].team ];
		const Real from = t == 0 ? -BEYOND : MatchBoard_seam( teams, t - 1 ), to = t == teams - 1 ? BEYOND : MatchBoard_seam( teams, t );
		const Real half = screen.height() / 2;
		m_paint.shape( NULL, BoardShape_card( from, screen.top, to - from, half, faded( color, TOP_TINT ), faded( color, MIDDLE_TINT ) ) );
		m_paint.shape( NULL, BoardShape_card( from, screen.top + half, to - from, half, faded( color, MIDDLE_TINT ), faded( color, FOOT_TINT ) ) );
	}
}

/// the dark under the heads and behind the names
void MatchBoard::drawShade( Real strength, Real from )
{
	static const Real HEAD_ENDS = 190.0f, FOOT_STARTS = 610.0f, FOOT_DARK = 817.0f;
	const BoardBox &screen = m_paint.screen();
	if (from <= 0.0f)
		m_paint.fadeDown( boardBox( screen.left, screen.top, screen.right, HEAD_ENDS ), faded( NIGHT, 0.86f * strength ), faded( NIGHT, 0.0f ) );
	m_paint.fadeDown( boardBox( screen.left, FOOT_STARTS, screen.right, FOOT_DARK ), faded( NIGHT, 0.0f ), faded( NIGHT, 0.82f * strength ) );
	m_paint.fadeDown( boardBox( screen.left, FOOT_DARK, screen.right, screen.bottom ), faded( NIGHT, 0.82f * strength ), faded( NIGHT, 0.97f * strength ) );
}

//-------------------------------------------------------------------------------------------------
// One or two a team: whole generals, dark against the light until VS lands.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawBust( Int index )
{
	static const Real COMES = 0.62f, FROM = 520.0f, FEET = 900.0f, RIM = 0.55f, LIT_IN = 0.44f, UNTINTED = 0.65f;
	static const Color SILHOUETTE = GameMakeColor( 8, 10, 24, 255 );
	static const Color OUTER[] = { GameMakeColor( 155, 162, 200, 255 ), GameMakeColor( 215, 155, 155, 255 ) };
	static const Color BEHIND = GameMakeColor( 204, 204, 212, 255 );
	const MatchBoardSpot &spot = m_spots[ index ];
	const Real late = spot.nearness == 1 ? 0.08f : 0.0f;
	const Real come = landing( through( m_clock, MATCH_BOARD_GENERALS + late, COMES - late ) );
	if (come <= 0.0f)
		return;
	const Real lit = smooth( through( m_clock, MATCH_BOARD_V - 0.02f, LIT_IN ) ), turn = turnOf( index );
	const Real since = max( 0.0f, m_clock - MATCH_BOARD_SHUT ), toward = spot.side ? 1.0f : -1.0f;
	const Real aside = toward * ( ( 1.0f - come ) * FROM - min( 10.0f, since * 0.9f ) * ( spot.nearness == 2 ? 0.5f : 1.0f ) );
	const Real grown = 1.0f + min( 0.02f, since * 0.0016f ) + 0.022f * turn, sway = 2.0f * sinf( m_clock * 0.7f + spot.centre );

	const GeneralHead &head = headOf( m_match.players[ spot.seat ].general );
	const BoardBox still = generalBox( head, spot.centre, spot.chin - spot.head, spot.head );
	const BoardBox at = boardBox( spot.centre + ( still.left - spot.centre ) * grown + aside, FEET + ( still.top - FEET ) * grown + sway,
		spot.centre + ( still.right - spot.centre ) * grown + aside, FEET + ( still.bottom - FEET ) * grown + sway );
	const BoardShape within = half( spot.side );
	const Image *image = generalPicture( head, "" );
	const Real shown = min( 1.0f, come * 1.6f );
	if (lit < 1.0f)
		m_paint.picture( image, at, faded( SILHOUETTE, shown ), Display::DRAW_IMAGE_ALPHA, &within );
	if (lit > 0.0f)
	{
		const Color plain = faded( spot.nearness == 2 ? BEHIND : WHITE, lit ), outer = faded( OUTER[ spot.side ], lit );
		const Real u = spot.side ? 1.0f - UNTINTED : UNTINTED, x = between( at.left, at.right, u );
		BoardShape tinted = BoardShape_box( spot.side ? boardBox( x, at.top, at.right, at.bottom ) : boardBox( at.left, at.top, x, at.bottom ),
			plain );
		BoardShape rest = BoardShape_box( spot.side ? boardBox( at.left, at.top, x, at.bottom ) : boardBox( x, at.top, at.right, at.bottom ), plain );
		// corners in turn: left and right at the top, right and left at the foot
		const Int outerCorners[ 2 ][ 2 ] = { { 0, 3 }, { 1, 2 } }, innerCorners[ 2 ][ 2 ] = { { 1, 2 }, { 0, 3 } };
		for (Int c = 0; c < 2; ++c)
		{
			tinted[ outerCorners[ spot.side ][ c ] ].color = outer;
			tinted[ innerCorners[ spot.side ][ c ] ].u = u;
			rest[ outerCorners[ spot.side ][ c ] ].u = u;
		}
		m_paint.shape( image, BoardShape_cut( tinted, within ) );
		m_paint.shape( image, BoardShape_cut( rest, within ) );
	}
	const Bool isFaceless = m_match.players[ spot.seat ].general.isEmpty();
	const Image *rim = generalPicture( head, isFaceless ? "Light" : spot.side ? "LightLeft" : "LightRight" );
	m_paint.light( rim, at, WHITE, shown * ( RIM + 0.09f * sinf( m_clock * 1.3f + spot.centre ) + 0.8f * landingLight( m_clock ) + 0.6f * turn ), &within );
}

/// a general's name, army and load under his picture
void MatchBoard::drawPlate( Int index )
{
	static const Real COMES = 0.45f, BAR = 8.0f, FLASH_SPEED = 3.5f;
	const MatchBoardSpot &spot = m_spots[ index ];
	const MatchBoardPlayer &player = m_match.players[ spot.seat ];
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES + ( spot.nearness == 2 ? 0.1f : 0.0f ), COMES ) );
	if (shown <= 0.0f)
		return;
	const Bool isAlone = spot.nearness == 0, isReady = m_doneAt[ spot.seat ] >= 0.0f;
	const Real aside = isAlone ? 0.0f : ( spot.side ? -20.0f : 20.0f ) * ( spot.nearness == 1 ? 0.6f : -0.2f );
	const Real x = spot.centre + aside, y = ( isAlone ? 822.0f : 818.0f ) + ( 1.0f - shown ) * 26.0f, room = spot.plate + 20.0f;
	const Real flash = isReady ? fading( m_clock, m_doneAt[ spot.seat ], FLASH_SPEED ) : 0.0f, turn = turnOf( index );
	const Image *spotlight = imageOf( "LightSpot" );
	m_paint.light( spotlight, boardAround( x, y - 14.0f, spot.plate * 1.6f, 180.0f ), UIStyle::ACTIVE, flash * 0.5f );
	m_paint.light( spotlight, boardAround( x, y - 8.0f, spot.plate * 1.5f, 192.0f ), player.color, turn * 0.55f );

	const Int nameSize = m_paint.fitting( player.name, isAlone ? 78 : 50, isAlone ? 52 : 34, room );
	m_paint.words( x, y, player.name, nameSize, faded( player.isLocal ? UIStyle::GOLD : WHITE, shown ), HOME_CENTRE, TRUE, room, TRUE );
	const Int armySize = isAlone ? 32 : 26;
	m_paint.words( x, y + ( isAlone ? 44.0f : 38.0f ), player.army, armySize, faded( PALE, shown ), HOME_CENTRE, FALSE, room );

	const Real left = x - spot.plate / 2, top = y + ( isAlone ? 66.0f : 57.0f ), stateAt = top + 36.0f;
	enum { STATE = 24 };
	if (player.isComputer)
	{
		m_paint.words( x, stateAt, player.level, STATE, faded( PALE, shown ), HOME_CENTRE, TRUE, room );
		return;
	}
	m_paint.fill( boardBox( left, top, left + spot.plate, top + BAR ), faded( UIStyle::FRAME, shown * 0.6f ) );
	m_paint.fill( boardBox( left, top, left + spot.plate * player.percent / 100, top + BAR ), faded( isReady ? UIStyle::ACTIVE : player.color, shown ) );
	if (!isReady)
	{
		m_paint.words( x, stateAt, UIStyle::percentText( player.percent ), STATE, faded( UIStyle::MUTED, shown ), HOME_CENTRE );
		return;
	}
	static const Real TICK = 24.0f, TICK_APART = 10.0f;
	const UnicodeString ready = UIStyle::capitals( TheGameText->fetch( "GUI:LoadReady" ) );
	const Real wide = m_paint.words( x + ( TICK + TICK_APART ) / 2, stateAt, ready, STATE, faded( UIStyle::ACTIVE, shown ), HOME_CENTRE );
	const Real tickLeft = x - ( wide + TICK + TICK_APART ) / 2;
	m_paint.picture( imageOf( "MatchTick" ), boardBox( tickLeft, stateAt - TICK + 3.0f, tickLeft + TICK, stateAt + 3.0f ), faded( UIStyle::ACTIVE, shown ) );
}

/// a team that plays one country: its people under the one general, each with his own load
void MatchBoard::drawFlagPeople( Int index )
{
	static const Real WIDE = 560.0f, APART = 24.0f, LINE = 46.0f, TALL = 40.0f, FIRST = 818.0f, STRIPE = 5.0f, BAR = 4.0f;
	enum { ARMY = 52, ARMY_LEAST = 30, NAME = 27, FIGURE = 22, ONE_COLUMN = 3 };
	const MatchBoardSpot &spot = m_spots[ index ];
	const std::vector< Int > &people = m_teams[ spot.group ];
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES, 0.45f ) );
	if (shown <= 0.0f)
		return;
	Bool isMine = FALSE;
	for (size_t i = 0; i < people.size(); ++i)
		isMine = isMine || m_match.players[ people[ i ] ].isLocal;
	const UnicodeString &army = m_match.players[ spot.seat ].army;
	m_paint.words( spot.centre, 764.0f + ( 1.0f - shown ) * 26.0f, army, m_paint.fitting( army, ARMY, ARMY_LEAST, WIDE ),
		faded( isMine ? UIStyle::GOLD : WHITE, shown ), HOME_CENTRE, TRUE, WIDE );
	const Int columns = (Int)people.size() > ONE_COLUMN ? 2 : 1;
	const Real wide = ( WIDE - APART * ( columns - 1 ) ) / columns;
	for (size_t i = 0; i < people.size(); ++i)
	{
		const MatchBoardPlayer &player = m_match.players[ people[ i ] ];
		const Real come = settling( through( m_clock, MATCH_BOARD_PLATES + 0.1f + i * 0.06f, 0.35f ) );
		const Real left = spot.centre - WIDE / 2 + ( i % columns ) * ( wide + APART ), top = FIRST - 30.0f + ( i / columns ) * LINE + ( 1.0f - come ) * 18.0f;
		const Bool isReady = m_doneAt[ people[ i ] ] >= 0.0f;
		const Color fill = isReady ? UIStyle::ACTIVE : player.isLocal ? UIStyle::GOLD : BAR_FILL;
		m_paint.fill( boardBox( left, top, left + wide, top + TALL ), faded( NIGHT, 0.72f * come ) );
		m_paint.fill( boardBox( left, top, left + STRIPE, top + TALL ), faded( player.color, come ) );
		m_paint.fill( boardBox( left + STRIPE, top + TALL - BAR, left + wide, top + TALL ), faded( BAR_GROUND, come ) );
		m_paint.fill( boardBox( left + STRIPE, top + TALL - BAR, left + STRIPE + ( wide - STRIPE ) * player.percent / 100, top + TALL ), faded( fill, come ) );
		m_paint.words( left + 18.0f, top + 30.0f, player.name, NAME, faded( player.isLocal ? UIStyle::GOLD : WHITE, come ), HOME_LEFT, TRUE, wide - 100.0f, TRUE );
		if (isReady)
			m_paint.picture( imageOf( "MatchTick" ), boardBox( left + wide - 34.0f, top + 8.0f, left + wide - 12.0f, top + 30.0f ), faded( UIStyle::ACTIVE, come ) );
		else
			m_paint.words( left + wide - 12.0f, top + 30.0f, UIStyle::percentText( player.percent ), FIGURE, faded( UIStyle::MUTED, come ), HOME_RIGHT );
	}
}

//-------------------------------------------------------------------------------------------------
// Three and more a team: leaning cards, dark until VS lands, coloured from the foot up as the machine loads.
//-------------------------------------------------------------------------------------------------
struct MatchBoard::Card
{
	MatchBoardCard plan;
	const MatchBoardPlayer *player;
	Int side;
	Real wide, tall;				///< at rest
	Real left, top, size;		///< the foot's left edge and the card's top now, and how many times larger
	Real loadedFrom;				///< down the board: from here to the foot it is lit
	Real shown;
	Real x( Real across ) const { return left + across * size; }
	Real y( Real down ) const { return top + down * size; }
	BoardBox box( const BoardBox &at ) const { return boardBox( x( at.left ), y( at.top ), x( at.right ), y( at.bottom ) ); }
	BoardShape face( Color high, Color low, Real from = 0.0f, Real to = 1.0f ) const
	{
		const Real start = y( tall * from ), foot = y( tall ), high540 = left + ( foot - 540.0f ) * MATCH_BOARD_SLANT;
		return BoardShape_card( high540, start, wide * size, y( tall * to ) - start, high, low );
	}
};

/// a layer of the card, its picture dim over the part that is not loaded yet
void MatchBoard::cardLayer( const Card &card, const Image *image, const BoardShape &shape, Display::DrawImageMode mode )
{
	static const Color DIM = GameMakeColor( 128, 138, 168, 255 );
	const BoardShape inside = BoardShape_cut( shape, card.face( WHITE, WHITE ) );
	m_paint.shape( image, BoardShape_cutAlong( inside, 0.0f, 1.0f, -card.loadedFrom ), mode );
	BoardShape waiting = BoardShape_cutAlong( inside, 0.0f, -1.0f, card.loadedFrom );
	if (image && mode == Display::DRAW_IMAGE_ALPHA)
	{
		for (size_t i = 0; i < waiting.size(); ++i)
			waiting[ i ].color = faded( DIM, card.shown );
	}
	m_paint.shape( image, waiting, mode );
}

/// who stands in the card: a general, a mod's photograph or emblem, or the commander without a face
void MatchBoard::cardPicture( const Card &card )
{
	const MatchBoardPlayer &player = *card.player;
	const Real across = card.wide + card.plan.lean;
	const Color color = faded( WHITE, card.shown );
	if (player.general.isEmpty() && player.picture.image)
	{
		const Real imageWide = (Real)player.picture.image->getImageWidth(), imageTall = (Real)player.picture.image->getImageHeight();
		if (player.picture.isEmblem)
		{
			const Real most = min( card.wide * 0.82f, card.tall * 0.60f ), size = most / max( imageWide, imageTall );
			const BoardBox at = boardAround( across / 2 + card.plan.lean * 0.12f, card.tall * 0.37f, imageWide * size, imageTall * size );
			cardLayer( card, player.picture.image, BoardShape_box( card.box( at ), color ) );
			return;
		}
		static const Real TALL = 0.86f, MELTS = 0.55f;
		const Real tall = card.tall * TALL, size = max( across / imageWide, tall / imageTall );
		const Real shareAcross = across / ( imageWide * size ), shareDown = tall / ( imageTall * size );
		BoardShape photograph = BoardShape_box( card.box( boardBox( 0.0f, 0.0f, across, tall ) ), color );
		for (size_t i = 0; i < photograph.size(); ++i)
		{
			photograph[ i ].u = 0.5f + ( photograph[ i ].u - 0.5f ) * shareAcross;
			photograph[ i ].v *= shareDown;
		}
		cardLayer( card, player.picture.image, photograph );
		static const Color CARD_DARK = GameMakeColor( 5, 7, 22, 255 );
		cardLayer( card, NULL, card.face( faded( CARD_DARK, 0.0f ), faded( CARD_DARK, card.shown ), TALL * MELTS, TALL ) );
		cardLayer( card, NULL, card.face( faded( CARD_DARK, card.shown ), faded( CARD_DARK, card.shown ), TALL, 1.0f ) );
		return;
	}
	const GeneralHead &head = headOf( player.general );
	if (!card.plan.large && head.column >= 0)
	{
		const Real size = card.plan.head / CELL_HEAD, left = card.plan.headCentre - CELL_MIDDLE * size, top = card.plan.headTop - CELL_TOP * size;
		BoardShape cell = BoardShape_box( card.box( boardBox( left, top, left + CELL_SIDE * size, top + CELL_SIDE * size ) ), color );
		for (size_t i = 0; i < cell.size(); ++i)
		{
			cell[ i ].u = ( head.column + cell[ i ].u ) / SHEET_ACROSS;
			cell[ i ].v = ( head.row + cell[ i ].v ) / SHEET_ACROSS;
		}
		cardLayer( card, imageOf( "MatchHeads" ), cell );
		return;
	}
	const BoardShape whole = BoardShape_box( card.box( generalBox( head, card.plan.headCentre, card.plan.headTop, card.plan.head ) ), color );
	cardLayer( card, generalPicture( head, "" ), whole );
	if (player.general.isEmpty())
		cardLayer( card, generalPicture( head, "Light" ), whole, Display::DRAW_IMAGE_ADDITIVE );
}

void MatchBoard::drawCard( Int index, Real turn )
{
	static const Real COMES = 0.5f, FROM = 700.0f, LIT_IN = 0.22f, FLASH_SPEED = 4.0f, SAFE_LEFT = 26.0f, SAFE_RIGHT = 1894.0f, SAFE_FOOT = 960.0f;
	static const Real SAFE_TOP = 118.0f, SAFE_TOP_UNDER_NAME = 436.0f;
	static const Color GROUND = GameMakeColor( 7, 10, 28, 255 ), DARK = GameMakeColor( 5, 7, 22, 255 ), UNLOADED = GameMakeColor( 9, 12, 32, 158 );
	const MatchBoardSpot &spot = m_spots[ index ];
	const MatchBoardPlayer &player = m_match.players[ spot.seat ];
	const Real middle = spot.u + spot.w / 2, outward = fabsf( middle - MIDDLE ) / 900.0f;
	const Real waits = MATCH_BOARD_GENERALS - 0.05f + outward * 0.16f + ( spot.y - MATCH_BOARD_TOP ) / MATCH_BOARD_HEIGHT * 0.20f;
	const Real come = landing( through( m_clock, waits, COMES ) );
	if (come <= 0.0f)
		return;

	Card card;
	card.plan = MatchBoard_card( spot.w, spot.h );
	card.player = &player;
	card.side = spot.side;
	card.wide = spot.w;
	card.tall = spot.h;
	card.shown = min( 1.0f, come * 1.5f );
	const Real toward = spot.side < 0 ? ( middle < MIDDLE ? -1.0f : 1.0f ) : spot.side ? 1.0f : -1.0f;
	Real mostGrown = 1.0f;
	for (size_t i = 0; i < m_spots.size(); ++i)
		mostGrown = max( mostGrown, MatchBoard_turnGrowth( m_spots[ i ], m_match.kind ) );
	card.size = 1.0f + ( mostGrown - 1.0f ) * turn;
	const Real halfWide = ( spot.w + card.plan.lean ) * card.size / 2, halfTall = spot.h * card.size / 2;
	const Real restX = MatchBoard_lean( spot.u, spot.y + spot.h ) + toward * ( 1.0f - come ) * FROM + ( spot.w + card.plan.lean ) / 2, restY = spot.y + spot.h / 2;
	const Real highest = m_match.kind == MATCH_BOARD_COOP ? SAFE_TOP_UNDER_NAME : SAFE_TOP;
	const Real turnX = min( max( restX, SAFE_LEFT + halfWide ), SAFE_RIGHT - halfWide ), turnY = min( max( restY, highest + halfTall ), SAFE_FOOT - halfTall );
	card.left = between( restX, turnX, turn ) - halfWide;
	card.top = between( restY, turnY, turn ) - halfTall;
	card.loadedFrom = card.y( spot.h * ( 100 - player.percent ) / 100 );

	const Color edge = player.isLocal ? UIStyle::GOLD : player.color;
	const Real shown = card.shown, litAt = MATCH_BOARD_V + outward * 0.30f, lit = smooth( through( m_clock, litAt, LIT_IN ) );
	if (turn > 0.0f)
		m_paint.frame( card.face( BLACK, BLACK ), 26.0f, faded( NIGHT, 0.6f * turn ) );
	m_paint.shape( NULL, card.face( faded( GROUND, shown ), faded( GROUND, shown ) ) );
	if (lit <= 0.0f)
		return;

	const Color tint = sideColor( spot );
	static const Real TINT_TURNS = 0.55f;
	cardLayer( card, NULL, card.face( faded( tint, 0.20f * shown ), faded( tint, 0.42f * shown ), 0.0f, TINT_TURNS ) );
	cardLayer( card, NULL, card.face( faded( tint, 0.42f * shown ), faded( tint, 0.10f * shown ), TINT_TURNS, 1.0f ) );
	const Real across = spot.w + card.plan.lean;
	const BoardBox glow = card.box( boardAround( across / 2, card.plan.headTop + card.plan.head * 0.55f, spot.w * 1.5f, card.plan.head * 1.9f ) );
	const Color glowColor = mixed( BLACK, player.color, 0.75f * shown );
	cardLayer( card, imageOf( "LightSpot" ), BoardShape_box( glow, glowColor ), Display::DRAW_IMAGE_ADDITIVE );
	cardPicture( card );
	const Bool isTall = spot.h > 300.0f;
	const Real shadeFrom = isTall ? 0.56f : 0.42f, shadeTurns = shadeFrom + ( 1.0f - shadeFrom ) * ( isTall ? 0.45f : 0.75f );
	cardLayer( card, NULL, card.face( faded( DARK, 0.0f ), faded( DARK, 0.86f * shown ), shadeFrom, shadeTurns ) );
	cardLayer( card, NULL, card.face( faded( DARK, 0.86f * shown ), faded( DARK, 0.96f * shown ), shadeTurns, 1.0f ) );
	m_paint.shape( NULL, BoardShape_cutAlong( card.face( faded( UNLOADED, shown ), faded( UNLOADED, shown ) ), 0.0f, -1.0f, card.loadedFrom ) );

	const Real room = spot.w - 22.0f, percentRoom = isTall ? 0.0f : 20.0f;
	const Int nameSize = REAL_TO_INT( m_paint.fitting( player.name, card.plan.nameSize, card.plan.nameLeast, room - percentRoom ) * card.size + 0.5f );
	m_paint.words( card.x( card.plan.nameLeft ), card.y( card.plan.nameBase ), player.name, nameSize, faded( player.isLocal ? UIStyle::GOLD : WHITE, shown * lit ),
		HOME_LEFT, TRUE, ( room - percentRoom ) * card.size, TRUE );
	if (card.plan.army)
	{
		enum { ARMY_LEAST = 16 };
		const Int armySize = REAL_TO_INT( m_paint.fitting( player.army, card.plan.armySize, ARMY_LEAST, room, FALSE ) * card.size + 0.5f );
		m_paint.words( card.x( card.plan.nameLeft - MATCH_BOARD_SLANT * card.plan.armyDrop ), card.y( card.plan.nameBase + card.plan.armyDrop ), player.army, armySize,
			faded( PALE, shown * lit ), HOME_LEFT, FALSE, room * card.size );
	}

	const Bool isReady = m_doneAt[ spot.seat ] >= 0.0f;
	if (!isReady)
	{
		const Real aside = MATCH_BOARD_SLANT * ( card.y( spot.h ) - card.loadedFrom );
		m_paint.line( card.left + aside, card.loadedFrom, card.left + aside + spot.w * card.size, card.loadedFrom, 3.0f, faded( player.color, 0.9f * shown ) );
	}
	const Real barLeft = 6.0f + MATCH_BOARD_SLANT * ( card.plan.barHeight + 4.0f ), barWide = spot.w - 6.0f - barLeft, barFoot = card.plan.barTop + card.plan.barHeight;
	const Color fill = isReady ? UIStyle::ACTIVE : player.isLocal ? UIStyle::GOLD : BAR_FILL;
	m_paint.fill( card.box( boardBox( barLeft, card.plan.barTop, barLeft + barWide, barFoot ) ), faded( BAR_GROUND, shown ) );
	m_paint.fill( card.box( boardBox( barLeft, card.plan.barTop, barLeft + barWide * player.percent / 100, barFoot ) ), faded( fill, shown ) );
	m_paint.frame( card.face( WHITE, WHITE ), player.isLocal ? 3.0f : 2.0f, faded( edge, shown ) );
	if (turn > 0.0f)
		m_paint.frame( card.face( WHITE, WHITE ), 3.0f, faded( player.isLocal ? UIStyle::GOLD : WHITE, 0.9f * turn ) );

	const Real topRight = card.plan.lean + spot.w;
	if (isReady && !player.isComputer)
	{
		const Real tick = isTall ? 30.0f : 22.0f, right = topRight - 12.0f - MATCH_BOARD_SLANT * 20.0f;
		m_paint.picture( imageOf( "MatchTick" ), card.box( boardBox( right - tick, 12.0f, right, 12.0f + tick ) ),
			faded( UIStyle::ACTIVE, through( m_clock, m_doneAt[ spot.seat ], 0.17f ) * lit ) );
	}
	else if (!isReady && card.plan.percent)
		m_paint.words( card.x( topRight - 12.0f - MATCH_BOARD_SLANT * 24.0f ), card.y( isTall ? 40.0f : 30.0f ), UIStyle::percentText( player.percent ),
			REAL_TO_INT( ( isTall ? 26 : 20 ) * card.size + 0.5f ), faded( WHITE, shown * lit ), HOME_RIGHT );

	const Real flash = isReady ? 0.38f * fading( m_clock, m_doneAt[ spot.seat ], FLASH_SPEED ) : 0.0f;
	const Real wave = 0.5f * max( 0.0f, 1.0f - fabsf( m_clock - litAt - 0.08f ) * 7.0f );
	const Color light = flash > wave ? mixed( BLACK, UIStyle::ACTIVE, flash ) : mixed( BLACK, BLADE, wave );
	if (max( flash, wave ) > 0.01f)
		m_paint.shape( NULL, card.face( light, light ), Display::DRAW_IMAGE_ADDITIVE );
	if (lit < 1.0f)
		m_paint.shape( NULL, card.face( faded( GROUND, shown * ( 1.0f - lit ) ), faded( GROUND, shown * ( 1.0f - lit ) ) ) );
}

//-------------------------------------------------------------------------------------------------
// VS, and a mode's name in its place where everyone stands on one side.
//-------------------------------------------------------------------------------------------------
/// a picture of gold letters that lands at a moment, shining from it; size is what one of its pixels is on the board
static void landLetters( const BoardPaint &paint, const Image *letters, const Image *flash, Real x, Real y, Real size, Real from, Real clock, Real lands )
{
	static const Real FLASH_SPEED = 6.0f, FLASH_BEFORE = 0.4f;
	const Real fall = through( clock, lands - LETTER_FALLS, LETTER_FALLS );
	if (fall <= 0.0f || letters == NULL)
		return;
	const Real now = size * between( from, 1.0f, fall * fall * fall );
	const BoardBox at = boardAround( x, y, letters->getImageWidth() * now, letters->getImageHeight() * now );
	paint.picture( letters, at, faded( WHITE, fall * 1.4f ) );
	paint.light( flash, at, WHITE, fall < 1.0f ? FLASH_BEFORE : fading( clock, lands, FLASH_SPEED ) );
}

static void drawRing( const BoardPaint &paint, Real x, Real y, Real since, Real lasts, Real from, Real reach, Real strength, Color color )
{
	const Real share = through( since, 0.0f, lasts ), wide = 2 * ( from + reach * settling( share ) );
	if (since > 0.0f && share < 1.0f)
		paint.light( imageOf( "LightRing" ), boardAround( x, y, wide, wide ), color, strength * ( 1.0f - share ) * ( 1.0f - share ) );
}

void MatchBoard::drawLetters( Real u, Real y, Real apart, Real size, Real at, Real later )
{
	static const Real FROM = 3.1f;
	const Real x = MatchBoard_lean( u, y );
	landLetters( m_paint, imageOf( "MatchLetterV" ), imageOf( "MatchLetterVFlash" ), x - apart, y, size, FROM, m_clock, at );
	landLetters( m_paint, imageOf( "MatchLetterS" ), imageOf( "MatchLetterSFlash" ), x + apart, y, size, FROM, m_clock, at + later );
}

void MatchBoard::drawVersus( void )
{
	static const Real SMALL = 0.517f;
	if (m_teams.size() == 2)
	{
		const Real y = m_hasCards ? 520.0f : 660.0f, since = m_clock - MATCH_BOARD_S;
		drawLetters( MIDDLE, y, m_hasCards ? 46.0f : 98.0f, m_hasCards ? SMALL : 1.0f, MATCH_BOARD_V, MATCH_BOARD_S - MATCH_BOARD_V );
		drawSparks( MIDDLE, y, since, m_hasCards ? 90 : 150, 1100.0f );
		drawRing( m_paint, MIDDLE, y, since, 0.9f, 80.0f, 1500.0f, 0.7f, SUN );
		return;
	}
	enum { MOST_WITH_LETTERS = 4 };
	static const Real SHARE = 0.54f, APART = 0.09f;
	const Int teams = (Int)m_teams.size();
	for (Int seam = 0; seam + 1 < teams && teams <= MOST_WITH_LETTERS; ++seam)
	{
		const Real at = MATCH_BOARD_V + seam * APART, u = MatchBoard_seam( teams, seam );
		drawLetters( u, 540.0f, 46.0f * SHARE, SMALL * SHARE, at, 0.0f );
		drawRing( m_paint, u, 540.0f, m_clock - at, 0.7f, 40.0f, 340.0f, 0.6f, SUN );
	}
}

/// the title's picture as wide as room at most, a pixel of it on the board
static Real titleSize( const Image *title, Real room ) { return title ? min( 1.0f, room / title->getImageWidth() ) : 1.0f; }

void MatchBoard::drawModeHeading( void )
{
	static const Real ROOM = 1500.0f, FROM = 2.6f, Y = 262.0f;
	enum { FACT = 36, FIRST = 27 };
	AsciiString name;
	name.format( "MatchTitle%s", m_match.mode.str() );
	const Image *title = MatchBoard_wordPicture( name.str(), FALSE );
	landLetters( m_paint, title, MatchBoard_wordPicture( name.str(), TRUE ), MIDDLE, Y, titleSize( title, ROOM ), FROM, m_clock, MATCH_BOARD_S );
	drawRing( m_paint, MIDDLE, Y, m_clock - MATCH_BOARD_S, 0.9f, 80.0f, 1300.0f, 0.6f, SUN );
	drawSparks( MIDDLE, Y, m_clock - MATCH_BOARD_S, 90, 900.0f );
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES - 0.1f, 0.4f ) );
	m_paint.words( MIDDLE, 366.0f, m_match.modeFact, FACT, faded( WHITE, shown ), HOME_CENTRE, TRUE, ROOM );
	if (m_match.figures.empty())
		return;
	UnicodeString first = m_match.figures[ 0 ].label;
	first.concat( u"  " );
	first.concat( m_match.figures[ 0 ].value );
	m_paint.words( MIDDLE, 412.0f, first, FIRST, faded( SUN, shown ), HOME_CENTRE, FALSE, ROOM );
}

//-------------------------------------------------------------------------------------------------
// The heads: the map's plate in the middle, each team's name and how many of it are ready.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawReadyCount( Real x, Real baseline, Int size, const std::vector< Int > &players, HomeAlign align )
{
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES - 0.1f, 0.4f ) );
	Int ready = 0;
	for (size_t i = 0; i < players.size(); ++i)
		ready += m_doneAt[ players[ i ] ] >= 0.0f;
	UnicodeString words = UIStyle::capitals( TheGameText->fetch( "GUI:LoadReady" ) );
	UnicodeString count;
	count.format( u"  %d/%d", ready, (Int)players.size() );
	words.concat( count );
	m_paint.words( x, baseline, words, size, faded( ready == (Int)players.size() ? UIStyle::ACTIVE : PALE, shown ), align );
}

void MatchBoard::drawChip( void )
{
	static const Real WIDE = 480.0f, TALL = 104.0f, SPREAD = 26.0f, ROOM = 440.0f, GOAL_TOP = 108.0f, GOAL_FOOT = 148.0f;
	enum { NAME = 36, NAME_LEAST = 24, MODE = 28, MODE_LEAST = 20, GOAL = 26 };
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES - 0.1f, 0.4f ) );
	const Color ground = faded( NIGHT, 0.90f * shown ), edge = faded( UIStyle::FRAME, shown );
	const Real top = m_paint.screen().top;
	if (shown <= 0.0f)
		return;
	const Bool isTopHeld = m_match.mode.isNotEmpty() && !isMany() && !m_match.modeFact.isEmpty();
	if (isTopHeld)
	{
		const Real half = m_paint.wordsWidth( m_match.modeFact, GOAL ) / 2 + 30.0f;
		m_paint.fill( boardBox( MIDDLE - half, GOAL_TOP, MIDDLE + half, GOAL_FOOT ), ground );
		m_paint.fill( boardBox( MIDDLE - half, GOAL_TOP, MIDDLE - half + 5.0f, GOAL_FOOT ), faded( UIStyle::GOLD, shown ) );
		m_paint.fill( boardBox( MIDDLE + half - 5.0f, GOAL_TOP, MIDDLE + half, GOAL_FOOT ), faded( UIStyle::GOLD, shown ) );
		m_paint.words( MIDDLE, 137.0f, m_match.modeFact, GOAL, faded( WHITE, shown ), HOME_CENTRE );
	}
	BoardShape plate = BoardShape_box( boardBox( MIDDLE - WIDE / 2, top, MIDDLE + WIDE / 2, TALL ), ground );
	plate[ 0 ].x -= SPREAD;
	plate[ 1 ].x += SPREAD;
	m_paint.shape( NULL, plate );
	m_paint.frame( plate, 3.0f, edge );
	m_paint.fill( boardBox( MIDDLE - 60.0f, TALL - 2.0f, MIDDLE + 60.0f, TALL + 2.0f ), faded( UIStyle::EDGE_LIT, shown ) );
	m_paint.words( MIDDLE, 48.0f, m_match.title, m_paint.fitting( m_match.title, NAME, NAME_LEAST, ROOM ), faded( WHITE, shown ), HOME_CENTRE, TRUE, ROOM, TRUE );
	m_paint.words( MIDDLE, 84.0f, m_match.subtitle, m_paint.fitting( m_match.subtitle, MODE, MODE_LEAST, ROOM ), faded( UIStyle::GOLD, shown ), HOME_CENTRE, TRUE, ROOM );
}

void MatchBoard::drawHeads( void )
{
	static const Real EDGE_LEFT = 60.0f, EDGE_RIGHT = 1860.0f, STRIPE = 7.0f, STRIPE_TOP = 44.0f, STRIPE_FOOT = 90.0f, BASELINE = 84.0f;
	enum { TEAM = 50, TEAM_LEAST = 30, READY = 28, SLAB_TEAM = 28, SLAB_TEAM_SMALL = 24, ROOMY_SLABS = 4, COUNTED_SLABS = 6 };
	static const Real TEAM_ROOM = 380.0f;
	const Real shown = settling( through( m_clock, MATCH_BOARD_PLATES - 0.1f, 0.4f ) );
	if (shown <= 0.0f)
		return;
	const Int teams = (Int)m_teams.size();
	if (isMany())
	{
		const Real share = ( MATCH_BOARD_RIGHT - MATCH_BOARD_LEFT - 34.0f * ( teams - 1 ) ) / teams, baseline = 134.0f;
		const Bool isRoomy = teams <= ROOMY_SLABS;
		for (Int t = 0; t < teams; ++t)
		{
			const Int team = m_match.players[ m_teams[ t ][ 0 ] ].team, size = isRoomy ? SLAB_TEAM : SLAB_TEAM_SMALL;
			const Real u = MATCH_BOARD_LEFT + t * ( share + 34.0f ), x = MatchBoard_lean( u, baseline ) + 4.0f;
			m_paint.fill( boardBox( x - 2.0f, baseline - size + 2.0f, x + 4.0f, baseline + 2.0f ), faded( m_match.teamColors[ team ], shown ) );
			m_paint.words( x + 14.0f, baseline, m_match.teamWords[ team ], size, faded( WHITE, shown ), HOME_LEFT, TRUE, share * 0.55f );
			if (teams <= COUNTED_SLABS)
				drawReadyCount( MatchBoard_lean( u + share, baseline ) - 2.0f, baseline, isRoomy ? 22 : 18, m_teams[ t ], HOME_RIGHT );
		}
		return;
	}
	if (teams == 1)
	{
		const UnicodeString &words = m_match.teamWords[ 0 ];
		const Bool isNamed = !m_match.isFreeForAll || m_match.kind == MATCH_BOARD_COOP;
		const Real wide = !isNamed ? 0.0f : m_paint.words( EDGE_LEFT, BASELINE, words, TEAM, faded( WHITE, shown ), HOME_LEFT, TRUE, 620.0f ) + 30.0f;
		drawReadyCount( EDGE_LEFT + wide, 82.0f, READY, m_teams[ 0 ], HOME_LEFT );
		return;
	}
	for (Int side = 0; side < 2; ++side)
	{
		const Real inward = side ? -1.0f : 1.0f, edge = ( side ? EDGE_RIGHT : EDGE_LEFT ) - inward * ( 1.0f - shown ) * 80.0f;
		const UnicodeString &words = m_match.teamWords[ m_match.players[ m_teams[ side ][ 0 ] ].team ];
		const HomeAlign align = side ? HOME_RIGHT : HOME_LEFT;
		m_paint.fill( boardBox( min( edge, edge + inward * STRIPE ), STRIPE_TOP, max( edge, edge + inward * STRIPE ), STRIPE_FOOT ), faded( side ? RED_SIDE : BLUE_SIDE, shown ) );
		const Real wide = m_paint.words( edge + inward * 24.0f, BASELINE, words, m_paint.fitting( words, TEAM, TEAM_LEAST, TEAM_ROOM ), faded( WHITE, shown ), align, TRUE, TEAM_ROOM );
		drawReadyCount( edge + inward * ( 24.0f + wide + 30.0f ), 82.0f, READY, m_teams[ side ], align );
	}
}

//-------------------------------------------------------------------------------------------------
// The teams, whole or on their doors.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawTeams( void )
{
	const Real hit = landingLight( m_clock ), sunAt = m_hasCards ? 500.0f : 440.0f, met = m_clock - MATCH_BOARD_SHUT;
	drawSky();
	const Real sunlight = isMany() ? 0.12f + 0.2f * hit : 0.34f + 0.9f * hit;
	m_paint.light( imageOf( "LightSpot" ), boardAround( MatchBoard_lean( MIDDLE, sunAt ), sunAt, 1240.0f, 860.0f ), SUN, sunlight );
	drawShade( 1.0f, 0.0f );

	for (Int nearness = 2; nearness >= 0; --nearness)
		for (size_t i = 0; i < m_spots.size(); ++i)
			if (m_spots[ i ].bust && m_spots[ i ].nearness == nearness)
				drawBust( (Int)i );
	if (!m_hasCards)
		drawShade( 0.85f, 1.0f );

	const Real alight = min( 1.0f, max( 0.0f, met ) * 8.0f );
	if (isMany())
		for (Int seam = 0; seam + 1 < (Int)m_teams.size(); ++seam)
			lightAlong( m_paint, "MatchLightLine", MatchBoard_seam( (Int)m_teams.size(), seam ), 120.0f,
				alight * 0.8f + fading( m_clock, MATCH_BOARD_V + seam * 0.09f, 4.0f ) );
	else if (m_teams.size() == 2)
		lightAlong( m_paint, "MatchLightLine", MIDDLE, 340.0f, alight * ( 0.86f + 0.14f * sinf( m_clock * 3.0f ) ) + 0.8f * hit );
	if (m_match.kind == MATCH_BOARD_COOP)
		drawModeHeading();

	for (size_t i = 0; i < m_spots.size(); ++i)
		if (!m_spots[ i ].bust && turnOf( (Int)i ) <= 0.0f)
			drawCard( (Int)i, 0.0f );
	if (m_teams.size() == 2)
		drawVersus();
	for (size_t i = 0; i < m_spots.size(); ++i)
		if (!m_spots[ i ].bust && turnOf( (Int)i ) > 0.0f)
			drawCard( (Int)i, turnOf( (Int)i ) );
	if (isMany())
		drawVersus();
	for (size_t i = 0; i < m_spots.size(); ++i)
	{
		if (m_match.kind == MATCH_BOARD_FLAG && m_spots[ i ].bust)
			drawFlagPeople( (Int)i );
		else if (m_spots[ i ].bust)
			drawPlate( (Int)i );
	}
	drawHeads();
}

/// a slab's edge as the match sees it: dull steel, its inside to the left or to the right of u
static void steelAlong( const BoardPaint &paint, Real u, Bool isInsideLeft )
{
	static const Real WIDE = 46.0f, BRIGHT_WIDE = 7.0f, DARK_WIDE = 6.0f;
	static const Color STEEL = GameMakeColor( 23, 25, 27, 255 ), BRIGHT = GameMakeColor( 75, 79, 82, 255 ), DARK = GameMakeColor( 6, 7, 7, 255 );
	const auto strip = [ & ]( Real from, Real wide, Color color )
	{
		const Real left = isInsideLeft ? u - from - wide : u + from;
		paint.shape( NULL, BoardShape_card( left, paint.screen().top, wide, paint.screen().height(), color, color ) );
	};
	strip( 0.0f, WIDE, STEEL );
	strip( 0.0f, BRIGHT_WIDE, BRIGHT );
	strip( WIDE - DARK_WIDE, DARK_WIDE, DARK );
}

/// the players on doors that far apart; 0 is shut.  Light on their edges, or steel
void MatchBoard::drawTeamsBetween( Real gap, Bool isSteel )
{
	if (gap <= 0.0f)
	{
		drawTeams();
		return;
	}
	const Int slabs = isMany() ? (Int)m_teams.size() : 2;
	for (Int slab = 0; slab < slabs; ++slab)
	{
		const Real from = slab == 0 ? -BEYOND : isMany() ? MatchBoard_seam( slabs, slab - 1 ) : MIDDLE;
		const Real to = slab == slabs - 1 ? BEYOND : isMany() ? MatchBoard_seam( slabs, slab ) : MIDDLE;
		const Real aside = isMany() ? 0.0f : slab ? gap : -gap, down = isMany() ? MatchBoard_slabOffset( slabs, slab, gap ) : 0.0f;
		if (fabsf( aside ) > MIDDLE + m_paint.screen().width() / 2 || fabsf( down ) >= 1200.0f)
			continue;
		m_paint.slab( from, to, aside, down );
		drawTeams();
		m_paint.whole( aside, down );
		if (isSteel && slab > 0)
			steelAlong( m_paint, from, FALSE );
		if (isSteel && slab < slabs - 1)
			steelAlong( m_paint, to, TRUE );
		if (!isSteel && !isMany())
			lightAlong( m_paint, "MatchDoorLight", MIDDLE, 240.0f, 1.0f );
	}
	m_paint.whole();
}

void MatchBoard::drawDoors( Real gap )
{
	m_paint = BoardPaint();
	drawTeamsBetween( gap, TRUE );
}

//-------------------------------------------------------------------------------------------------
// The map on its table.
//-------------------------------------------------------------------------------------------------
namespace
{
	/// the eye over the table: it comes round and down while the tiles lock in
	struct TableEye
	{
		Real turn, tilt, size;
		explicit TableEye( Real clock )
		{
			const Real come = settling( through( clock, 0.0f, 2.9f ) );
			turn = between( 0.60f, 0.30f, come ) - clock * 0.016f;
			tilt = between( 1.05f, 0.74f, come ) + 0.008f * sinf( clock * 0.9f );
			size = between( 350.0f, 408.0f, come );
		}
		/// a place on the table: right, away from the eye and up, 1 being half the map
		Coord2D at( Real right, Real away, Real up = 0.0f ) const
		{
			static const Real MIDDLE_X = 590.0f, MIDDLE_Y = 540.0f, DISTANCE = 4.6f;
			const Real x = right * cosf( turn ) - away * sinf( turn ), y = right * sinf( turn ) + away * cosf( turn );
			const Real nearer = DISTANCE / ( DISTANCE + y * cosf( tilt ) - up * sinf( tilt ) );
			Coord2D place;
			place.x = MIDDLE_X + x * size * nearer;
			place.y = MIDDLE_Y - ( y * sinf( tilt ) + up * cosf( tilt ) ) * size * nearer;
			return place;
		}
	};

	/// a flat piece of the table between two corners of the map
	BoardShape onTable( const TableEye &eye, Real left, Real near_, Real right, Real far_, Real up, Color color )
	{
		const Coord2D corners[] = { eye.at( left, far_, up ), eye.at( right, far_, up ), eye.at( right, near_, up ), eye.at( left, near_, up ) };
		BoardShape shape = BoardShape_box( boardBox( 0.0f, 0.0f, 1.0f, 1.0f ), color );
		for (size_t i = 0; i < shape.size(); ++i)
		{
			shape[ i ].x = corners[ i ].x;
			shape[ i ].y = corners[ i ].y;
		}
		return shape;
	}
}

void MatchBoard::drawStartSpot( Int player, const Coord2D &foot, Real since )
{
	static const Real TALL = 150.0f, FACE = 92.0f;
	enum { FEW = 4, NAME = 26 };
	const MatchBoardPlayer &who = m_match.players[ player ];
	const Real up = springing( through( since, 0.0f, 0.34f ), 1.2f ), tall = TALL * up, round = fmodf( since * 0.9f, 1.0f );
	const Color color = mixed( BLACK, who.color, 0.95f ), faint = mixed( BLACK, who.color, 0.12f );
	const Image *ring = imageOf( "LightRing" );
	BoardShape post = BoardShape_box( boardBox( foot.x - 3.0f, foot.y - tall, foot.x + 3.0f, foot.y ), color );
	post[ 0 ].color = post[ 1 ].color = faint;
	m_paint.shape( NULL, post, Display::DRAW_IMAGE_ADDITIVE );
	m_paint.light( ring, boardAround( foot.x, foot.y, 44.0f, 24.0f ), who.color, 0.9f );
	m_paint.light( ring, boardAround( foot.x, foot.y, 44.0f + round * 92.0f, 24.0f + round * 50.0f ), who.color, 0.7f * ( 1.0f - round ) );
	m_paint.light( imageOf( "LightSpot" ), boardAround( foot.x, foot.y, 180.0f, 110.0f ), who.color, 0.8f * min( up, 1.0f ) );
	if ((Int)m_match.players.size() > FEW)
		return;

	const Real side = FACE * up;
	const BoardBox at = boardBox( foot.x - side / 2, foot.y - tall - side, foot.x + side / 2, foot.y - tall );
	const Color edge = who.isLocal ? UIStyle::GOLD : who.color;
	m_paint.fill( at, GameMakeColor( 10, 16, 48, 255 ) );
	const BoardShape within = BoardShape_box( at, WHITE );
	m_paint.light( imageOf( "LightSpot" ), boardAround( foot.x, ( at.top + at.bottom ) / 2, side * 1.2f, side * 1.2f ), who.color, 0.9f, &within );
	if (who.general.isEmpty() && who.picture.image)
		m_paint.picture( who.picture.image, at );
	else
	{
		const GeneralHead &head = headOf( who.general );
		m_paint.picture( generalPicture( head, "" ), generalBox( head, foot.x, at.top + side * 0.05f, side * 0.94f ), WHITE, Display::DRAW_IMAGE_ALPHA, &within );
	}
	m_paint.frame( within, 4.0f, edge );
	m_paint.words( foot.x, at.top - 12.0f, who.name, NAME, faded( who.isLocal ? UIStyle::GOLD : WHITE, up ), HOME_CENTRE, TRUE, 260.0f, TRUE );
}

void MatchBoard::drawTable( void )
{
	enum { TILES = 16, LONG_LINE = 4 };
	static const Real FALL = 0.42f, FROM_ABOVE = 0.75f, SLAB = 1.035f, THICK = 0.13f, PIN_APART = 0.11f;
	static const Color DEEP = GameMakeColor( 3, 4, 13, 255 ), GLOW = GameMakeColor( 18, 32, 95, 255 ), GRID = GameMakeColor( 90, 190, 255, 255 );
	static const Color SLAB_TOP = GameMakeColor( 10, 18, 56, 255 ), WALL_TOP = GameMakeColor( 34, 52, 126, 255 ), WALL_FOOT = GameMakeColor( 6, 10, 34, 255 );
	static const Color HOT = GameMakeColor( 40, 130, 230, 255 );
	const TableEye eye( m_clock );
	const Real arrives = smooth( through( m_clock, 0.0f, 0.4f ) ), locked = smooth( through( m_clock, MATCH_BOARD_TILES + 0.45f, 0.5f ) );
	const Real across = m_match.mapAspect >= 1.0f ? 1.0f : m_match.mapAspect, away = m_match.mapAspect >= 1.0f ? 1.0f / m_match.mapAspect : 1.0f;
	m_paint.fill( m_paint.screen(), DEEP );
	m_paint.light( imageOf( "LightSpot" ), boardAround( 590.0f, 540.0f, 3000.0f, 2400.0f ), GLOW, 1.0f );
	m_paint.light( imageOf( "LightSpot" ), boardAround( 590.0f, 600.0f, 1720.0f, 960.0f ), UIStyle::EDGE, 0.30f * arrives );

	const Color grid = mixed( BLACK, UIStyle::EDGE, 0.16f * arrives );
	for (Int i = -6; i <= 6; ++i)
	{
		const Coord2D nearEnd = eye.at( i / 2.0f, -3.0f, -0.2f ), farEnd = eye.at( i / 2.0f, 2.4f, -0.2f ), left = eye.at( -3.0f, i / 2.0f, -0.2f ), right = eye.at( 3.0f, i / 2.0f, -0.2f );
		m_paint.line( nearEnd.x, nearEnd.y, farEnd.x, farEnd.y, 1.5f, grid, Display::DRAW_IMAGE_ADDITIVE );
		m_paint.line( left.x, left.y, right.x, right.y, 1.5f, grid, Display::DRAW_IMAGE_ADDITIVE );
	}

	// the slab: its top, then the two sides that face the eye
	const Real wide = across * SLAB, deep = away * SLAB;
	m_paint.shape( NULL, onTable( eye, -wide, -deep, wide, deep, 0.0f, faded( SLAB_TOP, locked ) ) );
	const Real sides[ 2 ][ 4 ] = { { -wide, -deep, wide, -deep }, { -wide, deep, -wide, -deep } };
	for (Int side = 0; side < 2; ++side)
	{
		const Coord2D from = eye.at( sides[ side ][ 0 ], sides[ side ][ 1 ] ), to = eye.at( sides[ side ][ 2 ], sides[ side ][ 3 ] );
		const Coord2D fromFoot = eye.at( sides[ side ][ 0 ], sides[ side ][ 1 ], -THICK ), toFoot = eye.at( sides[ side ][ 2 ], sides[ side ][ 3 ], -THICK );
		const Coord2D corners[] = { from, to, toFoot, fromFoot };
		BoardShape wall = BoardShape_box( boardBox( 0.0f, 0.0f, 1.0f, 1.0f ), faded( WALL_TOP, locked ) );
		for (size_t i = 0; i < wall.size(); ++i)
		{
			wall[ i ].x = corners[ i ].x;
			wall[ i ].y = corners[ i ].y;
		}
		wall[ 2 ].color = wall[ 3 ].color = faded( WALL_FOOT, locked );
		m_paint.shape( NULL, wall );
		m_paint.line( fromFoot.x, fromFoot.y, toFoot.x, toFoot.y, 2.0f, faded( UIStyle::EDGE_LIT, locked ) );
	}

	const Image *map = m_match.map ? m_match.map : imageOf( "MatchHiddenMap" );
	const Bool isDescent = TankSkin_wearsScreen( TankSkin_localLoadout(), SKIN_SCREEN_SATELLITE );
	if (isDescent)
	{
		static const Real HEIGHT_ABOVE = 30.0f;
		SkinScreenDescent steps[ SKIN_SCREEN_DESCENT_STEPS ];
		Int height = 0;
		const Int count = SkinScreen_descent( m_clock, steps, height );
		for (Int i = 0; i < count; ++i)
		{
			const Real reach = steps[ i ].reach, seen = steps[ i ].seen, from = 0.5f - seen / 2, share = 1.0f / TILES;
			for (Int part = 0; part < TILES * TILES; ++part)			// in tiles as below: over one large quad the picture would bend
			{
				const Real u = (Real)( part % TILES ) / TILES, v = (Real)( part / TILES ) / TILES;
				BoardShape tile = onTable( eye, ( 2.0f * u - 1.0f ) * across * reach, ( 1.0f - 2.0f * ( v + share ) ) * away * reach, ( 2.0f * ( u + share ) - 1.0f ) * across * reach,
					( 1.0f - 2.0f * v ) * away * reach, 0.0f, faded( WHITE, steps[ i ].strength * arrives ) );
				for (size_t c = 0; c < tile.size(); ++c)
				{
					tile[ c ].u = from + ( u + tile[ c ].u * share ) * seen;
					tile[ c ].v = from + ( v + tile[ c ].v * share ) * seen;
				}
				m_paint.shape( steps[ i ].picture ? steps[ i ].picture : map, tile );
			}
			if (reach < 1.0f)
				m_paint.frame( onTable( eye, -across * reach, -away * reach, across * reach, away * reach, 0.0f, WHITE ), 2.0f, faded( UIStyle::EDGE_LIT, steps[ i ].strength ) );
		}
		if (m_clock < SKIN_SCREEN_LANDED)
		{
			enum { HEIGHT_TEXT = 34 };
			UnicodeString words;
			words.format( u"%d km", height );
			const Coord2D corner = eye.at( -wide, deep );
			m_paint.words( corner.x, corner.y - HEIGHT_ABOVE, words, HEIGHT_TEXT, UIStyle::EDGE_LIT, HOME_CENTRE );
		}
	}
	for (Int pass = 0; pass < 2 && !isDescent; ++pass)			// the picture, then the light on what is just landing
		for (Int i = 0; i < TILES * TILES; ++i)
		{
			const Real u = (Real)( i % TILES ) / TILES, v = (Real)( i / TILES ) / TILES, share = 1.0f / TILES;
			const Real right = ( 2.0f * u - 1.0f ) * across, far_ = ( 1.0f - 2.0f * v ) * away;
			const Real waits = MATCH_BOARD_TILES + 0.42f * hypotf( 2.0f * u - 1.0f + share, 2.0f * v - 1.0f + share ) + 0.16f * scattered( i );
			const Real fall = through( m_clock, waits, FALL ), hot = 0.5f * ( 1.0f - fabsf( fall - 0.55f ) * 2.4f );
			if (fall <= 0.0f || ( pass == 1 && ( hot <= 0.0f || fall >= 1.0f ) ))
				continue;
			const Color color = pass == 0 ? faded( WHITE, smooth( min( 1.0f, fall * 2.5f ) ) ) : mixed( BLACK, HOT, hot );
			BoardShape tile = onTable( eye, right, far_ - 2.0f * share * away, right + 2.0f * share * across, far_, ( 1.0f - springing( fall, 1.3f ) ) * FROM_ABOVE, color );
			for (size_t c = 0; c < tile.size(); ++c)
			{
				tile[ c ].u = u + tile[ c ].u * share;
				tile[ c ].v = v + tile[ c ].v * share;
			}
			if (pass == 0)
				m_paint.shape( map, tile );
			else
				m_paint.shape( NULL, tile, Display::DRAW_IMAGE_ADDITIVE );
		}

	for (Int i = 0; i <= TILES; ++i)
	{
		const Real at = 2.0f * i / TILES - 1.0f;
		const Color line = mixed( BLACK, GRID, ( i % LONG_LINE == 0 ? 0.22f : 0.09f ) * locked );
		const Coord2D nearEnd = eye.at( at * across, -away ), farEnd = eye.at( at * across, away ), left = eye.at( -across, at * away ), right = eye.at( across, at * away );
		m_paint.line( nearEnd.x, nearEnd.y, farEnd.x, farEnd.y, 1.4f, line, Display::DRAW_IMAGE_ADDITIVE );
		m_paint.line( left.x, left.y, right.x, right.y, 1.4f, line, Display::DRAW_IMAGE_ADDITIVE );
	}
	const BoardShape rim = onTable( eye, -wide, -deep, wide, deep, 0.0f, WHITE );
	m_paint.frame( rim, 10.0f, faded( UIStyle::EDGE_LIT, 0.16f * locked ) );
	m_paint.frame( rim, 3.0f, faded( UIStyle::EDGE_LIT, 0.95f * locked ) );
	static const Real SCAN_FROM = 0.9f, SCAN_LASTS = 1.5f;
	if (m_clock > SCAN_FROM)
	{
		const Real round = fmodf( ( m_clock - SCAN_FROM ) / SCAN_LASTS, 1.0f ), at = between( -away, away, round );
		const Color bright = mixed( BLACK, UIStyle::EDGE_LIT, 0.5f * sinf( PI * round ) );
		BoardShape scan = onTable( eye, -across, max( -away, at - 0.16f ), across, at, 0.0f, bright );
		scan[ 2 ].color = scan[ 3 ].color = BLACK;
		m_paint.shape( NULL, scan, Display::DRAW_IMAGE_ADDITIVE );
	}
	if (m_match.map == NULL)
	{
		const Coord2D middle = eye.at( 0.0f, 0.0f );
		m_paint.words( middle.x, middle.y + 110.0f, UnicodeString( u"?" ), 300, faded( WHITE, through( m_clock, 0.7f, 0.35f ) ), HOME_CENTRE );
	}

	// the far spots first, so that a near one's general stands before them
	std::vector< std::pair< Real, Int > > order;
	for (size_t i = 0; i < m_match.players.size(); ++i)
		if (m_match.players[ i ].hasStart)
			order.push_back( std::make_pair( eye.at( ( 2.0f * m_match.players[ i ].start.x - 1.0f ) * across, ( 1.0f - 2.0f * m_match.players[ i ].start.y ) * away ).y, (Int)i ) );
	std::sort( order.begin(), order.end() );
	for (size_t i = 0; i < order.size(); ++i)
	{
		const MatchBoardPlayer &player = m_match.players[ order[ i ].second ];
		const Real since = m_clock - ( isDescent ? SKIN_SCREEN_LANDED : MATCH_BOARD_PINS ) - i * PIN_APART;
		if (since > 0.0f)
			drawStartSpot( order[ i ].second, eye.at( ( 2.0f * player.start.x - 1.0f ) * across, ( 1.0f - 2.0f * player.start.y ) * away ), since );
	}

	// the map's name, a line for as many words as fit
	enum { NAME = 104, NAME_LEAST = 48, NAME_STEP = 8, MOST_LINES = 3, SUBTITLE = 52, SUBTITLE_LEAST = 30 };
	static const Real LEFT = 1150.0f, ROOM = 700.0f, FIRST_LINE = 470.0f, LINE = 1.04f, RULE = 690.0f;
	std::vector< UnicodeString > lines;
	Int size = NAME;
	for (; size >= NAME_LEAST; size -= NAME_STEP)
	{
		lines.clear();
		UnicodeString rest = m_match.title, word;
		Bool isFitting = TRUE;
		while (rest.nextToken( &word, UnicodeString( u" " ) ))
		{
			UnicodeString longer = lines.empty() ? UnicodeString::TheEmptyString : lines.back();
			if (!lines.empty())
				longer.concat( u" " );
			longer.concat( word );
			if (lines.empty() || m_paint.wordsWidth( longer, size ) > ROOM)
				lines.push_back( word );
			else
				lines.back() = longer;
			isFitting = isFitting && m_paint.wordsWidth( word, size ) <= ROOM;
		}
		if (isFitting && (Int)lines.size() <= MOST_LINES)
			break;
	}
	size = max( size, (Int)NAME_LEAST );
	const Real come = landing( through( m_clock, MATCH_BOARD_NAME, 0.55f ) ), first = FIRST_LINE - ( lines.empty() ? 0.0f : ( lines.size() - 1 ) * size * LINE / 2 );
	for (size_t i = 0; i < lines.size() && i < (size_t)MOST_LINES; ++i)
		m_paint.words( LEFT + ( 1.0f - come ) * 90.0f, first + i * size * LINE, lines[ i ], size, faded( WHITE, come ), HOME_LEFT, TRUE, ROOM );
	const Real rule = first + ( max( (Int)lines.size(), 1 ) - 1 ) * size * LINE + 40.0f;
	const Real drawn = RULE * settling( through( m_clock, MATCH_BOARD_NAME + 0.2f, 0.7f ) );
	m_paint.fadeAcross( boardBox( LEFT, rule, LEFT + drawn, rule + 4.0f ), faded( UIStyle::GOLD, come ), faded( UIStyle::GOLD, 0.0f ) );
	const Real below = settling( through( m_clock, MATCH_BOARD_NAME + 0.25f, 0.45f ) );
	m_paint.words( LEFT + ( 1.0f - below ) * 60.0f, rule + 66.0f, m_match.subtitle, m_paint.fitting( m_match.subtitle, SUBTITLE, SUBTITLE_LEAST, ROOM ),
		faded( UIStyle::GOLD, below ), HOME_LEFT, TRUE, ROOM );
}

//-------------------------------------------------------------------------------------------------
// A mode's own picture in the map's place: its name, what wins it and the numbers that decide it.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawCover( void )
{
	enum { STRIPS = 7, FACT = 46, FACT_LEAST = 30, VALUE = 60, LABEL = 23, MOST_FIGURES = 4 };
	static const Real STRIP_APART = 0.055f, STRIP_COMES = 0.62f, FROM = 1200.0f, LEFT = 100.0f, TITLE_ROOM = 1250.0f, TITLE_LANDS = 0.82f, TITLE_Y = 400.0f;
	const BoardBox screen = m_paint.screen();
	m_paint.fill( screen, NIGHT );
	AsciiString name;
	name.format( "MatchMode%s", m_match.mode.str() );
	const Real size = 1.10f - 0.055f * settling( through( m_clock, 0.0f, 3.0f ) ) - m_clock * 0.002f;
	const Real cover = max( 1.0f, max( screen.width() / 2040.0f, screen.height() / 1160.0f ) ) * size;
	const BoardBox whole = boardAround( MIDDLE, FLOOR / 2, 2040.0f * cover, 1160.0f * cover );
	const Real first = screen.left - 160.0f, wide = ( screen.width() + 320.0f ) / STRIPS;
	for (Int strip = 0; strip < STRIPS; ++strip)
	{
		const Real come = landing( through( m_clock, strip * STRIP_APART, STRIP_COMES ) );
		if (come <= 0.0f)
			continue;
		m_paint.slab( first + strip * wide, first + ( strip + 1 ) * wide, 0.0f, ( strip % 2 ? 1.0f : -1.0f ) * ( 1.0f - come ) * FROM );
		m_paint.picture( imageOf( name ), whole );
	}
	m_paint.whole();
	const Real dark = smooth( through( m_clock, 0.25f, 0.55f ) );
	m_paint.fadeAcross( boardBox( screen.left, screen.top, 740.0f, screen.bottom ), faded( NIGHT, 0.88f * dark ), faded( NIGHT, 0.56f * dark ) );
	m_paint.fadeAcross( boardBox( 740.0f, screen.top, 1350.0f, screen.bottom ), faded( NIGHT, 0.56f * dark ), faded( NIGHT, 0.0f ) );
	m_paint.fadeDown( boardBox( screen.left, 640.0f, screen.right, screen.bottom ), faded( NIGHT, 0.0f ), faded( NIGHT, 0.9f * dark ) );

	name.format( "MatchTitle%s", m_match.mode.str() );
	const Image *title = MatchBoard_wordPicture( name.str(), FALSE );
	const Real letters = titleSize( title, TITLE_ROOM ), middle = LEFT + ( title ? title->getImageWidth() * letters / 2 : 0.0f );
	const Real shake = shaking( m_clock, TITLE_LANDS, 9.0f, 40.0f );
	landLetters( m_paint, title, MatchBoard_wordPicture( name.str(), TRUE ), middle, TITLE_Y + shake, letters, 2.2f, m_clock, TITLE_LANDS );
	m_paint.light( imageOf( "LightSpot" ), boardAround( middle, TITLE_Y, 1400.0f, 400.0f ), SUN, 0.5f * fading( m_clock, TITLE_LANDS, 5.0f ) );
	const Real below = settling( through( m_clock, 0.95f, 0.4f ) ), drawn = 900.0f * settling( through( m_clock, 1.0f, 0.7f ) );
	m_paint.fadeAcross( boardBox( LEFT, 478.0f, LEFT + drawn, 482.0f ), faded( UIStyle::GOLD, below ), faded( UIStyle::GOLD, 0.0f ) );
	m_paint.words( LEFT - ( 1.0f - below ) * 40.0f, 540.0f, m_match.modeFact, m_paint.fitting( m_match.modeFact, FACT, FACT_LEAST, TITLE_ROOM ), faded( WHITE, below ), HOME_LEFT, TRUE, TITLE_ROOM );

	static const Real TOP = 640.0f, TALL = 128.0f, APART = 18.0f, STRIPE = 7.0f;
	static const Color BOX = GameMakeColor( 7, 10, 34, 204 );
	Real left = LEFT;
	for (size_t i = 0; i < m_match.figures.size() && i < (size_t)MOST_FIGURES; ++i)
	{
		const MatchBoardFigure &figure = m_match.figures[ i ];
		const Real come = springing( through( m_clock, 1.3f + i * 0.13f, 0.34f ), 1.3f );
		const Real across = max( m_paint.wordsWidth( figure.value, VALUE ), m_paint.wordsWidth( figure.label, LABEL ) ) + 62.0f, top = TOP + ( 1.0f - come ) * 60.0f;
		const Color edge = figure.isDanger ? DANGER : UIStyle::EDGE_LIT;
		const Real u = left + ( top + TALL - FLOOR / 2 ) * MATCH_BOARD_SLANT;
		const BoardShape box = BoardShape_card( u, top, across, TALL, faded( BOX, come ), faded( BOX, come ) );
		m_paint.shape( NULL, box );
		m_paint.frame( box, 3.0f, faded( figure.isDanger ? DANGER : UIStyle::FRAME, come ) );
		m_paint.shape( NULL, BoardShape_card( u, top, STRIPE, TALL, faded( edge, come ), faded( edge, come ) ) );
		m_paint.words( left + 38.0f, top + 70.0f, figure.value, VALUE, faded( figure.isDanger ? DANGER : WHITE, come ) );
		m_paint.words( left + 32.0f, top + 108.0f, figure.label, LABEL, faded( PALE, come ) );
		left += across + APART;
	}
}

//-------------------------------------------------------------------------------------------------
// The foot, and the whole board.
//-------------------------------------------------------------------------------------------------
void MatchBoard::drawFoot( void )
{
	static const Real COMES = 0.10f, LEFT = 60.0f, RIGHT = 1860.0f, TOP = 1022.0f, TALL = 20.0f, INSET = 3.0f, BASELINE = 1006.0f, SHADE_FROM = 900.0f;
	enum { TIP = 27, CHIP = 20, READY = 34, NOTCHES = 20 };
	static const Color FILL_FROM = GameMakeColor( 29, 43, 220, 255 ), TRACK = GameMakeColor( 40, 52, 130, 115 );
	const Real shown = settling( through( m_clock, COMES, 0.4f ) ), down = ( 1.0f - shown ) * 40.0f, top = TOP + down;
	const BoardBox &screen = m_paint.screen();
	const Bool isEveryone = m_readyAt >= 0.0f;
	m_paint.fadeDown( boardBox( screen.left, SHADE_FROM, screen.right, SHADE_FROM + 76.0f ), faded( NIGHT, 0.0f ), faded( NIGHT, 0.86f * shown ) );
	m_paint.fadeDown( boardBox( screen.left, SHADE_FROM + 76.0f, screen.right, screen.bottom ), faded( NIGHT, 0.86f * shown ), faded( NIGHT, 0.97f * shown ) );
	const BoardShape track = BoardShape_box( boardBox( LEFT, top, RIGHT, top + TALL ), faded( TRACK, shown ) );
	m_paint.shape( NULL, track );
	const Real filled = LEFT + INSET + ( RIGHT - LEFT - 2 * INSET ) * m_share;
	const BoardBox fill = boardBox( LEFT + INSET, top + INSET, filled, top + TALL - INSET );
	if (isEveryone)
		m_paint.fill( fill, UIStyle::ACTIVE );
	else
	{
		m_paint.fadeAcross( fill, faded( FILL_FROM, shown ), faded( mixed( FILL_FROM, UIStyle::EDGE_LIT, m_share ), shown ) );
		m_paint.light( imageOf( "LightSpot" ), boardAround( filled, top + TALL / 2, 120.0f, 68.0f ), UIStyle::EDGE_LIT, m_share < 1.0f ? 0.9f * shown : 0.0f );
	}
	for (Int notch = 1; notch < NOTCHES; ++notch)
	{
		const Real x = LEFT + ( RIGHT - LEFT ) * notch / NOTCHES;
		if (x < filled)
			m_paint.fill( boardBox( x, top + INSET, x + 2.0f, top + TALL - INSET ), faded( NIGHT, 0.5f * shown ) );
	}
	m_paint.frame( track, 2.0f, faded( isEveryone ? UIStyle::ACTIVE : UIStyle::FRAME, shown ) );

	if (isEveryone)
	{
		m_paint.words( MIDDLE, BASELINE + 2.0f, UIStyle::capitals( TheGameText->fetch( "GUI:LoadEveryoneReady" ) ), READY,
			faded( UIStyle::ACTIVE, through( m_clock, m_readyAt, 0.12f ) ), HOME_CENTRE );
		return;
	}
	const Real labelWide = m_paint.words( RIGHT, BASELINE + down, m_label, TIP, faded( m_share >= 1.0f ? UIStyle::ACTIVE : WHITE, shown ), HOME_RIGHT );
	if (m_tip.isEmpty())
		return;
	const UnicodeString chip = UIStyle::capitals( TheGameText->fetch( "GUI:LoadTip" ) );
	const Real chipWide = m_paint.wordsWidth( chip, CHIP ) + 26.0f, baseline = BASELINE + down, tipLeft = LEFT + chipWide + 20.0f;
	m_paint.frame( BoardShape_box( boardBox( LEFT + 1.0f, baseline - 23.0f, LEFT + chipWide, baseline + 7.0f ), WHITE ), 2.0f, faded( UIStyle::ACTIVE, 0.7f * shown ) );
	m_paint.words( LEFT + chipWide / 2, baseline - 1.0f, chip, CHIP, faded( UIStyle::ACTIVE, shown ), HOME_CENTRE );
	m_paint.words( tipLeft, baseline, m_tip, TIP, faded( PALE, shown ), HOME_LEFT, FALSE, RIGHT - labelWide - 40.0f - tipLeft );
}

void MatchBoard::draw( void )
{
	m_paint = BoardPaint();
	const Bool isClosing = m_clock < MATCH_BOARD_SHUT;
	if (isClosing)
	{
		if (m_match.mode.isEmpty())
			drawTable();
		else
			drawCover();
	}
	if (m_clock >= MATCH_BOARD_CLOSE)
	{
		const Real apart = isClosing ? MatchBoard_closingGap( through( m_clock, MATCH_BOARD_CLOSE, DOORS_BACK ) ) : gap();
		if (!isClosing && apart <= 0.0f)
		{
			const Real shake = shaking( m_clock, MATCH_BOARD_SHUT, 16.0f, 40.0f, 7.0f ) + shaking( m_clock, MATCH_BOARD_V, 7.0f, 40.0f )
				+ shaking( m_clock, MATCH_BOARD_S, 14.0f, 40.0f );
			m_paint.whole( shake * 0.7f, shake );
		}
		drawTeamsBetween( apart, FALSE );
		m_paint.whole();
	}
	static const Real FLASH_SPEED = 11.0f, READY_SPEED = 5.0f;
	const Color flash = mixed( BLACK, SUN, 0.42f * fading( m_clock, MATCH_BOARD_SHUT, FLASH_SPEED ) );
	if (m_clock >= MATCH_BOARD_SHUT && m_clock < MATCH_BOARD_SHUT + 0.5f)
	{
		m_paint.shape( NULL, BoardShape_box( m_paint.screen(), flash ), Display::DRAW_IMAGE_ADDITIVE );
		drawSparks( MIDDLE, FLOOR / 2, m_clock - MATCH_BOARD_SHUT, 120, 1400.0f );
	}
	if (m_readyAt >= 0.0f)
		m_paint.shape( NULL, BoardShape_box( m_paint.screen(), mixed( BLACK, UIStyle::ACTIVE, 0.16f * fading( m_clock, m_readyAt, READY_SPEED ) ) ),
			Display::DRAW_IMAGE_ADDITIVE );
	if (m_clock >= MATCH_BOARD_SHUT && m_match.kind != MATCH_BOARD_COOP && !isStageSeen())
		drawChip();
	drawFoot();
}
