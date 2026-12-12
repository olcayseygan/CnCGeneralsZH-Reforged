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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GeneralsExpPoints.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Oct 2002
//
//	Filename: 	GeneralsExpPoints.cpp
//
//	author:		Chris Huybregts
//	
//	purpose:	File used to populate/update/show/hide the generals exp screen
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "GameClient/ControlBar.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/ControlBar.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBarSidebar.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/Image.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Lib/Clock.h"
#include <algorithm>
#include <map>
//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

/// under touch a point is bought in two taps on the same cameo, as the number keys buy in two presses:
/// this is the cameo the first one marked, NULL for none
static GameWindow *theArmedCameo = NULL;

/// under touch the screen is a page of its own on the menus' sheet (TouchBox): its title and BACK held down
static DisplayString *theSheetTitle = NULL;
static Bool theBackDown = FALSE;

//-----------------------------------------------------------------------------
/* The touch page (the owner, 2026-12-05: "design the promotion screen for mobile").  The window covers
	 the screen and draws everything itself in dp on the sheet; its cameo and talent buttons stand off
	 screen and stay what they are on the desktop, the state the control bar keeps and the path a
	 purchase goes by.  The bar carries the rank and the points; the body scrolls by finger with momentum
	 through the three tiers of powers (rank 1, 3 and 5; the rank 3 tier a chain to a row) and the five
	 talent pairs; a tap selects a card and names it in the key row, and only BUY or PICK there buys. */
