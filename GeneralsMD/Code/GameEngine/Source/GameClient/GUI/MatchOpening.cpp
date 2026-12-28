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
// FILE: MatchOpening.cpp /////////////////////////////////////////////////////////////////////////
// The first seconds of a match (MatchOpening.h): a satellite's grey feed of the base, five looks cut one to the next, and
// one cut from the last of them to the game.  Everything on it is flat and either there or not: nothing glows, fades or
// slides.  Seconds count from the doors' first move, which is the first held frame; MatchBoardLayout.h has the looks.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Lib/Clock.h"

#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Display.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/MatchOpening.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

using BoardMotion::faded;
using UIStyle::through;

static const char WINDOW_NAME[] = "MatchOpening.wnd:Opening";
static const char FEED_FACE[] = "Consolas";		///< every figure as wide as the next: a reading that runs does not jump
static const Color INK = GameMakeColor( 228, 229, 218, 255 );
static const Real PICTURES_A_SECOND = 60.0f;	///< what the feed's own pictures are counted in, whatever the screen draws
static const Real TYPES_FROM = 0.5f, TYPES_FOR = 0.7f;
static const Real FEED_HEARD = 0.3f;
static const Real RADIO_LATER = 0.27f;				///< after the last second: the player's general is on the radio

struct Opening
{
	std::unique_ptr< MatchBoard > board;
	Int frames;							///< the hold, 0 for a match that starts at once
	Int framesPerSecond;
	Real seconds;
	UnsignedInt drawnAt;		///< the wall clock at the last picture, 0 before the first
	Bool isFlown;						///< the picture is the feed's; an observer has only the figure
	Bool isBarUp;
	Coord3D base;						///< what the camera comes down to
	Coord3D target;					///< what the feed has in its middle: the command centre, the base without one
	UnicodeString place;		///< "TWILIGHT FLAME / 2V2"
	AsciiString radio;
	AudioHandle feed;
	Real begun( void ) const { return (Real)MATCH_OPENING_SECONDS; }
	Bool isCounted( void ) const { return frames > 0; }
	Real ends( void ) const { return isCounted() ? begun() + RADIO_LATER : MATCH_BOARD_DOORS; }
	/// how many pictures the look has stood
	Int picture( Int look ) const { return REAL_TO_INT_FLOOR( ( seconds - MatchOpening_beat( look ) ) * PICTURES_A_SECOND ); }
	Int typed( Real at ) const { return REAL_TO_INT( place.getLength() * through( at, TYPES_FROM, TYPES_FOR ) ); }
};
static std::unique_ptr< Opening > s_opening;

static AudioHandle play( const AsciiString &name )
{
	AudioEventRTS sound( name );
	return TheAudio->addAudioEvent( &sound );
}

static GameWindow *openingWindow( void )
{
	return TheWindowManager->winGetWindowFromId( NULL, (Int)TheNameKeyGenerator->nameToKey( AsciiString( WINDOW_NAME ) ) );
}

/// the view's picture turned grey, or the game's own
static void showFeed( Bool isFeed )
{
	TheTacticalView->setViewFilterMode( isFeed ? FM_VIEW_BW_FEED : FM_VIEW_DEFAULT );
	TheTacticalView->setViewFilter( isFeed ? FT_VIEW_BW_FILTER : FT_VIEW_DEFAULT );
	TheTacticalView->setFilterTear( 0, -1 );
	if (isFeed)
		TheTacticalView->setFadeParameters( 0, 1 );
}

