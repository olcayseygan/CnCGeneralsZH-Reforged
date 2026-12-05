// Ally views (AllyViews.h).  Each player's cursor and camera footprint go to the seats allied with
// them at most ten times a second, skipped while nothing moved and repeated once a second while it
// sits still; a report not repeated for two and a half seconds fades out over the next second, which
// is what an ally who alt-tabbed or dropped looks like.  The minimap (W3DRadar) and the pool on the
// map (W3DInGameUI) draw what AllyViews_forDraw hands them.
//
// Thread: LOGIC-THREAD.md.  AllyViews_note runs in the network's update and AllyViews_update in the
// client's, both before the tick goes to the logic thread, so the player reads here never meet a tick.
// The radar draws inside the render's window and reads only the copies made here.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/AllyViews.h"

#include "Lib/Clock.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Mouse.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetCommandMsg.h"
#include "GameNetwork/NetworkInterface.h"

namespace
{
	const UnsignedInt SEND_INTERVAL_MS = 100;		///< ten a second
	const UnsignedInt IDLE_RESEND_MS = 1000;		///< a still mouse and camera still say so, or they would time out
	const UnsignedInt HOLD_MS = 2500;						///< heard from this recently, drawn at full strength
	const UnsignedInt STALE_MS = 3500;					///< and faded out entirely by here
	const Real EASE_MS = 110.0f;								///< how long the pool takes to catch up with a new report
	const Real JUMP_DIST = 400.0f;							///< further than this it snaps: a camera jump is not a mouse move

	struct Heard
	{
		Short coords[ NetAllyViewCommandMsg::COORD_COUNT ];
		UnsignedInt heardMs;
		Bool known;
		Bool refusedLogged;
		Real shownX, shownY;			///< the pool, eased towards the reported cursor
		Bool shownValid;
	};

	Heard s_heard[ MAX_SLOTS ];
	AllyViewForDraw s_draw[ MAX_SLOTS ];
	UnicodeString s_names[ MAX_SLOTS ];
	UnsignedInt s_easedMs = 0;
	Short s_sent[ NetAllyViewCommandMsg::COORD_COUNT ];
	UnsignedInt s_sentMs = 0;
	SlotMask s_loggedMask = 0;

	UnsignedInt nowMs( void )
	{
		return MAX( 1u, (UnsignedInt)Clock_Milliseconds() );
	}

	/// a shared-seat game (co-op, Captain) puts several slots on one Player, so a slot's Player is the
	/// seat table's answer there and "player<slot>" would miss every seat past a team's first
	Player *playerAtSlot( Int slot )
	{
		if( ThePlayerList->hasSharedSeats() && ThePlayerList->getSlotPlayer( slot ) != NULL )
			return ThePlayerList->getSlotPlayer( slot );
		AsciiString name;
		name.format( "player%d", slot );
		return ThePlayerList->findPlayerWithNameKey( TheNameKeyGenerator->nameToKey( name ) );
	}

	/// the local seat's slot, or -1 for none (an observer still has one; isPlayerActive turns it away).
	/// The Player's slot is its team's first seat, so a mate asks the lobby for its own
	Int localSlot( void )
	{
		if( ThePlayerList->hasSharedSeats() && TheGameInfo != NULL )
			return TheGameInfo->getLocalSlotNum();
		Player *local = ThePlayerList->getLocalPlayer();
		return local != NULL ? ThePlayerList->getSlotIndex( local->getPlayerIndex() ) : -1;
	}

	/// a seat sharing this machine's Player: drawn in its own lobby colour under its own name, since
	/// the Player's colour and joined name are the whole team's
	Bool slotIsSeatMate( Int slot, Int mySlot, const Player *player )
	{
		return ThePlayerList->hasSharedSeats() && slot != mySlot && player == ThePlayerList->getLocalPlayer();
	}

	/// is the player at that slot one this machine draws: both active, and a seat mate or allied both ways
	Bool slotIsAlly( Int slot, Int mySlot, Player *player )
	{
		Player *local = ThePlayerList->getLocalPlayer();
		if( player == NULL || local == NULL || !player->isPlayerActive() || !local->isPlayerActive() )
			return FALSE;
		if( slotIsSeatMate( slot, mySlot, player ) )
			return TRUE;
		return AllyViews_accepts( slot, mySlot, player->getRelationship( local->getDefaultTeam() ),
															local->getRelationship( player->getDefaultTeam() ) );
	}

