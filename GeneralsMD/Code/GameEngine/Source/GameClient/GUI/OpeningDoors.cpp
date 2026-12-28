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
// FILE: OpeningDoors.cpp /////////////////////////////////////////////////////////////////////////
//
// See OpeningDoors.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <memory>

#include "Lib/Clock.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/StartupProgress.h"
#include "GameClient/BoardPaint.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MatchBoardLayout.h"
#include "GameClient/OpeningBoard.h"
#include "GameClient/OpeningDoors.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"

using namespace BoardMotion;
using UIStyle::settling;
using UIStyle::through;

static const char WINDOW_NAME[] = "OpeningDoors.wnd:Doors";
static const Color WHITE = BoardPaint::WHITE, NIGHT = GameMakeColor( 4, 4, 16, 255 ), SUN = GameMakeColor( 255, 176, 102, 255 );
static const Real MIDDLE = 960.0f, EMBLEM_Y = 400.0f, BEYOND = 4000.0f;
static const Real LONGEST_STEP = 0.05f;					///< a slow picture holds the doors' clock instead of skipping them
static const Int PICTURES_OF_MENU = 3;					///< drawn by the menu before anybody sees it

struct Doors
{
	Real seconds;
	Real fading;							///< of the hurried end without doors
	Real loaded;							///< share of the menu's map
	UnsignedInt drawnAt;
	Int engineSteps;					///< of the load, before the menu's map
	Int menuPictures;
	Bool isHurried;
	Bool isShut( void ) const { return seconds >= OPENING_DOORS_SHUT; }
	Bool isMenuReady( void ) const { return menuPictures >= PICTURES_OF_MENU; }
};
static std::unique_ptr< Doors > s_doors;

static const Image *imageOf( const char *name ) { return TheMappedImageCollection->findImageByName( name ); }

static void play( const char *name )
{
	AudioEventRTS sound( name );
	TheAudio->addAudioEvent( &sound );
}

//-------------------------------------------------------------------------------------------------
// The picture.
//-------------------------------------------------------------------------------------------------
/// the table as its own window leaves it (Main/OpeningTable.cpp), and the only one a system without that window shows
static void drawTable( const BoardPaint &paint, Real loaded, Real share )
{
	static const Real WIDE = 2560.0f, TALL = 1080.0f, COPYRIGHT_X = 172.0f, COPYRIGHT_Y = 954.0f, READY_Y = 1000.0f;
	static const Real LEFT = 60.0f, RIGHT = 1860.0f, TOP = 1022.0f, BOTTOM = 1042.0f, GAP = 4.0f;
	static const Color PALE = GameMakeColor( 164, 170, 190, 255 );
	enum { COPYRIGHT = 22, READY = 28, PARTS = 20 };
	paint.fill( paint.screen(), faded( NIGHT, share ) );
	paint.picture( imageOf( "OpeningTable" ), boardAround( MIDDLE, TALL / 2, WIDE, TALL ), faded( WHITE, share ) );
	paint.words( COPYRIGHT_X, COPYRIGHT_Y, TheGameText->fetch( "GUI:EACopyright" ), COPYRIGHT, faded( PALE, share ) );
	const Color done = faded( UIStyle::ACTIVE, share );
	if (loaded >= 1.0f)
		paint.words( RIGHT, READY_Y, TheGameText->fetch( "GUI:LoadReady" ), READY, done, HOME_RIGHT );
	const Real wide = ( RIGHT - LEFT + GAP ) / PARTS;
	for (Int part = 0; part < loaded * PARTS; ++part)
		paint.fill( boardBox( LEFT + part * wide, TOP, LEFT + ( part + 1 ) * wide - GAP, BOTTOM ), done );
}

/// words that fall into their place, and the light on them where they hit
static void drawTitle( const BoardPaint &paint, const char *name, Real y, Real wide, Real tall, Real from, Real seconds, Real lands )
{
	static const Real FALLS = 0.14f, FLASH_SPEED = 6.0f;
	const Real fall = through( seconds, lands - FALLS, FALLS );
	if (fall <= 0.0f)
		return;
	const Real size = between( from, 1.0f, fall * fall * fall );
	const BoardBox at = boardAround( MIDDLE, y, wide * size, tall * size );
	AsciiString flash( name );
	flash.concat( "Flash" );
	paint.picture( imageOf( name ), at, faded( WHITE, fall ) );
	paint.light( imageOf( flash.str() ), at, WHITE, fading( seconds, lands, FLASH_SPEED ) );
}

