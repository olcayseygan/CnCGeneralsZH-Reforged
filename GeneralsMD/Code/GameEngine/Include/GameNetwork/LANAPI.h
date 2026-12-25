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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// LANAPI.h ///////////////////////////////////////////////////////////////
// LANAPI singleton class - defines interface to LAN broadcast communications
// Author: Matthew D. Campbell, October 2001

#pragma once

#ifndef _LANAPI_H_
#define _LANAPI_H_


#include <stddef.h>	// offsetof, for the wire-layout asserts (B4)
#include <map>
#include "GameNetwork/Transport.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameNetwork/LANPlayer.h"
#include "GameNetwork/LANGameInfo.h"

//static const Int g_lanPlayerNameLength = 20;
static const Int g_lanPlayerNameLength = 12; // reduced length because of game option length
//static const Int g_lanLoginNameLength = 16;
//static const Int g_lanHostNameLength = 16;
static const Int g_lanLoginNameLength = 1;
static const Int g_lanHostNameLength = 1;
//static const Int g_lanGameNameLength = 32;
static const Int g_lanGameNameLength = 16; // reduced length because of game option length
static const Int g_lanGameNameReservedLength = 16; // save N wchars for ID info
static const Int g_lanMaxChatLength = 100;

/// how much of a chat line's `left` characters at `text` the next packet carries: all of it when it fits, else up
/// to the last space inside g_lanMaxChatLength, or a hard cut when the first g_lanMaxChatLength hold no space
inline Int LANChatPiece( const WideChar *text, Int left )
{
	if( left <= g_lanMaxChatLength )
		return left;
	for( Int take = g_lanMaxChatLength; take > 0; --take )
		if( text[ take ] == u' ' )
			return take;
	return g_lanMaxChatLength;
}
/* The game options go out in parts: a 32-seat room's string is several times what one datagram
	 holds.  g_lanOptionsPartLength is what one LANMessage carries (its fixed fields and the two part
	 bytes come off the packet), m_lanMaxOptionsLength the whole string, g_lanOptionsParts of those. */
static const Int g_lanOptionsPartLength = MAX_LANAPI_PACKET_SIZE - ( 8 + (g_lanGameNameLength+1)*2 + 4 + (g_lanPlayerNameLength+1)*2
																														+ (g_lanLoginNameLength+1) + (g_lanHostNameLength+1) ) - 2;
static const Int g_lanOptionsParts = 4;
static const Int g_lanDenyModSetLength = 599;		///< JOIN_DENY's mod keys, room for the 22 hosted mods
static const Int g_lanDenyModNamesLength = 383;	///< and their names, cut when longer
static const Int m_lanMaxOptionsLength = g_lanOptionsParts * g_lanOptionsPartLength;
static const Int g_maxSerialLength = 23; // including the trailing '\0'

//
// Whether to put this machine's Windows login and computer name on the wire.  EA cut the
// LANMessage fields for them down to one character each (the two lengths above) to save packet
// space, but the game options string still carried both in full, broadcast to every machine on
// the network, for a tooltip.  Off: the two names stay empty and the tooltip shows the player
// name the player chose, which is the part anybody wanted.
//
#define TELL_COMPUTER_IDENTITY_IN_LAN_LOBBY 0

struct LANMessage;

/**
 * The LANAPI class is used to instantiate a singleton which 
 * implements the interface to all LAN broadcast communications.
 */
class LANAPIInterface : public SubsystemInterface
{
public:

	virtual ~LANAPIInterface() { };

	virtual void init( void ) = 0;															///< Initialize or re-initialize the instance
	virtual void reset( void ) = 0;															///< reset the logic system
	virtual void update( void ) = 0;														///< update the world

	virtual void setIsActive(Bool isActive ) = 0;								///< Tell TheLAN whether or not the app is active.

