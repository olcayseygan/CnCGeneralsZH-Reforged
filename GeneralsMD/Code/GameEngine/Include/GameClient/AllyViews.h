// Ally views (AllyViews.cpp): in a network game each player's cursor and the ground their camera shows
// go to their allies ten times a second, and the minimap draws them in that ally's colour.  Client
// only.  The reports travel on NETCOMMANDTYPE_ALLYVIEW, which takes no command id, is never acked,
// resent or recorded and is never frame-synchronized, so nothing here reaches the simulation, its CRC
// or a replay.  Whether the sender is an ally is decided here on the receiving end, never by the
// sender's mask.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef ALLYVIEWS_H
#define ALLYVIEWS_H

#include "Lib/BaseType.h"
#include "Common/GameCommon.h"
#include "GameClient/Color.h"

/// one ally's report as the minimap draws it, filled at the client update so the draw reads no player
struct AllyViewForDraw
{
	Bool drawn;							///< allied, heard from in the last few seconds, and the option on
	Bool hasCursor;					///< FALSE while that ally's mouse is over no ground
	Coord2D cursor;
	Coord2D corners[ 4 ];		///< the camera's ground footprint: upper left, upper right, lower right, lower left
	Color color;						///< that ally's player colour
};

/// a report off the network, from that slot
extern void AllyViews_note( Int slot, const Short *coords );

/// once a client update, outside the render's window: send this machine's report when due, and work
/// out who is drawn and in what colour
extern void AllyViews_update( void );

/// forget every report, for the start and end of a match
extern void AllyViews_reset( void );

/// what the minimap draws for that slot
extern const AllyViewForDraw &AllyViews_forDraw( Int slot );

/// whether the receiver draws a report: another seat, allied both ways
extern Bool AllyViews_accepts( Int senderSlot, Int localSlot, Relationship senderToLocal, Relationship localToSender );

/// the wire's ten coordinates from a cursor (NULL for none) and the camera's four ground corners
extern void AllyViews_pack( const Coord3D *cursor, const Coord3D *corners, Short *coords );

#endif