static void drawEmblem( const BoardPaint &paint, Real seconds )
{
	static const Real SIDE = 597.0f, APART = 1.10f, RINGS = 9.0f, CALMS = 7.0f, FLASH_SPEED = 5.0f;
	static const Real SHINE_AT = 1.18f, SHINE_LASTS = 0.5f, SHINE_WIDE = 180.0f, SHINE = 0.55f;
	static const Real GLOW_WIDE = 760.0f, GLOW_TALL = 560.0f, GLOW = 0.45f;
	const Real since = seconds - OPENING_DOORS_SHUT;
	const Real size = SIDE * ( since < 0.0f ? APART : 1.0f + ( APART - 1.0f ) * cosf( RINGS * since ) * expf( -CALMS * since ) );
	const BoardBox at = boardAround( MIDDLE, EMBLEM_Y, size, size );
	paint.light( imageOf( "LightSpot" ), boardAround( MIDDLE, EMBLEM_Y, GLOW_WIDE, GLOW_TALL ), SUN, GLOW );
	paint.picture( imageOf( "OpeningEmblem" ), at );
	paint.light( imageOf( "OpeningEmblemFlash" ), at, WHITE, fading( seconds, OPENING_DOORS_SHUT, FLASH_SPEED ) );
	const Real shine = through( seconds, SHINE_AT, SHINE_LASTS );
	if (shine <= 0.0f || shine >= 1.0f)
		return;
	const BoardShape strip = BoardShape_card( between( at.left - SHINE_WIDE, at.right, shine ), at.top, SHINE_WIDE, size, WHITE, WHITE );
	paint.light( imageOf( "OpeningEmblemFlash" ), at, WHITE, SHINE, &strip );
}

/// both doors that far apart, each with its sky and its half of the emblem
static void drawDoors( Real gap, Real seconds )
{
	static const Real SKY_WIDE = 2040.0f, SKY_TALL = 1160.0f, EDGE_LIGHT = 240.0f, SHAKES = 14.0f, SHAKE_TURNS = 70.0f;
	static const Real ZERO_Y = 798.0f, REFORGED_Y = 912.0f, ZERO_FROM = 2.6f, REFORGED_FROM = 2.2f;
	static const char *const SKIES[] = { "MatchSkyBlue", "MatchSkyRed" };
	const Real shake = shaking( seconds, OPENING_DOORS_SHUT, SHAKES, SHAKE_TURNS );
	for (Int side = 0; side < 2; ++side)
	{
		const Real away = side ? gap : -gap;
		BoardPaint paint;
		if (gap > MIDDLE + paint.screen().width() / 2)
			continue;
		paint.slab( side ? MIDDLE : -BEYOND, side ? BEYOND : MIDDLE, away, shake );
		const Real size = max( 1.0f, max( paint.screen().width() / SKY_WIDE, ( paint.screen().height() + 2 * SHAKES ) / SKY_TALL ) );
		paint.picture( imageOf( SKIES[ side ] ), boardAround( MIDDLE, 540.0f, SKY_WIDE * size, SKY_TALL * size ) );
		drawEmblem( paint, seconds );
		drawTitle( paint, "OpeningZeroHour", ZERO_Y, 2048.0f, 256.0f, ZERO_FROM, seconds, OPENING_DOORS_ZERO );
		drawTitle( paint, "OpeningReforged", REFORGED_Y, 1024.0f, 128.0f, REFORGED_FROM, seconds, OPENING_DOORS_REFORGED );
		if (gap <= 0.0f)
			continue;
		paint.whole( away );
		const BoardBox &screen = paint.screen();
		const BoardShape edge = BoardShape_card( MIDDLE - EDGE_LIGHT / 2, screen.top, EDGE_LIGHT, screen.height(), WHITE, WHITE );
		if (const Image *light = imageOf( "MatchDoorLight" ))
			paint.shape( light, edge, Display::DRAW_IMAGE_ADDITIVE );
	}
	static const Real FLASH = 0.8f, FLASH_SPEED = 9.0f, SPREADS = 0.7f, RING = 1500.0f;
	const BoardPaint paint;
	const Real spread = through( seconds, OPENING_DOORS_SHUT, SPREADS );
	if (spread <= 0.0f || spread >= 1.0f)
		return;
	const Real wide = RING * settling( spread );
	paint.light( imageOf( "LightRing" ), boardAround( MIDDLE, EMBLEM_Y, wide, wide ), SUN, 1.0f - spread );
	paint.fill( paint.screen(), faded( WHITE, FLASH * fading( seconds, OPENING_DOORS_SHUT, FLASH_SPEED ) ) );
}

static void drawOpening( GameWindow *, WinInstanceData * )
{
	if (!s_doors)
		return;
	const Real seconds = s_doors->seconds;
	const Bool isOpening = seconds >= OPENING_DOORS_OPEN;
	if (!s_doors->isShut())
		drawTable( BoardPaint(), s_doors->loaded, 1.0f - s_doors->fading );
	if (s_doors->fading > 0.0f)
		return;
	const Real opened = through( seconds, OPENING_DOORS_OPEN, OPENING_DOORS_ALL - OPENING_DOORS_OPEN );
	if (isOpening)
	{
		static const Real DARK = 0.55f;
		const BoardPaint paint;
		paint.fill( paint.screen(), faded( GameMakeColor( 0, 0, 0, 255 ), DARK * ( 1.0f - opened ) ) );
	}
	const Real closed = through( seconds, OPENING_DOORS_CLOSE, OPENING_DOORS_SHUT - OPENING_DOORS_CLOSE );
	drawDoors( isOpening ? MatchBoard_openingGap( opened ) : MatchBoard_closingGap( closed ), seconds );
}

