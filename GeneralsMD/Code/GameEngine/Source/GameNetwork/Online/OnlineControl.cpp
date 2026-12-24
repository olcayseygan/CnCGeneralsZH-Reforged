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

// FILE: OnlineControl.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   The online side of the console's agent command; see OnlineControl.h.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ControlServer.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/OnlineHead.h"
#include "GameClient/OnlineRoom.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/StagingRoomGameInfo.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/Online/OnlineControl.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/Online/OnlineSession.h"

#include <deque>

static const WideChar *const AGENT_NOTICE = u"Claude (AI) is playing this seat.";
static const WideChar *const AGENT_SIGNATURE = u"Claude (AI): ";
static const size_t ROOM_LINES_KEPT = 6;

/// the room's last lines in UTF-8; std::string, since this outlives the engine's allocator
static std::deque<std::string> theRoomLines;

AsciiString OnlineAgent_account( AsciiString *why )
{
	const AsciiString account = TheGameSpyInfo ? TheGameSpyInfo->getLocalName() : AsciiString::TheEmptyString;
	if (account.isEmpty())
	{
		why->set( "sign in online first" );
		return AsciiString::TheEmptyString;
	}
	if (!OnlineBadgesOf( account ).admin)
	{
		why->set( "only a site admin's account may open it for now" );
		return AsciiString::TheEmptyString;
	}
	return account;
}

Bool OnlineAgent_isSignedIn( const AsciiString &account )
{
	return TheGameSpyInfo != NULL && TheGameSpyInfo->getLocalName().compare( account ) == 0;
}

const char *OnlineAgent_roomRefusal( const GameInfo &game, Bool isRated )
{
	if (isRated)
		return "the agent stays out of rated matches: Quick Match and Play vs AI";
	if (LobbyMapMode( game.getMap() ) != HOST_MODE_CLASSIC || game.getDeathmatchTarget() > 0 || game.getCoopKind() > 0
		|| game.getCaptain() || game.getSmallMap())
		return "the agent plays classic games only";
	return NULL;
}

const char *OnlineAgent_matchRefusal( void )
{
	if (TheGameInfo == NULL)
		return "this match has no room behind it";
	const Bool isQuickMatch = TheGameLogic->isInInternetGame() && (TheGameSpyGame == NULL || TheGameSpyGame->isQMGame());
	const Bool isAgainstAI = OnlineIsTeamAIMatch() || (TheGameLogic->isInSkirmishGame() && OnlineIsAIMatchLive());
	return OnlineAgent_roomRefusal( *TheGameInfo, isQuickMatch || isAgainstAI );
}

static Bool isMatchUp( void )
{
	return TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

/// the online room the player sits in, NULL out of one and once its match runs
static GameSpyStagingRoom *roomUp( void )
{
	GameSpyStagingRoom *room = TheGameSpyInfo ? TheGameSpyInfo->getCurrentStagingRoom() : NULL;
	return room != NULL && room->isInGame() && !room->isGameInProgress() ? room : NULL;
}

/// straight to the queue: GameSpyInfo::sendChat drops a line that repeats the last one
static void sayInRoom( const UnicodeString &line )
{
	PeerRequest request;
	request.peerRequestType = PeerRequest::PEERREQUEST_MESSAGEROOM;
	request.text = line.str();
	request.message.isAction = FALSE;
	TheGameSpyPeerMessageQueue->addRequest( request );
}

void OnlineAgent_announce( void )
{
	static Bool s_isMatchTold = FALSE;
	static Int s_humansTold = 1;		// this seat's own player

	if (isMatchUp())
	{
		OnlineSession &session = OnlineSession::get();
		session.agentMatch = session.matchId;
		if (!s_isMatchTold && !TheGameLogic->isLoadingMap() && TheGameLogic->isInMultiplayerGame() && IsInGameChatAvailable())
		{
			s_isMatchTold = TRUE;
			InGameChat_sendLine( UnicodeString( AGENT_NOTICE ), INGAME_CHAT_EVERYONE, -1 );
		}
		return;
	}
	s_isMatchTold = FALSE;

	Int humans = 1;
	if (const GameSpyStagingRoom *room = roomUp())
	{
		humans = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = room->getConstSlot( i );
			if (slot != NULL && slot->isHuman())
				++humans;
		}
	}
	if (humans > s_humansTold)
		sayInRoom( UnicodeString( AGENT_NOTICE ) );
	s_humansTold = humans;
}

void OnlineControl_heard( const std::string &nick, const std::string &text )
{
	theRoomLines.push_back( "[" + nick + "] " + text );
	if (theRoomLines.size() > ROOM_LINES_KEPT)
		theRoomLines.pop_front();
}

static void appendMember( std::string &out, const char *name, const std::string &json )
{
	out += ",\"";
	out += name;
	out += "\":";
	out += json;
}

