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

// FILE: OnlineHome.h /////////////////////////////////////////////////////////////////////////////
//
// The online home's board and what its panes are drawn with (OnlineHome.cpp), for WOLWelcomeMenu.cpp and
// the panes themselves.  The home is the one online page over a live scene, so its board is not the
// menu board: it is scaled by the height alone, the left column stands at the screen's left, the right
// column at its right, and the stage between them takes the difference.  On 16:9 the two are the same.
//
// A pane is a plain window of the master with a draw callback.  It draws its words as it goes, each
// string kept while it is drawn, and lays a cell over every part that can be pressed.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_HOME_H_
#define _ONLINE_HOME_H_

#include <vector>

#include "Lib/BaseType.h"
#include "GameClient/Color.h"
#include "GameClient/GameWindow.h"
#include "GameClient/UIStyle.h"
#include "Common/UnicodeString.h"
#include "GameNetwork/Online/OnlineProfile.h"

class GameFont;
class Image;
struct GameModeCard;
struct LobbyKindCount;

/// a length at 1080 inside a pane, never under 1 (a phone's panes draw larger), and pixels back to that
Int homePx( Real at1080 );
Real homeUnits( Int pixels );
/// a rectangle at 1080 on the screen: an edge up to HOME_LEFT_ANCHORED is measured from the screen's left, one
/// past it from the right
enum { HOME_LEFT_ANCHORED = 1300 };
IRegion2D homeRect( Int left, Int top, Int right, Int bottom );
/// the calls that follow measure on the menu board (UIStyle::boardFit), for what stands among a page's own windows
/// there; every call puts the home's board back with FALSE.  A finger's rows and the 13 dp text floor need more room than
/// a mouse's: a phone's panes draw everything in them that much larger
const Real HOME_TOUCH_SCALE = 1.6f;
void homeStandOn( Bool menuBoard, Real touchScale = HOME_TOUCH_SCALE );
/// a window's rectangle on the screen
IRegion2D homeWindowBox( GameWindow *window );
/// the stage is too narrow for the unit's figures beside its name (4:3): they stand under it
Bool homeNarrow( void );
/// the room for the unit, from the header to the line its feet are on: between the home's two columns, right of a
/// profile's blocks, over a battle pass's track, or left of the sign-in card.  A page sets its place before it opens
/// the stage
enum HomeStagePlace { HOME_STAGE_HOME, HOME_STAGE_PROFILE, HOME_STAGE_PASS, HOME_STAGE_SIGN_IN };
void homeSetStage( HomeStagePlace place );
IRegion2D homeStage( void );
GameFont *homeFont( Int px1080, Bool bold = FALSE );

enum HomeAlign { HOME_LEFT, HOME_RIGHT, HOME_CENTRE };
/// words from x (their left edge, right edge or centre), centred on middle, shortened to widest when it is
/// given: a label by its language's rule, a player's own name with an ellipsis.  Their width
Int homeWords( const UnicodeString &words, GameFont *font, Int x, Int middle, Color color, HomeAlign align = HOME_LEFT,
	Int widest = 0, Bool name = FALSE );
Int homeWidth( const UnicodeString &words, GameFont *font );
/** A player's shown name, the one way every page draws it: his name in color, his clan before it and his tag after it
	* smaller and grey, on one baseline.  Without room for all of it the tag goes first, then the size steps down as far
	* as smallest, then the name's end goes; the clan stays, and a list where two names would then read alike keeps both
	* tags.  In a pane that is drawing, a name without its tag has the whole of it as its tooltip. */
struct HomeName
{
	Int width;
	UnicodeString lostTag;		///< the tag there was no room for, which a card's head puts on its status line
};
HomeName homeName( const AsciiString &nick, Int text1080, Bool bold, Int x, Int middle, Color color, HomeAlign align, Int widest,
	Int smallest = 0 );
