// Alt and a click on a piece of the HUD tells the allies what it shows: the cash, the power, a
// superweapon's clock, whether a button can be used.  It goes out as a line of chat holding names and
// numbers instead of words, so each machine reads it in its own language with its own pictures.
// Client only: chat never reaches the logic.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once

#ifndef __HUDCALL_H__
#define __HUDCALL_H__

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

class Image;
class Player;

struct HudCall
{
	enum Kind { CALL_CASH, CALL_ENERGY, CALL_SUPERWEAPON, CALL_BUTTON, CALL_KIND_COUNT };
	enum State { CALL_READY, CALL_WAITING, CALL_SHORT_OF_CASH, CALL_BUYABLE, CALL_NOT_YET, CALL_STATE_COUNT };

	Kind kind;
	AsciiString name;				///< the superweapon's special power or the command button; "-" for the other two kinds
	State state;
	Int number;							///< the cash, the power made, the seconds to go or the cash short
	Int other;							///< the power used, or whose superweapon by player index
};

UnicodeString HudCall_write( const HudCall &call );
/// FALSE for any other line of chat, and for a call no HUD of ours wrote: it came over the network
Bool HudCall_read( const UnicodeString &line, HudCall *call );

/// what the call says in this machine's language, empty when it names something this game does not have
UnicodeString HudCall_words( const HudCall &call, const Player *sender );
const Image *HudCall_picture( const HudCall &call );

/** Alt and the left button at `mouse`.  TRUE when a piece of the HUD stood there and the press is spent;
	* one call a second goes out, like a signal. */
Bool HudCall_press( const ICoord2D &mouse );

#endif // __HUDCALL_H__
