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

// FILE: OnlinePassPage.cpp ///////////////////////////////////////////////////////////////////////
//
// The battle pass's page.  See OnlinePassPage.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include <vector>

#include "Common/ThingFactory.h"
#include "GameClient/Display.h"
#include "GameClient/OnlinePass.h"
#include "GameClient/OnlinePassPage.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/Shell.h"
#include "GameClient/TouchUI.h"

using namespace OnlineWords;

enum { LEFT = 60, RIGHT = 1860, LEVELS_BEFORE_MINE = 3 };

static OnlinePass s_pass;
static Int s_first = 0;					///< the first level of the row, 0 until the server has answered
static Int s_picked = 0;				///< the skin on the stage, by its place among the pass's

static Int shownLevels( void )
{
	enum { SHOWN = 10, TOUCH_SHOWN = 6 };
	return TouchUI_enabled() ? TOUCH_SHOWN : SHOWN;
}

static void showFrom( Int level )
{
	s_first = max( 1, min( level, s_pass.levels - shownLevels() + 1 ) );
}

static Int skinCount( void )
{
	return (Int)min( s_pass.skinLevels.size(), s_pass.skinIds.size() );
}

/// the place among the pass's skins of the one that level gives, -1 for none
static Int skinAt( Int level )
{
	for (Int i = 0; i < skinCount(); ++i)
		if (s_pass.skinLevels[ i ] == level)
			return i;
	return -1;
}

static void pick( Int skin )
{
	s_picked = skin;
	const OnlinePassSkin *picked = skin >= 0 && skin < skinCount() ? onlinePassSkin( s_pass.skinIds[ skin ] ) : NULL;
	if (TouchUI_enabled())
		return;
	homeSetStage( HOME_STAGE_PASS );
	TheShell->hideBackground( picked && TheDisplay->openUnitStage( picked->unit, picked->id ) );
}

/// from the hundred at the foot: the row goes there too
static void pickAndShow( Int skin )
{
	pick( skin );
	showFrom( s_pass.skinLevels[ skin ] - LEVELS_BEFORE_MINE );
}

static void showLine( Int line )
{
	showFrom( line + 1 );
}

void onlinePassPageTurn( Int levels )
{
	if (s_first > 0)
		showFrom( s_first + levels );
}

void onlinePassPageOpen( void )
{
	s_pass = OnlinePass();
	s_first = 0;
	onlinePassPageTick();
}

void onlinePassPageTick( void )
{
	OnlineGetPass( s_pass );
	if (s_first > 0 || s_pass.levels <= 0)
		return;
	showFrom( s_pass.level - LEVELS_BEFORE_MINE );
	pick( onlinePassNextSkin( s_pass ) );
}

//-------------------------------------------------------------------------------------------------
// The cards.
//-------------------------------------------------------------------------------------------------

static Bool isFull( void )
{
	return s_pass.level >= s_pass.levels;
}

static void drawSeason( const OnlineBoard &board, Real x, Real y )
{
	enum { WIDE = 360, TALL = 200, PAD = 16, HEAD = 22, REACH = 58, GAP = 14, SECONDS_PER_DAY = 86400 };
	board.block( x, y, x + WIDE, y + TALL );
	if (s_pass.season <= 0)
		return;
	const Real left = x + PAD, right = x + WIDE - PAD;
	Real days = 0.0f;
	if (s_pass.running)
		days = board.words( right, y + HEAD, sayCount( "GUI:OnlinePassDaysLeft", s_pass.endsInSeconds / SECONDS_PER_DAY ), TEXT_HINT, UIStyle::MUTED,
			FALSE, HOME_RIGHT ) + GAP;
	board.capitals( left, y + HEAD, sayNumber( s_pass.running ? "GUI:OnlinePassSeason" : "GUI:OnlinePassSeasonOver", s_pass.season ), UIStyle::ACTIVE,
		HOME_LEFT, right - left - days );
	board.words( left, y + 54, onlinePassSeasonName( s_pass.name ), TEXT_NAME, UIStyle::INK, TRUE, HOME_LEFT, right - left );

	const ICoord2D centre = board.at( x + 76, y + 134, 0, 0 ).lo;
	onlineDiamond( centre.x, centre.y, homePx( (Real)REACH ), UIStyle::withAlpha( BLACK, 215 ), UIStyle::EDGE_LIT, (Real)homePx( 2.2f ) );
	board.words( x + 76, y + 135, number( s_pass.level ), TEXT_TITLE, UIStyle::INK, TRUE, HOME_CENTRE );
	const Real text = x + 152, room = right - text;
	board.capitals( text, y + 106, sayNumber( "GUI:OnlineLevelValue", s_pass.level ), UIStyle::MUTED, HOME_LEFT, room );
	board.bar( text, right, y + 151, isFull() ? 1 : s_pass.into, isFull() ? 1 : s_pass.need, 8 );
	if (isFull())
		return;
	board.words( text, y + 133, sayPair( "GUI:OnlineXpOf", s_pass.into, s_pass.need ), TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, room );
	if (s_pass.running)
		board.words( text, y + 176, sayPair( "GUI:OnlinePassNextAt", s_pass.need - s_pass.into, s_pass.level + 1 ), TEXT_HINT, UIStyle::MUTED, FALSE,
			HOME_LEFT, room );
}