	// Possible types of chat messages
	enum ChatType
	{
		LANCHAT_NORMAL = 0,
		LANCHAT_EMOTE,
		LANCHAT_SYSTEM,
		LANCHAT_MAX
	};

	// Request functions generate network traffic
	virtual void RequestLocations( void ) = 0;																				///< Request everybody to respond with where they are
	virtual void RequestGameJoin( LANGameInfo *game, UnsignedInt ip = 0 ) = 0;				///< Request to join a game
	virtual void RequestGameJoinDirectConnect( UnsignedInt ipaddress ) = 0;						///< Request to join a game at an IP address
	virtual void RequestGameLeave( void ) = 0;																				///< Tell everyone we're leaving
	virtual void RequestAccept( void ) = 0;																						///< Indicate we're OK with the game options
	virtual void RequestHasMap( void ) = 0;																						///< Send our map status
	virtual void RequestChat( UnicodeString message, ChatType format ) = 0;						///< Send a chat message
	virtual void RequestGameStart( void ) = 0;																				///< Tell everyone the game is starting
	virtual void RequestGameStartTimer( Int seconds ) = 0;
	virtual void RequestCancelGameStartTimer( void ) {}
	virtual void RequestGameOptions( AsciiString gameOptions, Bool isPublic, UnsignedInt ip = 0 ) = 0;		///< Change the game options
	virtual void RequestGameCreate( UnicodeString gameName, Bool isDirectConnect ) = 0;	///< Try to host a game
	virtual void RequestGameAnnounce( void ) = 0;																			///< Sound out current game info if host
//	virtual void RequestSlotList( void ) = 0;																					///< Pump out the Slot info.
	virtual void RequestSetName( UnicodeString newName ) = 0;													///< Pick a new name
	virtual void RequestLobbyLeave( Bool forced ) = 0;																///< Announce that we're leaving the lobby
	virtual void ResetGameStartTimer( void ) = 0;

	// Possible result codes passed to On functions
	enum ReturnType
	{
		RET_OK,							// Any function
		RET_TIMEOUT,				// OnGameJoin/Leave/Start, etc
		RET_GAME_FULL,			// OnGameJoin
		RET_DUPLICATE_NAME,	// OnGameJoin
		RET_CRC_MISMATCH,		// OnGameJoin
		RET_SERIAL_DUPE,		// OnGameJoin
		RET_GAME_STARTED,		// OnGameJoin
		RET_GAME_EXISTS,		// OnGameCreate
		RET_GAME_GONE,			// OnGameJoin
		RET_BUSY,						// OnGameCreate/Join/etc if another action is in progress
		RET_UNKNOWN,				// Default message for oddity
		RET_MAX
	};
	UnicodeString getErrorStringFromReturnType( ReturnType ret );

	// On functions are (generally) the result of network traffic
	virtual void OnGameList( LANGameInfo *gameList ) = 0;																							///< List of games
	virtual void OnPlayerList( LANPlayer *playerList ) = 0;																				///< List of players in the Lobby
	virtual void OnGameJoin( ReturnType ret, LANGameInfo *theGame ) = 0;															///< Did we get in the game?
	virtual void OnPlayerJoin( Int slot, UnicodeString playerName ) = 0;													///< Someone else joined our game (host only; joiners get a slotlist)
	virtual void OnHostLeave( void ) = 0;																													///< Host left the game
	virtual void OnPlayerLeave( UnicodeString player ) = 0;																				///< Someone left the game
	virtual void OnAccept( UnsignedInt playerIP, Bool status ) = 0;																///< Someone's accept status changed
	virtual void OnHasMap( UnsignedInt playerIP, Bool status ) = 0;																///< Someone's map status changed
	virtual void OnChat( UnicodeString player, UnsignedInt ip,
											 UnicodeString message, ChatType format ) = 0;														///< Chat message from someone
	virtual void OnGameStart( void ) = 0;																													///< The game is starting
	virtual void OnGameStartTimer( Int seconds ) = 0;
	virtual void OnGameOptions( UnsignedInt playerIP, Int playerSlot, AsciiString options ) = 0;	///< Someone sent game options
	virtual void OnGameCreate( ReturnType ret ) = 0;																							///< Your game is created
//	virtual void OnSlotList( ReturnType ret, LANGameInfo *theGame ) = 0;															///< Slotlist for a game in setup
	virtual void OnNameChange( UnsignedInt IP, UnicodeString newName ) = 0;												///< Someone has morphed