//-----------------------------------------------------------------------------
namespace
{

enum CardState { CARD_BOUGHT, CARD_OPEN, CARD_SHORT, CARD_LOCKED, CARD_RANK, CARD_REJECTED };

struct PageCard
{
	IRegion2D box;					///< as drawn, clipped to the view
	GameWindow *window;			///< the desktop button it stands for
};

struct Page
{
	std::vector< DisplayString * > strings;
	size_t used;
	std::vector< PageCard > cards;
	GameWindow *selected;
	Bool talentSelected;
	Real scroll;						///< pixels the content is pulled up
	Int contentHeight;
	IRegion2D view;
	Bool shown;
	Bool down, dragging, buyDown;
	ICoord2D start;
	Int lastY, sampleY;
	UnsignedInt sampleMs, lastMoveMs, flingMs;
	Real velocity;					///< pixels a millisecond, positive pulls the content up
	Bool flinging;
};

Page thePage;

/// each child's place in the desktop window, taken before the page parks it: the powers' grid is read off it
std::map< GameWindow *, ICoord2D > theDesktopAt;

const Real FLING_MIN_DP_PER_MS = 0.15f;		///< GameWindowManager's list fling, so both feel alike
const Real FLING_STOP_DP_PER_MS = 0.02f;
const Real FLING_DECAY_MS = 325.0f;
const UnsignedInt FLING_LATE_MS = 80;
const Real CARD_DP = 64.0f;
const Color OPEN_INK = GameMakeColor( 0, 227, 255, 255 );		///< the menu's cyan: buyable now
const Color LEVEL_PLATE = GameMakeColor( 0, 0, 0, 200 );		///< under a card's level numeral

Int px( Real dp ) { return TouchUI_dp( dp ); }

IRegion2D box( Int x0, Int y0, Int x1, Int y1 )
{
	IRegion2D r = { { x0, y0 }, { x1, y1 } };
	return r;
}

IRegion2D meet( const IRegion2D &a, const IRegion2D &b )
{
	return box( max( a.lo.x, b.lo.x ), max( a.lo.y, b.lo.y ), min( a.hi.x, b.hi.x ), min( a.hi.y, b.hi.y ) );
}

Bool inside( const IRegion2D &r, const IRegion2D &in )
{
	return r.lo.x >= in.lo.x && r.lo.y >= in.lo.y && r.hi.x <= in.hi.x && r.hi.y <= in.hi.y;
}

/// a fill cut to the view: the display clips only its pictures
void fillIn( const IRegion2D &r, Color c, const IRegion2D &view )
{
	const IRegion2D m = meet( r, view );
	if( m.hi.x > m.lo.x && m.hi.y > m.lo.y )
		TheDisplay->drawFillRect( m.lo.x, m.lo.y, m.hi.x - m.lo.x, m.hi.y - m.lo.y, c );
}

void frameIn( const IRegion2D &r, Int w, Color c, const IRegion2D &view )
{
	fillIn( box( r.lo.x, r.lo.y, r.hi.x, r.lo.y + w ), c, view );
	fillIn( box( r.lo.x, r.hi.y - w, r.hi.x, r.hi.y ), c, view );
	fillIn( box( r.lo.x, r.lo.y + w, r.lo.x + w, r.hi.y - w ), c, view );
	fillIn( box( r.hi.x - w, r.lo.y + w, r.hi.x, r.hi.y - w ), c, view );
}

enum Align { START, MIDDLE, END };

/// a string at sizeDp with its across and down edge on x, y, cut to clip, wrapped at wrap pixels (0 none); its box
IRegion2D text( const UnicodeString &words, Real sizeDp, Bool bold, Int x, Int y, Align across, Align down, Color color,
								const IRegion2D &clip, Int wrap = 0 )
{
	if( thePage.used == thePage.strings.size() )
		thePage.strings.push_back( TheDisplayStringManager->newDisplayString() );
	DisplayString *string = thePage.strings[ thePage.used++ ];
	GameFont *font = TouchUI_font( sizeDp, bold );
	if( string->getFont() != font )
		string->setFont( font );
	string->setWordWrap( wrap );
	if( string->getText().compare( words ) != 0 )
		string->setText( words );
	Int w = 0, h = 0;
	string->getSize( &w, &h );
	const Int left = across == START ? x : across == END ? x - w : x - w / 2;
	const Int top = down == START ? y : down == END ? y - h : y - h / 2;
	IRegion2D cut = clip;
	string->setClipRegion( &cut );
	string->draw( left, top, color, UIStyle::SHADOW );
	return box( left, top, left + w, top + h );
}

UnicodeString word( const char *key )
{
	return TheGameText->fetch( key );
}

/* The side's own metal (the owner, 2026-12-05: "unique per army"): the page stands on the side's plate
	 (TouchPromoteBack<Side>, the wrapper's experiments/android-touch-mockups/promote.py) and wears the touch
	 HUD's pieces of that side (ReforgedHudTouchPlates<Side>, ReforgedHudTouchKeys<Side>): the cards and keys
	 TouchButton, the bar TouchFanTitle, the tier bands TouchNameplate, the talent badges TouchArcKey, the
	 detail TouchTag.  Drawn at their art's size in this screen's dp, as TouchControls draws them. */
const Real ART_PIXELS_PER_DP = 3.125f;			///< the touch sheets are painted at the S25 Ultra's density
const Color BACKDROP_TINT = GameMakeColor( 150, 150, 150, 255 );	///< the plate stepped back under the cards
const Color BACKDROP_BARE = GameMakeColor( 10, 12, 14, 255 );		///< without the side's plate
const char *theSide = "";				///< TouchControls_sideSuffix of the watched player's side

const Image *art( const char *name, const char *part = "" )
{
	if( TheMappedImageCollection == NULL )
		return NULL;
	AsciiString shared( name );
	shared.concat( part );
	if( theSide[ 0 ] != '\0' )
	{
		AsciiString own( shared );
		own.concat( theSide );
		const Image *image = TheMappedImageCollection->findImageByName( own );
		if( image != NULL )
			return image;
	}
	return TheMappedImageCollection->findImageByName( shared );
}

Int artPixels( Int pixels )
{
	return REAL_TO_INT( pixels * TouchUI_pixelsPerDp() / ART_PIXELS_PER_DP );
}

void stretch( const Image *image, Int x0, Int y0, Int x1, Int y1 )
{
	if( image != NULL && x1 > x0 && y1 > y0 )
		TheDisplay->drawImage( image, x0, y0, x1, y1 );
}

/// a 9-slice piece over r: corners at their size, edges and centre stretched; FALSE without the art
Bool nine( const char *prefix, const IRegion2D &r )
{
	const Image *topLeft = art( prefix, "TL" );
	const Image *bottomRight = art( prefix, "BR" );
	if( topLeft == NULL || bottomRight == NULL )
		return FALSE;
	const Int left = r.lo.x + artPixels( topLeft->getImageWidth() );
	const Int top = r.lo.y + artPixels( topLeft->getImageHeight() );
	const Int right = r.hi.x - artPixels( bottomRight->getImageWidth() );
	const Int foot = r.hi.y - artPixels( bottomRight->getImageHeight() );
	stretch( art( prefix, "C" ), left, top, right, foot );
	stretch( art( prefix, "T" ), left, r.lo.y, right, top );
	stretch( art( prefix, "B" ), left, foot, right, r.hi.y );
	stretch( art( prefix, "L" ), r.lo.x, top, left, foot );
	stretch( art( prefix, "R" ), right, top, r.hi.x, foot );
	stretch( topLeft, r.lo.x, r.lo.y, left, top );
	stretch( art( prefix, "TR" ), right, r.lo.y, r.hi.x, top );
	stretch( art( prefix, "BL" ), r.lo.x, foot, left, r.hi.y );
	stretch( bottomRight, right, foot, r.hi.x, r.hi.y );
	return TRUE;
}

/// a 3-slice piece across r: the ends at their width, the middle stretched; FALSE without the art
Bool three( const char *prefix, const IRegion2D &r )
{
	const Image *leftEnd = art( prefix, "L" );
	const Image *rightEnd = art( prefix, "R" );
	if( leftEnd == NULL || rightEnd == NULL )
		return FALSE;
	const Int left = min( r.lo.x + artPixels( leftEnd->getImageWidth() ), ( r.lo.x + r.hi.x ) / 2 );
	const Int right = max( r.hi.x - artPixels( rightEnd->getImageWidth() ), left );
	stretch( leftEnd, r.lo.x, r.lo.y, left, r.hi.y );
	stretch( art( prefix, "C" ), left, r.lo.y, right, r.hi.y );
	stretch( rightEnd, right, r.lo.y, r.hi.x, r.hi.y );
	return TRUE;
}

/// the whole screen the side's plate, at its own aspect, what overhangs cut off by the screen
void drawBackdrop( void )
{
	const Int width = TheDisplay->getWidth(), height = TheDisplay->getHeight();
	const Image *plate = theSide[ 0 ] != '\0' ? art( "TouchPromoteBack" ) : NULL;
	if( plate == NULL || plate->getImageWidth() <= 0 || plate->getImageHeight() <= 0 )
	{
		TheDisplay->drawFillRect( 0, 0, width, height, BACKDROP_BARE );
		return;
	}
	const Real scale = max( (Real)width / plate->getImageWidth(), (Real)height / plate->getImageHeight() );
	const Int w = REAL_TO_INT_CEIL( plate->getImageWidth() * scale );
	const Int h = REAL_TO_INT_CEIL( plate->getImageHeight() * scale );
	const Int x = ( width - w ) / 2, y = ( height - h ) / 2;
	TheDisplay->drawImage( plate, x, y, x + w, y + h, BACKDROP_TINT );
}

/// the side's bezel round r, pressed or dimmed; the menu's glass and edge without the art
void bezel( const IRegion2D &r, Bool pressed, Bool dim, const IRegion2D &view )
{
	if( nine( dim ? "TouchButtonI" : pressed ? "TouchButtonP" : "TouchButton", r ) )
		return;
	fillIn( r, pressed ? GameMakeColor( 40, 52, 70, 235 ) : UIStyle::CARD, view );
	frameIn( r, max( 1, px( 1.0f ) ), dim ? UIStyle::FRAME : UIStyle::EDGE, view );
}

/// a key in the side's bezel, its word centred: cyan on the one that buys while it can
void sideKey( const IRegion2D &r, const UnicodeString &label, UIStyle::KeyState state, Bool lit )
{
	const Bool off = state == UIStyle::KEY_DISABLED;
	bezel( r, state == UIStyle::KEY_PRESSED, off, r );
	text( label, TOUCH_TEXT_BODY_DP, TRUE, ( r.lo.x + r.hi.x ) / 2, ( r.lo.y + r.hi.y ) / 2, MIDDLE, MIDDLE,
		off ? UIStyle::MUTED : lit ? OPEN_INK : UIStyle::INK, r );
}

/// a tick, the bought or picked mark, in a square of side `side` at x, y
void tick( Int x, Int y, Int side, Color c )
{
	const Real w = (Real)max( 2, side / 6 );
	TheDisplay->drawLine( x + side / 6, y + side / 2, x + side * 5 / 12, y + side * 3 / 4, w, c );
	TheDisplay->drawLine( x + side * 5 / 12, y + side * 3 / 4, x + side * 5 / 6, y + side / 4, w, c );
}

/// a padlock in a square of side `side` at x, y
void padlock( Int x, Int y, Int side, Color c )
{
	const Int t = max( 1, side / 10 );
	TheDisplay->drawOpenRect( x + side / 4, y, side / 2, side / 2 + t, (Real)t, c );
	TheDisplay->drawFillRect( x + side / 8, y + side * 7 / 16, side * 3 / 4, side * 9 / 16, c );
}

/// what the card shows and the window a purchase goes by
struct CardView
{
	GameWindow *window;
	const Image *picture;
	UnicodeString name, effect;
	Int state;
	Int value;				///< the cost, or the rank a locked card waits for
	Int level;				///< its place in its power's line, 1 to 3; 0 for a power of one level
	ScienceType science;
};

/// one card: the picture, the name (and a talent's effect), its state drawn: a tick bought, the cost lit
/// while it can be bought, a lock and the rank it waits for, a dim picture where it is out of reach
void drawCard( const IRegion2D &r, const CardView &c, const IRegion2D &view )
{
	const IRegion2D shown = meet( r, view );
	if( shown.hi.y <= shown.lo.y )
		return;
	const Bool selected = c.window != NULL && c.window == thePage.selected;
	const Bool dim = c.state == CARD_LOCKED || c.state == CARD_RANK || c.state == CARD_REJECTED;
	bezel( r, selected, dim, view );
	const Int pad = px( 8.0f );
	if( selected )
	{
		// two lit rails along the glass, clear of the side's corners
		const Int rail = max( 2, px( 2.0f ) ), corner = px( 10.0f ), in = px( 4.0f );
		fillIn( box( r.lo.x + corner, r.lo.y + in, r.hi.x - corner, r.lo.y + in + rail ), OPEN_INK, view );
		fillIn( box( r.lo.x + corner, r.hi.y - in - rail, r.hi.x - corner, r.hi.y - in ), OPEN_INK, view );
	}

	Int x = r.lo.x + pad;
	if( c.picture )
	{
		const Int h = r.hi.y - r.lo.y - 2 * pad;
		const Int w = h * 5 / 4;
		TheDisplay->drawImage( c.picture, x, r.lo.y + pad, x + w, r.hi.y - pad,
			dim ? GameMakeColor( 110, 110, 110, 255 ) : 0xFFFFFFFF );
		if( c.level > 0 )
		{
			// the level large on the picture's foot right corner, on a dark square
			const Int side = px( 26.0f );
			const IRegion2D plate = box( x + w - side, r.hi.y - pad - side, x + w, r.hi.y - pad );
			fillIn( plate, LEVEL_PLATE, view );
			UnicodeString n;
			n.format( u"%d", c.level );
			text( n, 22.0f, TRUE, ( plate.lo.x + plate.hi.x ) / 2, ( plate.lo.y + plate.hi.y ) / 2, MIDDLE, MIDDLE,
				dim ? UIStyle::MUTED : UIStyle::INK, meet( plate, view ) );
		}
		x += w + pad;
	}

	// the mark at the right: tick, cost, lock
	const Int mark = px( 22.0f );
	const IRegion2D markBox = box( r.hi.x - pad - mark, r.lo.y + pad, r.hi.x - pad, r.lo.y + pad + mark );
	Int right = markBox.lo.x - pad;
	if( inside( markBox, view ) )
	{
		UnicodeString n;
		if( c.state == CARD_BOUGHT )
			tick( markBox.lo.x, markBox.lo.y, mark, UIStyle::ACTIVE );
		else if( c.state == CARD_OPEN || c.state == CARD_SHORT )
		{
			if( c.value > 0 )
			{
				n.format( u"%d", c.value );
				const Color ink = c.state == CARD_OPEN ? OPEN_INK : UIStyle::MUTED;
				TheDisplay->drawOpenRect( markBox.lo.x, markBox.lo.y, mark, mark, 1.0f, ink );
				text( n, TOUCH_TEXT_BODY_DP, TRUE, ( markBox.lo.x + markBox.hi.x ) / 2, ( markBox.lo.y + markBox.hi.y ) / 2,
					MIDDLE, MIDDLE, ink, view );
			}
		}
		else if( c.state == CARD_LOCKED || c.state == CARD_RANK )
		{
			padlock( markBox.lo.x + mark / 8, markBox.lo.y, mark * 3 / 4, UIStyle::MUTED );
			if( c.state == CARD_RANK )
			{
				// the rank it waits for under the lock, the name kept clear of it
				UnicodeString number;
				number.format( u" %d", c.value );
				n = UIStyle::capitals( word( "GUI:Rank" ) );
				n.concat( number );
				const IRegion2D at = text( n, TOUCH_TEXT_SMALL_DP, TRUE, r.hi.x - pad, r.hi.y - pad, END, END, UIStyle::MUTED, view );
				right = min( right, at.lo.x - pad );
			}
		}
	}

	// the name, wrapped to two lines; a talent's effect under it
	const IRegion2D words = meet( box( x, r.lo.y, right, r.hi.y ), view );
	const Color ink = dim ? UIStyle::MUTED : UIStyle::INK;
	const Int room = max( 1, right - x );
	if( c.effect.isEmpty() )
		text( c.name, TOUCH_TEXT_BODY_DP, TRUE, x, ( r.lo.y + r.hi.y ) / 2, START, MIDDLE, ink, words, room );
	else
	{
		text( UIStyle::fitText( c.name, TouchUI_font( TOUCH_TEXT_BODY_DP, TRUE ), room ), TOUCH_TEXT_BODY_DP, TRUE,
			x, r.lo.y + pad, START, START, ink, words );
		text( c.effect, TOUCH_TEXT_SMALL_DP, FALSE, x, r.lo.y + pad + px( 22.0f ), START, START,
			dim ? UIStyle::MUTED : GameMakeColor( 200, 210, 222, 255 ), words, room );
	}

	if( c.window )
	{
		PageCard hit;
		hit.box = shown;
		hit.window = c.window;
		thePage.cards.push_back( hit );
	}
}

/// a power's card as the control bar left its button: hidden is not on this general's screen
Bool powerView( Player *player, GameWindow *window, Int tierRank, CardView &c )
{
	if( window == NULL || window->winIsHidden() )
		return FALSE;
	const CommandButton *command = (const CommandButton *)GadgetButtonGetData( window );
	if( command == NULL || command->getScienceVec().empty() )
		return FALSE;
	const ScienceType science = command->getScienceVec()[ 0 ];
	UnicodeString description;
	TheScienceStore->getNameAndDescription( science, c.name, description );
	c.window = window;
	c.picture = command->getButtonImage();
	c.effect.clear();
	c.level = 0;
	c.science = science;
	c.value = TheScienceStore->getSciencePurchaseCost( science );
	if( player->hasScience( science ) )
		c.state = CARD_BOUGHT;
	else if( player->isCapableOfPurchasingScience( science ) )
		c.state = CARD_OPEN;
	else if( player->getRankLevel() < tierRank )
	{
		c.state = CARD_RANK;
		c.value = tierRank;
	}
	else if( player->isScienceDisabled( science ) || !TheScienceStore->playerHasPrereqsForScience( player, science ) )
		c.state = CARD_LOCKED;
	else
		c.state = CARD_SHORT;
	return TRUE;
}

GameWindow *windowNamed( const char *format, Int i, Int j = -1 )
{
	AsciiString name;
	if( j < 0 )
		name.format( format, i );
	else
		name.format( format, i, j );
	return TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( name ) );
}