//-------------------------------------------------------------------------------------------------
// The picture.
//-------------------------------------------------------------------------------------------------
/// a grid lying at the base's height, not on the ground: what nobody has seen yet stays flat
static void drawGround( const BoardPaint &paint, const Coord3D &base )
{
	enum { LINES = 25 };
	static const Real APART = 150.0f, THICK = 1.5f;
	static const Color GRID = GameMakeColor( 214, 220, 196, 43 );
	Coord2D pixels[ LINES ][ LINES ];
	Bool isSeen[ LINES ][ LINES ];
	for (Int row = 0; row < LINES; ++row)
	{
		for (Int column = 0; column < LINES; ++column)
		{
			Coord3D place = base;
			place.x += ( column - LINES / 2 ) * APART;
			place.y += ( row - LINES / 2 ) * APART;
			Real pixelsPerUnit;
			isSeen[ row ][ column ] = TheTacticalView->worldToScreenScaled( place, &pixels[ row ][ column ], &pixelsPerUnit );
		}
	}
	const Real half = max( 1.0f, THICK * paint.scale() ) / 2;
	std::vector< Display::ImageCorner > triangles;
	const auto join = [ & ]( Int row, Int column, Int toRow, Int toColumn )
	{
		if (toRow >= LINES || toColumn >= LINES || !isSeen[ row ][ column ] || !isSeen[ toRow ][ toColumn ])
			return;
		const Coord2D &from = pixels[ row ][ column ], &to = pixels[ toRow ][ toColumn ];
		const Real length = hypotf( to.x - from.x, to.y - from.y );
		if (length <= 0.0f)
			return;
		const Real across = -( to.y - from.y ) / length * half, down = ( to.x - from.x ) / length * half;
		const Display::ImageCorner corners[] =
		{
			{ from.x - across, from.y - down, 0.0f, 0.0f, GRID }, { to.x - across, to.y - down, 0.0f, 0.0f, GRID },
			{ to.x + across, to.y + down, 0.0f, 0.0f, GRID }, { from.x + across, from.y + down, 0.0f, 0.0f, GRID }
		};
		static const Int ORDER[] = { 0, 1, 2, 0, 2, 3 };
		for (Int corner : ORDER)
			triangles.push_back( corners[ corner ] );
	};
	for (Int row = 0; row < LINES; ++row)
	{
		for (Int column = 0; column < LINES; ++column)
		{
			join( row, column, row, column + 1 );
			join( row, column, row + 1, column );
		}
	}
	TheDisplay->drawImageTriangles( NULL, triangles );
}

/// what a bad line does to a picture: snow that never stands still, the tube's lines, the dark at its edge
static void drawStatic( const BoardPaint &paint, Real seconds )
{
	static const Real SNOW = 1024.0f, SNOWS_A_SECOND = 30.0f, LINES = 64.0f;
	const BoardBox &screen = paint.screen();
	const UnsignedInt scattered = ( (UnsignedInt)( seconds * SNOWS_A_SECOND ) + 1 ) * 2654435761u;
	const Real fromX = screen.left - (Real)( scattered >> 22 ), fromY = screen.top - (Real)( ( scattered >> 10 ) & 1023 );
	const Image *snow = TheMappedImageCollection->findImageByName( "MatchNoise" );
	for (Real y = fromY; y < screen.bottom; y += SNOW)
		for (Real x = fromX; x < screen.right; x += SNOW)
			paint.picture( snow, boardBox( x, y, x + SNOW, y + SNOW ) );
	const Image *lines = TheMappedImageCollection->findImageByName( "MatchScan" );
	for (Real y = screen.top; y < screen.bottom; y += LINES)
		paint.picture( lines, boardBox( screen.left, y, screen.right, y + LINES ) );
	paint.picture( TheMappedImageCollection->findImageByName( "MatchEdge" ), screen );
}

/// a box's four corners
static void drawBrackets( const BoardPaint &paint, const BoardBox &box, Real arm, Real thick )
{
	for (Int each = 0; each < 4; ++each)
	{
		const Bool isRight = each & 1, isLow = each & 2;
		const Real x = isRight ? box.right - thick : box.left, y = isLow ? box.bottom - thick : box.top;
		const Real armX = isRight ? box.right - arm : box.left, armY = isLow ? box.bottom - arm : box.top;
		paint.fill( boardBox( armX, y, armX + arm, y + thick ), INK );
		paint.fill( boardBox( x, armY, x + thick, armY + arm ), INK );
	}
}