	// Misc utility functions
	virtual LANGameInfo * LookupGame( UnicodeString gameName ) = 0;														///< return a pointer to a game we know about
	virtual LANGameInfo * LookupGameByListOffset( Int offset ) = 0;														///< return a pointer to a game we know about
	virtual Bool SetLocalIP( UnsignedInt localIP ) = 0;																		///< For multiple NIC machines
	virtual void SetLocalIP( AsciiString localIP ) = 0;																		///< For multiple NIC machines
	virtual Bool AmIHost( void ) = 0;																											///< Am I hosting a game?
	virtual inline UnicodeString GetMyName( void ) = 0;																		///< What's my name?
	virtual inline LANGameInfo *GetMyGame( void ) = 0;															          ///< What's my Game?
	virtual void fillInLANMessage( LANMessage *msg ) = 0;																	///< Fill in default params
	virtual void checkMOTD( void ) = 0;
};


/**
 * The LANAPI class is used to instantiate a singleton which 
 * implements the interface to all LAN broadcast communications.
 */
class LANAPI : public LANAPIInterface
{
public:

	LANAPI();
	virtual ~LANAPI();

	virtual void init( void );															///< Initialize or re-initialize the instance
	virtual void reset( void );															///< reset the logic system
	virtual void update( void );														///< update the world

	virtual void setIsActive(Bool isActive);								///< tell TheLAN whether or not

	// Request functions generate network traffic
	virtual void RequestLocations( void );																				///< Request everybody to respond with where they are
	virtual void RequestGameJoin( LANGameInfo *game, UnsignedInt ip = 0 );				///< Request to join a game
	virtual void RequestGameJoinDirectConnect( UnsignedInt ipaddress );						///< Request to join a game at an IP address
	virtual void RequestGameLeave( void );																				///< Tell everyone we're leaving
	virtual void RequestAccept( void );																						///< Indicate we're OK with the game options
	virtual void RequestHasMap( void );																						///< Send our map status
	virtual void RequestChat( UnicodeString message, ChatType format );						///< Send a chat message
	virtual void RequestGameStart( void );																				///< Tell everyone the game is starting
	virtual void RequestGameStartTimer( Int seconds );
	virtual void RequestCancelGameStartTimer( void );
	virtual void RequestGameOptions( AsciiString gameOptions, Bool isPublic, UnsignedInt ip = 0 );		///< Change the game options
	virtual void RequestGameCreate( UnicodeString gameName, Bool isDirectConnect );	///< Try to host a game
	virtual void RequestGameAnnounce( void );																			///< Send out game info if host
	virtual void RequestSetName( UnicodeString newName );													///< Pick a new name
//	virtual void RequestSlotList( void );																					///< Pump out the Slot info.
	virtual void RequestLobbyLeave( Bool forced );																///< Announce that we're leaving the lobby
	virtual void ResetGameStartTimer( void );