/// how wide the whole of it stands
Int homeNameWidth( const AsciiString &nick, Int text1080, Bool bold = FALSE );
/// the same name for a page that lays its own strings out, in one font: the clan, the name afterClan past it, the tag
/// beforeTag past that, the two in quiet and drop lower than the name's middle
struct HomeNamePieces
{
	GameFont *font, *quiet;
	UnicodeString clan, name, tag;
	Int afterClan, beforeTag, drop, width;
};
HomeNamePieces homeNamePieces( const UnicodeString &name, GameFont *font, Int widest );
/// a section's name: 14 px bold capitals, letter spaced
Int homeCapitals( const UnicodeString &words, Int x, Int middle, Color color, HomeAlign align = HOME_LEFT, Int widest = 0 );
/// a paragraph broken to widest, at most mostLines; the lines, good until the next pass
const std::vector<UnicodeString> &homeLines( const UnicodeString &words, GameFont *font, Int widest, Int mostLines );

/// black, or that color, over a rectangle in bands, its alpha going from first to last, sideways or down
void homeFade( const IRegion2D &r, Int first, Int last, Bool sideways, Color color = GameMakeColor( 0, 0, 0, 255 ) );
void homeFill( const IRegion2D &r, Color color );
void homeEdge( const IRegion2D &r, Color color );
/// a card: glass over the live scene in a 1 px edge
void homeBox( const IRegion2D &box );
/// a "?" where a rank portrait would stand
void homeWell( const IRegion2D &box );
void homePortrait( const Image *portrait, const IRegion2D &box );
/// the local player's rank portrait, in the uniform of the side he picked
const Image *homeMyPortrait( UIStyle::RatingTier tier );
/// a player's, the local one's too.  NULL, a "?" well, until the server said what he is: he is asked about once a
/// visit, as he comes into sight, a few players a second
const Image *homePlayerPortrait( Int id, const AsciiString &nick );
/// a clan's plate: the brackets of its tag, which goes between them where there is room for the words
void homeClanPlate( const IRegion2D &at );
/// an army's picture, NULL for Random and the observer
const Image *homeArmyPortrait( Int playerTemplate );
/// the same by the name the site keeps ("FactionChinaTankGeneral"), empty for Random, and what a card calls it
const Image *homeArmyPicture( const AsciiString &army );
UnicodeString homeArmyName( const AsciiString &army );
/// "a · b", how long ago in the coarsest unit that says it, and a share of games won, "-" of none
UnicodeString homeJoined( const UnicodeString &first, const UnicodeString &second );
UnicodeString homeAge( Int seconds );
UnicodeString homePercent( Int part, Int whole );
/// a game's W or L on its colour
void homeResultChip( const IRegion2D &at, Bool won );
/// a seat's colour, grey and "Random" for none, and its square with a "?" for none
Color homeSeatColor( Int color );
UnicodeString homeColorName( Int color );
void homeSwatch( const IRegion2D &at, Int color );
/// a presence or unread lamp
void homeDot( Int left, Int middle, Color color );
void homeDisc( Int centre, Int middle, Int radius, Color color );
void homeRing( Int centre, Int middle, Int radius, Color color );
/// a line through points on the screen, stroke wide at 1080, and the shape they enclose
void homeStroke( const std::vector<ICoord2D> &points, Real stroke, Color color );
void homeArea( const std::vector<ICoord2D> &points, Color color );
/// a small line drawing in the middle of a rectangle: a tick, a cross, the chevrons right, down and left, a plus
enum HomeMark { HOME_MARK_YES, HOME_MARK_NO, HOME_MARK_CLOSED, HOME_MARK_OPEN, HOME_MARK_BACK, HOME_MARK_PLUS };
void homeMark( const IRegion2D &box, HomeMark mark, Color color, Real larger = 1.0f );
/// a round trip as four bars, 22 wide from left, none lit for an unknown one (-1)
void homePingBars( Int left, Int middle, Int ms );
/// a room's lock, 15 square from left
void homeLock( Int left, Int middle );

/// a pane's part that answers a click (press) and a right click or a long press (menu), with its index
typedef void (*HomePress)( Int index );
void homeCell( GameWindow *pane, const IRegion2D &at, HomePress press, Int index = 0, HomePress menu = NULL );
/// a press on that index is the second click of a double one; told of every press on the list
Bool homePressedTwice( Int index );
/// the pointer over that part of the pane, with nothing on top of the pane there
Bool homeHovered( GameWindow *pane, const IRegion2D &at );
/// a key drawn in a pane, with its cell; a disabled one has none
void homeKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, HomePress press, Int index = 0,
	Bool enabled = TRUE, Int text1080 = 14 );