	/// this machine's cursor and camera to its allies, when due
	void sendLocal( Int mySlot )
	{
		const UnsignedInt now = nowMs();
		if( s_sentMs != 0 && now - s_sentMs < SEND_INTERVAL_MS )
			return;
		if( TheTacticalView == NULL || TheTerrainLogic == NULL )
			return;

		// at the ground under the look point, as the observer camera measures a screen
		Coord3D at;
		TheTacticalView->getPosition( &at );
		Coord3D corners[ 4 ];
		TheTacticalView->getScreenCornerWorldPointsAtZ( &corners[ 0 ], &corners[ 1 ], &corners[ 2 ], &corners[ 3 ],
																										 TheTerrainLogic->getGroundHeight( at.x, at.y ) );
		Coord3D cursor;
		Bool hasCursor = FALSE;
		if( TheMouse != NULL )
			hasCursor = TheTacticalView->screenToTerrain( &TheMouse->getMouseStatus()->pos, &cursor );

		Short coords[ NetAllyViewCommandMsg::COORD_COUNT ];
		AllyViews_pack( hasCursor ? &cursor : NULL, corners, coords );
		if( s_sentMs != 0 && now - s_sentMs < IDLE_RESEND_MS && memcmp( coords, s_sent, sizeof( coords ) ) == 0 )
			return;

		SlotMask mask = 0;
		for( Int slot = 0; slot < MAX_SLOTS; ++slot )
			if( slot != mySlot && slotIsAlly( slot, mySlot, playerAtSlot( slot ) ) )
				mask |= slotBit( slot );

		if( mask != s_loggedMask )
		{
			DEBUG_LOG(( "ALLYVIEW slot %d sends to mask %X\n", mySlot, (UnsignedInt)mask ));
			s_loggedMask = mask;
		}
		if( mask == 0 )
			return;

		TheNetwork->sendAllyView( coords, mask );
		memcpy( s_sent, coords, sizeof( coords ) );
		s_sentMs = now;
	}
}

//-------------------------------------------------------------------------------------------------
Bool AllyViews_accepts( Int senderSlot, Int localSlot, Relationship senderToLocal, Relationship localToSender )
{
	if( senderSlot < 0 || senderSlot >= MAX_SLOTS || senderSlot == localSlot )
		return FALSE;
	return senderToLocal == ALLIES && localToSender == ALLIES;
}

//-------------------------------------------------------------------------------------------------
void AllyViews_pack( const Coord3D *cursor, const Coord3D *corners, Short *coords )
{
	coords[ 0 ] = cursor ? NetAllyViewCommandMsg::packCoord( cursor->x ) : NetAllyViewCommandMsg::NO_CURSOR;
	coords[ 1 ] = cursor ? NetAllyViewCommandMsg::packCoord( cursor->y ) : 0;
	for( Int c = 0; c < 4; ++c )
	{
		coords[ 2 + c * 2 ] = NetAllyViewCommandMsg::packCoord( corners[ c ].x );
		coords[ 3 + c * 2 ] = NetAllyViewCommandMsg::packCoord( corners[ c ].y );
	}
}

//-------------------------------------------------------------------------------------------------
void AllyViews_note( Int slot, const Short *coords )
{
	if( slot < 0 || slot >= MAX_SLOTS )
		return;
	Heard &heard = s_heard[ slot ];
	if( !heard.known )
		DEBUG_LOG(( "ALLYVIEW first report from slot %d, cursor %d,%d\n", slot, coords[ 0 ], coords[ 1 ] ));
	memcpy( heard.coords, coords, sizeof( heard.coords ) );
	heard.heardMs = nowMs();
	heard.known = TRUE;
}