	// On functions are (generally) the result of network traffic
	virtual void OnGameList( LANGameInfo *gameList );																							///< List of games
	virtual void OnPlayerList( LANPlayer *playerList );																				///< List of players in the Lobby
	virtual void OnGameJoin( ReturnType ret, LANGameInfo *theGame );															///< Did we get in the game?
	virtual void OnPlayerJoin( Int slot, UnicodeString playerName );													///< Someone else joined our game (host only; joiners get a slotlist)
	virtual void OnHostLeave( void );																													///< Host left the game
	virtual void OnPlayerLeave( UnicodeString player );																				///< Someone left the game
	virtual void OnAccept( UnsignedInt playerIP, Bool status );																///< Someone's accept status changed
	virtual void OnHasMap( UnsignedInt playerIP, Bool status );																///< Someone's map status changed
	virtual void OnChat( UnicodeString player, UnsignedInt ip,
											 UnicodeString message, ChatType format );														///< Chat message from someone
	virtual void OnGameStart( void );																													///< The game is starting
	virtual void OnGameStartTimer( Int seconds );
	virtual void OnGameOptions( UnsignedInt playerIP, Int playerSlot, AsciiString options );	///< Someone sent game options
	virtual void OnGameCreate( ReturnType ret );																							///< Your game is created
	//virtual void OnSlotList( ReturnType ret, LANGameInfo *theGame );															///< Slotlist for a game in setup
	virtual void OnNameChange( UnsignedInt IP, UnicodeString newName );												///< Someone has morphed
	virtual void OnInActive( UnsignedInt IP );																								///< Someone has alt-tabbed out.


	// Misc utility functions
	virtual LANGameInfo * LookupGame( UnicodeString gameName );														///< return a pointer to a game we know about
	virtual LANGameInfo * LookupGameByListOffset( Int offset );														///< return a pointer to a game we know about
	virtual LANPlayer * LookupPlayer( UnsignedInt playerIP );													///< return a pointer to a player we know about
	virtual Bool SetLocalIP( UnsignedInt localIP );																		///< For multiple NIC machines
	virtual void SetLocalIP( AsciiString localIP );																		///< For multiple NIC machines
	virtual Bool AmIHost( void );																											///< Am I hosting a game?
	virtual inline UnicodeString GetMyName( void ) { return m_name; }                 ///< What's my name?
	virtual inline LANGameInfo* GetMyGame( void ) { return m_currentGame; }					      ///< What's my Game?
	virtual inline UnsignedInt GetLocalIP( void ) { return m_localIP; }								///< What's my IP?
	UnsignedInt GetRedirectedIP( void ) const { return m_transport->getRedirectedIP(); }	///< Where the system bound the lobby socket instead of GetLocalIP, 0 when it did not
	virtual void fillInLANMessage( LANMessage *msg );																	///< Fill in default params
	virtual void checkMOTD( void );

	/// the last round trip to the room's player at ip in ms, -1 while none came back in the last few seconds
	Int getPeerPing( UnsignedInt ip ) const;
	/// the platform letter (NetPlatform.h) of the player at ip, ours for our own; 0 while unheard or from an older build
	char getPlatform( UnsignedInt ip ) const;

	/// the first player seen in the lobby, us among them; the others by getNext
	LANPlayer *getLobbyPlayers( void ) const { return m_lobbyPlayers; }
	Bool isInLobby( void ) const { return m_inLobby; }
	/// the host's match counts down
	Bool isStarting( void ) const { return m_gameStartTime != 0; }

	/// -netgame: build a game out of a slot list handed to us and start it, with no lobby traffic
	Bool StartAutomatedGame( AsciiString mapName, Int seed, const UnsignedInt *slotIPs,
													 Int numSlots, Int localSlot );
protected:

	enum PendingActionType
	{
		ACT_NONE = 0,
		ACT_JOIN,
		ACT_JOINDIRECTCONNECT,
		ACT_LEAVE,
		ACT_MAX
	};

	static const UnsignedInt s_resendDelta; // in ms

protected:
	LANPlayer *					m_lobbyPlayers;			///< List of players in the lobby
	LANGameInfo *				m_games;								///< List of games
	UnicodeString				m_name;							///< Who do we think we are?
	AsciiString					m_userName;						///< login name
	AsciiString					m_hostName;						///< machine name
	UnsignedInt					m_gameStartTime;
	Int									m_gameStartSeconds;