/// words of the feed on a baseline; how wide they stand
static Real drawReading( const BoardPaint &paint, Real x, Real baseline, const UnicodeString &text, Int size, Color color, HomeAlign align = HOME_LEFT )
{
	static const Real UNDER_MIDDLE = 0.334f;		///< the face's baseline under its line's middle, of its size
	GameFont *font = TheFontLibrary->getFont( FEED_FACE,
		UIStyle::menuFontPoints( UIStyle::menuTextPixels( size, TheDisplay->getWidth(), TheDisplay->getHeight() ) ), TRUE );
	return homeWords( text, font, paint.pixelsX( x ), paint.pixelsY( baseline - UNDER_MIDDLE * size ), color, align ) / paint.scale();
}

/// brackets that close on the middle of the screen at every cut, blink and stand
static void drawTarget( const BoardPaint &paint, Int picture )
{
	static const Real WIDE = 580.0f, TALL = 600.0f, FROM = 180.0f, CLOSES = 5.0f, BLINKS = 30.0f, THICK = 4.0f, ARM = 60.0f;
	enum { BLINK = 4 };
	if (picture >= CLOSES && picture < BLINKS && picture / BLINK % 2)
		return;
	const BoardBox &screen = paint.screen();
	const Real open = FROM * max( 0.0f, 1.0f - picture / CLOSES );
	drawBrackets( paint, boardAround( screen.middleX(), screen.middleY(), WIDE + open, TALL + open ), ARM, THICK );
}

/// how high the camera stands, on a ruler and in figures
static void drawReadings( const BoardPaint &paint, const BoardBox &frame, const Opening &opening )
{
	static const Real RULER_TOP = 260.0f, RULER_TALL = 560.0f, APART = 14.0f, SHORT = 10.0f, LONG = 24.0f, THICK = 3.0f;
	static const Real HIGHEST = 4.9f, METRES = 832.0f, SOUTH = 229.0f, OWN_PITCH = 37.5f, PITCHES = 50.5f;
	enum { MARKS = 41, LONG_EVERY = 5, ALTITUDE = 34, HEADING = 28 };
	const MatchOpeningCamera camera = MatchOpening_camera( opening.seconds );
	const Real ruler = frame.right - 22.0f;
	for (Int mark = 0; mark < MARKS; ++mark)
	{
		const Real y = RULER_TOP + mark * APART;
		paint.fill( boardBox( ruler - ( mark % LONG_EVERY ? SHORT : LONG ), y, ruler, y + THICK ), INK );
	}
	const Real high = RULER_TOP + RULER_TALL * ( 1.0f - ( camera.distance - 1.0f ) / ( HIGHEST - 1.0f ) );
	paint.fill( boardBox( ruler - 74.0f, high - 4.0f, ruler - 34.0f, high + 5.0f ), INK );
	UnicodeString words;
	words.format( u"ALT %04d M", REAL_TO_INT( camera.distance * METRES ) );
	drawReading( paint, frame.right - 92.0f, frame.top + 36.0f, words, ALTITUDE, INK, HOME_RIGHT );
	words.format( u"AZ %03d  EL %02d", REAL_TO_INT( SOUTH + camera.yaw ), REAL_TO_INT( OWN_PITCH + PITCHES * camera.pitch ) );
	drawReading( paint, frame.right - 92.0f, frame.top + 78.0f, words, HEADING, faded( INK, 0.7f ), HOME_RIGHT );
}