static void appendText( std::string &out, const char *name, const UnicodeString &text )
{
	std::string json;
	ControlServer_appendJson( json, text );
	appendMember( out, name, json );
}

static void appendText( std::string &out, const char *name, const char *text )
{
	std::string json;
	ControlServer_appendJson( json, text );
	appendMember( out, name, json );
}

static const char *jsonOf( Bool value )
{
	return value ? "true" : "false";
}

static void appendRoom( std::string &out, GameSpyStagingRoom *room )
{
	extern void LanControl_appendRoom( std::string &out, GameInfo *game );

	std::string name;
	ControlServer_appendJson( name, room->getGameName() );
	out += ",\"room\":{\"name\":" + name;
	appendMember( out, "id", std::to_string( TheGameSpyInfo->getCurrentStagingRoomID() ) );
	appendMember( out, "host", jsonOf( TheGameSpyInfo->amIHost() ) );
	LanControl_appendRoom( out, room );
	if (const char *refused = OnlineAgent_roomRefusal( *room, room->isQMGame() ))
		appendText( out, "agentRefused", refused );
	out += "}";
}

/// in the server's chat room, which every online page is but which only the custom games page lists the rooms of
static Bool isInChatRoom( void )
{
	return !isMatchUp() && TheGameSpyInfo != NULL && TheGameSpyInfo->getCurrentGroupRoom() != 0;
}

static Bool isInLobby( void )
{
	return isInChatRoom() && WOLLobbyMenuShowing();
}

static void appendStatus( std::string &out )
{
	GameSpyStagingRoom *room = roomUp();
	out += "\"screen\":\"";
	out += isMatchUp() ? "game" : room != NULL ? "room" : isInLobby() ? "lobby" : "shell";
	out += "\"";
	if (TheGameSpyInfo != NULL)
		appendText( out, "name", TheGameSpyInfo->getLocalName().str() );
	appendMember( out, "agent", jsonOf( ControlServer_agentPort() > 0 ) );
	if (isMatchUp())
	{
		const Player *local = ThePlayerList->getLocalPlayer();
		appendMember( out, "frame", std::to_string( TheGameLogic->getFrame() ) );
		appendMember( out, "localSlot", std::to_string( local ? ThePlayerList->getSlotIndex( local->getPlayerIndex() ) : -1 ) );
		if (const char *refused = OnlineAgent_matchRefusal())
			appendText( out, "agentRefused", refused );
		return;
	}
	if (room != NULL)
		appendRoom( out, room );
	else if (!WOLLobbyMenuRefusal().isEmpty())
		appendText( out, "refused", WOLLobbyMenuRefusal() );

	std::string lines;
	for (std::deque<std::string>::const_iterator line = theRoomLines.begin(); line != theRoomLines.end(); ++line)
	{
		if (!lines.empty())
			lines += ",";
		ControlServer_appendJson( lines, UnicodeString( MultiByteToWideCharSingleLine( line->c_str() ).c_str() ) );
	}
	appendMember( out, "chat", "[" + lines + "]" );
}

static void appendGames( std::string &out )
{
	out += "\"games\":[";
	const StagingRoomMap &rooms = *TheGameSpyInfo->getStagingRoomList();
	Bool isFirst = TRUE;
	for (StagingRoomMap::const_iterator it = rooms.begin(); it != rooms.end(); ++it)
	{
		const GameSpyStagingRoom *room = it->second;
		if (room == NULL)
			continue;
		const GameSlot *host = room->getConstSlot( 0 );
		out += isFirst ? "{\"id\":" : ",{\"id\":";
		out += std::to_string( it->first );
		appendText( out, "name", room->getGameName() );
		appendText( out, "hostName", host ? host->getName() : UnicodeString::TheEmptyString );
		appendText( out, "map", room->getMap().str() );
		appendMember( out, "players", std::to_string( room->getReportedNumPlayers() ) );
		appendMember( out, "maxPlayers", std::to_string( room->getReportedMaxPlayers() ) );
		appendMember( out, "password", jsonOf( room->getHasPassword() ) );
		appendMember( out, "inProgress", jsonOf( room->isGameInProgress() ) );
		appendMember( out, "sameBuild", jsonOf( room->getExeCRC() == TheGlobalData->m_exeCRC && room->getIniCRC() == TheGlobalData->m_iniCRC ) );
		appendMember( out, "classic", jsonOf( OnlineAgent_roomRefusal( *room, FALSE ) == NULL ) );
		out += "}";
		isFirst = FALSE;
	}
	out += "]";
}

static Bool refuse( std::string *out, const char *why )
{
	*out = "\"error\":";
	ControlServer_appendJson( *out, why );
	return FALSE;
}

static Bool refuse( std::string *out, const UnicodeString &why )
{
	*out = "\"error\":";
	ControlServer_appendJson( *out, why );
	return FALSE;
}