/// a section's band: the side's nameplate across the view, its words in the layouts' green on the glass; the y under it
Int section( const UnicodeString &head, const UnicodeString &aside, Int top, const IRegion2D &view )
{
	const IRegion2D band = box( view.lo.x, top, view.hi.x - px( 12.0f ), top + px( 26.0f ) );
	if( !three( "TouchNameplate", band ) )
		fillIn( box( band.lo.x, band.hi.y - max( 1, px( 1.0f ) ), band.hi.x, band.hi.y ), UIStyle::GRID, view );
	const Int middle = ( band.lo.y + band.hi.y ) / 2;
	text( UIStyle::capitals( head ), TOUCH_TEXT_SMALL_DP, TRUE, band.lo.x + px( 14.0f ), middle, START, MIDDLE, UIStyle::ACTIVE, view );
	if( !aside.isEmpty() )
		text( aside, TOUCH_TEXT_SMALL_DP, TRUE, band.hi.x - px( 14.0f ), middle, END, MIDDLE, OPEN_INK, view );
	return band.hi.y + px( 8.0f );
}

/// the powers: three tiers, cards across as many to a row as fit at their least width
Int drawPowers( Player *player, Int y, const IRegion2D &view )
{
	static const char *const heads[ 3 ] = { "GUI:Rank1Required", "GUI:Rank3Required", "GUI:Rank8Required" };
	static const char *const names[ 3 ] = { "GeneralsExpPoints.wnd:ButtonRank1Number%d", "GeneralsExpPoints.wnd:ButtonRank3Number%d",
		"GeneralsExpPoints.wnd:ButtonRank8Number%d" };
	static const Int counts[ 3 ] = { MAX_PURCHASE_SCIENCE_RANK_1, MAX_PURCHASE_SCIENCE_RANK_3, MAX_PURCHASE_SCIENCE_RANK_8 };
	static const Int ranks[ 3 ] = { 1, 3, 5 };
	const Int gap = px( 8.0f ), cardH = px( CARD_DP );
	const Int width = view.hi.x - view.lo.x - px( 12.0f );		// the scroll bar's lane at the right
	for( Int tier = 0; tier < 3; tier++ )
	{
		/* The desktop window's own grid, read off where its buttons stand: a tier of one row holds
			 separate powers side by side, kept as that row; a tier of several rows stacks a power's
			 levels down a column (rank 3), each level under the science it needs.  There every run of
			 a column whose card needs the one above it is one power's line, and each line takes a row
			 of its own, its first level at the left and the next ones after it, in the desktop's
			 column order; a power of one level is a line of one, its other cells empty.  A line
			 never breaks and two never mix.  On a narrow screen the cards shrink rather than wrap. */
		std::vector< CardView > cards;
		std::vector< ICoord2D > places;
		std::vector< Int > xs, ys;
		for( Int i = 0; i < counts[ tier ]; i++ )
		{
			GameWindow *window = windowNamed( names[ tier ], i );
			if( window == NULL )
				continue;
			ICoord2D at;
			at.x = i;
			at.y = 0;
			const std::map< GameWindow *, ICoord2D >::const_iterator known = theDesktopAt.find( window );
			if( known != theDesktopAt.end() )
				at = known->second;
			xs.push_back( at.x );
			ys.push_back( at.y );
			CardView c;
			if( powerView( player, window, ranks[ tier ], c ) )
			{
				cards.push_back( c );
				places.push_back( at );
			}
		}
		if( cards.empty() )
			continue;
		std::sort( xs.begin(), xs.end() );
		xs.erase( std::unique( xs.begin(), xs.end() ), xs.end() );
		std::sort( ys.begin(), ys.end() );
		ys.erase( std::unique( ys.begin(), ys.end() ), ys.end() );
		const Int count = (Int)cards.size();
		std::vector< Int > across( count ), down( count ), order( count );
		for( Int i = 0; i < count; i++ )
		{
			across[ i ] = (Int)( std::lower_bound( xs.begin(), xs.end(), places[ i ].x ) - xs.begin() );
			down[ i ] = (Int)( std::lower_bound( ys.begin(), ys.end(), places[ i ].y ) - ys.begin() );
			order[ i ] = i;
		}
		std::vector< Int > row( count ), column( count );
		Int rows = 0, columns = 0;
		if( ys.size() <= 1 )
		{
			rows = 1;
			columns = (Int)xs.size();
			for( Int i = 0; i < count; i++ )
			{
				row[ i ] = 0;
				column[ i ] = across[ i ];
			}
		}
		else
		{
			// down each desktop column in turn; a card that needs the card right above it carries its line on
			for( Int a = 1; a < count; a++ )
				for( Int b = a; b > 0; b-- )
				{
					const Int p = order[ b - 1 ], q = order[ b ];
					if( across[ p ] < across[ q ] || ( across[ p ] == across[ q ] && down[ p ] <= down[ q ] ) )
						break;
					std::swap( order[ b - 1 ], order[ b ] );
				}
			for( Int k = 0; k < count; k++ )
			{
				const Int i = order[ k ];
				const Int above = k > 0 ? order[ k - 1 ] : -1;
				const Bool carries = above >= 0 && across[ above ] == across[ i ] && down[ above ] + 1 == down[ i ]
					&& TheScienceStore->isPrereqOf( cards[ above ].science, cards[ i ].science );
				if( carries )
				{
					row[ i ] = row[ above ];
					column[ i ] = column[ above ] + 1;
					cards[ i ].level = column[ i ] + 1;
					cards[ above ].level = column[ above ] + 1;
				}
				else
				{
					row[ i ] = rows++;
					column[ i ] = 0;
				}
				columns = max( columns, column[ i ] + 1 );
			}
			columns = max( columns, (Int)ys.size() );
		}

		y = section( word( heads[ tier ] ), UnicodeString::TheEmptyString, y, view );
		const Int cardW = ( width - ( columns - 1 ) * gap ) / max( 1, columns );
		for( Int i = 0; i < count; i++ )
		{
			const Int x = view.lo.x + column[ i ] * ( cardW + gap );
			const Int top = y + row[ i ] * ( cardH + gap );
			drawCard( box( x, top, x + cardW, top + cardH ), cards[ i ], view );
		}
		y += rows * ( cardH + gap ) + px( 4.0f );
	}
	return y;
}