/// the map and the match, typed
static void drawPlace( const BoardPaint &paint, const BoardBox &frame, const Opening &opening )
{
	static const Real BLINKS_A_SECOND = 4.0f, CURSOR_WIDE = 16.0f, CURSOR_TALL = 26.0f;
	enum { SIZE = 30 };
	const Int typed = opening.typed( opening.seconds );
	UnicodeString words;
	for (Int letter = 0; letter < typed; ++letter)
		words.concat( opening.place.getCharAt( letter ) );
	const Real x = frame.left + 116.0f, baseline = frame.bottom - 14.0f;
	const Real wide = typed ? drawReading( paint, x, baseline, words, SIZE, INK ) + 6.0f : 0.0f;
	if (REAL_TO_INT( opening.seconds * BLINKS_A_SECOND ) % 2 == 0)
		paint.fill( boardBox( x + wide, baseline + 3.0f - CURSOR_TALL, x + wide + CURSOR_WIDE, baseline + 3.0f ), INK );
}

static void drawFeed( const BoardPaint &paint, const Opening &opening )
{
	static const Real INSET = 60.0f, ARM = 96.0f, THICK = 5.0f;
	static const Color TORN = GameMakeColor( 228, 232, 214, 255 );
	const BoardBox &screen = paint.screen();
	const Int look = MatchOpening_look( opening.seconds ), picture = opening.picture( max( look, 0 ) );
	drawGround( paint, opening.base );
	drawStatic( paint, opening.seconds );
	paint.fill( screen, faded( TORN, MatchOpening_tearWhite( picture ) ) );
	const BoardBox frame = boardBox( screen.left + INSET, screen.top + INSET, screen.right - INSET, screen.bottom - INSET );
	drawBrackets( paint, frame, ARM, THICK );
	drawReadings( paint, frame, opening );
	drawPlace( paint, frame, opening );
	if (look >= 0)
		drawTarget( paint, picture );
}

/** Five, four, three, two, one in the middle of the screen: at its full size on the picture it comes, gone on the picture
	* the next one does.  The middle of a figure's picture is the middle of its ink, so the 1 does not lean either. */
static void drawCount( const BoardPaint &paint, const Opening &opening )
{
	static const Real SIZE = 512.0f, SHADOW = 9.0f, PLATE_MARGIN = 96.0f, PLATE_TALL = 500.0f;
	static const Real INK_WIDE[ MATCH_OPENING_SECONDS ] = { 320.0f, 371.0f, 320.0f, 321.0f, 202.0f };		///< from five down
	static const Real BOXES_WIDE = 362.0f, BOXES_UNDER = 262.0f, BOX_WIDE = 66.0f, BOX_TALL = 16.0f, BOX_APART = 74.0f, BOX_RIM = 4.0f, SPENT = 0.2f;
	static const Color SHADE = GameMakeColor( 8, 9, 7, 217 ), DARK = GameMakeColor( 11, 12, 10, 255 ), LAMP = GameMakeColor( 194, 58, 36, 255 );
	static const Color BEHIND_BOXES = GameMakeColor( 8, 9, 7, 179 );
	enum { FIRST_INVERTED = 1, LAST_INVERTED = 2, CLOCK = 34 };
	const Real edge = paint.screen().left, top = paint.screen().top, middleX = paint.screen().middleX(), middleY = paint.screen().middleY();
	const Int look = max( MatchOpening_look( opening.seconds ), 0 ), left = MATCH_OPENING_SECONDS - look;

	UnicodeString words;
	words.format( u"T-%02d", left );
	drawReading( paint, edge + 216.0f, top + 96.0f, words, CLOCK, INK );
	if (opening.seconds - REAL_TO_INT_FLOOR( opening.seconds ) < 0.5f)
		paint.fill( boardBox( edge + 176.0f, top + 72.0f, edge + 200.0f, top + 96.0f ), LAMP );
	if (opening.seconds < MATCH_OPENING_FIRST)
		return;

	AsciiString name;
	name.format( "MatchFigure%d", left );
	const Image *figure = TheMappedImageCollection->findImageByName( name );
	const Int picture = opening.picture( look );
	const Bool isInverted = picture >= FIRST_INVERTED && picture <= LAST_INVERTED;
	if (isInverted)
		paint.fill( boardAround( middleX, middleY, INK_WIDE[ look ] + PLATE_MARGIN, PLATE_TALL ), INK );
	else
		paint.picture( figure, boardAround( middleX + SHADOW, middleY + SHADOW, SIZE, SIZE ), SHADE );
	paint.picture( figure, boardAround( middleX, middleY, SIZE, SIZE ), isInverted ? DARK : INK );
	const Real boxesLeft = middleX - BOXES_WIDE / 2, boxesTop = middleY + BOXES_UNDER;
	paint.fill( boardBox( boxesLeft - BOX_RIM, boxesTop - BOX_RIM, boxesLeft + BOXES_WIDE + BOX_RIM, boxesTop + BOX_TALL + BOX_RIM ), BEHIND_BOXES );
	for (Int box = 0; box < MATCH_OPENING_SECONDS; ++box)
	{
		const Real x = boxesLeft + box * BOX_APART;
		paint.fill( boardBox( x, boxesTop, x + BOX_WIDE, boxesTop + BOX_TALL ), box < left ? INK : faded( INK, SPENT ) );
	}
}

