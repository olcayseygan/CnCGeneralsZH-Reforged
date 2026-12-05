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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: PlayerList.h ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information					         
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  PlayerList.h
//
// Created:    Steven Johnson, October 2001
//
// Desc:			 @todo
//
//-----------------------------------------------------------------------------

#pragma once

#ifndef _PLAYERLIST_H_
#define _PLAYERLIST_H_

#include "Common/SubsystemInterface.h"
#include "Common/GameCommon.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Snapshot.h"

class DataChunkInput;
struct DataChunkInfo;
class DataChunkOutput;
class GameInfo;
class Player;
class Team;
class TeamFactory;

//-------------------------------------------------------------------------------------------------
enum AllowPlayerRelationship
{
	ALLOW_SAME_PLAYER			= 0x01,		///< allow only objects of the same player as m_obj
	ALLOW_ALLIES					= 0x02,		///< allow objects that m_obj considers allies
	ALLOW_ENEMIES					= 0x04,		///< allow objects that m_obj considers enemy 
	ALLOW_NEUTRAL					= 0x08		///< allow objects that m_obj considers neutral
};


//-------------------------------------------------------------------------------------------------
/**
	This is a singleton class that maintains the list of Players.
*/
class PlayerList : public SubsystemInterface,
									 public Snapshot
{

public:

	PlayerList();
	~PlayerList();

	// subsystem methods
	virtual void init( void );
	virtual void reset( void );
	virtual void update( void );

	virtual void newGame( void ); // called during GameLogic::startNewGame()
	virtual void newMap( void );	 // Called after a new map is loaded.

	void teamAboutToBeDeleted(Team* team);

	/**
		return the total number of players (including the neutral player).
	*/
	inline Int getPlayerCount() { return m_playerCount; }

	/**
		return the nth player. Note that players are in an arbitrary order.
		you should generally only use this if you want to iterate thru
		all players, NOT to get a specific player!
	*/
	Player *getNthPlayer(Int i);

	/**
		return the "neutral" Player. there is always a player that is "neutral" wrt
		all other players (this is so that everything can be associated with a nonnull
		Player, to simplify the universe). This will never return null.
	*/
	Player *getNeutralPlayer() { DEBUG_ASSERTCRASH(m_players[0] != NULL, ("null neutral")); return m_players[0]; }

	/**
		return the Player with the given internal name, or null if none found. 
	*/
	Player *findPlayerWithNameKey(NameKeyType key);

	/**
		Return the "local" player (ie, the human playing the game).
		This will never return null.
	*/
	inline Player *getLocalPlayer() { DEBUG_ASSERTCRASH(m_local != NULL, ("null m_local")); return m_local; }

	/**
		Set the local player. You cannot set it to null; if you pass null, you'll
		end up setting the local player to be the neutral player.
	*/
	void setLocalPlayer(Player *player);

	/**
		The seat at the keyboard as the logic knows it: the local player of a single-player game when the
		match starts, moved only by a recorded Shift-Ctrl-T, and NULL in a network game and its replay.
		A playback puts the ReplayObserver in the local seat and this stays where the recording had it, so
		anything the simulation does for "whoever is playing" reads this and never getLocalPlayer().
	*/
	inline Player *getKeyboardPlayer() { return m_keyboardPlayer; }
	inline void setKeyboardPlayer(Player *player) { m_keyboardPlayer = player; }

	/**
		Return the player matching the player mask
	*/
	Player *getPlayerFromMask( PlayerMaskType mask );
	
	/**
		Get each player in numerical order that this mask represents.
		Note that maskToAdjust will be adjusted by removing the associated player's mask from it.
	*/
	Player *getEachPlayerFromMask( PlayerMaskType& maskToAdjust );

	Team *validateTeam( AsciiString owner );

	/**
		a convenience routine to quickly clear the entered/exited flags on all teams.
	*/
	void updateTeamStates(void);

	/**
		a convenience routine to return the players who srcPlayer considers to have one of the 
		relationships specified in allowedRelationships. Note that allowedRelationships should be 
		a bitwise OR of AllowPlayerRelationship flags.
	*/
	PlayerMaskType getPlayersWithRelationship( Int srcPlayerIndex, UnsignedInt allowedRelationships );

	/**
		The network slot a player index came from, or -1 if this player is not somebody's seat in the
		game (the neutral player, and every player in a game that has no GameInfo behind it).

		These two numbers are not interchangeable and the network code is indexed by the slot: player
		0 is always the neutral player, so the slot a human sits in is not the index their Player has.
	*/
	Int getSlotIndex( Int playerIndex ) const;

	/**
		Shared Players.  In a co-op mission (COOP-MISSIONS.md) every human slot drives the mission's one
		human Player; in Captain mode (CAPTAIN-MODE.md) every human slot of a team drives the Player of the
		team's lowest slot.  Each slot is a seat on its Player, 0 to n-1 in slot order.  getSeatForSlot is
		that seat, 0 for any slot outside such a game, so every other game sees seat 0 alone.
		getSlotPlayer is the Player a seat drives, NULL outside such a game.  isMateSlot is a seat past the
		first, a slot that has no Player of its own.  findPlayerWithNameKey answers "player<slot>" of such a
		slot with its shared Player, which makes every per-slot lookup resolve to it.
	*/
	Int getSeatForSlot( Int slot ) const;
	Int getSlotForSeat( const Player *player, Int seat ) const;
	Player *getSlotPlayer( Int slot ) const;
	Bool isMateSlot( Int slot ) const { return getSeatForSlot( slot ) > 0; }
	Bool hasSharedSeats() const { return m_sharedSeats; }
	Int getCoopSeatCount() const { return m_coopSeatCount; }
	Player *getCoopPlayer() { return m_coopPlayer; }
	/// this machine's seat on its shared Player, for the client's selection and squad reads; 0 otherwise
	Int getLocalSeat() const { return m_localSeat; }

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer );
	virtual void xfer( Xfer *xfer );
	virtual void loadPostProcess( void );

private:

	void assignSlotIndices( const GameInfo *gameInfo );
	void setSlotIndex( Int playerIndex, Int slotIndex );

	Player				*m_local;
	Player				*m_keyboardPlayer;
	Int						m_playerCount;
	Player				*m_players[MAX_PLAYER_COUNT];
	Int						m_slotIndices[MAX_PLAYER_COUNT];	///< which network slot each player index came from, -1 for none
	Player				*m_coopPlayer;										///< the Player every co-op seat drives, NULL outside a co-op mission
	Int						m_coopSeatCount;									///< seats on m_coopPlayer, 0 outside a co-op mission
	Int						m_localSeat;											///< this machine's seat on its shared Player, 0 otherwise
	Bool					m_sharedSeats;										///< a co-op mission or a Captain game: some Player has seats
	Int						m_slotSeat[MAX_PLAYER_COUNT];			///< seat of each network slot, -1 for none (indexed by slot)
	Player				*m_slotPlayer[MAX_PLAYER_COUNT];	///< the Player each seat's slot drives, NULL for none
	NameKeyType		m_slotNameKey[MAX_PLAYER_COUNT];	///< "player<slot>" of each seat's slot, NAMEKEY_INVALID for none

	void clearSeats();
	void addSeat( Int slot, Player *player );

};


// ----------------------------------------------------------------------------------------------
extern PlayerList *ThePlayerList;	///< singleton instance of PlayerList

#endif // _PLAYERLIST_H_