	PendingActionType		m_pendingAction;	///< What action are we performing?
	UnsignedInt					m_expiration;						///< When should we give up on our action?
	UnsignedInt					m_actionTimeout;
	UnsignedInt					m_directConnectRemoteIP;///< The IP address of the game we are direct connecting to.
	Int									m_joinDenyDataMatch;		///< GameDataMatchResult of the last JOIN_DENY when the host said, else 0 (GAMEDATA_MATCHES)
	Bool								m_joinDenyNamesMods;		///< whether that host said which mods it has on, the next two
	AsciiString					m_joinDenyModSet;				///< empty for none
	AsciiString					m_joinDenyModNames;

	// Resend timer ---------------------------------------------------------------------------
	UnsignedInt					m_lastResendTime; // in ms

	Bool								m_isInLANMenu;		///< true while we are in a LAN menu (lobby, game options, direct connect)
	Bool								m_inLobby;											///< Are we in the lobby (not in a game)?
	LANGameInfo *				m_currentGame;							///< Pointer to game (setup screen) we are currently in (NULL for lobby)
	//LANGameInfo *m_currentGameInfo;			///< Pointer to game setup info we are currently in.

	UnsignedInt					m_localIP;
	Transport*					m_transport;
#if !defined(_WIN32)
	/* Port defect 29: the wildcard socket that takes the broadcasts m_transport, bound to m_localIP, cannot
		 hear off Windows (udp.h).  listenForBroadcasts (re)binds it whenever m_transport is bound to an
		 address; collectBroadcasts moves what it heard into m_transport's inbox, so every lobby message
		 goes through the one loop in update(), and its own-address filter, exactly once. */
	Transport*					m_broadcastListener;
	void listenForBroadcasts( void );
	void collectBroadcasts( void );
#endif

	UnsignedInt					m_broadcastAddr;

	UnsignedInt					m_lastUpdate;
	AsciiString					m_lastGameopt; /// @todo: hack for demo - remove this

	Bool								m_isActive;			///< is the game currently active?

	/// A GAME_ANNOUNCE or GAME_OPTIONS whose options came in parts, gathered per sender and type.
	struct OptionsAssembly
	{
		Int nextPart;
		AsciiString text;
		OptionsAssembly() : nextPart(0) {}
	};
	std::map<UnsignedInt64, OptionsAssembly>	m_optionsAssembly;
	AsciiString					m_assembledOptions;	///< the whole options string of the message being handled

	/// a room's round trips: every second a PING to each other human seat, its PONG timed on return
	struct PeerPing
	{
		Int ms;
		UnsignedInt heard;	///< Clock_Milliseconds of the PONG
	};
	std::map<UnsignedInt, PeerPing>	m_peerPing;		///< by IP
	std::map<UnsignedInt, char>	m_platformByIP;	///< the platform letter each sender's last message carried in hostName[1]
	UnsignedInt					m_lastPingTime;
	void pingRoom( UnsignedInt now );

protected:
	void sendMessage(LANMessage *msg, UnsignedInt ip = 0); // Convenience function
	void sendOptions(LANMessage *msg, const AsciiString& options, UnsignedInt ip = 0);	///< a GAME_ANNOUNCE or GAME_OPTIONS, the options in as many parts as they take
	Bool assembleOptions(LANMessage *msg, UnsignedInt senderIP);	///< TRUE when msg completes an options string, left in m_assembledOptions
	void notePlatform(const LANMessage *msg, Int length, UnsignedInt senderIP);	///< the sender's platform letter from a received datagram, before it is terminated
	void removePlayer(LANPlayer *player);
	void removeGame(LANGameInfo *game);
	void addPlayer(LANPlayer *player);
	void addGame(LANGameInfo *game);
	AsciiString createSlotString( void );