/// the talents: a row a rank, 6 to 10, its numeral and its two choices
Int drawTalents( Player *player, Int y, const IRegion2D &view )
{
	const ControlBar::TalentView &v = TheControlBar->getTalentView();
	if( !v.taken || !v.hasTree )
		return y;
	const ScienceVec &talents = player->getPlayerTemplate()->getTalentSciences();
	y = section( v.caption, v.waitingLine, y, view );
	const Int gap = px( 8.0f ), cardH = px( CARD_DP ), badge = px( 60.0f );
	const Int width = view.hi.x - view.lo.x - px( 12.0f );
	const Int cardW = ( width - badge - 2 * gap ) / 2;
	for( Int row = 0; row < ControlBar::TALENT_VIEW_ROWS; row++ )
	{
		const Int top = y + row * ( cardH + gap );
		const Bool reached = v.rank >= row + 6;
		const IRegion2D b = box( view.lo.x, top, view.lo.x + badge, top + cardH );
		// the side's round key for the badge (octagon, stepped square, torn ring, hexagon), dim while ahead
		const Image *key = art( reached ? "TouchArcKey" : "TouchArcKeyI" );
		const Int size = min( badge, cardH ), cx = ( b.lo.x + b.hi.x ) / 2, cy = ( b.lo.y + b.hi.y ) / 2;
		if( key != NULL )
			TheDisplay->drawImage( key, cx - size / 2, cy - size / 2, cx + size / 2, cy + size / 2 );
		else
		{
			fillIn( b, UIStyle::CARD, view );
			frameIn( b, max( 1, px( 1.0f ) ), reached ? UIStyle::EDGE : UIStyle::FRAME, view );
		}
		text( v.numeral[ row ], 24.0f, TRUE, ( b.lo.x + b.hi.x ) / 2, ( b.lo.y + b.hi.y ) / 2, MIDDLE, MIDDLE,
			reached ? UIStyle::INK : UIStyle::MUTED, meet( b, view ) );
		for( Int side = 0; side < 2; side++ )
		{
			const Int i = 2 * row + side;
			CardView c;
			c.window = windowNamed( "GeneralsExpPoints.wnd:ButtonTalent%d%c", row + 6, 'A' + side );
			c.picture = i < (Int)talents.size() && TheMappedImageCollection
				? TheMappedImageCollection->findImageByName( TheScienceStore->getInternalNameForScience( talents[ i ] ) ) : NULL;
			c.name = v.name[ i ];
			c.effect = v.shortLine[ i ];
			c.value = row + 6;
			c.level = 0;
			c.science = i < (Int)talents.size() ? talents[ i ] : SCIENCE_INVALID;
			switch( v.state[ i ] )
			{
				case 2: c.state = CARD_BOUGHT; break;
				case 3: c.state = CARD_REJECTED; break;
				case 1: c.state = CARD_OPEN; c.value = 0; break;
				default: c.state = reached ? CARD_LOCKED : CARD_RANK; break;
			}
			const Int x = b.hi.x + gap + side * ( cardW + gap );
			drawCard( box( x, top, x + cardW, top + cardH ), c, view );
		}
	}
	return y + ControlBar::TALENT_VIEW_ROWS * ( cardH + gap );
}