static void drawOpening( GameWindow *, WinInstanceData * )
{
	if (!s_opening)
		return;
	static const Color CUT = GameMakeColor( 232, 234, 222, 153 );
	const Opening &opening = *s_opening;
	const Real since = opening.seconds - opening.begun();
	const BoardPaint paint;
	if (opening.isCounted() && since < 0.0f)
	{
		if (opening.isFlown)
			drawFeed( paint, opening );
		drawCount( paint, opening );
	}
	else if (opening.isFlown && since < MATCH_OPENING_FLASH)
		paint.fill( paint.screen(), CUT );
	if (opening.seconds < MATCH_BOARD_DOORS)
		opening.board->drawDoors( MatchBoard_openingGap( opening.seconds / MATCH_BOARD_DOORS ) );
}

//-------------------------------------------------------------------------------------------------
// The run.
//-------------------------------------------------------------------------------------------------
Bool MatchOpening_hidesPanels( void )
{
	return s_opening && !s_opening->isBarUp;
}

/// the player's own view, in the game's own colours
static void landCamera( void )
{
	TheTacticalView->setOpeningFlight( 1.0f, 0.0f, 0.0f, 0.0f, s_opening->target, 0.0f );
	showFeed( FALSE );
}

void MatchOpening_end( void )
{
	if (!s_opening)
		return;
	if (GameWindow *window = openingWindow())
		TheWindowManager->winDestroy( window );
	TheAudio->removeAudioEvent( s_opening->feed );
	if (s_opening->isFlown && !s_opening->isBarUp)
		landCamera();
	s_opening.reset();
}

void MatchOpening_begin( std::unique_ptr< MatchBoard > board )
{
	MatchOpening_end();
	Player *local = ThePlayerList->getLocalPlayer();
	s_opening.reset( NEW Opening );
	Opening &opening = *s_opening;
	opening.board = std::move( board );
	opening.frames = TheGameLogic->isInReplayGame() ? 0 : TheGameLogic->getOpeningHold();
	opening.framesPerSecond = max( 1, opening.frames / MATCH_OPENING_SECONDS );
	opening.seconds = 0.0f;
	opening.drawnAt = 0;
	opening.isFlown = opening.isCounted() && !local->isPlayerObserver();
	opening.isBarUp = !opening.isCounted();
	opening.feed = AHSV_NoSound;
	TheTacticalView->getPosition( &opening.base );
	opening.base.z = TheTerrainLogic->getGroundHeight( opening.base.x, opening.base.y );
	const Object *centre = local->findNaturalCommandCenter();
	opening.target = centre ? *centre->getPosition() : opening.base;
	const MatchBoardMatch &match = opening.board->match();
	opening.place = UIStyle::nameCapitals( match.title );
	if (!match.subtitle.isEmpty())
	{
		opening.place.concat( u" / " );
		opening.place.concat( UIStyle::capitals( match.subtitle ) );
	}
	opening.radio.format( "MatchCountRadio%s", UIStyle::gamesArmy( local->getPlayerTemplate() ).str() );

	GameWindow *window = homeMakePane( NULL, WINDOW_NAME, GameWinDefaultSystem, drawOpening, NULL );
	window->winSetPosition( 0, 0 );
	window->winSetSize( TheDisplay->getWidth(), TheDisplay->getHeight() );
	window->winSetStatus( WIN_STATUS_NO_INPUT );
	window->winBringToTop();
	if (!opening.isBarUp)
		HideControlBar( TRUE );
	if (opening.isFlown)
		showFeed( TRUE );
	play( "MatchCountDoors" );
	MatchOpening_update();
}