	// Functions to handle incoming messages -----------------------------------
	void handleRequestLocations( LANMessage *msg, UnsignedInt senderIP );
	void handleGameAnnounce( LANMessage *msg, UnsignedInt senderIP );
	void handleLobbyAnnounce( LANMessage *msg, UnsignedInt senderIP );
	void handleRequestGameInfo( LANMessage *msg, UnsignedInt senderIP );
	void handleRequestJoin( LANMessage *msg, UnsignedInt senderIP );
	void handleJoinAccept( LANMessage *msg, UnsignedInt senderIP );
	void handleJoinDeny( LANMessage *msg, UnsignedInt senderIP );
	void handleRequestGameLeave( LANMessage *msg, UnsignedInt senderIP );
	void handleRequestLobbyLeave( LANMessage *msg, UnsignedInt senderIP );
	void handleSetAccept( LANMessage *msg, UnsignedInt senderIP );
	void handleHasMap( LANMessage *msg, UnsignedInt senderIP );
	void handleChat( LANMessage *msg, UnsignedInt senderIP );
	void handleGameStart( LANMessage *msg, UnsignedInt senderIP );
	void handleGameStartTimer( LANMessage *msg, UnsignedInt senderIP );
	void handleGameOptions( LANMessage *msg, UnsignedInt senderIP );
	void handleInActive( LANMessage *msg, UnsignedInt senderIP );

};



/**
 * LAN message class
 */
#pragma pack(push, 1)
struct LANMessage
{
	enum											///< What kind of message are we?
	{
		// Locating everybody
		MSG_REQUEST_LOCATIONS,	///< Hey, where is everybody?
		MSG_GAME_ANNOUNCE,			///< Here I am, and here's my game info!
		MSG_LOBBY_ANNOUNCE,			///< Hey, I'm in the lobby!

		// Joining games
		MSG_REQUEST_JOIN,				///< Let me in!  Let me in!
		MSG_JOIN_ACCEPT,				///< Okay, you can join.
		MSG_JOIN_DENY,					///< Go away!  We don't want any!

		// Leaving games
		MSG_REQUEST_GAME_LEAVE,	///< I want to leave the game
		MSG_REQUEST_LOBBY_LEAVE,///< I'm leaving the lobby

		// Game options, chat, etc
		MSG_SET_ACCEPT,					///< I'm cool with everything as is.
		MSG_MAP_AVAILABILITY,		///< I do (not) have the map.
		MSG_CHAT,								///< Just spouting my mouth off.
		MSG_GAME_START,					///< Hold on; we're starting!
		MSG_GAME_START_TIMER,		///< The game will start in N seconds
		MSG_GAME_OPTIONS,				///< Here's some info about the game.
		MSG_INACTIVE,						///< I've alt-tabbed out.  Unaccept me cause I'm a poo-flinging monkey.

		MSG_REQUEST_GAME_INFO,	///< For direct connect, get the game info from a specific IP Address

		// A room's round trips, appended: an older build logs them as unknown and drops them
		MSG_PING,								///< Send this stamp back to me.
		MSG_PONG,								///< Your stamp, back.

		MSG_MAX
	} LANMessageType;

	WideChar name[g_lanPlayerNameLength+1]; ///< My name, for convenience
	char userName[g_lanLoginNameLength+1];	///< login name, for convenience
	char hostName[g_lanHostNameLength+1];		///< machine name, for convenience

	// No additional data is required for REQUEST_LOCATIONS, LOBBY_ANNOUNCE,
	// REQUEST_LOBBY_LEAVE, GAME_START.
	union
	{
		// StartTimer is sent with GAME_START_TIMER
		struct
		{
			Int seconds;
		} StartTimer;

		// GameJoined is sent with REQUEST_GAME_LEAVE
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
		} GameToLeave;