Bool isTalentWindow( GameWindow *window )
{
	for( Int i = 0; i < TALENT_SCIENCE_COUNT; i++ )
		if( window == windowNamed( "GeneralsExpPoints.wnd:ButtonTalent%d%c", i / 2 + 6, 'A' + i % 2 ) )
			return TRUE;
	return FALSE;
}

/// the selected card's name and what it does, at the key row's left
void drawDetail( Player *player, const IRegion2D &room )
{
	GameWindow *window = thePage.selected;
	if( window == NULL )
		return;
	UnicodeString name, description;
	const ScienceVec &talents = player->getPlayerTemplate()->getTalentSciences();
	for( Int i = 0; i < (Int)talents.size() && i < TALENT_SCIENCE_COUNT; i++ )
		if( window == windowNamed( "GeneralsExpPoints.wnd:ButtonTalent%d%c", i / 2 + 6, 'A' + i % 2 ) )
			TheScienceStore->getNameAndDescription( talents[ i ], name, description );
	const CommandButton *command = name.isEmpty() ? (const CommandButton *)GadgetButtonGetData( window ) : NULL;
	if( command && !command->getScienceVec().empty() )
		TheScienceStore->getNameAndDescription( command->getScienceVec()[ 0 ], name, description );
	// the description's lines run on as one, so two lines under the name hold it
	UnicodeString line;
	for( Int i = 0; i < description.getLength(); i++ )
	{
		const WideChar c = description.getCharAt( i );
		if( c == u'\n' || c == u'\r' )
		{
			if( !line.isEmpty() && line.getCharAt( line.getLength() - 1 ) != u' ' )
			{
				line.concat( (WideChar)' ' );
				line.concat( (WideChar)0x00B7 );		// a middle dot between the lines
				line.concat( (WideChar)' ' );
			}
		}
		else
			line.concat( c );
	}
	const IRegion2D head = text( name, 18.0f, TRUE, room.lo.x, room.lo.y, START, START, UIStyle::INK, room );
	text( line, TOUCH_TEXT_SMALL_DP, FALSE, room.lo.x, head.hi.y + px( 2.0f ), START, START, UIStyle::MUTED, room,
		room.hi.x - room.lo.x );
}