/// the same with a second line under the words, as PLAY has, and the lit look
void homeMainKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, HomePress press,
	Bool enabled, Bool primary, Int text1080 );
/// a key that gives something up: red, with a second line or none, and a cross beside its words where it is asked for
extern const Color HOME_RED;
void homeRedKey( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, const UnicodeString &line, Bool crossed, HomePress press,
	Int index = 0, Int text1080 = 16 );
/// a box over the page, which it blurs and darkens: its title over a rule, another rule keysTall over its foot, and a
/// click beside it is close's
void homeBoxGround( GameWindow *pane, const IRegion2D &box, const UnicodeString &title, Real keysTall, HomePress close );
/// a tab drawn in a pane, with its cell
enum { HOME_TAB_TEXT = 16 };		///< a tab's words, at 1080
void homeTab( GameWindow *pane, const IRegion2D &at, const UnicodeString &words, Bool open, HomePress press, Int index,
	Int text1080 = HOME_TAB_TEXT );
/// a map's shown name: the map cache's, "Random" for a generated one, else its file's stem
UnicodeString homeMapName( const AsciiString &path );
/// its preview, NULL for one without: a search of the files, so one a pass and never the same twice
const Image *homeMapPicture( const AsciiString &map );
/// beside a list, how much of its lines is in sight: first to end of all.  With a pane and toLine it answers a click
/// and a drag there with the line that goes first
void homeScrollBar( const IRegion2D &track, Int first, Int end, Int all, GameWindow *pane = NULL, HomePress toLine = NULL );
/// the answering part alone, for a bar its page draws itself; one wider than tall slides sideways
void homeTrack( const IRegion2D &track, Int shown, Int all, GameWindow *pane, HomePress toLine );
/// today's game, one kind a day, and its card in a pane: the painting, its name and fact, who plays it and how many
/// rooms are open, and PLAY, which hands play the kind's HostGameMode
GameModeCard homeToday( void );
void homeTodayCard( GameWindow *pane, const IRegion2D &at, const LobbyKindCount &count, HomePress play, Bool enabled );
/// the server's notice on a card that wide in pixels: its height at 1080, 0 while the server has none, and the card's
/// words, on the ground its page gave it
Int homeNoticeTall( Int width );
void homeNoticeCard( const IRegion2D &at );
/// a master's push button drawn at the home's sizes: the words, and a second line under them for PLAY
void homeButton( GameWindow *button, Bool primary, Int text1080, const UnicodeString &line = UnicodeString::TheEmptyString );
/// a text field stood at a rectangle of the screen, with a muted hint while nothing is typed; mostCharacters of text
void homeEntry( GameWindow *entry, const IRegion2D &at, const UnicodeString &hint, Int mostCharacters );
/// one made in code, for homeEntry to stand; owner hears GEM_EDIT_DONE and GEM_UPDATE_TEXT
GameWindow *homeMakeEntry( GameWindow *parent, const char *name, GameWindow *owner );
/// a search field's ground with its lens, lit while its entry is typed in; the part of it the entry stands in; the
/// entry stood there; and whether a name holds what was typed
void homeSearchField( const IRegion2D &field, const GameWindow *entry );
IRegion2D homeSearchWords( const IRegion2D &field );
void homeSearchEntry( GameWindow *entry, const IRegion2D &field, const UnicodeString &hint, Int mostCharacters );
Bool homeSearchFinds( const UnicodeString &name, const UnicodeString &typed );

/// the pane draws with draw, answers its cells, and hands the wheel, or a finger's drag, to wheel (+1 down)
void homePane( GameWindow *pane, GameWinDrawFunc draw, HomePress wheel = NULL );
/// a pane made in code, under a page's window or over everything (NULL); a pixel large until it is placed
GameWindow *homeMakePane( GameWindow *parent, const char *name, GameWinSystemFunc system, GameWinDrawFunc draw, HomePress wheel = NULL );
/// what opens over a page stands on a darker card, for muted words over snow at noon, a phone's over the page's other
/// panes; a click on it reaches nothing under it
void homePanelGround( GameWindow *pane, const IRegion2D &box );
/// a pane's own draw starts here: its rectangle on the screen, its cells gone
IRegion2D homePaneBegin( GameWindow *pane );
/// a rectangle inside a pane, at 1080 from its top left
IRegion2D homeIn( const IRegion2D &pane, Real left, Real top, Real right, Real bottom );