//-------------------------------------------------------------------------------------------------
// The run.
//-------------------------------------------------------------------------------------------------
static GameWindow *doorsWindow( void )
{
	return TheWindowManager->winGetWindowFromId( NULL, (Int)TheNameKeyGenerator->nameToKey( AsciiString( WINDOW_NAME ) ) );
}

static void end( void )
{
	if (GameWindow *window = doorsWindow())
		TheWindowManager->winDestroy( window );
	StartupProgress::stage = StartupProgress::COVERED;
	s_doors.reset();
}

void OpeningDoors_begin( Bool isShort )
{
	s_doors.reset( NEW Doors );
	s_doors->seconds = OPENING_DOORS_CLOSE;		// the table's own window has shown READY for as long
	s_doors->fading = 0.0f;
	s_doors->loaded = 0.0f;
	s_doors->drawnAt = Clock_Milliseconds();
	s_doors->engineSteps = StartupProgress::steps;
	s_doors->menuPictures = 0;
	s_doors->isHurried = isShort;
	GameWindow *window = homeMakePane( NULL, WINDOW_NAME, GameWinDefaultSystem, drawOpening, NULL );
	window->winSetPosition( 0, 0 );
	window->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	window->winSetStatus( WIN_STATUS_NO_INPUT );
}

Bool OpeningDoors_areUp( void ) { return s_doors != NULL; }

Bool OpeningDoors_takePress( void )
{
	if (!s_doors || s_doors->seconds >= OPENING_DOORS_OPEN)
		return FALSE;
	s_doors->isHurried = TRUE;
	return TRUE;
}

static void cues( Real before, Real now )
{
	static const struct { Real at; const char *name; } CUES[] =
	{
		{ OPENING_DOORS_CLOSE, "MatchBoardEveryoneReady" }, { OPENING_DOORS_SHUT, "MatchBoardDoors" }, { OPENING_DOORS_SHUT, "MatchBoardLastLetter" },
		{ OPENING_DOORS_ZERO, "MatchBoardLetter" }, { OPENING_DOORS_REFORGED, "MatchBoardLetter" }, { OPENING_DOORS_OPEN, "MatchCountDoors" }
	};
	for (size_t i = 0; i < sizeof( CUES ) / sizeof( CUES[ 0 ] ); ++i)
		if (before <= CUES[ i ].at && now > CUES[ i ].at)
			play( CUES[ i ].name );
}

void OpeningDoors_update( void )
{
	if (!s_doors)
		return;
	GameWindow *window = doorsWindow();
	if (!window)		// the engine was reset under them: a menu map that would not load
	{
		end();
		return;
	}
	window->winBringToTop();
	Doors &doors = *s_doors;
	const UnsignedInt now = Clock_Milliseconds();
	const Real step = min( ( now - doors.drawnAt ) / 1000.0f, LONGEST_STEP );
	doors.drawnAt = now;

	doors.isHurried = doors.isHurried || StartupProgress::isHurried;
	if (!doors.isMenuReady())
	{
		const Bool isMapAhead = TheGlobalData->m_pendingFile.isNotEmpty() || TheGameLogic->isLoadingMap();
		if (TheShell->getScreenCount() == 0 || isMapAhead)
			return;
		++StartupProgress::steps;
		if (++doors.menuPictures < PICTURES_OF_MENU)
			return;
		doors.loaded = 1.0f;
		StartupProgress::stage = StartupProgress::LOADED;
		return;
	}
	if (!StartupProgress::isEnded && !doors.isHurried)
		return;
	StartupProgress::stage = StartupProgress::COVERED;

	if (doors.isHurried && !doors.isShut())
	{
		doors.fading += step / OPENING_DOORS_HURRY;
		if (doors.fading >= 1.0f)
			end();
		return;
	}
	const Real before = doors.seconds;
	if (doors.isHurried)
		doors.seconds = max( doors.seconds, OPENING_DOORS_OPEN );
	doors.seconds += doors.isHurried ? step * ( OPENING_DOORS_ALL - OPENING_DOORS_OPEN ) / OPENING_DOORS_HURRY : step;
	cues( before, doors.seconds );
	if (doors.seconds >= OPENING_DOORS_ALL)
		end();
}

void OpeningDoors_updateLoad( Int percent )
{
	static const Int ALL = 100;
	if (s_doors)
	{
		s_doors->loaded = min( percent, ALL ) / (Real)ALL;
		StartupProgress::steps = s_doors->engineSteps + percent;
	}
	OpeningDoors_update();
}