/// "Level 40 · 3 levels to go", or that he has it; the level alone once the season is over
static UnicodeString skinStanding( Int skin )
{
	const Int level = s_pass.skinLevels[ skin ];
	const UnicodeString at = sayNumber( "GUI:OnlineLevelValue", level );
	if (level > s_pass.level && !s_pass.running)
		return at;
	return homeJoined( at, level > s_pass.level ? sayCount( "GUI:OnlinePassToGo", level - s_pass.level ) : say( "GUI:OnlinePassTaken" ) );
}

static void drawSkinCard( const OnlineBoard &board, Real x, Real y, Real wide, Real tall, Int skin, const char *head )
{
	enum { PAD = 16, HEAD = 21, PICTURE_TOP = 38, PICTURE_FOOT = 14 };
	static const Real PICTURE_SHAPE = 1.25f;
	board.block( x, y, x + wide, y + tall );
	if (skin < 0 || skin >= skinCount())
		return;
	board.head( x + PAD, y + HEAD, head, wide - 2 * PAD );
	const Real pictureTall = tall - PICTURE_TOP - PICTURE_FOOT, text = x + 2 * PAD + pictureTall * PICTURE_SHAPE, room = x + wide - PAD - text;
	const IRegion2D picture = board.at( x + PAD, y + PICTURE_TOP, text - PAD, y + tall - PICTURE_FOOT );
	onlinePassPicture( picture, s_pass.skinIds[ skin ] );
	homeEdge( picture, UIStyle::EDGE_LIT );
	if (const OnlinePassSkin *known = onlinePassSkin( s_pass.skinIds[ skin ] ))
	{
		board.words( text, y + PICTURE_TOP + 12, say( known->unitLabel ), TEXT_FIGURE, UIStyle::INK, TRUE, HOME_LEFT, room );
		board.words( text, y + PICTURE_TOP + 39, say( known->label ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, room );
	}
	board.words( text, y + tall - PICTURE_FOOT - 12, skinStanding( skin ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, room );
}

static void drawHowXp( const OnlineBoard &board, Real x, Real y, Real tall )
{
	enum { WIDE = 360, PAD = 16, HEAD = 21, FIGURE_END = 76, TEXT = 88 };
	enum { MINUTE = 10, BOT_MINUTE = 6, WIN_PERCENT = 50, FIRST_WIN = 100 };		// the server's rules (its xp.js)
	UnicodeString win( u"+" );
	win.concat( UIStyle::percentText( WIN_PERCENT ) );
	const struct { Real middle; UnicodeString figure; const char *words, *where; } rows[] = {
		{ 47, gain( MINUTE ), "GUI:OnlinePassMinute", "GUI:OnlinePassMinuteIn" }, { 89, gain( BOT_MINUTE ), "GUI:OnlinePassBotMinute", "GUI:OnlinePassBotMinuteIn" },
		{ 133, win, "GUI:OnlinePassForWin", NULL }, { 160, gain( FIRST_WIN ), "GUI:OnlinePassForFirstWin", NULL } };
	board.block( x, y, x + WIDE, y + tall );
	board.head( x + PAD, y + HEAD, "GUI:OnlinePassHowXp", WIDE - 2 * PAD );
	const Real room = WIDE - PAD - TEXT;
	for (size_t i = 0; i < ARRAY_SIZE( rows ); ++i)
	{
		board.words( x + FIGURE_END, y + rows[ i ].middle, rows[ i ].figure, TEXT_KEY, UIStyle::INK, TRUE, HOME_RIGHT );
		board.words( x + TEXT, y + rows[ i ].middle, say( rows[ i ].words ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, room );
		if (rows[ i ].where)
			board.words( x + TEXT, y + rows[ i ].middle + 19, say( rows[ i ].where ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_LEFT, room );
	}
}

/// what stands on the stage, at its foot
static void drawPicked( const OnlineBoard &board )
{
	enum { CARD_LEFT = 1460, FOOT = 676, TEXT = 1476, ROOM = 368, RARE_TALL = 156, TALL = 124, BADGE_PAD = 6, BADGE_TALL = 20, MARK = 18, MARK_ROOM = 28 };
	if (s_picked < 0 || s_picked >= skinCount())
		return;
	const OnlinePassSkin *skin = onlinePassSkin( s_pass.skinIds[ s_picked ] );
	if (skin == NULL)
		return;
	board.block( CARD_LEFT, FOOT - ( skin->isRare ? RARE_TALL : TALL ), RIGHT, FOOT );
	if (skin->isRare)
	{
		const Real wide = board.capitals( TEXT + BADGE_PAD, 542, say( "GUI:OnlinePassRare" ), UIStyle::INK );
		homeEdge( board.at( TEXT, 542 - BADGE_TALL / 2, TEXT + wide + 2 * BADGE_PAD, 542 + BADGE_TALL / 2 ), UIStyle::EDGE_LIT );
	}
	board.words( TEXT, 580, say( skin->label ), TEXT_TITLE, UIStyle::INK, TRUE, HOME_LEFT, ROOM );
	const ThingTemplate *thing = TheThingFactory->findTemplate( skin->unit, FALSE );
	board.words( TEXT, 617, thing ? homeJoined( say( skin->unitLabel ), onlineUnitArmyName( thing ) ) : say( skin->unitLabel ), TEXT_BODY, UIStyle::INK,
		FALSE, HOME_LEFT, ROOM );
	const IRegion2D mark = board.at( TEXT, 652 - MARK / 2, TEXT + MARK, 652 + MARK / 2 );
	if (s_pass.skinLevels[ s_picked ] > s_pass.level)
		homeLock( mark.lo.x, ( mark.lo.y + mark.hi.y ) / 2 );
	else
		homeMark( mark, HOME_MARK_YES, UIStyle::ACTIVE );
	board.words( TEXT + MARK_ROOM, 652, skinStanding( s_picked ), TEXT_BODY, UIStyle::INK, FALSE, HOME_LEFT, ROOM - MARK_ROOM );
}

//-------------------------------------------------------------------------------------------------
// The row of levels.
//-------------------------------------------------------------------------------------------------

static void drawReward( const OnlineBoard &board, Int level, Real left, Real top, Real right, Real foot )
{
	enum { PAD = 12, NAME_FADE = 74, HEAD_FADE = 44, XP_REACH = 28, FIFTH = 5 };
	static const Color XP_EDGE = GameMakeColor( 118, 124, 168, 255 );
	const IRegion2D box = board.at( left, top, right, foot );
	const Bool isTaken = level <= s_pass.level, isNext = s_pass.running && level == s_pass.level + 1;
	const Color ink = isTaken ? UIStyle::MUTED : UIStyle::INK;
	const Real centre = ( left + right ) / 2, room = right - left - 2 * PAD;
	const Int skin = skinAt( level );
	homeFill( box, UIStyle::withAlpha( BLACK, 150 ) );
	if (skin >= 0)
	{
		onlinePassPicture( box, s_pass.skinIds[ skin ] );
		if (isTaken)
			homeFill( box, UIStyle::withAlpha( BLACK, 128 ) );
		homeFade( board.at( left, foot - NAME_FADE, right, foot ), 0, 235, FALSE );
		homeFade( board.at( left, top, right, top + HEAD_FADE ), 170, 0, FALSE );
		if (const OnlinePassSkin *known = onlinePassSkin( s_pass.skinIds[ skin ] ))
		{
			board.words( left + PAD, foot - 38, say( known->unitLabel ), TEXT_KEY, UIStyle::INK, TRUE, HOME_LEFT, room );
			board.words( left + PAD, foot - 15, say( known->label ), TEXT_HINT, UIStyle::INK, FALSE, HOME_LEFT, room );
		}
		homeCell( board.pane, box, pick, skin );
	}
	else
	{
		const ICoord2D middle = board.at( centre, top + 76, 0, 0 ).lo;
		onlineDiamond( middle.x, middle.y, homePx( (Real)XP_REACH ), 0, isTaken ? UIStyle::MUTED : XP_EDGE, (Real)homePx( 2.0f ) );
		board.words( centre, top + 77, UnicodeString( u"XP" ), TEXT_BODY, ink, TRUE, HOME_CENTRE );
		board.words( centre, foot - 38, gain( level % FIFTH ? s_pass.levelXp : s_pass.fifthXp ), TEXT_FIGURE, ink, TRUE, HOME_CENTRE );
		board.words( centre, foot - 14, say( "GUI:OnlinePassProfileXp" ), TEXT_HINT, UIStyle::MUTED, FALSE, HOME_CENTRE, room );
	}
	const Bool isPicked = skin >= 0 && skin == s_picked, isLit = isNext || ( skin >= 0 && homeHovered( board.pane, box ) );
	homeEdge( box, isPicked ? UIStyle::ACTIVE : isLit ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	if (isPicked || isNext)
		homeEdge( board.at( left + 1, top + 1, right - 1, foot - 1 ), isPicked ? UIStyle::ACTIVE : UIStyle::EDGE_LIT );

	const Real numberWide = board.words( left + PAD, top + 20, number( level ), TEXT_FIGURE, ink, TRUE );
	if (isTaken)
	{
		board.tick( right - 8, top + 10 );
		board.words( right - 34, top + 20, say( "GUI:OnlinePassTaken" ), TEXT_LABEL, UIStyle::MUTED, FALSE, HOME_RIGHT, room - numberWide - 30 );
	}
	else if (isNext)
		board.words( right - PAD, top + 20, sayNumber( "GUI:OnlinePassXpToGo", s_pass.need - s_pass.into ), TEXT_LABEL, UIStyle::EDGE_LIT, TRUE,
			HOME_RIGHT, room - numberWide - 8 );
}

static void step( Int levels )
{
	onlinePassPageTurn( levels );
}

static void drawStepKey( const OnlineBoard &board, Real left, Real top, HomeMark mark, Int levels, Bool enabled )
{
	enum { WIDE = 36, TALL = 30 };
	const IRegion2D at = board.at( left, top, left + WIDE, top + TALL );
	homeKey( board.pane, at, UnicodeString::TheEmptyString, step, levels, enabled );
	homeMark( at, mark, enabled ? UIStyle::INK : UIStyle::MUTED );
}

/// where I stand on the line, in gold: what is mine is, in every list
static void drawMine( const OnlineBoard &board, Real x, Real line, Real wordsFrom )
{
	enum { HALF = 8, TOP = 18, TIP = 5, WORDS_UP = 31 };
	std::vector<ICoord2D> corners;
	corners.push_back( board.at( x - HALF, line - TOP, 0, 0 ).lo );
	corners.push_back( board.at( x + HALF, line - TOP, 0, 0 ).lo );
	corners.push_back( board.at( x, line - TIP, 0, 0 ).lo );
	homeArea( corners, UIStyle::GOLD );
	const UnicodeString words = sayPair( "GUI:OnlineXpOf", s_pass.into, s_pass.need );
	const Real half = homeUnits( homeWidth( words, homeFont( TEXT_HINT, TRUE ) ) ) / 2;
	if (!isFull() && x - half > wordsFrom)
		board.words( min( x, RIGHT - half ), line - WORDS_UP, words, TEXT_HINT, UIStyle::GOLD, TRUE, HOME_CENTRE );
}

/// the line with a node for every level shown, and under each what it gives; end is where the row stops at the right
static void drawTrack( const OnlineBoard &board, Real line, Real end, Bool hasHead )
{
	enum { HEAD_UP = 40, KEYS_UP = 55, CELL_TOP = 22, CELL_FOOT = 182, NODE = 11, MINE_IN = 8 };
	static const Real GAP = 8.8f;
	static const Color NODE_EDGE = GameMakeColor( 118, 124, 168, 255 );
	const Int shown = min( shownLevels(), s_pass.levels ), last = s_first + shown - 1;
	const Real pitch = ( end - LEFT + GAP ) / shownLevels(), across = pitch - GAP;
	Real headWide = 0.0f;
	if (hasHead)
	{
		headWide = board.capitals( LEFT, line - HEAD_UP, sayPair( "GUI:OnlinePassLevels", s_first, last ), UIStyle::INK ) + NODE;
		drawStepKey( board, 1784, line - KEYS_UP, HOME_MARK_BACK, -shown, s_first > 1 );
		drawStepKey( board, 1824, line - KEYS_UP, HOME_MARK_CLOSED, shown, last < s_pass.levels );
	}
	const Real share = s_pass.need > 0 && !isFull() ? s_pass.into / (Real)s_pass.need : 0.0f;
	const Real mine = LEFT + ( s_pass.level + share - s_first ) * pitch + across / 2;
	homeFill( board.at( LEFT, line - 2, end, line + 2 ), UIStyle::FRAME );
	if (mine > LEFT)
	{
		const IRegion2D done = board.at( LEFT, line - 2, min( mine, end ), line + 2 );
		UIStyle::litLine( done.lo.x, done.lo.y, done.hi.x - done.lo.x, done.hi.y - done.lo.y, UIStyle::EDGE_LIT );
	}
	for (Int level = s_first; level <= last; ++level)
	{
		const Real left = LEFT + ( level - s_first ) * pitch;
		const Bool isDone = level <= s_pass.level;
		const IRegion2D node = board.at( left + across / 2 - NODE, line - NODE, left + across / 2 + NODE, line + NODE );
		onlineDiamond( ( node.lo.x + node.hi.x ) / 2, ( node.lo.y + node.hi.y ) / 2, ( node.hi.x - node.lo.x ) / 2, isDone ? UIStyle::EDGE_LIT : BLACK,
			isDone ? UIStyle::EDGE_LIT : NODE_EDGE, (Real)homePx( 2.0f ) );
		if (isDone)
			homeMark( node, HOME_MARK_YES, BLACK, 0.8f );
		drawReward( board, level, left, line + CELL_TOP, left + across, line + CELL_FOOT );
	}
	if (mine <= end && ( mine > LEFT || s_first == 1 ))
		drawMine( board, max( mine, (Real)( LEFT + MINE_IN ) ), line, LEFT + headWide );
}

/// all the levels with their skins: a click puts one on the stage, a drag along the bar moves the row
static void drawWhole( const OnlineBoard &board, Real end, Real foot )
{
	enum { TOP = 948, PAD = 16, CELL_WIDE = 72, CELL_TALL = 52, NUMBER = 34, NUMBER_GAP = 8, BAR_UP = 13, BAR = 4, WINDOW_UP = 5, WINDOW_FOOT = 9 };
	const IRegion2D box = board.at( LEFT, TOP, end, foot );
	homeBox( box );
	const Real left = LEFT + PAD, right = end - PAD, bar = foot - BAR_UP;
	const Int count = skinCount();
	const Real pitch = ( right - left ) / max( 1, count );
	const Bool hasNumbers = pitch >= CELL_WIDE + NUMBER + NUMBER_GAP;
	const Real wide = min( (Real)CELL_WIDE, pitch - NUMBER_GAP ), tall = wide * CELL_TALL / CELL_WIDE;
	for (Int i = 0; i < count; ++i)
	{
		const Int level = s_pass.skinLevels[ i ];
		const Real x = left + ( right - left ) * level / s_pass.levels, top = TOP + 6;
		const IRegion2D cell = board.at( x - wide, top, x, top + tall );
		const Bool isTaken = level <= s_pass.level, isPicked = i == s_picked;
		onlinePassPicture( cell, s_pass.skinIds[ i ] );
		if (isTaken)
			homeFill( cell, UIStyle::withAlpha( BLACK, 128 ) );
		const Bool isLit = i == onlinePassNextSkin( s_pass ) || homeHovered( board.pane, cell );
		homeEdge( cell, isPicked ? UIStyle::ACTIVE : isLit ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		if (isPicked)
			homeEdge( board.at( x - wide + 1, top + 1, x - 1, top + tall - 1 ), UIStyle::ACTIVE );
		if (hasNumbers)
			board.words( x - wide - NUMBER_GAP, top + tall / 2, number( level ), TEXT_BODY, isTaken ? UIStyle::MUTED : UIStyle::INK, TRUE, HOME_RIGHT );
		if (isTaken)
			board.tick( x - 2, top + 2 );
		homeCell( board.pane, cell, pickAndShow, i );
	}
	const Int shown = min( shownLevels(), s_pass.levels );
	const Real each = ( right - left ) / s_pass.levels;
	board.bar( left, right, bar - BAR / 2, s_pass.need > 0 ? s_pass.level * s_pass.need + s_pass.into : s_pass.level, s_pass.levels * max( 1, s_pass.need ), BAR );
	const IRegion2D window = board.at( left + ( s_first - 1 ) * each, bar - WINDOW_UP, left + ( s_first - 1 + shown ) * each, bar + WINDOW_FOOT );
	homeFill( window, UIStyle::withAlpha( UIStyle::INK, 40 ) );
	homeEdge( window, UIStyle::INK );
	homeTrack( board.at( left, bar - WINDOW_UP, right, bar + WINDOW_FOOT ), shown, s_pass.levels, board.pane, showLine );
}

/// the drawing with this point of it at a corner of the screen's board
static OnlineBoard standAt( const OnlineBoard &board, Int x, Int y, Int screenTop )
{
	OnlineBoard stood = board;
	const IRegion2D corner = homeRect( LEFT, screenTop, 0, 0 );
	stood.zero.lo.x = corner.lo.x - homePx( (Real)x );
	stood.zero.lo.y = corner.lo.y - homePx( (Real)y );
	return stood;
}

void onlinePassPageDraw( const OnlineBoard &board )
{
	enum { TOP = 130, TOUCH_TOP = 126, TOUCH_FOOT = 916, TOUCH_WIDE = 1200, TOUCH_CARD = 200, TOUCH_LINE = 384, TOUCH_WHOLE = 760 };
	const Bool isKnown = s_first > 0;
	const Int next = isKnown ? onlinePassNextSkin( s_pass ) : -1;
	if (TouchUI_enabled())
	{
		// no stage on a phone: the skin picked takes the next one's card
		const OnlineBoard page = standAt( board, LEFT, TOP, TOUCH_TOP );
		drawSeason( page, LEFT, TOP );
		drawSkinCard( page, 432, TOP, 456, TOUCH_CARD, s_picked, s_picked == next ? "GUI:OnlinePassNextSkin" : "GUI:OnlineSkinsButton" );
		drawHowXp( page, 900, TOP, TOUCH_CARD );
		if (!isKnown)
			return;
		drawTrack( page, TOUCH_LINE, LEFT + TOUCH_WIDE, FALSE );
		drawWhole( standAt( board, LEFT, 948, TOUCH_FOOT ), LEFT + TOUCH_WHOLE, 948 + 74 );
		return;
	}
	drawSeason( board, LEFT, TOP );
	drawSkinCard( board, LEFT, 342, 360, 140, next, "GUI:OnlinePassNextSkin" );
	drawHowXp( board, LEFT, 494, 182 );
	if (!isKnown)
		return;
	drawPicked( board );
	drawTrack( board, 752, RIGHT, TRUE );
	drawWhole( board, 1440, 1028 );
}