/// say <words>: to the match, the room or the lobby, wherever the player is.  The lobby has had no word of the agent, so
/// there every line says whose it is
static Bool commandSay( const AsciiString &words, std::string *out )
{
	if (words.isEmpty())
		return refuse( out, "online say <words>" );
	const UnicodeString line( MultiByteToWideCharSingleLine( words.str() ).c_str() );
	if (isMatchUp())
	{
		if (const char *refused = OnlineAgent_matchRefusal())
			return refuse( out, refused );
		if (!IsInGameChatAvailable())
			return refuse( out, "this match has no chat" );
		InGameChat_sendLine( line, INGAME_CHAT_EVERYONE, -1 );
	}
	else if (roomUp() != NULL)
		sayInRoom( line );
	else if (isInChatRoom())
	{
		UnicodeString signedLine( AGENT_SIGNATURE );
		signedLine.concat( line );
		sayInRoom( signedLine );
	}
	else
		return refuse( out, "not in the online lobby, a room or a match" );
	*out = "\"sent\":true";
	return TRUE;
}

/// a listed game by its id, its name or its host's; 0 for none
static Int listedGame( const AsciiString &asked )
{
	const UnicodeString wanted( MultiByteToWideCharSingleLine( asked.str() ).c_str() );
	const StagingRoomMap &rooms = *TheGameSpyInfo->getStagingRoomList();
	for (StagingRoomMap::const_iterator it = rooms.begin(); it != rooms.end(); ++it)
	{
		const GameSpyStagingRoom *room = it->second;
		if (room == NULL)
			continue;
		const GameSlot *host = room->getConstSlot( 0 );
		if (std::to_string( it->first ) == asked.str() || room->getGameName().compareNoCase( wanted ) == 0
			|| (host != NULL && host->getName().compareNoCase( wanted ) == 0))
			return it->first;
	}
	return 0;
}

/// host <name> and join <game>: the server's answer shows in the next online status
static Bool commandEnter( const AsciiString &verb, const AsciiString &words, std::string *out )
{
	if (!isInLobby())
		return refuse( out, "not in the online lobby (online lobby opens it)" );
	if (words.isEmpty())
		return refuse( out, verb == "host" ? "online host <name>" : "online join <id, name or host>" );
	UnicodeString why;
	if (verb == "host")
	{
		if (!WOLLobbyMenuHost( UnicodeString( MultiByteToWideCharSingleLine( words.str() ).c_str() ), &why ))
			return refuse( out, why );
		*out = "\"hosting\":true";
		return TRUE;
	}
	const Int game = listedGame( words );
	GameSpyStagingRoom *room = game ? TheGameSpyInfo->findStagingRoomByID( game ) : NULL;
	if (room == NULL)
		return refuse( out, "no such game in the list (online list names them)" );
	if (const char *refused = OnlineAgent_roomRefusal( *room, FALSE ))
		return refuse( out, refused );
	if (!WOLLobbyMenuJoin( game, &why ))
		return refuse( out, why );
	*out = "\"joining\":true";
	return TRUE;
}

Bool OnlineControl_command( const char *args, std::string *out )
{
	AsciiString rest( args );
	AsciiString verb;
	rest.trim();
	rest.nextToken( &verb, " " );
	rest.trim();
	out->clear();

	if (verb.isEmpty() || verb == "status")
	{
		appendStatus( *out );
		return TRUE;
	}
	if (verb == "say")
		return commandSay( rest, out );
	if (isMatchUp())
		return refuse( out, "a match is running: the lobby is shut until it ends" );
	if (verb == "list")
	{
		if (!isInLobby())
			return refuse( out, "not in the online lobby (online lobby opens it)" );
		appendGames( *out );
		return TRUE;
	}
	if (verb == "lobby")
	{
		if (WOLLobbyMenuShowing())
			return refuse( out, "the lobby is up already" );
		if (UIStyle::onlineTabOpen() == UIStyle::ONLINE_TAB_HOME)
			WOLWelcomeMenuOpenTab( UIStyle::ONLINE_TAB_CUSTOM );		// a home just opened has no room list yet and drops a press
		else if (!onlineHeadPress( UIStyle::ONLINE_TAB_CUSTOM ))
			return refuse( out, "no online page is up: the player signs in first" );
		*out = "\"opening\":true";
		return TRUE;
	}
	if (verb == "host" || verb == "join")
		return commandEnter( verb, rest, out );
	static const char *const ROOM_VERBS[] = { "side", "color", "team", "spot", "ready", "map", "option", "start", "leave" };
	for (size_t i = 0; i < ARRAY_SIZE( ROOM_VERBS ); ++i)
	{
		if (verb != ROOM_VERBS[ i ])
			continue;
		UnicodeString why;
		if (!onlineRoomCommand( verb, rest, &why ))
			return refuse( out, why );
		*out = "\"done\":true";
		return TRUE;
	}
	return refuse( out, "online status | list | lobby | host | join | side | color | team | spot | ready | map | option | start | say | leave" );
}