static void cues( Opening &opening, Real before )
{
	static const char *const BLOWS[ MATCH_OPENING_SECONDS ] = { "MatchCountFive", "MatchCountFour", "MatchCountThree", "MatchCountTwo", "MatchCountOne" };
	const auto passes = [ & ]( Real at ) { return before < at && opening.seconds >= at; };
	for (Int look = 0; look < MATCH_OPENING_SECONDS; ++look)
		if (passes( MatchOpening_beat( look ) ))
			play( BLOWS[ look ] );
	if (passes( opening.begun() ))
		play( "MatchCountStart" );
	if (!opening.isFlown)
		return;
	if (passes( FEED_HEARD ))
		opening.feed = play( "MatchCountFeed" );
	if (opening.typed( opening.seconds ) > opening.typed( before ))
		play( "MatchCountLetter" );
	if (passes( MATCH_OPENING_DIVE ))
		play( "MatchCountDive" );
	if (passes( opening.begun() + RADIO_LATER ) && TheAudio->findAudioEventInfo( opening.radio ))
		play( opening.radio );
}

/** The wall clock, never further from the held frames than a few pictures: a stall on the network holds the figure as it
	* holds the match, and the match starts on the picture that says so. */
static Real openingSeconds( const Opening &opening, Real passed )
{
	static const Real AHEAD = 0.10f, BEHIND = 0.05f;
	const Real wall = opening.seconds + passed;
	const Int left = TheGameLogic->getOpeningHold();
	if (!opening.isCounted() || left <= 0)
		return max( wall, opening.isCounted() ? opening.begun() : 0.0f );
	const Real held = (Real)( opening.frames - left ) / opening.framesPerSecond;
	return max( opening.seconds, min( min( max( wall, held - BEHIND ), held + AHEAD ), opening.begun() - 0.001f ) );
}

/// one cut: the feed is gone, the bar is there and the ground still shakes
static void showGame( Opening &opening )
{
	opening.isBarUp = TRUE;
	ShowControlBar( TRUE );
	if (!opening.isFlown)
		return;
	landCamera();
	TheTacticalView->shake( &opening.base, View::SHAKE_STRONG );
}

void MatchOpening_update( void )
{
	if (!s_opening)
		return;
	Opening &opening = *s_opening;
	const UnsignedInt now = Clock_Milliseconds();
	const Real before = opening.seconds;
	opening.seconds = openingSeconds( opening, opening.drawnAt == 0 ? 0.0f : min( ( now - opening.drawnAt ) / 1000.0f, MATCH_BOARD_LONGEST_STEP * 2 ) );
	opening.drawnAt = now;
	if (opening.isCounted())
		cues( opening, before );
	if (!opening.isBarUp && opening.seconds >= opening.begun())
		showGame( opening );
	else if (opening.isFlown && !opening.isBarUp)
	{
		const MatchOpeningCamera camera = MatchOpening_camera( opening.seconds );
		TheTacticalView->setOpeningFlight( camera.distance, camera.pitch, DEG_TO_RADF( camera.yaw ), DEG_TO_RADF( camera.roll ), opening.target, camera.aim );
		const Int look = MatchOpening_look( opening.seconds );
		TheTacticalView->setFilterTear( look, look < 0 ? -1 : opening.picture( look ) );
	}
	if (opening.seconds >= opening.ends())
		MatchOpening_end();
}