/// The side bar that slides in over a page, PLAY's and a room's.  Its content stands in one column down the right
/// side, PLAY's key at its foot; a phone's covers the screen, with a second column beside that one.
enum { HOME_BAR_LEFT = 1430, HOME_BAR_TOP = 112, HOME_BAR_COLUMN = 400, PLAY_LEFT = 1460, PLAY_TOP = 948, PLAY_RIGHT = 1860, PLAY_BOTTOM = 1028 };
/// TOUCH_KEY is 48 dp; Tools/online_layout.py has T_PLAY_LEFT and T_PLAY_TOP
enum { TOUCH_PLAY_LEFT = 1220, TOUCH_PLAY_TOP = 880, TOUCH_ASIDE_LEFT = 540, TOUCH_BAR_TOP = 40, TOUCH_KEY = 112 };
IRegion2D homePlayBox( void );
/// the window's place on the screen: from the header down, or a phone's whole screen
IRegion2D homeBarPane( void );
/// the page behind it blurred and dark, then the bar's ground with a mode's painting at its head; a click beside it is
/// close's, as its fold key's is.  slide is how far it still has to come in, in pixels, and the bar comes back at its
/// place on the way
IRegion2D homeBarGround( GameWindow *pane, Int hostMode, UnsignedInt since, HomePress close, Int &slide );
/// a bar that belongs to its page and never slides, from its head down to the screen's foot: the picture, or a mode's
/// painting without one, over that head, and gone between those two heights
void homeStandingBar( GameWindow *pane, const IRegion2D &head, Int fadeTop, Int fadeFoot, const Image *art, Int hostMode );
/// where the offline pages have it
void homeStandingBar( GameWindow *pane, const Image *art, Int hostMode );
/// the fold key, after everything the bar draws
void homeBarFold( GameWindow *pane, const IRegion2D &bar, HomePress close );
/// the docked friends list's lines: a head for every group that has somebody, over its friends
enum HomeFriendGroup { HOME_REQUESTS, HOME_IN_MATCH, HOME_IN_ROOM, HOME_ONLINE, HOME_OFFLINE, HOME_FRIEND_GROUPS };
struct HomeFriendLine
{
	HomeFriendGroup group;
	Int count;						///< on a head, how many the group has; 0 on a friend
	OnlineFriend row;
	OnlineClanInvitation asked;		///< a clan's request, its id 0 on a friend
};
/// a request either way is one of the first group's, and a clan's with them; a blocked player nobody's; the offline
/// ones' names only when open
void homeFriendLines( const std::vector<OnlineFriend> &rows, const std::vector<OnlineClanInvitation> &clans, Bool offlineOpen,
	std::vector<HomeFriendLine> &lines );

/// every window of the panel from the menu board, where the master was fitted, to the home's
void homePlace( GameWindow *panel );
/// the page's own draw, before its panes: the dark under the columns and the figures, frame A, the title,
/// the server
void homeHead( Bool stage );
/// the offline game's head (SoloShell.h): its own title, no server, and nothing dark over the battle's middle
void homeHeadOffline( Bool isOffline );
/// the same without a ground, for a page that darkens its own scene
void homeHeadFrame( void );
/// the head's title and the server alone, for a head drawn again over a bar
void homeHeadWords( void );
/// what stands between those two, in pixels: the title ends before left, the server between right and keys
/// (OnlineHead.cpp).  Every value 0 puts the masters' own tabs back
void homeHeadRoom( Int tabsRight, Int keysLeft );
/// where the title ends
Int homeTitleRight( void );
/// a length and a font of the head's, which a phone draws at the board's own size and not its panes'
Int homeHeadPx( Real at1080 );
GameFont *homeHeadFont( Int px1080, Bool bold = FALSE );
/// a line icon of the kit (Tools/options_icons.py: "Gear") in a colour, size1080 across around a point
void homeIcon( const char *icon, Int centre, Int middle, Int size1080, Color color );
void homeTick( void );			///< once a pass of the home: strings not drawn lately go
void homeShutdown( void );	///< every string and cell

#endif // _ONLINE_HOME_H_