/// the rank and the points at the bar's right, large
void drawHeader( Player *player, const TouchBox::Sheet &s )
{
	const IRegion2D all = box( 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight() );
	const Int middle = ( s.title.lo.y + s.title.hi.y ) / 2;
	UnicodeString n;
	n.format( u"%d", player->getSciencePurchasePoints() );
	const Int points = player->getSciencePurchasePoints();
	const IRegion2D value = text( n, 32.0f, TRUE, s.title.hi.x, middle, END, MIDDLE, points > 0 ? OPEN_INK : UIStyle::MUTED, all );
	const IRegion2D label = text( UIStyle::capitals( word( "GUI:TouchPromotePoints" ) ), TOUCH_TEXT_SMALL_DP, TRUE,
		value.lo.x - px( 8.0f ), middle, END, MIDDLE, UIStyle::MUTED, all );
	AsciiString key;
	key.format( "SCIENCE:Rank%d", player->getRankLevel() );
	const Int right = label.lo.x - px( 24.0f );
	const IRegion2D rank = text( UIStyle::capitals( word( key.str() ) ), 20.0f, TRUE, right, middle - px( 4.0f ), END, MIDDLE,
		UIStyle::INK, all );
	// the way to the next rank under it
	const Int barW = max( rank.hi.x - rank.lo.x, px( 140.0f ) );
	const Int barY = rank.hi.y + px( 3.0f );
	const Int barH = max( 2, px( 4.0f ) );
	TheDisplay->drawFillRect( right - barW, barY, barW, barH, UIStyle::GRID );
	const Int progress = max( 0, min( 100, player->getRankProgressPercent() ) );
	TheDisplay->drawFillRect( right - barW, barY, barW * progress / 100, barH, UIStyle::ACTIVE );
}

UIStyle::KeyState buyState( void )
{
	if( thePage.selected == NULL || !thePage.selected->winGetEnabled() )
		return UIStyle::KEY_DISABLED;
	return thePage.buyDown ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL;
}

/// BUY or PICK: the selected card through the path its button's press takes on the desktop
void buySelected( void )
{
	GameWindow *window = thePage.selected;
	if( window == NULL || !window->winGetEnabled() )
		return;
	if( !TheControlBar->purchaseTalent( window ) )
		TheControlBar->processContextSensitiveButtonClick( window, GBM_SELECTED );
}

void selectAt( Int x, Int y )
{
	for( size_t i = 0; i < thePage.cards.size(); i++ )
		if( TouchBox::holds( thePage.cards[ i ].box, x, y ) )
		{
			thePage.selected = thePage.cards[ i ].window;
			thePage.talentSelected = isTalentWindow( thePage.selected );
			return;
		}
}

void pagePress( Int x, Int y )
{
	thePage.down = TRUE;
	thePage.dragging = FALSE;
	thePage.flinging = FALSE;
	thePage.start.x = x;
	thePage.start.y = y;
	thePage.lastY = thePage.sampleY = y;
	thePage.sampleMs = thePage.lastMoveMs = Clock_Milliseconds();
	thePage.velocity = 0.0f;
	thePage.buyDown = TouchBox::holds( TouchBox::sheetKey( TouchBox::sheet( TRUE ), 0 ), x, y ) && buyState() != UIStyle::KEY_DISABLED;
}

void pageMove( Int x, Int y )
{
	if( !thePage.down )
		return;
	if( !thePage.dragging )
	{
		const Int slop = TouchUI_tapSlop();
		if( thePage.buyDown || ( abs( x - thePage.start.x ) <= slop && abs( y - thePage.start.y ) <= slop )
				|| !TouchBox::holds( thePage.view, thePage.start.x, thePage.start.y ) )
			return;
		thePage.dragging = TRUE;
		thePage.lastY = y;
	}
	const UnsignedInt now = Clock_Milliseconds();
	thePage.scroll += (Real)( thePage.lastY - y );
	if( now - thePage.sampleMs >= 8 )
	{
		const Real sample = (Real)( thePage.sampleY - y ) / (Real)( now - thePage.sampleMs );
		thePage.velocity = thePage.velocity * 0.2f + sample * 0.8f;
		thePage.sampleY = y;
		thePage.sampleMs = now;
	}
	if( y != thePage.lastY )
		thePage.lastMoveMs = now;
	thePage.lastY = y;
}