//-------------------------------------------------------------------------------------------------
void AllyViews_update( void )
{
	for( Int slot = 0; slot < MAX_SLOTS; ++slot )
		s_draw[ slot ].drawn = FALSE;

	// TheNetwork is the whole test for "is this a game with other people in it"
	if( !TheGlobalData->m_showAllyViews || TheNetwork == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
		return;

	const Int mySlot = localSlot();
	if( mySlot < 0 )
		return;

	sendLocal( mySlot );

	// ten reports a second drawn raw would step; eased over a tenth of a second they read as one hand
	// moving.  Here and not in a draw: the pool goes down in the terrain pass and the name over it later
	const UnsignedInt now = nowMs();
	const UnsignedInt elapsedMs = s_easedMs == 0 ? 0 : now - s_easedMs;
	s_easedMs = now;
	const Real step = min( 1.0f, (Real)elapsedMs / EASE_MS );

	for( Int slot = 0; slot < MAX_SLOTS; ++slot )
	{
		Heard &heard = s_heard[ slot ];
		if( !heard.known || now - heard.heardMs >= STALE_MS )
			continue;

		// decided here and not by the sender's mask: a machine made to send to everyone gets the same answer
		Player *player = playerAtSlot( slot );
		if( !slotIsAlly( slot, mySlot, player ) )
		{
			if( !heard.refusedLogged )
				DEBUG_LOG(( "ALLYVIEW report from slot %d refused, not an ally of slot %d\n", slot, mySlot ));
			heard.refusedLogged = TRUE;
			continue;
		}

		AllyViewForDraw &draw = s_draw[ slot ];
		draw.drawn = TRUE;
		draw.hasCursor = heard.coords[ 0 ] != NetAllyViewCommandMsg::NO_CURSOR;
		draw.cursor.x = heard.coords[ 0 ];
		draw.cursor.y = heard.coords[ 1 ];
		for( Int c = 0; c < 4; ++c )
		{
			draw.corners[ c ].x = heard.coords[ 2 + c * 2 ];
			draw.corners[ c ].y = heard.coords[ 3 + c * 2 ];
		}
		draw.color = clientPlayerColor( player );
		s_names[ slot ] = player->getPlayerDisplayName();
		const GameSlot *seat = TheGameInfo != NULL ? TheGameInfo->getConstSlot( slot ) : NULL;
		if( seat != NULL && slotIsSeatMate( slot, mySlot, player ) )
		{
			const MultiplayerColorDefinition *seatColor = TheMultiplayerSettings->getColor( seat->getColor() );
			if( seatColor != NULL && seat->getColor() >= 0 )
				draw.color = seatColor->getColor();
			s_names[ slot ] = seat->getName();
		}

		const UnsignedInt age = now - heard.heardMs;
		draw.fade = age <= HOLD_MS ? 1.0f : 1.0f - (Real)( age - HOLD_MS ) / (Real)( STALE_MS - HOLD_MS );

		if( !draw.hasCursor )
		{
			heard.shownValid = FALSE;
			continue;
		}
		const Real dx = draw.cursor.x - heard.shownX, dy = draw.cursor.y - heard.shownY;
		if( !heard.shownValid || dx * dx + dy * dy > JUMP_DIST * JUMP_DIST )
		{
			heard.shownX = draw.cursor.x;
			heard.shownY = draw.cursor.y;
			heard.shownValid = TRUE;
		}
		else
		{
			heard.shownX += dx * step;
			heard.shownY += dy * step;
		}
		// the height off this machine's own terrain, read here, outside the render's window
		draw.pool.set( heard.shownX, heard.shownY, TheTerrainLogic->getGroundHeight( heard.shownX, heard.shownY ) );
	}
}

//-------------------------------------------------------------------------------------------------
const UnicodeString &AllyViews_name( Int slot )
{
	return s_names[ slot ];
}

//-------------------------------------------------------------------------------------------------
void AllyViews_reset( void )
{
	memset( s_heard, 0, sizeof( s_heard ) );
	memset( s_draw, 0, sizeof( s_draw ) );
	for( Int slot = 0; slot < MAX_SLOTS; ++slot )
		s_names[ slot ].clear();
	s_easedMs = 0;
	s_sentMs = 0;
	s_loggedMask = 0;
}

//-------------------------------------------------------------------------------------------------
const AllyViewForDraw &AllyViews_forDraw( Int slot )
{
	return s_draw[ slot ];
}