		// GameInfo if sent with GAME_ANNOUNCE; options is part optionsPart of optionsParts (sendOptions)
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			Bool inProgress;
			UnsignedByte optionsPart;
			UnsignedByte optionsParts;
			char options[g_lanOptionsPartLength+1];
			Bool isDirectConnect;
		} GameInfo;

		// PlayerInfo is sent with REQUEST_GAME_INFO for direct connect games.
		struct
		{
			UnsignedInt ip;
			WideChar playerName[g_lanPlayerNameLength+1];
		} PlayerInfo;

		// GameToJoin is sent with REQUEST_JOIN
		struct
		{
			UnsignedInt gameIP;
			UnsignedInt exeCRC;
			UnsignedInt iniCRC;
			char serial[g_maxSerialLength];
		} GameToJoin;

		// GameJoined is sent with JOIN_ACCEPT
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			UnsignedInt gameIP;
			UnsignedInt playerIP;
			Int slotPosition;
		} GameJoined;

		// GameNotJoined is sent with JOIN_DENY
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			UnsignedInt gameIP;
			UnsignedInt playerIP;
			LANAPIInterface::ReturnType reason;
			/* Which half differs on RET_CRC_MISMATCH, a GameDataMatchResult, valid only beside
				 LAN_JOIN_DENY_DATA_TAG: an older host leaves both as stack bytes, an older joiner reads
				 only the reason before them, so either side of the pair keeps its bare "mismatch". */
			UnsignedInt dataTag;
			Int dataMatch;
			/* The host's mods on that refusal, as CommandLine_modSet keys and as players read them, valid only
				 beside LAN_JOIN_DENY_MODS_TAG.  A mod's own scripts count into the exe CRC, so either half can
				 differ over mods. */
			UnsignedInt modsTag;
			char modSet[g_lanDenyModSetLength+1];
			char modNames[g_lanDenyModNamesLength+1];
		} GameNotJoined;

		// Accept is sent with SET_ACCEPT
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			Bool isAccepted;
		} Accept;

		// Accept is sent with MAP_AVAILABILITY
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			UnsignedInt mapCRC;	// to make sure we're talking about the same map
			Bool hasMap;
		} MapStatus;

		// Chat is sent with CHAT
		struct
		{
			WideChar gameName[g_lanGameNameLength+1];
			LANAPIInterface::ChatType chatType;
			WideChar message[g_lanMaxChatLength+1];
		} Chat;

		// GameOptions is sent with GAME_OPTIONS, in parts like GameInfo's
		struct
		{
			UnsignedByte optionsPart;
			UnsignedByte optionsParts;
			char options[g_lanOptionsPartLength+1];
		} GameOptions;

		// Ping is sent with PING, and the same stamp comes back with PONG
		struct
		{
			UnsignedInt stamp;		///< the sender's Clock_Milliseconds when it sent the PING
		} Ping;

	};
};
#pragma pack(pop)

// The lobby broadcast is read at fixed offsets out of one datagram, so it has to fit in one.
static_assert(sizeof(LANMessage) <= MAX_LANAPI_PACKET_SIZE,
	"LANMessage must fit in a single LAN datagram");
// And its layout is the wire format, shared with every other build of the game (see NetworkDefs.h).
// EA's was 471 bytes with a 401-byte options field in one piece; this one is 1089, options in parts.
static_assert(sizeof(LANMessage) == 73 + g_lanOptionsPartLength, "LANMessage is 1089 bytes on the wire");
static_assert(g_lanOptionsPartLength == 1016, "LANMessage carries 1016 bytes of the options string a part");
/* And where the handlers read each field (B4), from the definition at pack(1): the 4-byte type, name
	 (13 WideChars), userName (2), hostName (2), then the union at 34.  Every arm starts there; the fields
	 after each arm's gameName (17 WideChars, 34 bytes) start at 68.  GameInfo is the longest arm and
	 fills the struct: 34 + 34 + inProgress (1) + part (1) + parts (1) + options (1017) + isDirectConnect (1) = 1089. */