void pageLift( Int x, Int y )
{
	if( !thePage.down )
		return;
	thePage.down = FALSE;
	const UnsignedInt now = Clock_Milliseconds();
	if( thePage.dragging )
	{
		thePage.dragging = FALSE;
		if( now - thePage.lastMoveMs <= FLING_LATE_MS && fabs( thePage.velocity ) >= FLING_MIN_DP_PER_MS * TouchUI_pixelsPerDp() )
		{
			thePage.flinging = TRUE;
			thePage.flingMs = now;
		}
		return;
	}
	if( thePage.buyDown )
	{
		thePage.buyDown = FALSE;
		if( TouchBox::holds( TouchBox::sheetKey( TouchBox::sheet( TRUE ), 0 ), x, y ) )
			buySelected();
		return;
	}
	if( TouchBox::holds( thePage.view, x, y ) )
		selectAt( thePage.start.x, thePage.start.y );
}

void pageDraw( GameWindow *, WinInstanceData * )
{
	const TouchBox::Sheet s = TouchBox::sheet( TRUE );
	thePage.used = 0;
	thePage.cards.clear();
	Player *player = TheControlBar ? TheControlBar->getWatchedPlayer() : NULL;
	theSide = player != NULL ? TouchControls_sideSuffix( player->getSide().str() ) : "";

	// edge to edge on the side's plate; the bar its hanging plate across the top, BACK and the title on its glass
	drawBackdrop();
	three( "TouchFanTitle", box( 0, 0, TheDisplay->getWidth(), s.barBottom ) );
	sideKey( s.back, UIStyle::capitals( word( "GUI:Back" ) ), theBackDown ? UIStyle::KEY_PRESSED : UIStyle::KEY_NORMAL, FALSE );
	MenuBox::words( theSheetTitle, TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE ), s.title.lo.x, ( s.title.lo.y + s.title.hi.y ) / 2,
		UIStyle::INK );
	if( player == NULL || player->getPlayerTemplate() == NULL )
		return;
	drawHeader( player, s );

	// the momentum, then the scroll held inside the content
	thePage.view = s.body;
	const Int viewH = s.body.hi.y - s.body.lo.y;
	if( thePage.flinging )
	{
		const UnsignedInt now = Clock_Milliseconds();
		const Real dt = (Real)min( now - thePage.flingMs, (UnsignedInt)50 );
		thePage.flingMs = now;
		thePage.scroll += thePage.velocity * dt;
		thePage.velocity *= expf( -dt / FLING_DECAY_MS );
		if( fabs( thePage.velocity ) < FLING_STOP_DP_PER_MS * TouchUI_pixelsPerDp() )
			thePage.flinging = FALSE;
	}
	const Real most = (Real)max( 0, thePage.contentHeight - viewH );
	if( thePage.scroll <= 0.0f || thePage.scroll >= most )
	{
		thePage.scroll = max( 0.0f, min( thePage.scroll, most ) );
		thePage.flinging = FALSE;
	}

	const Int top = s.body.lo.y - REAL_TO_INT_FLOOR( thePage.scroll );
	IRegion2D clip = s.body;
	TheDisplay->setClipRegion( &clip );
	Int y = drawPowers( player, top, s.body );
	y = drawTalents( player, y + px( 4.0f ), s.body );
	TheDisplay->enableClipping( FALSE );
	thePage.contentHeight = y - top;

	// the scroll bar in its lane while there is more than shows
	if( thePage.contentHeight > viewH )
	{
		const Int laneX = s.body.hi.x - px( 4.0f );
		const Int thumbH = max( px( 32.0f ), viewH * viewH / thePage.contentHeight );
		const Int thumbY = s.body.lo.y + REAL_TO_INT_FLOOR( ( viewH - thumbH ) * thePage.scroll / max( 1.0f, most ) );
		TheDisplay->drawFillRect( laneX, s.body.lo.y, max( 1, px( 2.0f ) ), viewH, UIStyle::GRID );
		TheDisplay->drawFillRect( laneX - px( 1.0f ), thumbY, max( 2, px( 4.0f ) ), thumbH, UIStyle::EDGE );
	}

	// the key row: what the selected card is, and the one key that buys it
	const IRegion2D key = TouchBox::sheetKey( s, 0 );
	if( thePage.selected != NULL )
	{
		// the detail on the side's dark tag, its words a pad in
		const IRegion2D tag = box( s.keys.lo.x, s.keys.lo.y, key.lo.x - s.gap, s.keys.hi.y );
		const Int in = px( 10.0f );
		nine( "TouchTag", tag );
		drawDetail( player, box( tag.lo.x + in, tag.lo.y + px( 6.0f ), tag.hi.x - in, tag.hi.y - px( 4.0f ) ) );
	}
	const UnicodeString label = UIStyle::capitals( word( thePage.talentSelected ? "GUI:TouchPromotePick" : "GUI:TouchPromoteBuy" ) );
	sideKey( key, label, buyState(), TRUE );
}

}	// namespace

//-------------------------------------------------------------------------------------------------
// The same steel for the Tab screen's touch sheet (Diplomacy.cpp)
Bool TouchSteel::use( const Player *player )
{
	theSide = player != NULL ? TouchControls_sideSuffix( player->getSide().str() ) : "";
	return theSide[ 0 ] != '\0' && art( "TouchButton", "TL" ) != NULL && art( "TouchTag", "TL" ) != NULL;
}

void TouchSteel::backdrop( void )
{
	drawBackdrop();
}

void TouchSteel::bar( const IRegion2D &r )
{
	three( "TouchFanTitle", r );
}

void TouchSteel::tag( const IRegion2D &r )
{
	nine( "TouchTag", r );
}

void TouchSteel::bezel( const IRegion2D &r, Bool pressed, Bool dim )
{
	::bezel( r, pressed, dim, r );
}

