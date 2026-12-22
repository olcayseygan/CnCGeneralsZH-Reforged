// Everything the match says in words, in the command bar's metal: the chat over the money tab, the feed of
// the match's events at the top left, and the one refusal over the bar.  The Classic layout and touch keep
// EA's message lines (MatchMessages_on).  Client only: logic tells it what happened (each entry point
// queues itself past the tick) and never reads it back.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __MATCHMESSAGES_H__
#define __MATCHMESSAGES_H__

#include "GameClient/InGameUI.h"

class GameWindow;
class Image;
class Player;
class ThingTemplate;
class UnicodeString;
class WinInstanceData;

/// what the feed tells; MatchMessages.cpp's EVENT_RULES says who reads each and in what ink
enum MatchNote
{
	NOTE_BUILT,					///< a superweapon stands
	NOTE_READY,					///< a superweapon is charged
	NOTE_FIRED,					///< a superweapon went off
	NOTE_USED,						///< a general's power
	NOTE_RANK,						///< a promotion; number is the new rank
	NOTE_LOST,						///< a hero died
	NOTE_CAPTURED,				///< a building taken
	NOTE_BOUNTY,					///< cash for a kill; number is the sum
	NOTE_MONEY,					///< cash given to another player; number is the sum
	NOTE_DEFEATED,
	NOTE_LEFT,
	NOTE_NO_DOZER,
	NOTE_NO_WORKER,
	NOTE_COUNT
};

/// the new chat, feed and refusal are drawn; FALSE keeps EA's lines (the Classic layout, touch, -headless)
Bool MatchMessages_on( void );

/// a line `from` said; toAllies when only his allies were sent it, picture what a HUD call is about (NULL for none)
void MatchMessages_chat( Player *from, const UnicodeString &words, Bool toAllies, const Image *picture );

/** An ally's signal as a line of chat: its sign, `word`, and the thing it was put on by picture and name.
	* A click on the line looks at `target` where it is, or at `place`. */
void MatchMessages_signal( Player *from, SignalKind kind, const UnicodeString &word, const InGameUI::SignalTarget &target,
	const Coord3D &place );

/// is the local player on `player`'s side: himself or a mutual ally; a watcher is on everybody's
Bool MatchMessages_isOnSideOf( const Player *player );

/// a thing's button picture, else the portrait it shows when selected; NULL for one with neither
const Image *MatchMessages_picture( const ThingTemplate *thing );

/** Something `who` did, for whoever may know of it.  picture, about and place may be NULL; only his own side
	* is given the place.  The same event from the same player within three seconds joins the plate that
	* stands.  FALSE while the new feed is off, so the caller says it in EA's line instead. */
Bool MatchMessages_note( MatchNote event, Player *who, const Image *picture = NULL, Int number = 0, Player *about = NULL,
	const Coord3D *place = NULL );

/// a plain message as a plate of the feed, NULL color in white; a click on one with a place looks there
void MatchMessages_text( const UnicodeString &words, const Color *color, const Coord3D *place );

/// why an order was refused: one line over the bar for two seconds, a new one in the old one's place
void MatchMessages_refuse( const UnicodeString &words );

/// the shut chat's fresh lines, the feed and the refusal (InGameUI::postDraw)
void MatchMessages_draw( void );
/// nothing said stays, and the text it was drawn with is given back
void MatchMessages_clear( void );
/// a press on a line with a place looks there; TRUE when one was hit
Bool MatchMessages_click( const ICoord2D *mouse, Bool cancel );
/// where the feed ends with all its plates up
Int MatchMessages_feedFoot( void );

// The open box over InGameChat.wnd, whose entry field takes the typing
void MatchMessages_openBox( GameWindow *parent, GameWindow *entry );		///< dress the layout's windows in the box
void MatchMessages_drawBox( GameWindow *parent, WinInstanceData *instance );
/// a press, a lift or the wheel over the box, all of which are its own; FALSE for any other message
Bool MatchMessages_boxInput( UnsignedInt message, const ICoord2D &mouse );
void MatchMessages_scroll( Int lines );		///< older for more than 0

#endif // __MATCHMESSAGES_H__