static_assert(offsetof(LANMessage, name) == 4, "LANMessage: name follows the type");
static_assert(offsetof(LANMessage, userName) == 30, "LANMessage: userName follows name");
static_assert(offsetof(LANMessage, hostName) == 32, "LANMessage: hostName follows userName");
/* The sender's platform (NetPlatform.h) rides in hostName[1], the terminator after a host name that is always empty
	 (TELL_COMPUTER_IDENTITY_IN_LAN_LOBBY is 0): an older build writes 0 there and stops reading at hostName[0]. */
static const Int LAN_PLATFORM_OFFSET = 33;
static_assert(offsetof(LANMessage, StartTimer.seconds) == 34, "LANMessage: the union starts at 34");
static_assert(offsetof(LANMessage, GameToLeave.gameName) == 34, "LANMessage::GameToLeave");
static_assert(offsetof(LANMessage, GameInfo.inProgress) == 68, "LANMessage::GameInfo.inProgress");
static_assert(offsetof(LANMessage, GameInfo.optionsPart) == 69, "LANMessage::GameInfo.optionsPart");
static_assert(offsetof(LANMessage, GameInfo.optionsParts) == 70, "LANMessage::GameInfo.optionsParts");
static_assert(offsetof(LANMessage, GameInfo.options) == 71, "LANMessage::GameInfo.options");
static_assert(offsetof(LANMessage, GameInfo.isDirectConnect) == 1088, "LANMessage::GameInfo.isDirectConnect is the last byte");
static_assert(offsetof(LANMessage, PlayerInfo.playerName) == 38, "LANMessage::PlayerInfo.playerName");
static_assert(offsetof(LANMessage, GameToJoin.exeCRC) == 38, "LANMessage::GameToJoin.exeCRC");
static_assert(offsetof(LANMessage, GameToJoin.iniCRC) == 42, "LANMessage::GameToJoin.iniCRC");
static_assert(offsetof(LANMessage, GameToJoin.serial) == 46, "LANMessage::GameToJoin.serial");
static_assert(offsetof(LANMessage, GameJoined.slotPosition) == 76, "LANMessage::GameJoined.slotPosition");
static_assert(offsetof(LANMessage, GameNotJoined.reason) == 76, "LANMessage::GameNotJoined.reason");
static_assert(offsetof(LANMessage, GameNotJoined.dataTag) == 80, "LANMessage::GameNotJoined.dataTag follows the reason");
static_assert(offsetof(LANMessage, GameNotJoined.dataMatch) == 84, "LANMessage::GameNotJoined.dataMatch");
static_assert(offsetof(LANMessage, GameNotJoined.modsTag) == 88, "LANMessage::GameNotJoined.modsTag");
static_assert(offsetof(LANMessage, GameNotJoined.modSet) == 92, "LANMessage::GameNotJoined.modSet");
static const UnsignedInt LAN_JOIN_DENY_MODS_TAG = 0x53444F4Du;	///< the same mark for modSet and modNames, which came later
static const UnsignedInt LAN_JOIN_DENY_DATA_TAG = 0x4744524Du;	///< marks GameNotJoined.dataMatch as written; a stack byte pattern will not hit it
static_assert(offsetof(LANMessage, Accept.isAccepted) == 68, "LANMessage::Accept.isAccepted");
static_assert(offsetof(LANMessage, MapStatus.hasMap) == 72, "LANMessage::MapStatus.hasMap");
static_assert(offsetof(LANMessage, Chat.chatType) == 68, "LANMessage::Chat.chatType");
static_assert(offsetof(LANMessage, Ping.stamp) == 34, "LANMessage::Ping.stamp");
static_assert(offsetof(LANMessage, Chat.message) == 72, "LANMessage::Chat.message");
static_assert(offsetof(LANMessage, GameOptions.optionsPart) == 34, "LANMessage::GameOptions.optionsPart");
static_assert(offsetof(LANMessage, GameOptions.options) == 36, "LANMessage::GameOptions.options");
static_assert(g_lanOptionsParts <= 255, "LANMessage counts the options parts in a byte");


#endif // _LANAPI_H_