//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GeneralsExpPointsInput( GameWindow *window, UnsignedInt msg,
																			WindowMsgData mData1, WindowMsgData mData2 )
{

	// the touch page takes its fingers here: BACK, a drag that scrolls, a tap that selects, BUY
	if( window->winGetDrawFunc() == pageDraw )
	{
		const Int x = (Int)( mData1 & 0xFFFF ), y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
		switch( msg )
		{
			case GWM_LEFT_DOWN:
				if( !GeneralsExpPoints_touchBack( x, y, TRUE ) )
					pagePress( x, y );
				return MSG_HANDLED;
			case GWM_LEFT_DRAG:
				pageMove( x, y );
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if( !GeneralsExpPoints_touchBack( x, y, FALSE ) )
					pageLift( x, y );
				return MSG_HANDLED;
			case GWM_RIGHT_UP:
				// a finger held still: the gesture layer let the press go as a right click; it selects
				thePage.down = thePage.buyDown = FALSE;
				selectAt( x, y );
				return MSG_HANDLED;
			default:
				break;
		}
	}

	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_MOUSE_ENTERING:
			//Get rid of any building placement mode!
			if( TheInGameUI )
			{
				TheInGameUI->placeBuildAvailable( NULL, NULL );
			}
			break;
	
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
//			UnsignedByte state = mData2;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					TheControlBar->hidePurchaseScience();
					return MSG_HANDLED;
					//return MSG_IGNORED;
				}  // end escape

			}  // end switch( key )

			return MSG_HANDLED;

		}  // end char


	}

	return MSG_HANDLED;

}  // end DiplomacyInput



//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
WindowMsgHandledType GeneralsExpPointsSystem( GameWindow *window, UnsignedInt msg, 
																			 WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg ) 
	{
		//---------------------------------------------------------------------------------------------
		case GGM_FOCUS_CHANGE:
		{
			//			Bool focus = (Bool) mData1;
			//if (focus)
				//TheWindowManager->winSetGrabWindow( chatTextEntry );
			break;
		} // end focus change

		//---------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{	
			// if we're given the opportunity to take the keyboard focus we must say we don't want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = FALSE;

			return MSG_HANDLED;
		}//case GWM_INPUT_FOCUS:

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			NameKeyType controlID = (NameKeyType)control->winGetWindowId();
			static NameKeyType buttonExitID = NAMEKEY( "GeneralsExpPoints.wnd:ButtonExit" );
			if (controlID == buttonExitID)
			{
				theArmedCameo = NULL;
				TheControlBar->hidePurchaseScience();
				break;
			}
			if (TheGlobalData->m_touchControls && control != theArmedCameo)
			{
				// a finger has no hover to read a cameo by and slips more than a mouse: the first tap
				// marks it, lit under the resting pointer, and the same cameo again buys it
				theArmedCameo = control;
				break;
			}
			theArmedCameo = NULL;
			if (TheControlBar->purchaseTalent( control ))
				break;
			TheControlBar->processContextSensitiveButtonClick( control, (GadgetGameMessage)msg );
			break;

		}  // end button selected

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}  // end switch( msg )

	return MSG_HANDLED;

}  // end GeneralsExpPointsSystem

//-----------------------------------------------------------------------------
/** Under touch, once a frame while a match shows: the promotion screen as its touch page (pageDraw)
	* over the whole screen, so every finger on it is the page's; its buttons stand off screen, where the
	* control bar still keeps their state, and the close key goes: BACK and the phone's Back close it.
	* Opened again, it starts at the top with nothing selected. */
//-----------------------------------------------------------------------------
void GeneralsExpPoints_touchLayout( const IRegion2D &, Real )
{
	static const NameKeyType screenID = NAMEKEY( "GeneralsExpPoints.wnd:GenExpParent" );
	static const NameKeyType exitID = NAMEKEY( "GeneralsExpPoints.wnd:ButtonExit" );
	GameWindow *screen = TheWindowManager->winGetWindowFromId( NULL, screenID );
	if (screen == NULL || TheControlBar == NULL || !TheControlBar->isPurchaseScienceVisible())
	{
		theArmedCameo = NULL;
		theBackDown = FALSE;
		thePage.shown = FALSE;
		thePage.down = thePage.buyDown = thePage.dragging = thePage.flinging = FALSE;
		return;
	}
	if (!thePage.shown)
	{
		thePage.shown = TRUE;
		thePage.selected = NULL;
		thePage.talentSelected = FALSE;
		thePage.scroll = 0.0f;
	}

	const TouchBox::Sheet s = TouchBox::sheet( TRUE );
	const IRegion2D whole = box( 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight() );
	ICoord2D size, at;
	screen->winGetSize( &size.x, &size.y );
	screen->winGetScreenPosition( &at.x, &at.y );
	if (at.x != whole.lo.x || at.y != whole.lo.y || size.x != whole.hi.x || size.y != whole.hi.y)
		TouchBox::place( screen, whole );
	const Int away = -4 * whole.hi.x;
	for (GameWindow *child = screen->winGetChild(); child; child = child->winGetNext())
	{
		Int cx, cy;
		child->winGetPosition( &cx, &cy );
		if (cx != away || cy != away)
		{
			ICoord2D desktop;
			desktop.x = cx;
			desktop.y = cy;
			theDesktopAt[ child ] = desktop;
			child->winSetPosition( away, away );
		}
	}

	GameWindow *exit = TheWindowManager->winGetWindowFromId( screen, exitID );
	if (exit != NULL)
		exit->winHide( TRUE );
	if (screen->winGetDrawFunc() != pageDraw)
		screen->winSetDrawFunc( pageDraw );
	if (theSheetTitle == NULL)
		theSheetTitle = TheDisplayStringManager->newDisplayString();
	GameFont *font = TouchUI_font( TOUCH_TEXT_TITLE_DP, TRUE );
	theSheetTitle->setFont( font );
	theSheetTitle->setText( UIStyle::fitText( UIStyle::capitals( TheGameText->fetch( "GUI:TouchPromote" ) ), font, s.title.width() ) );
}

//-----------------------------------------------------------------------------
/** A phone's BACK, the sheet's and no window's (it stands outside the fitted window, so the touch
	* layer hands its fingers here): pressed and lifted on it, the screen closes as Escape does. */
//-----------------------------------------------------------------------------
Bool GeneralsExpPoints_touchBack( Int x, Int y, Bool down )
{
	if (TheControlBar == NULL || !TheControlBar->isPurchaseScienceVisible())
		return FALSE;
	const Bool onBack = TouchBox::holds( TouchBox::sheet( FALSE ).back, x, y );
	if (down)
	{
		theBackDown = onBack;
		return onBack;
	}
	const Bool close = theBackDown && onBack;
	const Bool was = theBackDown;
	theBackDown = FALSE;
	if (close)
	{
		theArmedCameo = NULL;
		TheControlBar->hidePurchaseScience();
	}
	return was;
}

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

