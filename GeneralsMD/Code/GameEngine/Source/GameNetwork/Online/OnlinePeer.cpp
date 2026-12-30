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

// FILE: OnlinePeer.cpp ///////////////////////////////////////////////////////////////////////////
// Desc:   The peer queue (login, chat rooms, game list, staging room, Quick Match) answered from the
//         online service instead of GameSpy, and the session every adapter shares: the connection,
//         the server's lines turned into PeerResponses, and OnlineQueues.h's calls.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/CommandLine.h"
#include "Common/GlobalData.h"
#include "Common/InstallFiles.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/UserPreferences.h"
#include "Common/version.h"
#include "GameClient/TankSkin.h"
#include "Lib/WideCharFns.h"
#include "Platform/SleepMilliseconds.h"
#include "Common/FileSystem.h"
#include "GameNetwork/NetPlatform.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/MapUtil.h"
#include "GameClient/OnlinePlay.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/StagingRoomGameInfo.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/Online/OnlineControl.h"
#include "GameNetwork/Online/OnlineSession.h"
#include "zhio.h"

#include <algorithm>
#include <chrono>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(_WIN32)
#include <shellapi.h>		// ShellExecuteA, OnlineOpenURL
#endif

// wall time for Play vs AI's ticks and seconds, the ping, the lock and the timeouts
long long OnlineNowMs( void )
{
	return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch() ).count();
}

// FirewallHelperClass::FIREWALL_TYPE_SIMPLE: every route goes through the relay, nothing to negotiate
static const Int ONLINE_NAT_SIMPLE = 1;
// The one chat room the login lists.  Its name is looked up as GUI:<name> for the lobby's combo box.
static const Int ONLINE_LOBBY_ROOM = 1;
static const char *ONLINE_LOBBY_NAME = "Lobby";
// the protocol version login and resume announce
static const Int ONLINE_PROTO = 2;

UnsignedInt OnlineHostToNet( UnsignedInt v )
{
	return ((v & 0xFF) << 24) | ((v & 0xFF00) << 8) | ((v >> 8) & 0xFF00) | (v >> 24);
}

/* Chat rooms and staging rooms share the server's "room" field, and both kinds of id start at 1.  So a
	 chat room goes out as the text "lobby<N>" and a staging room as its game id, a number: a lobby line
	 never reads as the staging room's, the way room "1" and game 1 used to. */
static std::string chatRoomName( Int room )
{
	char buf[32];
	snprintf( buf, sizeof(buf), "lobby%d", room );
	return buf;
}

static Int chatRoomNumber( const std::string &name )
{
	return name.compare( 0, 5, "lobby" ) == 0 ? atoi( name.c_str() + 5 ) : 0;
}

/* Whether a line's "room" is this staging room (a number) or this chat room (lobby<N> text). */
static Bool namesGame( const OnlineMessage &m, long long game )
{
	const OnlineValue *v = m.find( "room" );
	return game && v && v->kind == OnlineValue::NUMBER && atoll( v->text.c_str() ) == game;
}

static Bool namesChatRoom( const OnlineMessage &m, Int room )
{
	const OnlineValue *v = m.find( "room" );
	return room && v && v->kind == OnlineValue::STRING && chatRoomNumber( v->text ) == room;
}

static PeerResponse makePeer( Int type )
{
	PeerResponse r;
	memset( &r.stagingRoom, 0, sizeof(r.stagingRoom) );		// the union's two largest members
	memset( &r.qmStatus, 0, sizeof(r.qmStatus) );
	r.peerResponseType = (decltype(r.peerResponseType))type;
	return r;
}

Int OnlineSeatSide( long long side, Int numTemplates )
{
	if (side >= 0)
		return side < numTemplates ? (Int)side : (Int)PLAYERTEMPLATE_RANDOM;
	// a keyed pool is a number of the machine that made it, so here it is any Random
	return side < PLAYERTEMPLATE_RANDOM_POOL && side > PLAYERTEMPLATE_KEYED_POOL ? (Int)side : (Int)PLAYERTEMPLATE_RANDOM;
}

Int OnlineSeatColor( long long color, Int numColors )
{
	return color >= 0 && color < numColors ? (Int)color : -1;
}

static Int seatSide( long long side )
{
	return OnlineSeatSide( side, ThePlayerTemplateStore ? ThePlayerTemplateStore->getPlayerTemplateCount() : 0 );
}

static Int seatColor( long long color )
{
	return OnlineSeatColor( color, TheMultiplayerSettings ? TheMultiplayerSettings->getNumColors() : 0 );
}

//-------------------------------------------------------------------------------------------------
// the session
//-------------------------------------------------------------------------------------------------

OnlineSession &OnlineSession::get()
{
	static OnlineSession s;
	return s;
}

OnlineSession::OnlineSession() :
	connection( NULL ), capture( NULL ), status( ONLINE_OFF ), relayPort( 0 ), testMode( FALSE ), failRetry( 0 ),
	noticeSerial( 0 ), maintenanceRefused( FALSE ), modsRefused( FALSE ), authed( FALSE ), relayTicketFresh( FALSE ), rejoinSerial( 0 ), cardSerial( 0 ), ladderState( ONLINE_LADDER_FAILED ), armiesState( ONLINE_LADDER_FAILED ), historySerial( 0 ), revealing( FALSE ),
	revealSerial( 0 ), aiSpeed( 100 ), aiVerdictSerial( 0 ), friendsOn( FALSE ), friendsSerial( 0 ), invitesSerial( 0 ), friendErrorSerial( 0 ),
	teamOn( FALSE ), partyNickOn( FALSE ), partyRoomsOn( FALSE ), aodModeOn( FALSE ), kothModeOn( FALSE ), partyLeader( 0 ), partySerial( 0 ), partyLinesSaid( 0 ), teamReady( FALSE ), teamQueueSize( 0 ), partyScriptInvited( FALSE ), partyScriptStarted( FALSE ), coopOn( FALSE ), missionsSerial( 0 ), missionLive( FALSE ), profileSerial( 0 ), clanLinesSaid( 0 ), peer( NULL ), buddy( NULL ), ps( NULL )
{
	connectionGone();
	forgetAccount();
}

void OnlineSession::connectionGone()
{
	filesSent = FALSE;		// a server keeps a connection's files with the connection
	counts.clear();
	serverInfo.clear();
	hasServerInfo = FALSE;
	pingN = pingHeardN = 0;
	pingSentMs = 0;
	pingSmoothedMs = -1;
	pingRefused = FALSE;
	friendsOn = FALSE;		// the next welcome says it again
	teamOn = FALSE;
	partyNickOn = FALSE;
	partyRoomsOn = FALSE;
	aodModeOn = FALSE;
	kothModeOn = FALSE;
	coopOn = FALSE;
	namesOn = xpOn = clanOn = FALSE;
	if (!noticeKind.empty())
		++noticeSerial;
	noticeKind.clear();
	noticeEn.clear();
	noticeTr.clear();
	noticeUntil.clear();
	maintenanceRefused = FALSE;
	maintenanceUntil.clear();
	modsRefused = FALSE;
}

void OnlineSession::forgetAccount()
{
	if (authed)
		TankSkin_setLocalLoadout( "" );		// the next account brings its own; without one it is -wearskins'
	authed = FALSE;
	peerLoggedIn = FALSE;
	serverAcks = FALSE;		// no answer comes for this account's report any more
	replayedMatch = matchId;		// the account's match is gone with it: no replay goes up under it after a new login
	quickMatch.clear();
	id = 0;
	nick.clear();
	token.clear();
	memset( ticket, 0, sizeof(ticket) );
	vip = 0;
	skinsOwned = 0;
	skinsState = ONLINE_SKINS_READY;
	skinsError.clear();
	pendingAuth.clear();
	hasPendingAuth = FALSE;
	authWaiting = FALSE;
	groupRoom = 0;
	gameId = 0;
	joiningGame = 0;
	hosting = FALSE;
	startAwaited = FALSE;
	hostStartWaiting = FALSE;
	startRefusal.clear();
	startRefusalUntil.clear();
	hostInfo.clear();
	roomListAgainMs = 0;
	hostNick.clear();
	hostLeftGame = 0;
	hostLeftPumps = 0;
	vips.clear();
	units.clear();
	cards.clear();
	statsAsked.clear();
	present.clear();
	++cardSerial;
	ladderState = ONLINE_LADDER_FAILED;
	ladder.clear();
	armiesState = ONLINE_LADDER_FAILED;
	armies.clear();
	history.clear();
	historyAsked.clear();
	qmLockUntilMs = 0;
	qmWindow.clear();
	qmWindowMs = 0;
	qmLeaveSent = FALSE;
	ready.clear();
	readyMs = readyLengthMs = 0;
	readyAccepted = 0;
	readyAnswered = FALSE;
	readyEnd.clear();
	revealing = FALSE;
	aiState = ONLINE_AI_IDLE;		// a match the server never hears the end of, it settles itself
	aiReady.clear();
	aiRefusal.clear();
	aiMatch.clear();
	aiReadyMs = aiTickMs = 0;
	aiWonMatch.clear();
	aiSentMatch.clear();
	aiVerdict.clear();
	if (!rejoinable.fields().empty())
		++rejoinSerial;
	rejoinable.clear();		// the next account hears its own at its sign-in
	rejoinableMs = 0;
	rejoinState = ONLINE_REJOIN_IDLE;
	rejoinOk.clear();
	rejoinRefusal.clear();
	forgetFriends();		// the next account's list comes with its sign-in
	forgetProfile();
	missionsDone.clear();		// the next account's progress is its own
	missionsStored.clear();
	missionsBest.clear();
	missionsOfFriends.clear();
	++missionsSerial;
	missionLive = FALSE;
}

void OnlineSession::pingServer()
{
	const long long now = OnlineNowMs();
	if (status != ONLINE_WELCOMED || pingRefused || (pingSentMs && now - pingSentMs < ONLINE_PING_MS))
		return;
	OnlineMessage m;
	m.setString( "t", "ping" ).setInt( "n", ++pingN );
	pingSentMs = now;
	send( m );
}

void OnlineSession::noteLock( long long seconds )
{
	// a year at most: a hostile number must not wrap the clock
	qmLockUntilMs = seconds > 0 ? OnlineNowMs() + (seconds < 86400LL * 365 ? seconds : 86400LL * 365) * 1000 : 0;
}

void OnlineSession::beginTest( std::vector<OnlineMessage> *lines )
{
	disconnect();
	capture = lines;
	matchId.clear();
	relayTicketFresh = FALSE;
	reportedMatch.clear();
	agentMatch.clear();
	replayedMatch.clear();
	quickMatch.clear();
	recordingMatch.clear();
	replaySentMatch.clear();
	reportAnswered.clear();
	replayAnswered.clear();
	resultLine.clear();
	result.clear();
	motd.clear();
	config.clear();
	relayPort = 8094;
	testMode = FALSE;
	registerUrl.clear();
	resetUrl.clear();
	accountUrl.clear();
	failCode.clear();
	failFile.clear();
	failUntil.clear();
	failReason.clear();
	failRetry = 0;
	status = lines ? ONLINE_WELCOMED : ONLINE_OFF;
}

void OnlineSession::send( const OnlineMessage &m )
{
	if (capture)
		capture->push_back( m );
	else if (connection && !connection->send( m ))
		DEBUG_LOG(("online: could not send %s\n", m.type().c_str()));
}

void OnlineSession::dial()
{
	if (capture || !OnlineIsEnabled())
		return;

	std::string ca;
	if (!TheGlobalData->m_onlineCAFile.isEmpty())
	{
		FILE *f = zh_fopen( TheGlobalData->m_onlineCAFile.str(), "rb" );
		if (f)
		{
			char buf[4096];
			size_t n;
			while ((n = fread( buf, 1, sizeof(buf), f )) > 0)
				ca.append( buf, n );
			fclose( f );
		}
		else
		{
			DEBUG_LOG(("online: cannot read -onlineca %s\n", TheGlobalData->m_onlineCAFile.str()));
		}
	}

	if (!connection)
		connection = new OnlineConnection;
	if (!connection->connect( TheGlobalData->m_onlineHost.str(), TheGlobalData->m_onlinePort, ca ))
	{
		DEBUG_LOG(("online: cannot connect: %s\n", connection->error().c_str()));
		status = ONLINE_FAILED;
		connectionGone();
		return;
	}
	status = ONLINE_CONNECTING;
	OnlineMessage hello = OnlineHelloLine( TheGlobalData->m_exeCRC, TheGlobalData->m_iniCRC,
		TheVersion ? TheVersion->getReleaseVersion().str() : "" );
	// the mods this run loaded: the server puts them on our rooms, refuses a room of another set and keeps us
	// out of Quick Match and Play vs AI (docs/plans/MOD-DISTRIBUTION.md); an older server ignores both
	if (CommandLine_modSet().isNotEmpty())
	{
		hello.setString( "mods", CommandLine_modSet().str() );
		hello.setString( "modnames", TheGlobalData->m_modName.str() );
	}
	connection->send( hello );
}

OnlineMessage OnlineHelloLine( UnsignedInt exe, UnsignedInt ini, const char *ver )
{
	// proto here as well as on the login: the welcome carries an object (counts) only to an exe that says
	// it reads them, and a server from before reads exe, ini and ver and nothing else
	OnlineMessage hello;
	hello.setString( "t", "hello" ).setInt( "exe", exe ).setInt( "ini", ini ).setString( "ver", ver ? ver : "" );
	hello.setInt( "proto", ONLINE_PROTO );
	hello.setInt( "files", 1 );		// the install files' hashes come before the login (OnlineSession::sendFiles)
	hello.setInt( "notice", 1 );	// the server's notices and maintenance, after the welcome and on every change
	hello.setInt( "speedask", 1 );	// a Quick Match's faster pick may be put to us (qm.matched speedAsk)
	hello.setInt( "accept", 1 );		// a Quick Match pairing is put to us first (qm.ready)
	hello.setInt( "friends", 1 );		// friends, presence and invites; a server that has them echoes it in the welcome
	hello.setInt( "teamai", 1 );		// Team vs AI: a party by invite, ai.team.ask and a team's ai.ready; echoed the same way
	hello.setInt( "names", 1 );		// shown names with their tags, and name.ok; without it every nick is a username
	hello.setInt( "xp", 1 );			// levels, the battle pass and the profile page
	hello.setInt( "clan", 1 );
	hello.setInt( "skinMax", TANK_SKIN_MAX_ID );	// the last skin id this build reads; a seat's ids past it stay on the server
	// the platform the lobbies mark before our nick; the server relays it as "plat" on our cards, an older one drops it
	hello.setString( "plat", std::string( 1, NetLocalPlatform() ) );
	return hello;
}

void OnlineSession::disconnect()
{
	if (connection)
	{
		connection->close();
		delete connection;
		connection = NULL;
	}
	if (!capture)
		status = ONLINE_OFF;
	connectionGone();
	forgetAccount();
}

void OnlineSession::requestAuth( const OnlineMessage &line )
{
	// proto 2: this exe reads object values (room.players, opponents, ladder rows) and answers ping;
	// a server sends neither to an exe that does not say so
	OnlineMessage m = line;
	m.setInt( "proto", ONLINE_PROTO );
	authWaiting = TRUE;
	failCode.clear();
	failFile.clear();
	failUntil.clear();
	failReason.clear();
	failRetry = 0;
	pendingAuth = m;
	hasPendingAuth = TRUE;
	if (status == ONLINE_OFF || status == ONLINE_FAILED)
		dial();
	if (status == ONLINE_FAILED)
		loginFailed( DISCONNECT_COULDNOTCONNECT );
	else
		flushAuth();
}

/* The login goes once the welcome is in and the install files are hashed (the first start on a machine
	 reads them all, the login screen says it is checking them meanwhile), right behind their hashes. */
void OnlineSession::flushAuth()
{
	if (!hasPendingAuth || status != ONLINE_WELCOMED || !InstallFiles_ready())
		return;
	hasPendingAuth = FALSE;
	sendFiles();
	send( pendingAuth );
}

/* files{seq,last,paths[],hashes[]}: every install file the game reads, path and sha256 at the same index,
	 cut into lines under 4096 bytes, at least one line.  A path's length is counted as if every byte were escaped as \uXXXX
	 where JSON may escape it, so no line can outgrow that however odd a file name. */
void OnlineSession::sendFiles()
{
	if (filesSent)
		return;
	filesSent = TRUE;
	const std::vector<InstallFile> &files = InstallFiles_list();
	enum { BUDGET = 3900 };		// under 4096 less the line's own keys and seq
	std::vector<std::string> paths, hashes;
	size_t bytes = 0;
	long long seq = 0;
	for (size_t i = 0; i <= files.size(); ++i)
	{
		const Bool end = i == files.size();
		size_t cost = 0;
		if (!end)
		{
			cost = files[i].sha256.size() + 6;		// two pairs of quotes and two commas
			for (size_t c = 0; c < files[i].path.size(); ++c)
			{
				const unsigned char ch = (unsigned char)files[i].path[c];
				cost += (ch < 0x20 || ch >= 0x7f || ch == '"' || ch == '\\') ? 6 : 1;
			}
		}
		// an empty list still goes, as one line with empty arrays: the server then refuses for want of
		// files instead of waiting on a list that never comes
		if ((end && seq == 0) || (!paths.empty() && (end || bytes + cost > BUDGET)))
		{
			OnlineMessage m;
			m.setString( "t", "files" ).setInt( "seq", seq++ ).setInt( "last", end ? 1 : 0 );
			m.setStrings( "paths", paths ).setStrings( "hashes", hashes );
			send( m );
			paths.clear();
			hashes.clear();
			bytes = 0;
		}
		if (!end)
		{
			paths.push_back( files[i].path );
			hashes.push_back( files[i].sha256 );
			bytes += cost;
		}
	}
	DEBUG_LOG(("online: files sent, %d in %d lines\n", (Int)files.size(), (Int)seq));
}

void OnlineSession::pump()
{
	if (status == ONLINE_OFF)
		dial();

	if (connection && !capture)
	{
		OnlineMessage m;
		while (connection->receive( m ))
			dispatch( m );

		if (connection->state() == OnlineConnection::CLOSED && status != ONLINE_FAILED)
		{
			DEBUG_LOG(("online: connection closed: %s\n", connection->error().c_str()));
			status = ONLINE_FAILED;
			Bool wasIn = authed;
			Bool wasTrying = authWaiting;
			connectionGone();
			forgetAccount();
			if (wasIn || wasTrying)
			{
				PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_DISCONNECT );
				r.discon.reason = wasIn ? DISCONNECT_LOSTCON : DISCONNECT_COULDNOTCONNECT;
				peerResponse( r );
			}
		}
	}

	flushAuth();		// a login that waited on the install files' hashes

	if (connection && !capture)
		pingServer();		// tests ping on the welcome alone, so a captured line list stays what the test sent

	if (roomListAgainMs && OnlineNowMs() >= roomListAgainMs)
	{
		roomListAgainMs = 0;
		if (hosting && gameId)
			send( roomList );
	}

	if (hostLeftGame && ++hostLeftPumps >= 2)
		resolveHostLeft();
}

void OnlineSession::peerResponse( const PeerResponse &r )
{
	if (peer)
		peer->addResponse( r );
}

void OnlineSession::loginFailed( DisconnectReason reason )
{
	authWaiting = FALSE;
	hasPendingAuth = FALSE;
	PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_DISCONNECT );
	r.discon.reason = reason;
	peerResponse( r );
}

/* PEERRESPONSE_LOGIN waits for relay.ok: its addresses are the relay's virtual one, and a player whose UDP
	 never reaches the relay should find out at the login screen, not in a staging room. */
void OnlineSession::finishPeerLogin()
{
	peerLoggedIn = TRUE;

	PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_LOGIN );
	r.nick = nick;
	r.player.profileID = (Int)id;
	r.player.internalIP = vip;
	r.player.externalIP = vip;
	peerResponse( r );

	PeerResponse room = makePeer( PeerResponse::PEERRESPONSE_GROUPROOM );
	room.groupRoom.id = ONLINE_LOBBY_ROOM;
	room.groupRoom.maxWaiting = 1000;
	room.groupRoomName = ONLINE_LOBBY_NAME;
	peerResponse( room );
	peerResponse( makePeer( PeerResponse::PEERRESPONSE_GROUPROOM ) );	// id 0: the end of the list, as GameSpy's

	OnlineMessage stats;
	stats.setString( "t", "stats.get" ).setInt( "id", id );
	send( stats );
}

void OnlineSession::resolveHostLeft()
{
	if (!hostLeftGame)
		return;
	PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_PLAYERLEFT );
	r.nick = hostNick;
	r.player.roomType = StagingRoom;
	hostLeftGame = 0;
	hostLeftPumps = 0;
	gameId = 0;
	peerResponse( r );
}

static DisconnectReason authFailReason( const std::string &code )
{
	if (code == "bademail" || code == "emailtaken")	return DISCONNECT_GP_LOGIN_BAD_EMAIL;
	if (code == "badnick")		return DISCONNECT_GP_NEWUSER_BAD_NICK;
	if (code == "nicktaken")	return DISCONNECT_NICKTAKEN;
	if (code == "badpass")		return DISCONNECT_GP_NEWUSER_BAD_PASSWORD;
	if (code == "badlogin" || code == "badtoken")	return DISCONNECT_GP_LOGIN_BAD_PASSWORD;
	if (code == "banned")			return DISCONNECT_SERIAL_BANNED;
	if (code == "elsewhere")	return DISCONNECT_LOSTCON;
	return DISCONNECT_COULDNOTCONNECT;		// reglimit, throttled, anything new
}

static Bool hexTicket( const std::string &hex, UnsignedByte out[16] )
{
	if (hex.size() != 32)
		return FALSE;
	for (Int i = 0; i < 16; ++i)
	{
		char pair[3] = { hex[i*2], hex[i*2+1], 0 };
		char *end = NULL;
		out[i] = (UnsignedByte)strtoul( pair, &end, 16 );
		if (end != pair + 2)
			return FALSE;
	}
	return TRUE;
}

/* Is this map a Direct Strike lane map, and its seed: the generated name is
	 "...\rmg_v<version>_<seed>_<n>p_..._lane", the seed the second number (stageRandomMap).  The game list's
	 copy is GameSpy's portable path with '/' for '\' (GameSpyInfo::setGameOptions), which the name reader
	 does not split, so it reads the leaf alone. */
static Bool directStrikeSeed( const std::string &map, Int *seed )
{
	const size_t slash = map.find_last_of( "\\/" );
	const char *leaf = map.c_str() + (slash == std::string::npos ? 0 : slash + 1);
	if (!IsDirectStrikeMap( AsciiString( leaf ) ))
		return FALSE;
	Int version = 0, s = -1;
	if (sscanf( leaf, "%*[rRmMgG]_v%d_%d_", &version, &s ) == 2 && s >= 0)
		*seed = s;
	return TRUE;
}

/* A game{action:add|update}: the server's fields plus what the host put in game.opts (OnlinePeerQueue's
	 SETGAMEOPTIONS writes it as a line of its own), as the lobby's game list wants it. */
void OnlineSession::gameListEntry( const OnlineMessage &m )
{
	PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_STAGINGROOM );
	r.stagingRoom.action = m.getString( "action" ) == "add" ? PEER_ADD : PEER_UPDATE;
	// GameSpy's meaning: a game being played is no longer staging.  The server keeps a started game listed
	// with playing:true and refuses a join to it as full.
	r.stagingRoom.isStaging = !m.getBool( "playing" );
	r.stagingRoom.percentComplete = 100;
	r.stagingRoom.id = (Int)m.getInt( "id" );
	r.stagingServerName = MultiByteToWideCharSingleLine( m.getString( "name" ).c_str() );
	r.stagingRoom.numPlayers = (Int)m.getInt( "count" );
	r.stagingRoom.maxPlayers = (Int)m.getInt( "maxp", MAX_SLOTS );
	r.stagingRoom.useStats = TRUE;
	r.stagingRoom.requiresPassword = m.getBool( "locked" );		// a friends server's password room
	r.stagingRoomPlayerNames[0] = m.getString( "host" );
	r.stagingRoomMods = m.getString( "mods" );
	r.stagingRoomModNames = m.getString( "modnames" );
	r.stagingRoomKind = m.getString( "kind", m.getString( "mode" ).c_str() );
	// a host sits in its staging room, out of the chat room, so the list's ping column reads its card from here
	if (m.has( "hostPing" ) && !m.getString( "host" ).empty())
	{
		OnlineCard &card = cards[OnlineNickKey( m.getString( "host" ) )];
		const long long ping = m.getInt( "hostPing" );
		if (card.ping != ping || !card.serial)
		{
			card.ping = ping;
			card.serial = ++cardSerial;
		}
	}

	OnlineMessage o;
	const std::string opts = m.getString( "opts" );
	if (!opts.empty() && OnlineMessage::parse( opts.data(), opts.size(), o ))
	{
		r.stagingRoom.exeCRC = (UnsignedInt)o.getInt( "exe" );
		r.stagingRoom.iniCRC = (UnsignedInt)o.getInt( "ini" );
		r.stagingRoom.version = (UnsignedInt)o.getInt( "ver" );
		r.stagingRoom.allowObservers = o.getBool( "obs" );
		r.stagingRoom.useStats = o.getBool( "stats", true );
		r.stagingRoom.ladderPort = (UnsignedShort)o.getInt( "ladPort" );
		r.stagingServerLadderIP = o.getString( "ladIP" );
		r.stagingServerPingString = o.getString( "ping" );
		r.stagingRoomMapName = o.getString( "map" );
		r.stagingRoom.numPlayers = (Int)o.getInt( "np", r.stagingRoom.numPlayers );
		r.stagingRoom.numObservers = (Int)o.getInt( "no" );
		r.stagingRoom.maxPlayers = (Int)o.getInt( "mp", r.stagingRoom.maxPlayers );
		r.stagingRoom.watchSeats = (Int)o.getInt( "ws" );
		const std::vector<std::string> names = o.getStrings( "names" );
		const std::vector<long long> wins = o.getInts( "wins" ), losses = o.getInts( "losses" ), pids = o.getInts( "pids" );
		const std::vector<long long> factions = o.getInts( "factions" ), colors = o.getInts( "colors" );
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			if (i < (Int)names.size() && !names[i].empty())
				r.stagingRoomPlayerNames[i] = names[i];
			if (i < (Int)wins.size())			r.stagingRoom.wins[i] = (Int)wins[i];
			if (i < (Int)losses.size())		r.stagingRoom.losses[i] = (Int)losses[i];
			if (i < (Int)pids.size())			r.stagingRoom.profileID[i] = (Int)pids[i];
			if (i < (Int)factions.size())	r.stagingRoom.faction[i] = seatSide( factions[i] );
			if (i < (Int)colors.size())		r.stagingRoom.color[i] = seatColor( colors[i] );
		}
	}
	peerResponse( r );
}

static void playerResponse( OnlineSession &s, Int type, RoomType roomType, long long who, const std::string &nick )
{
	PeerResponse r = makePeer( type );
	r.nick = nick;
	r.player.roomType = roomType;
	r.player.profileID = (Int)who;
	if (who > 0 && !nick.empty())
		s.nicksById[who] = nick;		// EA's ADDBUDDY names the id, friend.add the nick
	std::map<long long, UnsignedInt>::const_iterator it = s.vips.find( who );
	if (it != s.vips.end())
		r.player.IP = OnlineHostToNet( it->second );		// GameSpy's player IP is in network order
	if (s.peer)
		s.peer->addResponse( r );
}

static void noteRejoiningSeat( UnsignedInt was, UnsignedInt vip );		// below, with the rejoin

static void rememberVips( OnlineSession &s, const OnlineMessage &m )
{
	const std::vector<long long> ids = m.getInts( "ids" ), v = m.getInts( "vips" );
	for (size_t i = 0; i < ids.size() && i < v.size(); ++i)
		if (v[i])
			s.vips[ids[i]] = (UnsignedInt)v[i];
	if (m.has( "vip" ) && m.has( "id" ))
		s.vips[m.getInt( "id" )] = (UnsignedInt)m.getInt( "vip" );
}

/// a match's units: a name a seat in the order of ids[] ("" for none), or {id, unit} rows for those who have one
static void rememberUnits( OnlineSession &s, const OnlineMessage &m )
{
	s.units.clear();
	const std::vector<long long> ids = m.getInts( "ids" );
	const std::vector<std::string> names = m.getStrings( "units" );
	for (size_t i = 0; i < ids.size() && i < names.size(); ++i)
		s.units[ids[i]] = names[i];
	const std::vector<OnlineMessage> rows = m.getObjects( "units" );
	for (size_t i = 0; i < rows.size(); ++i)
		s.units[rows[i].getInt( "id" )] = rows[i].getString( "unit" );
}

/** An AI figure as an Elo, the AI's own scale: the Elo field when the server sent one, else the field
	* on the engine's old 0 to 30 scale (a server or site from before Bot ELO) mapped onto it.  FALSE, and
	* 0, when neither is a number. */
static Bool onlineAIElo( const OnlineMessage &m, const char *elo, const char *legacy, Real &out )
{
	const OnlineValue *v = m.find( elo );
	if (v != NULL && v->kind == OnlineValue::NUMBER)
	{
		out = (Real)m.getNumber( elo );
		return TRUE;
	}
	v = m.find( legacy );
	if (v != NULL && v->kind == OnlineValue::NUMBER)
	{
		out = aiRatingOfLegacy( (Real)m.getNumber( legacy ) );
		return TRUE;
	}
	out = 0.0f;
	return FALSE;
}

/* A field the line carries replaces what the card had; null clears it; a field the line leaves out
	 (an older server, a player the site has no record for) leaves it alone. */
void OnlineSession::noteCard( const OnlineMessage &m )
{
	const std::string who = m.getString( "nick" );
	if (who.empty())
		return;
	const Bool isStats = m.type() == "stats" || m.type() == "profile";		// the site's record: a profile opens with the same fields
	// the abandon lock rides on the player's own card (auth.ok, player, room.players), absent when free; a
	// stats answer carries none, so it says nothing either way
	if (authed && !isStats && OnlineNickKey( who ) == OnlineNickKey( nick ))
		noteLock( m.getInt( "lockSeconds" ) );
	OnlineCard &c = cards[OnlineNickKey( who )];
	const OnlineCard before = c;
	const OnlineValue *v;
	if ((v = m.find( "ping" )) != NULL)
		c.ping = v->kind == OnlineValue::NUMBER ? m.getInt( "ping" ) : -1;
	if ((v = m.find( "rating" )) != NULL)
	{
		c.hasRating = v->kind == OnlineValue::NUMBER;
		c.rating = c.hasRating ? m.getNumber( "rating" ) : 0;
	}
	// the plain Elo beside it, from a server with Elo; the screens show it when it came
	if ((v = m.find( "elo" )) != NULL)
	{
		c.hasElo = v->kind == OnlineValue::NUMBER;
		c.elo = c.hasElo ? m.getNumber( "elo" ) : 0;
	}
	if ((v = m.find( "tier" )) != NULL)
		c.tier = m.getString( "tier" );
	if ((v = m.find( "games" )) != NULL)
		c.games = v->kind == OnlineValue::NUMBER ? m.getInt( "games" ) : -1;
	if ((v = m.find( "wins" )) != NULL)
		c.wins = v->kind == OnlineValue::NUMBER ? m.getInt( "wins" ) : -1;
	if ((v = m.find( "losses" )) != NULL)
		c.losses = v->kind == OnlineValue::NUMBER ? m.getInt( "losses" ) : -1;
	if ((v = m.find( "rank" )) != NULL)
		c.rank = v->kind == OnlineValue::NUMBER ? m.getInt( "rank" ) : 0;
	if (m.find( "aiElo" ) != NULL || m.find( "aiRating" ) != NULL)
	{
		Real elo = 0.0f;
		c.hasAIRating = onlineAIElo( m, "aiElo", "aiRating", elo );
		c.aiRating = elo;
	}
	if ((v = m.find( "aiGames" )) != NULL)
		c.aiGames = v->kind == OnlineValue::NUMBER ? m.getInt( "aiGames" ) : 0;
	if ((v = m.find( "aiWins" )) != NULL)
		c.aiWins = v->kind == OnlineValue::NUMBER ? m.getInt( "aiWins" ) : 0;
	if (m.has( "level" ))
	{
		c.level = (Int)m.getInt( "level" );
		c.levelInto = (Int)m.getInt( "xpInto" );
		c.levelNeed = (Int)m.getInt( "xpNeed" );
	}
	if (isStats)
	{
		c.hasStats = TRUE;
		c.notOnline = FALSE;
		if (m.has( "plat" ))
			c.platform = m.getString( "plat" );		// a player signed in on the server: the card's mark; absent says nothing
		if (m.has( "badges" ))
			c.badges = m.getString( "badges" );		// a newer server's, left out for none: absent says nothing
	}
	else
	{
		c.badges = m.getString( "badges" );		// a whole card (auth.ok, player, a room's players, opponents): absent is none
		c.platform = m.getString( "plat" );		// the same, and an older server's card carries none
	}

	// the serial moves only on a real change: a screen redraws on it, and the same ping again is no news
	if (c.ping != before.ping || c.rating != before.rating || c.games != before.games || c.wins != before.wins
		|| c.losses != before.losses || c.rank != before.rank || c.hasRating != before.hasRating
		|| c.hasElo != before.hasElo || c.elo != before.elo
		|| c.notOnline != before.notOnline || c.hasStats != before.hasStats || c.tier != before.tier
		|| c.hasAIRating != before.hasAIRating || c.aiRating != before.aiRating || c.aiGames != before.aiGames
		|| c.aiWins != before.aiWins || c.badges != before.badges || c.platform != before.platform || c.level != before.level
		|| c.levelInto != before.levelInto || !before.serial)
		c.serial = ++cardSerial;
}

void OnlineSession::noteBadges( const std::string &who, const std::string &badges )
{
	if (who.empty())
		return;
	OnlineCard &card = cards[OnlineNickKey( who )];
	if (card.badges == badges)
		return;
	card.badges = badges;
	card.serial = ++cardSerial;
}

void OnlineSession::matched( const OnlineMessage &m )
{
	PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS );
	r.qmStatus.status = QM_MATCHED;
	r.qmStatus.seed = (Int)m.getInt( "seed" );
	r.qmStatus.mapIdx = (Int)m.getInt( "mapIdx" );
	r.qmStatus.speed = OnlineMatchSpeed( m.getInt( "speed", 100 ) );		// qm.speed's when an ask settled it
	const std::vector<std::string> nicks = m.getStrings( "nicks" );
	const std::vector<long long> v = m.getInts( "vips" ), sides = m.getInts( "sides" ), colors = m.getInts( "colors" );
	const std::vector<std::string> skins = m.getStrings( "skins" );		// each seat's "K1.3", as its account wears them
	for (size_t i = 0; i < nicks.size() && i < (size_t)MAX_SLOTS; ++i)
	{
		r.qmSkins[i] = i < skins.size() ? TankSkin_fromSlotField( skins[i].c_str() ) : 0;
		r.stagingRoomPlayerNames[i] = nicks[i];
		r.qmStatus.IP[i] = i < v.size() ? (UnsignedInt)v[i] : 0;		// host order, as GameSpy's matchbot sent it
		r.qmStatus.side[i] = i < sides.size() ? seatSide( sides[i] ) : -1;
		r.qmStatus.color[i] = i < colors.size() ? seatColor( colors[i] ) : -1;
		r.qmStatus.nat[i] = ONLINE_NAT_SIMPLE;
	}
	peerResponse( r );
}

void OnlineSession::noteSkins( const OnlineMessage &m )
{
	std::string wear;
	const std::vector<long long> worn = m.getInts( "skins" ), owned = m.getInts( "owned" );
	for (size_t i = 0; i < worn.size(); ++i)
		wear += std::to_string( worn[i] ) + " ";
	skinsOwned = TankSkin_setLocalLoadout( wear.c_str() );		// a skin worn is owned, whatever owned[] says
	for (size_t i = 0; i < owned.size(); ++i)
		if (owned[i] >= 1 && owned[i] <= TANK_SKIN_MAX_ID)
			skinsOwned.set( (size_t)owned[i] );
	skinsState = ONLINE_SKINS_READY;
	skinsError.clear();
}

void OnlineSession::noteMaintenance( const OnlineMessage &m )
{
	maintenanceRefused = TRUE;
	// an error names no time: the notice in force does
	maintenanceUntil = m.getString( "until", noticeUntil.c_str() );
	if (maintenanceUntil.empty())
		maintenanceUntil = noticeUntil;
	DEBUG_LOG(("ONLINE MAINTENANCE refused %s until=%s\n", m.type().c_str(), maintenanceUntil.c_str()));
}

void OnlineSession::dispatch( const OnlineMessage &m )
{
	const std::string t = m.type();
	if (t == "game.start" || t == "qm.matched")
		relayTicketFresh = FALSE;		// a new match: the last one's relay ticket is over

	// the server's liveness check, answered before anything else
	if (t == "ping")
	{
		OnlineMessage pong;
		pong.setString( "t", "pong" );
		if (const OnlineValue *n = m.find( "n" ))
			pong.set( "n", *n );
		send( pong );
		return;
	}
	// the answer to our own ping: the round trip, smoothed as TCP smooths its own (an eighth of each sample)
	if (t == "pong")
	{
		if (pingSentMs && m.getInt( "n", -1 ) == pingN && pingHeardN != pingN)
		{
			const double sample = (double)(OnlineNowMs() - pingSentMs);
			pingSmoothedMs = pingSmoothedMs < 0 ? sample : pingSmoothedMs + (sample - pingSmoothedMs) / 8;
			pingHeardN = pingN;
		}
		return;
	}

	// A game removed under a guest is the host leaving, unless it was removed because it started.
	if (hostLeftGame && t != "game.start")
		resolveHostLeft();

	// friends, invites and their refusals (OnlineBuddy.cpp)
	if (friendLine( m ))
		return;
	// names, XP, the pass, profiles and clans (OnlineProfile.cpp)
	if (profileLine( m ))
		return;

	if (t == "welcome")
	{
		namesOn = m.getInt( "names" ) == 1;		// older: usernames, and no change of name offered
		xpOn = m.getInt( "xp" ) == 1;					// older: no levels, no pass, no profile page
		clanOn = m.getInt( "clan" ) == 1;
		motd = m.getString( "motd" );
		config = m.getString( "config" );
		relayPort = (UnsignedShort)m.getInt( "relayPort" );
		testMode = m.getBool( "testMode" );
		registerUrl = m.getString( "registerUrl" );
		resetUrl = m.getString( "resetUrl" );
		accountUrl = m.getString( "accountUrl" );
		friendsOn = m.getInt( "friends" ) == 1;		// an older server: no friends, everything as before them
		teamOn = friendsOn && m.getInt( "teamai" ) == 1;		// a party needs the invite
		partyNickOn = teamOn && m.getInt( "partyNick" ) == 1;	// older: party invites to friends only, by id
		partyRoomsOn = teamOn && m.getInt( "partyRooms" ) == 1;	// older: a room and a mission take a member alone
		aodModeOn = m.getInt( "aod" ) == 1;		// older: an Art of Defense room goes to it as "classic"
		kothModeOn = m.getInt( "koth" ) == 1;		// older: no King of the Hill or Deathmatch card in the Host box
		coopOn = m.getInt( "coop" ) == 1;		// older: no Missions on the hub
		m.getObject( "counts", counts );		// none from an older server: cleared
		hasServerInfo = m.getObject( "server", serverInfo );
		status = ONLINE_WELCOMED;
		flushAuth();
		pingSentMs = 0;		// the first round trip at once
		pingServer();
	}
	else if (t == "auth.ok")
	{
		authWaiting = FALSE;
		authed = TRUE;
		peerLoggedIn = FALSE;
		serverAcks = m.getBool( "acks" );		// an older server answers neither a report nor a replay
		id = m.getInt( "id" );
		nick = m.getString( "nick" );
		token = m.getString( "token" );
		vip = 0;
		if (!hexTicket( m.getString( "ticket" ), ticket ))
			DEBUG_LOG(("online: auth.ok carries no usable relay ticket\n"));
		noteCard( m );
		noteSkins( m );		// fresh from the site on every sign-in; none is no key

		if (buddy)
		{
			BuddyResponse b;
			memset( &b, 0, sizeof(b) );
			b.buddyResponseType = BuddyResponse::BUDDYRESPONSE_LOGIN;
			b.result = GP_NO_ERROR;
			b.profile = (GPProfile)id;
			buddy->addResponse( b );
		}
	}
	else if (t == "auth.fail")
	{
		const std::string code = m.getString( "code" );
		DEBUG_LOG(("online: auth.fail %s\n", code.c_str()));
		if (code == "already")
			return;
		failCode = code;
		failFile = m.getString( "file" );		// code files: the install file that is not the release's
		failUntil = m.getString( "until" );	// code maintenance: when the service should be back, else the notice's
		const OnlineValue *untilValue = m.find( "until" );
		if (untilValue && untilValue->kind == OnlineValue::NUMBER)
		{
			// code banned: the ban's end in Unix ms, kept as UTC text so OnlineUntilText words it; none is indefinite
			const time_t end = (time_t)(m.getInt( "until" ) / 1000);
			const struct tm *utc = end > 0 ? gmtime( &end ) : NULL;
			char iso[32] = "";
			if (utc)
				strftime( iso, sizeof(iso), "%Y-%m-%dT%H:%M:%SZ", utc );
			failUntil = iso;
		}
		else if (failUntil.empty() && code == "maintenance")
			failUntil = noticeUntil;
		failReason = m.getString( "reason" );		// code banned: the site's words, empty when it gave none
		failRetry = (Int)m.getInt( "retry" );
		Bool wasIn = authed;
		forgetAccount();
		if (code == "elsewhere" || wasIn)
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_DISCONNECT );
			r.discon.reason = DISCONNECT_LOSTCON;
			peerResponse( r );
		}
		else
			loginFailed( authFailReason( code ) );
	}
	else if (t == "relay.ok")
	{
		vip = (UnsignedInt)m.getInt( "vip" );
		vips[id] = vip;
		if (authed && !peerLoggedIn)
			finishPeerLogin();
	}
	else if (t == "error")
	{
		const std::string what = m.getString( "for" ), code = m.getString( "code" );
		DEBUG_LOG(("online: %s refused: %s\n", what.c_str(), code.c_str()));
		if (profileRefused( m ))
			return;
		// a lobby, a game or a match the service will not open while it is under maintenance: the screen that
		// asked takes it with the answer below
		if (code == "maintenance" && (what == "room.join" || what == "game.host" || what == "game.join"
			|| what == "qm.join" || (what == "ai.start" && aiState == ONLINE_AI_WAITING)))
			noteMaintenance( m );
		if (what == "game.start")
			startAwaited = FALSE;
		// too many messages at once, as when a room fills: whichever of them it was, the room gets the last list
		if (what == "utm" && code == "throttled" && hosting)
			roomListAgainMs = OnlineNowMs() + ONLINE_ROOM_LIST_AGAIN_MS;
		// a start the host waited on, refused for any reason: the room stays, nothing launches, and the staging
		// screen takes the code (OnlineTakeStartRefusal)
		if (what == "game.start" && hostStartWaiting)
		{
			hostStartWaiting = FALSE;
			startRefusal = code.empty() ? std::string( "unknown" ) : code;
			startRefusalUntil = m.getString( "until", noticeUntil.c_str() );
			if (startRefusalUntil.empty())
				startRefusalUntil = noticeUntil;
		}
		if (what == "room.join")
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_JOINGROUPROOM );
			r.joinGroupRoom.id = groupRoom;
			r.joinGroupRoom.ok = FALSE;
			groupRoom = 0;
			peerResponse( r );
		}
		else if (what == "game.host")
		{
			hosting = FALSE;
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_CREATESTAGINGROOM );
			r.createStagingRoom.result = PEERJoinFailed;
			peerResponse( r );
		}
		else if (what == "game.join")
		{
			// a room whose mods our list did not have yet: the lobby names them (OnlineTakeModsRefusal)
			modsRefused = code == "mods";
			modsRefusedSet = m.getString( "mods" );
			modsRefusedNames = m.getString( "modnames" );
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_JOINSTAGINGROOM );
			r.joinStagingRoom.id = (Int)joiningGame;
			r.joinStagingRoom.ok = FALSE;
			r.joinStagingRoom.result = code == "full" ? PEERFullRoom : code == "badpass" ? PEERBadPassword : PEERJoinFailed;
			joiningGame = 0;
			peerResponse( r );
		}
		else if (what == "qm.join")
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS );
			r.qmStatus.status = code == "norelay" ? QM_COULDNOTNEGOTIATEFIREWALLS : QM_COULDNOTFINDBOT;
			peerResponse( r );
		}
		else if (what == "stats" && !statsAsked.empty())
		{
			OnlineCard &c = cards[statsAsked.front()];
			statsAsked.pop_front();
			c.notOnline = code == "noplayer";
			c.hasStats = FALSE;
			c.serial = ++cardSerial;
		}
		else if (what == "ladder")
		{
			ladderState = ONLINE_LADDER_FAILED;
		}
		else if (what == "armies")
		{
			armiesState = ONLINE_LADDER_FAILED;
		}
		else if (what == "history")
		{
			historyRefused( m );
		}
		else if (what == "ping" && code == "unknown")
		{
			pingRefused = TRUE;		// a server from before the client's ping: no round trip to show
		}
		else if (what == "skins.get" || what == "skins.set")
		{
			// a server from before skins.set answers unknown
			skinsState = ONLINE_SKINS_FAILED;
			skinsError = "unavailable";
		}
		else if (what == "ai.start" && aiState == ONLINE_AI_WAITING)
		{
			aiState = ONLINE_AI_REFUSED;		// a server from before Play vs AI, a throttle or maintenance
			aiRefusal = code == "throttled" || code == "maintenance" ? code : "unavailable";
		}
	}
	else if (t == "missions" || t == "mission")
	{
		// the whole list, or one track's stored count after a mission.done; a count only grows
		std::vector<OnlineMessage> rows = m.getObjects( "rows" );
		if (t == "mission")
			rows.push_back( m );
		for (size_t i = 0; i < rows.size(); ++i)
		{
			const std::string track = rows[i].getString( "track" );
			const Int done = (Int)rows[i].getInt( "done" );
			if (!track.empty() && done > missionsDone[track])
				missionsDone[track] = done;
			if (!track.empty() && done > missionsStored[track])
				missionsStored[track] = done;
			if (!track.empty())
				missionsBest[track] = rows[i].getString( "best" );
		}
		++missionsSerial;
		DEBUG_LOG(("ONLINE MISSIONS %s rows=%d\n", t.c_str(), (Int)rows.size()));
	}
	else if (t == "missions.friends")
	{
		const std::vector<OnlineMessage> rows = m.getObjects( "rows" );
		std::map<long long, Int> &won = missionsOfFriends[ m.getString( "track" ) ];
		won.clear();
		for (size_t i = 0; i < rows.size(); ++i)
			won[ rows[i].getInt( "id" ) ] = (Int)rows[i].getInt( "done" );
	}
	else if (t == "room")
	{
		groupRoom = chatRoomNumber( m.getString( "id" ) );
		rememberVips( *this, m );
		PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_JOINGROUPROOM );
		r.joinGroupRoom.id = groupRoom;
		r.joinGroupRoom.ok = TRUE;
		peerResponse( r );
		const std::vector<long long> ids = m.getInts( "ids" );
		const std::vector<std::string> nicks = m.getStrings( "nicks" );
		present.clear();
		present.insert( ids.begin(), ids.end() );
		// every member's ping and rating, as a `player` event would carry them (proto 2)
		const std::vector<OnlineMessage> players = m.getObjects( "players" );
		for (size_t i = 0; i < players.size(); ++i)
			noteCard( players[i] );
		for (size_t i = 0; i < ids.size() && i < nicks.size(); ++i)
			playerResponse( *this, PeerResponse::PEERRESPONSE_PLAYERJOIN, GroupRoom, ids[i], nicks[i] );
	}
	else if (t == "player" || t == "player.left")
	{
		rememberVips( *this, m );
		if (t == "player")
			noteCard( m );
		const long long who = m.getInt( "id" );
		RoomType roomType;
		if (m.has( "game" ) && gameId && m.getInt( "game" ) == gameId)
			roomType = StagingRoom;
		else if (namesChatRoom( m, groupRoom ))
			roomType = GroupRoom;
		else
			return;
		// a `player` for someone already here is a new ping or rating, not a join: the staging room would
		// seat the same joiner again
		if (t == "player" && !present.insert( who ).second)
			return;
		if (t == "player.left")
			present.erase( who );
		playerResponse( *this, t == "player" ? PeerResponse::PEERRESPONSE_PLAYERJOIN : PeerResponse::PEERRESPONSE_PLAYERLEFT,
			roomType, who, m.getString( "nick" ) );
	}
	else if (t == "said")
	{
		PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_MESSAGE );
		r.nick = m.getString( "nick" );
		r.text = MultiByteToWideCharSingleLine( m.getString( "text" ).c_str() );
		r.message.isAction = m.getInt( "action" ) != 0 || m.getBool( "action" );
		r.message.profileID = (Int)m.getInt( "from" );
		// the sender's badges for the line, a whisper's from outside the room too; a server without them says nothing
		if (m.has( "badges" ))
			noteBadges( r.nick, m.getString( "badges" ) );
		if (m.has( "to" ))
			r.message.isPrivate = TRUE;
		else if (!namesGame( m, gameId ) && !namesChatRoom( m, groupRoom ))
			return;		// a room this player has left, said before the server took the room.leave
		else
			OnlineControl_heard( r.nick, m.getString( "text" ) );
		peerResponse( r );
	}
	else if (t == "game")
	{
		const std::string action = m.getString( "action" );
		const long long g = m.getInt( "id" );
		if (action == "remove")
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_STAGINGROOM );
			r.stagingRoom.action = PEER_REMOVE;
			r.stagingRoom.isStaging = TRUE;
			r.stagingRoom.id = (Int)g;
			r.stagingRoom.percentComplete = 100;
			peerResponse( r );
			if (g == gameId && !hosting)
			{
				hostLeftGame = g;
				hostLeftPumps = 0;
			}
		}
		else
		{
			if (g == gameId)
				hostNick = m.getString( "host" );
			gameListEntry( m );
		}
	}
	else if (t == "game.joined")
	{
		gameId = m.getInt( "id" );
		joiningGame = 0;
		groupRoom = 0;
		hostNick = m.getString( "host" );
		hosting = m.getInt( "hostId" ) == id;
		rememberVips( *this, m );
		const std::vector<long long> ids = m.getInts( "ids" );
		const std::vector<std::string> nicks = m.getStrings( "nicks" );
		present.clear();
		present.insert( ids.begin(), ids.end() );
		const std::vector<OnlineMessage> players = m.getObjects( "players" );
		for (size_t i = 0; i < players.size(); ++i)
			noteCard( players[i] );
		if (hosting)
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_CREATESTAGINGROOM );
			r.createStagingRoom.result = PEERJoinSuccess;
			peerResponse( r );
		}
		else
		{
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_JOINSTAGINGROOM );
			r.joinStagingRoom.id = (Int)gameId;
			r.joinStagingRoom.ok = TRUE;
			r.joinStagingRoom.result = PEERJoinSuccess;
			for (size_t i = 0; i < nicks.size() && i < (size_t)MAX_SLOTS; ++i)
			{
				r.stagingRoomPlayerNames[i] = nicks[i];
				if (nicks[i] == hostNick)
					r.joinStagingRoom.isHostPresent = TRUE;
			}
			peerResponse( r );
		}
		/* Everyone in the room, ourselves included, into the screen's player list, which GameSpy filled from
			 each room's player keys.  Staging chat is shown only from a nick on that list, and the lobby's list
			 has lost the host by now (its room.leave), so without this the staging chat box stayed empty. */
		for (size_t i = 0; i < ids.size() && i < nicks.size(); ++i)
			playerResponse( *this, PeerResponse::PEERRESPONSE_PLAYERINFO, StagingRoom, ids[i], nicks[i] );
		for (size_t i = 0; i < ids.size(); ++i)
		{
			if (ids[i] == id)
				continue;
			OnlineMessage stats;
			stats.setString( "t", "stats.get" ).setInt( "id", ids[i] );
			send( stats );
		}
	}
	else if (t == "utm")
	{
		PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_PLAYERUTM );
		r.nick = m.getString( "nick" );
		r.command = m.getString( "cmd" );
		// the screens send "SL/", "REQ/", "KICK/" and compare "SL", "REQ", "KICK": GameSpy's peer SDK
		// dropped the slash on the way, so a joiner never read the host's slot list and left after a minute
		if (!r.command.empty() && r.command[r.command.size() - 1] == '/')
			r.command.erase( r.command.size() - 1 );
		r.commandOptions = m.getString( "opts" );
		if (!m.has( "to" ))
		{
			if (!namesGame( m, gameId ))
				return;		// GameSpy's room UTMs only ever reached a staging room
			r.peerResponseType = PeerResponse::PEERRESPONSE_ROOMUTM;
		}
		peerResponse( r );
	}
	else if (t == "game.start" && revealing && m.getString( "match" ) == reveal.getString( "match" ))
	{
		// the Quick Match's reveal is over: qm.matched's seats, at the addresses game.start gives
		revealing = FALSE;
		matchId = m.getString( "match" );
		rememberVips( *this, m );
		OnlineMessage seats = reveal;
		if (const OnlineValue *v = m.find( "vips" ))
			seats.set( "vips", *v );
		matched( seats );
	}
	else if (t == "game.start")
	{
		matchId = m.getString( "match" );
		quickMatch.clear();		// a custom game: its replay stays home
		hostLeftGame = 0;
		hostLeftPumps = 0;
		present.clear();
		rememberVips( *this, m );
		rememberUnits( *this, m );
		startAwaited = FALSE;
		const Bool wasHost = hosting;
		gameId = 0;
		hosting = FALSE;
		// the host started on its own click, unless it waited for this (OnlineIsHostStartWaiting)
		if (!wasHost || hostStartWaiting)
			peerResponse( makePeer( PeerResponse::PEERRESPONSE_GAMESTART ) );
		hostStartWaiting = FALSE;
	}
	else if (t == "qm.status")
	{
		const std::string st = m.getString( "status" );
		// our qm.leave is answered by a left, not by a searching or a window update still on its way
		const Bool qmLeaving = qmLeaveSent;
		if (st == "left")
			qmLeaveSent = FALSE;
		ready.clear();		// one of the two did not take the match, or its claim failed: no box is open past this
		readyEnd = m.getString( "ready" );
		if (revealing)
		{
			// the opponent dropped in the reveal (searching again), or we left: nothing starts
			DEBUG_LOG(("ONLINE REVEAL cancelled status=%s\n", st.c_str()));
			revealing = FALSE;
			quickMatch.clear();
		}
		m.getObject( "window", qmWindow );		// none from an older server, or once the search ended: cleared
		qmWindowMs = OnlineNowMs();
		PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS );
		r.qmStatus.poolSize = (Int)m.getInt( "pool" );
		if (st == "searching")
		{
			r.qmStatus.status = QM_WORKING;
			noteLock( 0 );		// the queue took us: no lock
		}
		else if (st == "left")
		{
			r.qmStatus.status = QM_STOPPED;
			// out of the queue without asking, while maintenance is on: the server closed it
			if (!qmLeaving && noticeKind == "maintenance")
				noteMaintenance( m );
		}
		else
		{
			// locked (the leaver lock) or busy.  The page tells a lock by OnlineGetQuickMatchLockSeconds, so a
			// lock always reads at least a second, even in its last fraction of one
			r.qmStatus.status = QM_COULDNOTFINDBOT;
			if (st == "maintenance")
				noteMaintenance( m );
			if (st == "locked" && m.has( "seconds" ))
				noteLock( m.getInt( "seconds" ) > 1 ? m.getInt( "seconds" ) : 1 );
		}
		peerResponse( r );
	}
	else if (t == "qm.ready")
	{
		// a pairing put to both players before either hears who the other is.  A box this client lost is sent
		// again, with the time left in acceptMs
		if (m.getString( "match" ) != ready.getString( "match" ))
		{
			readyLengthMs = m.getInt( "acceptMs" );
			readyAccepted = 0;
			readyAnswered = FALSE;
		}
		ready = m;
		readyMs = OnlineNowMs();
		readyEnd.clear();
		DEBUG_LOG(("ONLINE READY match=%s acceptMs=%d speed=%d ask=%d wait=%d\n", m.getString( "match" ).c_str(),
			(Int)m.getInt( "acceptMs" ), (Int)m.getInt( "speed", 100 ), (Int)m.getInt( "speedAsk" ), (Int)m.getInt( "speedWait" )));
	}
	else if (t == "qm.ready.state")
	{
		if (m.getString( "match" ) == ready.getString( "match" ))
			readyAccepted = (Int)m.getInt( "accepted" );
		DEBUG_LOG(("ONLINE READY STATE match=%s accepted=%d\n", m.getString( "match" ).c_str(), (Int)m.getInt( "accepted" )));
	}
	else if (t == "qm.matched")
	{
		ready.clear();
		matchId = m.getString( "match" );
		quickMatch = matchId;		// the one match whose replay may go up, claimed by the recording it starts
		qmWindow.clear();				// the search is over
		rememberVips( *this, m );
		rememberUnits( *this, m );
		const std::vector<OnlineMessage> opponents = m.getObjects( "opponents" );
		for (size_t i = 0; i < opponents.size(); ++i)
			noteCard( opponents[i] );
		/* A server that reveals first launches with game.start revealMs later; one that puts a faster pick to
			 the slower player (speedAsk to him, speedWait to the other) launches only after its qm.speed, with or
			 without a reveal. */
		if (m.has( "revealMs" ) || m.has( "speedAsk" ) || m.has( "speedWait" ))
		{
			reveal = m;
			revealing = TRUE;
			++revealSerial;
			DEBUG_LOG(("ONLINE REVEAL match=%s revealMs=%d speed=%d ask=%d wait=%d\n", matchId.c_str(),
				(Int)m.getInt( "revealMs" ), (Int)m.getInt( "speed", 100 ), (Int)m.getInt( "speedAsk" ), (Int)m.getInt( "speedWait" )));
		}
		else
			matched( m );
	}
	else if (t == "qm.speed" && revealing && m.getString( "match" ) == reveal.getString( "match" ))
	{
		// the ask is settled: the speed game.start plays, and the reveal's countdown starts again from here
		reveal.setInt( "speed", OnlineMatchSpeed( m.getInt( "speed", 100 ) ) ).setInt( "speedFinal", 1 );
		++revealSerial;
		DEBUG_LOG(("ONLINE SPEED match=%s speed=%d\n", m.getString( "match" ).c_str(), (Int)reveal.getInt( "speed" )));
	}
	else if (t == "stats")
	{
		if (ps && m.has( "kv" ))
			ps->statsArrived( m.getInt( "id" ), m.getString( "kv" ) );
		const std::string who = m.getString( "nick" );
		if (!who.empty())
		{
			for (std::deque<std::string>::iterator it = statsAsked.begin(); it != statsAsked.end(); ++it)
			{
				if (*it == OnlineNickKey( who ))
				{
					statsAsked.erase( it );
					break;
				}
			}
			noteCard( m );
		}
	}
	else if (t == "ladder")
	{
		ladder = m;
		ladderState = ONLINE_LADDER_READY;
	}
	else if (t == "skins.ok" && authed)
	{
		noteSkins( m );
	}
	else if (t == "skins.err")
	{
		skinsState = ONLINE_SKINS_FAILED;
		skinsError = m.getString( "code", "unknown" );
	}
	else if (t == "armies")
	{
		armies = m;
		armiesState = ONLINE_LADDER_READY;
	}
	else if (t == "history" && authed)
	{
		noteHistory( m );
	}
	else if (t == "counts")
	{
		// counts{players, games, queue} or the three at the top: either spelling of the 30-second push
		if (!m.getObject( "counts", counts ))
			counts = m;
	}
	else if (t == "report.ok" || t == "report.err" || t == "replay.ok" || t == "replay.err")
	{
		// the server has the report or the replay, or refused it: either way the score screen stops waiting
		const std::string match = m.getString( "match" );
		if (match.empty() || match != matchId)
		{
			DEBUG_LOG(("online: ignored a %s for match %s\n", t.c_str(), match.c_str()));
			return;
		}
		const Bool isReport = t.compare( 0, 7, "report." ) == 0;
		(isReport ? reportAnswered : replayAnswered) = match;
		// what online_check greps to see the answer arrive; the server logs the same ack with its time
		DEBUG_LOG(("ONLINE ACK %s match=%s\n", t.c_str(), match.c_str()));
		if (t == "report.err" || t == "replay.err")
			DEBUG_LOG(("ONLINE %s REFUSED match=%s code=%s\n", isReport ? "REPORT" : "REPLAY", match.c_str(), m.getString( "code", "unknown" ).c_str()));
	}
	else if (t == "rated" || t == "unrated")
	{
		// the match the hub offers for a rejoin is over
		if (!rejoinable.fields().empty() && m.getString( "match" ) == rejoinable.getString( "match" ))
		{
			rejoinable.clear();
			++rejoinSerial;
			return;		// not the score screen's: we were not in it at its end
		}
		result = m;
		// what the end-to-end check greps; the numbers as the server spelled them
		const OnlineValue *delta = m.find( "delta" ), *rating = m.find( "rating" ), *elo = m.find( "elo" ), *eloAfter = m.find( "eloAfter" );
		if (t == "rated")
		{
			resultLine = "ONLINE RATED delta=" + (delta ? delta->text : std::string()) + " rating=" + (rating ? rating->text : std::string());
			if (elo || eloAfter)
				resultLine += " elo=" + (elo ? elo->text : std::string()) + " eloAfter=" + (eloAfter ? eloAfter->text : std::string());
		}
		else
			resultLine = "ONLINE UNRATED reason=" + m.getString( "reason" );
		DEBUG_LOG(("%s match=%s\n", resultLine.c_str(), m.getString( "match" ).c_str()));
		if (authed)
		{
			OnlineMessage stats;
			stats.setString( "t", "stats.get" ).setInt( "id", id );
			send( stats );
		}
	}
	else if (t == "ai.ready" && (aiState == ONLINE_AI_WAITING || (teamOn && m.getInt( "team" ) == 1)))
	{
		// what the hub needs to start the match; one that names no match or no map cannot be played.  A team
		// match's comes to every member, the one who pressed Play and the others alike: a network match on the
		// relay, whose report goes up as a custom match's (OnlineSendReport), so it is the match id that one sends
		const Bool team = m.getInt( "team" ) == 1;
		if (m.getString( "matchId" ).empty() || m.getString( "map" ).empty())
		{
			if (aiState == ONLINE_AI_WAITING)
			{
				aiState = ONLINE_AI_REFUSED;
				aiRefusal = "unknown";
			}
		}
		else
		{
			aiReady = m;
			aiState = ONLINE_AI_READY;
			aiReadyMs = aiTickMs = OnlineNowMs();
			if (team)
			{
				teamReady = TRUE;
				teamAsk.clear();
				teamQueueSize = 0;		// a queued team's match: out of the queue
				matchId = m.getString( "matchId" );
				teamMatch = matchId;
				// a rated one's replay goes up as a Quick Match's does, for an admin to look at a judged win
				if (m.getBool( "rated" ))
					quickMatch = matchId;
				else
					quickMatch.clear();
				hostLeftGame = 0;
				hostLeftPumps = 0;
				gameId = 0;
				hosting = FALSE;
				rememberVips( *this, m );
				rememberUnits( *this, m );
			}
		}
		const OnlineValue *rating = m.find( "aiRating" ), *botElo = m.find( "botElo" );
		DEBUG_LOG(("ONLINE AI READY match=%s botElo=%s aiRating=%s map=%s seed=%lld\n", m.getString( "matchId" ).c_str(),
			botElo ? botElo->text.c_str() : "", rating ? rating->text.c_str() : "", m.getString( "map" ).c_str(), m.getInt( "seed" )));
	}
	else if (t == "ai.refused" && !m.has( "matchId" ) && aiState == ONLINE_AI_WAITING)
	{
		aiState = ONLINE_AI_REFUSED;
		aiRefusal = m.getString( "reason", "unknown" );
		if (aiRefusal == "maintenance")
			noteMaintenance( m );
		DEBUG_LOG(("ONLINE AI REFUSED reason=%s\n", aiRefusal.c_str()));
	}
	else if (t == "party" && teamOn)
	{
		// party{leader, members: [{id, nick}]}: the whole party at each change, leader 0 and no members once out
		partyLeader = m.getInt( "leader" );
		party.clear();
		const std::vector<OnlineMessage> members = m.getObjects( "members" );
		std::string names;
		for (size_t i = 0; i < members.size(); ++i)
		{
			party.push_back( std::make_pair( members[i].getInt( "id" ), members[i].getString( "nick" ) ) );
			nicksById[members[i].getInt( "id" )] = members[i].getString( "nick" );
			names += (i ? "," : "") + members[i].getString( "nick" );
		}
		if (party.empty())
		{
			partyLeader = 0;
			partyLines.clear();
		}
		++partySerial;
		DEBUG_LOG(("ONLINE PARTY leader=%lld members=%s\n", partyLeader, names.c_str()));
	}
	else if (t == "party.chat" && !party.empty())
	{
		OnlineMessage from;
		m.getObject( "from", from );
		OnlinePartyLine line;
		line.from = (Int)from.getInt( "id" );
		line.nick = from.getString( "nick" ).c_str();
		line.text = MultiByteToWideCharSingleLine( m.getString( "text" ).c_str() ).c_str();
		if (partyLines.size() == PARTY_LINES_KEPT)
			partyLines.erase( partyLines.begin() );
		partyLines.push_back( line );
		++partyLinesSaid;
	}
	else if (t == "ai.team.ask" && teamOn)
	{
		// a member pressed Play: the hub answers with the army it plays (OnlineTakeTeamAsk), or the start goes off
		teamAsk = m.getString( "matchId" );
		teamAskNick = m.getString( "nick" );
		DEBUG_LOG(("ONLINE AI TEAM ASK match=%s from=%s\n", teamAsk.c_str(), teamAskNick.c_str()));
	}
	else if (t == "ai.team.queued" && teamOn)
	{
		teamQueueSize = (Int)m.getInt( "size" );
		DEBUG_LOG(("ONLINE AI TEAM QUEUE size=%d members=%lld reason=%s\n", teamQueueSize, m.getInt( "members" ), m.getString( "reason" ).c_str()));
	}
	else if (t == "ai.team.off" && teamOn)
	{
		if (m.getString( "matchId" ) == teamAsk)
			teamAsk.clear();
		DEBUG_LOG(("ONLINE AI TEAM OFF match=%s reason=%s\n", m.getString( "matchId" ).c_str(), m.getString( "reason" ).c_str()));
	}
	else if (t == "match.hold" || t == "match.resume")
	{
		// match.hold{match, player, until, seconds, vip}: the server lost the line or the relay session of account
		// `player` in our match and keeps its seat; match.resume{match, player, vip}: it is back.  The game holds a
		// silent seat on its own clock (DisconnectManager), so for another seat these are a log line.  Our own
		// copy of a hold may carry a fresh relay ticket: the relay forgot us, and the ticket opens it again
		// (OnlineTakeRelayTicket).  A line for another match is late news from the last one.
		const std::string match = m.getString( "match" );
		const long long player = m.getInt( "player" );
		UnsignedByte fresh[16];
		if (!matchId.empty() && match == matchId && t == "match.hold" && player == id && hexTicket( m.getString( "ticket" ), fresh ))
		{
			memcpy( ticket, fresh, sizeof(ticket) );
			relayTicketFresh = TRUE;
		}
		DEBUG_LOG(("ONLINE %s player=%lld vip=%u seconds=%d match=%s%s\n", t == "match.hold" ? "HOLD" : "RESUME", player,
			(UnsignedInt)m.getInt( "vip" ), (Int)m.getInt( "seconds" ), match.c_str(), match == matchId ? "" : " (not ours)"));
	}
	else if (t == "match.rejoinable")
	{
		// match.rejoinable{match, ranked, map, players[{id, nick, side, present}], elapsed, logPeer}: after the
		// sign-in, a match we dropped out of that the others still play; the hub shows its card
		rejoinable = m;
		rejoinableMs = OnlineNowMs();
		++rejoinSerial;
		rejoinState = ONLINE_REJOIN_IDLE;
		rejoinOk.clear();
		rejoinRefusal.clear();
		DEBUG_LOG(("ONLINE REJOINABLE match=%s elapsed=%lld logPeer=%lld\n", m.getString( "match" ).c_str(),
			m.getInt( "elapsed" ), m.getInt( "logPeer" )));
	}
	else if (t == "match.rejoin.ok" && rejoinState == ONLINE_REJOIN_WAITING && m.getString( "match" ) == rejoinable.getString( "match" ))
	{
		// back in the seat on the server: the match is ours again, its seats at the addresses it gives
		rejoinOk = m;
		rejoinState = ONLINE_REJOIN_READY;
		matchId = m.getString( "match" );
		rememberVips( *this, m );
		rememberUnits( *this, m );
		rejoinable.clear();
		++rejoinSerial;
		DEBUG_LOG(("ONLINE REJOIN OK match=%s me=%lld logPeer=%lld\n", matchId.c_str(), m.getInt( "me" ), m.getInt( "logPeer" )));
	}
	else if (t == "match.rejoining")
	{
		// match.rejoining{match, player, vip, was}: a player of our match is coming back from the lobby, at vip
		if (!matchId.empty() && m.getString( "match" ) == matchId && m.getInt( "player" ) && m.getInt( "vip" ))
		{
			vips[m.getInt( "player" )] = (UnsignedInt)m.getInt( "vip" );
			noteRejoiningSeat( (UnsignedInt)m.getInt( "was" ), (UnsignedInt)m.getInt( "vip" ) );
		}
		DEBUG_LOG(("ONLINE REJOINING player=%lld vip=%u was=%u match=%s\n", m.getInt( "player" ), (UnsignedInt)m.getInt( "vip" ),
			(UnsignedInt)m.getInt( "was" ), m.getString( "match" ).c_str()));
	}
	else if (t == "match.refused")
	{
		// match.refused{match, code}: the answer to our match.rejoin (crc, settled, nomatch, norelay).  A match
		// that is over, or holds no seat of ours, leaves the hub's card with it
		const std::string code = m.getString( "code" );
		DEBUG_LOG(("ONLINE REJOIN REFUSED match=%s code=%s\n", m.getString( "match" ).c_str(), code.c_str()));
		if (rejoinState == ONLINE_REJOIN_WAITING && m.getString( "match" ) == rejoinable.getString( "match" ))
		{
			rejoinState = ONLINE_REJOIN_REFUSED;
			rejoinRefusal = code.empty() ? "unknown" : code;
			if (code == "settled" || code == "nomatch")
			{
				rejoinable.clear();
				++rejoinSerial;
			}
		}
	}
	else if (t == "notice")
	{
		// notice{kind, en, tr, until}: the banner across the top of the screen; no words in either language
		// takes it down
		noticeEn = m.getString( "en" );
		noticeTr = m.getString( "tr" );
		// maintenance shows with no words too (the game says it in its own); an info with none is the clear
		const Bool clear = noticeEn.empty() && noticeTr.empty() && m.getString( "kind" ) != "maintenance";
		noticeKind = clear ? std::string() : m.getString( "kind", "info" );
		noticeUntil = clear ? std::string() : m.getString( "until" );
		++noticeSerial;
		DEBUG_LOG(("ONLINE NOTICE kind=%s until=%s en=%s\n", noticeKind.c_str(), noticeUntil.c_str(), noticeEn.c_str()));
	}
	// an ai.refused naming a match turned its result down (unknown, reported, badinput, or the site's own
	// code): that match is not rated, as an ai.unrated says
	else if (t == "ai.rated" || t == "ai.unrated" || (t == "ai.refused" && m.has( "matchId" )))
	{
		aiVerdict = m;
		++aiVerdictSerial;
		if (t == "ai.rated" && authed)
		{
			// the hub's own card shows the new rating at once, without asking for stats
			OnlineCard &c = cards[OnlineNickKey( nick )];
			Real elo = 0.0f;
			c.hasAIRating = onlineAIElo( m, "eloAfter", "after", elo );
			c.aiRating = elo;
			c.aiGames = m.getInt( "games" );
			if (m.has( "wins" ))
				c.aiWins = m.getInt( "wins" );
			else if (m.getString( "matchId" ) == aiWonMatch)
				++c.aiWins;
			c.serial = ++cardSerial;
		}
		const OnlineValue *before = m.find( "before" ), *after = m.find( "after" );
		const OnlineValue *eloBefore = m.find( "eloBefore" ), *eloAfter = m.find( "eloAfter" );
		if (t == "ai.rated")
			DEBUG_LOG(("ONLINE AI RATED match=%s before=%s after=%s eloBefore=%s eloAfter=%s games=%lld\n", m.getString( "matchId" ).c_str(),
				before ? before->text.c_str() : "", after ? after->text.c_str() : "", eloBefore ? eloBefore->text.c_str() : "",
				eloAfter ? eloAfter->text.c_str() : "", m.getInt( "games" )));
		else
			DEBUG_LOG(("ONLINE AI UNRATED match=%s reason=%s\n", m.getString( "matchId" ).c_str(), m.getString( "reason" ).c_str()));
	}
	else
	{
		DEBUG_LOG(("online: ignored a %s line\n", t.c_str()));
	}
}

//-------------------------------------------------------------------------------------------------
// the peer queue
//-------------------------------------------------------------------------------------------------

OnlinePeerQueue::OnlinePeerQueue() : m_running( FALSE )
{
	OnlineSession::get().peer = this;
}

OnlinePeerQueue::~OnlinePeerQueue()
{
	if (OnlineSession::get().peer == this)
		OnlineSession::get().peer = NULL;
}

void OnlinePeerQueue::endThread( void )
{
	// TearDownGameSpy: the login ends with the queues
	m_running = FALSE;
	OnlineSession::get().disconnect();
}

Bool OnlinePeerQueue::isConnected( void )
{
	return OnlineSession::get().peerLoggedIn;
}

Bool OnlinePeerQueue::isConnecting( void )
{
	OnlineSession &s = OnlineSession::get();
	return s.authWaiting || (s.authed && !s.peerLoggedIn);
}

Bool OnlinePeerQueue::getResponse( PeerResponse& resp )
{
	OnlineSession::get().pump();
	if (m_responses.empty())
		return FALSE;
	resp = m_responses.front();
	m_responses.pop_front();
	return TRUE;
}

/// a co-op room's mission, which the server holds its host and every joiner to having reached
static void sayCoopMission( OnlineMessage &m, const AsciiString &campaign, Int mission )
{
	m.setString( "track", CampaignManager::trackOf( campaign ).str() ).setInt( "mission", mission );
}

static void leaveGame( OnlineSession &s )
{
	if (s.gameId || s.hosting || s.joiningGame)
	{
		OnlineMessage m;
		m.setString( "t", "game.leave" );
		s.send( m );
	}
	s.gameId = 0;
	s.joiningGame = 0;
	s.hosting = FALSE;
	s.hostLeftGame = 0;
	s.present.clear();
}

/* Out of the chat room on the server too, as GameSpy left the group room for a staging room or Quick Match:
	 the lobby's other players then stop listing somebody who no longer reads it. */
static void leaveChatRoom( OnlineSession &s )
{
	if (s.groupRoom)
	{
		OnlineMessage m;
		m.setString( "t", "room.leave" );
		s.send( m );
		s.present.clear();
	}
	s.groupRoom = 0;
}

void OnlinePeerQueue::addRequest( const PeerRequest& req )
{
	OnlineSession &s = OnlineSession::get();
	OnlineMessage m;
	// a maintenance refusal belongs to the last request that can draw one: a new one drops a stale one
	if (req.peerRequestType == PeerRequest::PEERREQUEST_JOINGROUPROOM || req.peerRequestType == PeerRequest::PEERREQUEST_CREATESTAGINGROOM
		|| req.peerRequestType == PeerRequest::PEERREQUEST_JOINSTAGINGROOM || req.peerRequestType == PeerRequest::PEERREQUEST_STARTQUICKMATCH)
		s.maintenanceRefused = FALSE;
	switch (req.peerRequestType)
	{
	case PeerRequest::PEERREQUEST_LOGIN:
		// the buddy login does the work; this only asks for the answer GameSpy's chat login gave
		if (s.authed && s.vip && !s.peerLoggedIn)
			s.finishPeerLogin();
		return;

	case PeerRequest::PEERREQUEST_LOGOUT:
		s.disconnect();
		return;

	case PeerRequest::PEERREQUEST_MESSAGEPLAYER:
		m.setString( "t", "say" ).setString( "to", req.nick );
		break;

	case PeerRequest::PEERREQUEST_MESSAGEROOM:
		m.setString( "t", "say" );
		if (s.gameId)
			m.setInt( "room", s.gameId );
		else if (s.groupRoom)
			m.setString( "room", chatRoomName( s.groupRoom ) );
		else
			return;
		break;

	case PeerRequest::PEERREQUEST_JOINGROUPROOM:
		leaveGame( s );
		s.groupRoom = req.groupRoom.id;
		m.setString( "t", "room.join" ).setString( "id", chatRoomName( req.groupRoom.id ) );
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_LEAVEGROUPROOM:
		leaveChatRoom( s );
		return;

	case PeerRequest::PEERREQUEST_STARTGAMELIST:
		{
			PeerResponse clear = makePeer( PeerResponse::PEERRESPONSE_STAGINGROOM );
			clear.stagingRoom.action = PEER_CLEAR;
			clear.stagingRoom.isStaging = TRUE;
			addResponse( clear );
			// games.watch answers with every game at once and marks no end; the list is complete as it lands
			addResponse( makePeer( PeerResponse::PEERRESPONSE_STAGINGROOMLISTCOMPLETE ) );
			m.setString( "t", "games.watch" );
			s.send( m );
		}
		return;

	case PeerRequest::PEERREQUEST_CREATESTAGINGROOM:
		s.quickMatch.clear();		// a custom game next: a Quick Match that never started is gone
		leaveGame( s );
		leaveChatRoom( s );
		s.hosting = TRUE;
		s.hostInfo.clear();
		s.hostInfo.setInt( "exe", req.stagingRoomCreation.exeCRC );
		s.hostInfo.setInt( "ini", req.stagingRoomCreation.iniCRC );
		s.hostInfo.setInt( "ver", req.stagingRoomCreation.gameVersion );
		s.hostInfo.setBool( "obs", req.stagingRoomCreation.allowObservers != 0 );
		s.hostInfo.setBool( "stats", req.stagingRoomCreation.useStats != 0 );
		s.hostInfo.setInt( "ladPort", req.stagingRoomCreation.ladPort );
		s.hostInfo.setString( "ladIP", req.ladderIP );
		s.hostInfo.setString( "ping", req.hostPingStr );
		// the map is chosen in the staging room, after this; game.opts carries it to the list
		m.setString( "t", "game.host" ).setString( "name", WideCharStringToMultiByte( req.text.c_str() ) );
		// how many the server lets in: whoever finds the seats to play in taken watches, but a mission is for its two
		m.setString( "map", "-" ).setInt( "maxp", TheHostGameMode == HOST_MODE_COOP ? (Int)COOP_SEATS : (Int)MAX_SLOTS );
		// for the server's records and room list only; every client reads the mode off the map's name.  A
		// server that does not know "apocalypse" refuses the room (badgame), which the host sees as a failed create;
		// "aod" goes only to a server whose welcome said it knows it, an older one hears "classic"
		m.setString( "mode", TheHostGameMode == HOST_MODE_DIRECT_STRIKE ? "directstrike"
			: TheHostGameMode == HOST_MODE_APOCALYPSE ? "apocalypse"
			: TheHostGameMode == HOST_MODE_AOD && s.aodModeOn ? "aod"
			: TheHostGameMode == HOST_MODE_KOTH && s.kothModeOn ? "koth"
			: TheHostGameMode == HOST_MODE_DEATHMATCH && s.kothModeOn ? "deathmatch"
			: TheHostGameMode == HOST_MODE_COOP && s.coopOn ? "coop" : "classic" );
		if (TheHostGameMode == HOST_MODE_COOP && s.coopOn)
			sayCoopMission( m, TheCoopPick.campaign, TheCoopPick.mission );
		if (s.friendsOn && !req.password.empty())
			m.setString( "pass", req.password );		// the host popup's password, which the list shows as locked
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_SETGAMEOPTIONS:
		{
			if (!s.gameId || !s.hosting)
				return;
			OnlineMessage o = s.hostInfo;
			o.setString( "map", req.gameOptsMapName );
			o.setInt( "np", req.gameOptions.numPlayers );
			o.setInt( "no", req.gameOptions.numObservers );
			o.setInt( "mp", req.gameOptions.maxPlayers );
			o.setInt( "ws", req.gameOptions.watchSeats );
			/* the seated players only, one entry each in the order GameSpyInfo::setGameOptions packs them, name
				 i with profile ID i: nothing past the last of them goes out, whatever the request holds there */
			std::vector<std::string> names;
			std::vector<long long> wins, losses, pids, factions, colors;
			const Int seated = req.gameOptions.numPlayers + req.gameOptions.numObservers;
			for (Int i = 0; i < seated && i < MAX_SLOTS; ++i)
			{
				names.push_back( req.gameOptsPlayerNames[i] );
				wins.push_back( req.gameOptions.wins[i] );
				losses.push_back( req.gameOptions.losses[i] );
				pids.push_back( req.gameOptions.profileID[i] );
				factions.push_back( req.gameOptions.faction[i] );
				colors.push_back( req.gameOptions.color[i] );
			}
			o.setStrings( "names", names ).setInts( "wins", wins ).setInts( "losses", losses );
			o.setInts( "pids", pids ).setInts( "factions", factions ).setInts( "colors", colors );
			std::string line;
			if (o.toLine( line ))
			{
				line.resize( line.size() - 1 );		// the newline
				// the map beside the options too, which the server passes on unread: a held seat's card and the site's
				// room list name the room by it, "Maps\MD_USA01\MD_USA01.map"
				std::string map = req.gameOptsMapName;
				std::replace( map.begin(), map.end(), '/', '\\' );
				m.setString( "t", "game.opts" ).setString( "opts", line ).setString( "map", map );
				// the room's mode is its map: a lane map is Direct Strike, its seed in its name.  A Direct Strike
				// or Apocalypse host's options from before its room staged its map (the room object's default
				// map) never reach the list, which would show the room as Classic on that map for a moment.
				Int seed = -1;
				const Bool directStrike = directStrikeSeed( req.gameOptsMapName, &seed );
				const Bool apocalypse = IsApocalypseMap( AsciiString( req.gameOptsMapName.c_str() ) );
				const Bool aod = IsAodMap( AsciiString( req.gameOptsMapName.c_str() ) );
				// a co-op room stands on the mission's own map, so the host's mode says it
				const Bool coop = TheHostGameMode == HOST_MODE_COOP && s.coopOn;
				// a hill map is King of the Hill; Deathmatch stands on any map, so its host's mode says it
				const Bool koth = IsKothMap( AsciiString( req.gameOptsMapName.c_str() ) );
				const Bool deathmatch = TheHostGameMode == HOST_MODE_DEATHMATCH && s.kothModeOn;
				m.setString( "mode", coop ? "coop" : directStrike ? "directstrike" : apocalypse ? "apocalypse" : aod && s.aodModeOn ? "aod"
					: koth && s.kothModeOn ? "koth" : deathmatch ? "deathmatch" : "classic" );
				if (seed >= 0)
					m.setInt( "seed", seed );
				if (coop && TheGameSpyGame && TheGameSpyGame->getCoopKind() > 0)
					sayCoopMission( m, TheGameSpyGame->getCoopCampaign(), TheGameSpyGame->getCoopMission() );		// its host may have picked another
				const Bool modeMapStaged = TheHostGameMode == HOST_MODE_DIRECT_STRIKE ? directStrike
					: TheHostGameMode == HOST_MODE_APOCALYPSE ? apocalypse : TheHostGameMode == HOST_MODE_AOD ? aod
					: TheHostGameMode == HOST_MODE_KOTH ? koth : TRUE;
				if (modeMapStaged)
					s.send( m );
			}
			// and the slot list to the room, as GameSpy's SL/ UTM
			OnlineMessage sl;
			sl.setString( "t", "utm" ).setInt( "room", s.gameId ).setString( "cmd", "SL/" ).setString( "opts", req.options );
			s.roomList = sl;
			s.send( sl );
		}
		return;

	case PeerRequest::PEERREQUEST_JOINSTAGINGROOM:
		s.quickMatch.clear();
		leaveGame( s );
		leaveChatRoom( s );
		s.joiningGame = req.stagingRoom.id;
		m.setString( "t", "game.join" ).setInt( "id", req.stagingRoom.id );
		if (s.friendsOn && !req.password.empty())
			m.setString( "pass", req.password );		// a server before friends has no room passwords
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_LEAVESTAGINGROOM:
		leaveGame( s );
		return;

	case PeerRequest::PEERREQUEST_UTMPLAYER:
		if (req.nick.empty())
			return;
		m.setString( "t", "utm" ).setString( "to", req.nick ).setString( "cmd", req.id ).setString( "opts", req.options );
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_UTMROOM:
		m.setString( "t", "utm" );
		if (req.UTM.isStagingRoom)
			m.setInt( "room", s.gameId );
		else
			m.setString( "room", chatRoomName( s.groupRoom ) );
		m.setString( "cmd", req.id ).setString( "opts", req.options );
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_STARTGAME:
		// under maintenance the host waits for the server's game.start before it launches (it may refuse)
		s.hostStartWaiting = s.hosting && s.noticeKind == "maintenance";
		s.startRefusal.clear();
		s.startAwaited = TRUE;
		s.units.clear();		// the last match's
		m.setString( "t", "game.start" );
		s.send( m );
		return;

	case PeerRequest::PEERREQUEST_STARTQUICKMATCH:
		{
			s.quickMatch.clear();
			leaveGame( s );
			std::vector<long long> maps;
			for (size_t i = 0; i < req.qmMaps.size(); ++i)
				if (req.qmMaps[i])
					maps.push_back( (long long)i );
			m.setString( "t", "qm.join" ).setInts( "maps", maps );
			m.setInt( "side", req.QM.side ).setInt( "color", req.QM.color );
			m.setInt( "speed", OnlineMatchSpeed( req.QM.speed ) );
			s.send( m );
		}
		return;

	case PeerRequest::PEERREQUEST_WIDENQUICKMATCHSEARCH:
		{
			m.setString( "t", "qm.widen" );
			s.send( m );
			PeerResponse r = makePeer( PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS );
			r.qmStatus.status = QM_WIDENINGSEARCH;
			addResponse( r );
		}
		return;

	case PeerRequest::PEERREQUEST_STOPQUICKMATCH:
		// a reveal ends with our leaving, whatever the server's qm.status says on its way back
		s.revealing = FALSE;
		s.ready.clear();
		s.quickMatch.clear();
		s.qmLeaveSent = TRUE;		// the qm.status{left} that answers is ours, not maintenance closing the queue
		m.setString( "t", "qm.leave" );
		s.send( m );
		return;

	default:
		return;		// PUSHSTATS (the server keeps stats), GETEXTENDEDSTAGINGROOMINFO, STOPGAMELIST
	}

	// the two says
	m.setString( "text", WideCharStringToMultiByte( req.text.c_str() ) );
	m.setBool( "action", req.message.isAction != 0 );
	s.send( m );
}

//-------------------------------------------------------------------------------------------------
// OnlineQueues.h
//-------------------------------------------------------------------------------------------------

Bool OnlineIsEnabled( void )
{
	if (OnlineSession::get().capture)
		return TRUE;
	return TheGlobalData && !TheGlobalData->m_onlineHost.isEmpty() && TheGlobalData->m_onlinePort != 0;
}

GameSpyPeerMessageQueueInterface *OnlineCreatePeerQueue( void )
{
	return new OnlinePeerQueue;
}

void OnlineUpdate( void )
{
	if (OnlineIsEnabled())
		OnlineSession::get().pump();
}

/* -onlineparty and -onlinepartyjoin (CommandLine.cpp): a Team vs AI party's clicks, each once.  The leader
	 invites that friend once the friend reads online and presses Play vs AI once the party has two; the other
	 takes the invite from that nick.  The page on top (OnlinePlay.cpp) does the rest as for a player. */
static void onlinePartyScript( OnlineSession &s )
{
	// with a co-op -onlinemap ("mission:coop:...") -onlineparty is the friend the co-op room invites once it stands
	const Bool coopRoom = TheGlobalData && TheGlobalData->m_onlineMap.startsWithNoCase( "mission:coop" );
	if (!TheGlobalData || !s.authed || !s.friendsOn || ( !s.teamOn && !coopRoom ) || ( coopRoom && s.gameId == 0 ))
		return;
	const AsciiString &lead = TheGlobalData->m_onlineParty, &join = TheGlobalData->m_onlinePartyJoin;
	if (!join.isEmpty())
	{
		const std::string key = OnlineNickKey( join.str() );
		for (std::deque<OnlineInviteEntry>::const_iterator it = s.invites.begin(); it != s.invites.end(); ++it)
			if (it->game == 0 && it->mode == "teamai" && OnlineNickKey( it->nick ) == key)
			{
				const Int from = (Int)it->from;
				OnlineAnswerInvite( from, 0, TRUE );		// takes it off the list
				break;
			}
	}
	if (lead.isEmpty())
		return;
	if (!s.partyScriptInvited)
	{
		const std::string key = OnlineNickKey( lead.str() );
		for (std::map<long long, OnlineFriendRow>::const_iterator it = s.friendRows.begin(); it != s.friendRows.end(); ++it)
			if (it->second.status == "accepted" && it->second.presence != "offline" && OnlineNickKey( it->second.nick ) == key)
			{
				s.partyScriptInvited = TRUE;
				OnlineInviteFriend( (Int)it->first );
				break;
			}
	}
	else if (TheGlobalData->m_onlineMap.isEmpty() && TheGlobalData->m_onlineHostGame.isEmpty() && !s.partyScriptStarted && s.party.size() >= 2)
	{		// neither a room nor a mission is asked for
		s.partyScriptStarted = TRUE;
		DEBUG_LOG(("ONLINE PARTY script presses Play vs AI\n"));
		onlinePlayComputer();
	}
}

void OnlinePumpIfConnected( void )
{
	OnlineSession &s = OnlineSession::get();
	if (s.connection && !s.capture && s.status != ONLINE_OFF && OnlineIsEnabled())
	{
		s.pump();
		onlinePartyScript( s );
	}
}

OnlineStatus OnlineGetStatus( void )
{
	return OnlineIsEnabled() ? OnlineSession::get().status : ONLINE_OFF;
}

AsciiString OnlineGetMOTD( void )
{
	return OnlineSession::get().motd.c_str();
}

AsciiString OnlineGetConfig( void )
{
	return OnlineSession::get().config.c_str();
}

void OnlineDisconnect( void )
{
	OnlineSession::get().disconnect();
}

Bool OnlineIsTestServer( void )
{
	return OnlineIsEnabled() && OnlineSession::get().testMode;
}

AsciiString OnlineGetRegisterUrl( void )
{
	return OnlineSession::get().registerUrl.c_str();
}

AsciiString OnlineGetResetUrl( void )
{
	return OnlineSession::get().resetUrl.c_str();
}

AsciiString OnlineGetAccountUrl( void )
{
	return OnlineSession::get().accountUrl.c_str();
}

Bool OnlineGetCounts( Int &players, Int &games, Int &queue )
{
	const OnlineMessage &c = OnlineSession::get().counts;
	players = (Int)c.getInt( "players" );
	games = (Int)c.getInt( "games" );
	queue = (Int)c.getInt( "queue" );
	return c.has( "players" );
}

Bool OnlineGetMissionCounts( Int &rooms, Int &players )
{
	const OnlineMessage &c = OnlineSession::get().counts;
	rooms = (Int)c.getInt( "coopRooms" );
	players = (Int)c.getInt( "coopPlayers" );
	return c.has( "coopRooms" );
}

Bool OnlineGetServerInfo( AsciiString &name, AsciiString &city, Int &pingMs )
{
	const OnlineSession &s = OnlineSession::get();
	name = s.serverInfo.getString( "name" ).c_str();
	city = s.serverInfo.getString( "city" ).c_str();
	pingMs = s.pingSmoothedMs < 0 ? -1 : s.pingSmoothedMs >= INT_MAX ? INT_MAX : (Int)floor( s.pingSmoothedMs + 0.5 );
	return s.hasServerInfo;
}

Int OnlineGetQuickMatchLockSeconds( void )
{
	const OnlineSession &s = OnlineSession::get();
	if (!s.qmLockUntilMs)
		return 0;
	const long long left = s.qmLockUntilMs - OnlineNowMs();
	return left <= 0 ? 0 : (Int)((left + 999) / 1000);		// a lock in its last fraction of a second still reads 1
}

Bool OnlineTakeRelayTicket( UnsignedByte out[16] )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineIsEnabled() || !s.relayTicketFresh)
		return FALSE;
	s.relayTicketFresh = FALSE;
	memcpy( out, s.ticket, sizeof(s.ticket) );
	return TRUE;
}

Bool OnlineGetRejoinable( OnlineRejoinable &out )
{
	const OnlineSession &s = OnlineSession::get();
	out.serial = s.rejoinSerial;
	out.players.clear();
	const OnlineMessage &m = s.rejoinable;
	if (!OnlineIsEnabled() || !s.authed || m.getString( "match" ).empty())
		return FALSE;
	out.match = m.getString( "match" ).c_str();
	out.ranked = m.getBool( "ranked" );
	out.map = m.getString( "map" ).c_str();
	if (out.map.getLength() > 1)
		out.map = TheGameState->portableMapPathToRealMapPath( out.map );
	out.logPeer = m.getInt( "logPeer" );
	const long long since = (OnlineNowMs() - s.rejoinableMs) / 1000;
	out.elapsedSeconds = (Int)max( 0ll, min( m.getInt( "elapsed" ) + since, (long long)INT_MAX ) );
	out.awaySeconds = m.has( "away" ) ? (Int)max( 0ll, min( m.getInt( "away" ) + since, (long long)INT_MAX ) ) : -1;
	const std::vector<OnlineMessage> players = m.getObjects( "players" );
	for (size_t i = 0; i < players.size() && i < (size_t)MAX_SLOTS; ++i)
	{
		OnlineRejoinSeat seat;
		seat.id = players[i].getInt( "id" );
		seat.nick = players[i].getString( "nick" ).c_str();
		seat.side = seatSide( players[i].getInt( "side", -1 ) );
		seat.present = players[i].getBool( "present" );
		out.players.push_back( seat );
	}
	return TRUE;
}

void OnlineLeaveHeldMatch( void )
{
	OnlineSession &s = OnlineSession::get();
	const std::string match = s.rejoinable.getString( "match" );
	if (match.empty())
		return;
	OnlineMessage m;
	m.setString( "t", s.rejoinable.has( "away" ) ? "match.leave" : "qm.abort" ).setString( "match", match );
	s.send( m );
	s.rejoinable.clear();
	++s.rejoinSerial;
	s.rejoinState = ONLINE_REJOIN_IDLE;
	DEBUG_LOG(("ONLINE REJOIN LEFT match=%s by=%s\n", match.c_str(), m.type().c_str()));
}

void OnlineRequestRejoin( void )
{
	OnlineSession &s = OnlineSession::get();
	s.rejoinOk.clear();
	s.rejoinRefusal.clear();
	if (!s.authed)
	{
		s.rejoinState = ONLINE_REJOIN_REFUSED;
		s.rejoinRefusal = "signedout";
		return;
	}
	if (s.rejoinable.getString( "match" ).empty())
	{
		s.rejoinState = ONLINE_REJOIN_REFUSED;
		s.rejoinRefusal = "none";
		return;
	}
	s.rejoinState = ONLINE_REJOIN_WAITING;
	OnlineMessage m;
	m.setString( "t", "match.rejoin" ).setString( "match", s.rejoinable.getString( "match" ) );
	s.send( m );
}

OnlineRejoinState OnlineGetRejoin( RejoinInfo &out, AsciiString &refusal )
{
	OnlineSession &s = OnlineSession::get();
	const OnlineRejoinState state = (OnlineRejoinState)s.rejoinState;
	refusal.clear();
	if (state == ONLINE_REJOIN_REFUSED)
	{
		refusal = s.rejoinRefusal.c_str();
		s.rejoinState = ONLINE_REJOIN_IDLE;
	}
	else if (state == ONLINE_REJOIN_READY)
	{
		const OnlineMessage &m = s.rejoinOk;
		out = RejoinInfo();
		out.match = m.getString( "match" ).c_str();
		out.ranked = m.getBool( "ranked" );
		out.ids = m.getInts( "ids" );
		const std::vector<std::string> nicks = m.getStrings( "nicks" ), skins = m.getStrings( "skins" );
		for (size_t i = 0; i < nicks.size(); ++i)
			out.nicks.push_back( nicks[i].c_str() );
		for (size_t i = 0; i < skins.size(); ++i)
			out.skins.push_back( skins[i].c_str() );
		const std::vector<long long> v = m.getInts( "vips" ), sides = m.getInts( "sides" ), colors = m.getInts( "colors" );
		for (size_t i = 0; i < v.size(); ++i)
			out.vips.push_back( (UnsignedInt)v[i] );
		for (size_t i = 0; i < sides.size(); ++i)
			out.sides.push_back( seatSide( sides[i] ) );
		for (size_t i = 0; i < colors.size(); ++i)
			out.colors.push_back( seatColor( colors[i] ) );
		const long long me = m.getInt( "me", -1 );
		out.me = me >= 0 && me < (long long)out.ids.size() ? (Int)me : -1;
		out.exe = (UnsignedInt)m.getInt( "exe" );
		out.ini = (UnsignedInt)m.getInt( "ini" );
		out.logPeer = m.getInt( "logPeer" );
		const long long elapsed = m.getInt( "elapsed" );
		out.elapsedSeconds = elapsed < 0 ? 0 : elapsed > INT_MAX ? INT_MAX : (Int)elapsed;
		out.seed = (Int)(UnsignedInt)m.getInt( "seed" );
		out.map = m.getString( "map" ).c_str();
		out.opts = m.getString( "opts" ).c_str();
		out.speed = m.has( "speed" ) ? OnlineMatchSpeed( m.getInt( "speed" ) ) : 0;
		s.rejoinOk.clear();
		s.rejoinState = ONLINE_REJOIN_IDLE;
	}
	return state;
}

/* The game side of a rejoin.  The seat comes back the way -rejoinfrom does (Network::startRejoin): its
	 network is up from the start with the match's seats at their relay vips, it asks the room back in, and the
	 seat whose account is logPeer sends its replay once the room stands on the frame it takes this seat back
	 for.  Nothing starts the match here: the replay names it, slot list, map, seed and options as every seat
	 recorded them, and rejoinStartMatch starts it from there when the replay is in, then the network plays it
	 up to that frame and joins.  The seats, and so this seat's slot, come from the server's line until then:
	 a Quick Match seats its players in game.start's order with nothing between them, a custom game's slot
	 list is the host's options string (opts). */
static RejoinInfo s_rejoin;
static UnicodeString s_rejoinSeats[MAX_SLOTS];		///< the human seats the network was built with, by slot, empty for none

/// the human seats of TheGameSpyGame by slot, nicks as the server keys them
static void rejoinSeatLayout( UnicodeString seats[MAX_SLOTS] )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
		seats[i] = (slot != NULL && slot->isHuman()) ? slot->getName() : UnicodeString::TheEmptyString;
	}
}

/// every human seat at the vip the server gave its player now, matched by nick, and ours as the local one
static void placeRejoinSeats( void )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
		if (slot == NULL || !slot->isHuman())
			continue;
		const AsciiString nick = OnlineNickBytes( slot->getName() );
		for (size_t j = 0; j < s_rejoin.nicks.size() && j < s_rejoin.vips.size(); ++j)
		{
			if (OnlineIsSameNick( s_rejoin.nicks[j], nick ))
			{
				slot->setIP( s_rejoin.vips[j] );
				slot->setPort( 8888 );
				break;
			}
		}
	}
	TheGameSpyGame->setLocalIP( s_rejoin.vips[s_rejoin.me] );
}

/// Network's call once the replay is in: the match it records, at the seats' vips of now
static Bool rejoinStartMatch( const AsciiString &options, Int gameSpeedPercent )
{
	/* The shell map's battle first, as every other start does: GameLogic refuses a new game over a running
		 one, and until 2026-12-24 a player with the shell map on pressed Reconnect and stayed on the menu while
		 the room waited for the seat. */
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData( FALSE );
	TheGameSpyGame->enterGame();
	if (!ParseAsciiStringToGameInfo( TheGameSpyGame, options ))
		return FALSE;
	/* The network was built on the server's seats; the match is built on the recorded ones.  A seat in another
		 slot would send its orders as another player and wait on another seat's frames. */
	UnicodeString recorded[MAX_SLOTS];
	rejoinSeatLayout( recorded );
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (OnlineNickKey( WideCharAsUtf8( recorded[i].str() ).str() ) != OnlineNickKey( WideCharAsUtf8( s_rejoinSeats[i].str() ).str() ))
		{
			DEBUG_LOG(("ONLINE REJOIN slot %d is '%s' in the replay and '%s' on the server's line\n", i,
				WideCharAsUtf8( recorded[i].str() ).str(), WideCharAsUtf8( s_rejoinSeats[i].str() ).str()));
			return FALSE;
		}
	}
	if (s_rejoin.opts.isEmpty())
		TheGameSpyGame->markGameAsQM();
	// the speed the server set the match up with (a Quick Match's settled pick), over the replay's own
	if (s_rejoin.speed)
		gameSpeedPercent = s_rejoin.speed;
	// a custom room's slow pick (SP=50 or 75) recorded retail's speed; the options keep the wall pace
	else if (GameSpeed_isRoomSlow( TheGameSpyGame->getGameSpeedPercent() ) && gameSpeedPercent == RETAIL_GAME_SPEED_PERCENT)
		gameSpeedPercent = TheGameSpyGame->getGameSpeedPercent();
	TheGameSpyGame->setGameSpeedPercent( gameSpeedPercent );
	placeRejoinSeats();
	TheGameSpyGame->setGameInProgress( TRUE );

	TheWritableGlobalData->m_pendingFile = TheGameSpyGame->getMap();
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_INTERNET );
	msg->appendIntegerArgument( DIFFICULTY_NORMAL );
	msg->appendIntegerArgument( 0 );
	GameEngine_appendNewGameRates( msg, gameSpeedPercent );
	TheWritableGlobalData->m_useFpsLimit = false;
	InitRandom( TheGameSpyGame->getSeed() );
	DEBUG_LOG(("ONLINE REJOIN MATCH map=%s seed=%d speed=%d slot=%d\n", TheGameSpyGame->getMap().str(),
		TheGameSpyGame->getSeed(), gameSpeedPercent, TheGameSpyGame->getLocalSlotNum()));
	return TRUE;
}

void OnlineStartRejoin( const RejoinInfo &info )
{
	DEBUG_LOG(("ONLINE REJOIN START match=%s me=%d seats=%d logPeer=%lld\n", info.match.str(), info.me,
		(Int)info.ids.size(), info.logPeer));
	if (TheGameSpyGame == NULL || info.me < 0 || info.me >= (Int)info.vips.size() || info.me >= (Int)info.nicks.size())
		return;
	s_rejoin = info;

	TheGameSpyGame->enterGame();
	// a Quick Match has no options, and for a custom game the server may send the line its game list shows in their
	// place: the seats are the players' in their order then, and rejoinStartMatch refuses a match recorded with others
	if (info.opts.isEmpty() || !ParseAsciiStringToGameInfo( TheGameSpyGame, info.opts ))
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
			if (i >= (Int)info.nicks.size())
			{
				slot->setState( SLOT_CLOSED );
				continue;
			}
			slot->setState( SLOT_PLAYER, OnlineNickText( info.nicks[i] ), i < (Int)info.vips.size() ? info.vips[i] : 0 );
		}
	}
	placeRejoinSeats();
	rejoinSeatLayout( s_rejoinSeats );

	// the seat the server picked to send us the match so far
	Int logSlot = MAX_SLOTS;
	for (size_t j = 0; j < info.ids.size() && j < info.nicks.size(); ++j)
	{
		if (info.ids[j] != info.logPeer)
			continue;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
			if (slot->isHuman() && OnlineIsSameNick( OnlineNickBytes( slot->getName() ), info.nicks[j] ))
				logSlot = i;
		}
	}
	if (logSlot >= MAX_SLOTS)
	{
		DEBUG_LOG(("ONLINE REJOIN no seat holds logPeer=%lld\n", info.logPeer));
		return;
	}

	if (TheNetwork != NULL)
	{
		delete TheNetwork;
		TheNetwork = NULL;
	}
	TheNetwork = NetworkInterface::createNetwork();
	TheNetwork->init();
	TheNetwork->setLocalAddress( info.vips[info.me], 8888 );
	TheNetwork->initTransport();
	TheNetwork->parseUserList( TheGameSpyGame );

	AsciiString path;
	TheFileSystem->createDirectory( TheRecorder->getReplayDir() );
	path.format( "%srejoin.rep", TheRecorder->getReplayDir().str() );
	if (!TheNetwork->startRejoin( path, logSlot, rejoinStartMatch ))
	{
		delete TheNetwork;
		TheNetwork = NULL;
		return;
	}
	DEBUG_LOG(("ONLINE REJOIN asking the room: slot=%d log from slot=%d\n", TheGameSpyGame->getLocalSlotNum(), logSlot));
}

/* match.rejoining: a player of our match comes back at a new relay vip.  His seat left the lockstep, so it has
	 no connection here; the slot's address is what SEATREJOIN makes the new one to, what the router answers,
	 and what a REJOINREQUEST has to come from (ConnectionManager::processRejoinRequest). */
static void noteRejoiningSeat( UnsignedInt was, UnsignedInt vip )
{
	if (TheNetwork == NULL || TheGameInfo == NULL || was == 0 || vip == 0)
		return;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = TheGameInfo->getSlot( i );
		if (slot != NULL && slot->isHuman() && slot->getIP() == was)
		{
			slot->setIP( vip );
			DEBUG_LOG(("ONLINE REJOINING slot=%d now at %u\n", i, vip));
		}
	}
}

AsciiString OnlineGetLastAIMatchId( void )
{
	return OnlineSession::get().aiSentMatch.c_str();
}

AsciiString OnlineCurrentMatchId( void )
{
	return OnlineSession::get().matchId.c_str();
}

AsciiString OnlineUnitOfSeat( UnsignedInt vip )
{
	const OnlineSession &s = OnlineSession::get();
	for (std::map<long long, std::string>::const_iterator it = s.units.begin(); it != s.units.end(); ++it)
	{
		const std::map<long long, UnsignedInt>::const_iterator at = s.vips.find( it->first );
		if (at != s.vips.end() && at->second == vip)
			return it->second.c_str();
	}
	return AsciiString::TheEmptyString;
}

void OnlineAwaitGameStart( void )
{
	enum { MOST_MS = 333, PASS_MS = 5 };
	OnlineSession &s = OnlineSession::get();
	const long long since = OnlineNowMs();
	while (s.startAwaited && OnlineNowMs() - since < MOST_MS)		// his game.start ends it
	{
		s.pump();
		sleepMilliseconds( PASS_MS );
	}
	DEBUG_LOG(("ONLINE UNITS of %d players after %d ms%s\n", (Int)s.units.size(), (Int)(OnlineNowMs() - since), s.startAwaited ? ", no game.start yet" : ""));
}

Bool OnlineGetQuickMatchChanceWindow( Real &chanceLo, Real &chanceHi, Int &nextMs )
{
	const OnlineSession &s = OnlineSession::get();
	chanceLo = (Real)s.qmWindow.getNumber( "lo" );
	chanceHi = (Real)s.qmWindow.getNumber( "hi" );
	nextMs = -1;
	const OnlineValue *next = s.qmWindow.find( "nextMs" );
	if (next && next->kind == OnlineValue::NUMBER)
	{
		const long long left = s.qmWindow.getInt( "nextMs" ) - (OnlineNowMs() - s.qmWindowMs);
		nextMs = left <= 0 ? 0 : left >= INT_MAX ? INT_MAX : (Int)left;
	}
	return s.qmWindow.has( "lo" ) && s.qmWindow.has( "hi" );
}

AsciiString OnlineGetLoginFailure( Int *retrySeconds, AsciiString *file, AsciiString *until, AsciiString *reason )
{
	const OnlineSession &s = OnlineSession::get();
	if (reason)
		*reason = s.failReason.c_str();
	if (retrySeconds)
		*retrySeconds = s.failRetry > 0 ? s.failRetry : 0;
	if (file)
		*file = s.failFile.c_str();
	if (until)
		*until = s.failUntil.c_str();
	return s.failCode.c_str();
}

Bool OnlineGetNotice( OnlineNotice &out )
{
	const OnlineSession &s = OnlineSession::get();
	out.serial = s.noticeSerial;
	if (!s.noticeKind.empty())
	{
		out.maintenance = s.noticeKind == "maintenance";
		out.en = s.noticeEn.c_str();
		out.tr = s.noticeTr.c_str();
		out.until = s.noticeUntil.c_str();
		return TRUE;
	}
	// -testNotice: a fixed notice with no server, back two hours from the start, for the proof shots
	const AsciiString test = TheGlobalData ? TheGlobalData->m_testNotice : AsciiString::TheEmptyString;
	if (test.isEmpty())
		return FALSE;
	static time_t s_testStart = time( NULL );
	out.maintenance = test.compareNoCase( "info" ) != 0;
	if (out.maintenance)
	{
		out.en = "Online play is down for maintenance. Skirmish and LAN games are not affected.";
		out.tr = "\xC3\x87" "evrimi\xC3\xA7i oyun bak\xC4\xB1mda. \xC3\x87" "at\xC4\xB1\xC5\x9Fma ve LAN oyunlar\xC4\xB1 etkilenmiyor.";
	}
	else
	{
		out.en = "Test notice: this is where a message from the online service shows.";
		out.tr = "Deneme duyurusu: \xC3\xA7" "evrimi\xC3\xA7i hizmetten gelen mesaj burada g\xC3\xB6r\xC3\xBCn\xC3\xBCr.";
	}
	const time_t back = s_testStart + 2 * 3600;
	const struct tm *utc = gmtime( &back );
	char iso[32] = "";
	if (utc)
		strftime( iso, sizeof(iso), "%Y-%m-%dT%H:%M:%SZ", utc );
	out.until = iso;
	out.serial = 0;
	return TRUE;
}

AsciiString OnlineNoticeWords( const OnlineNotice &notice, Int language )
{
	const Bool turkish = language == TEXT_LANGUAGE_TURKISH;
	const AsciiString &first = turkish ? notice.tr : notice.en;
	return first.isNotEmpty() ? first : (turkish ? notice.en : notice.tr);
}

Bool OnlineIsHostStartWaiting( void )
{
	return OnlineIsEnabled() && OnlineSession::get().hostStartWaiting;
}

Bool OnlineTakeStartRefusal( AsciiString &code, AsciiString &until )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineIsEnabled() || s.startRefusal.empty())
		return FALSE;
	code = s.startRefusal.c_str();
	until = s.startRefusalUntil.c_str();
	s.startRefusal.clear();
	return TRUE;
}

Bool OnlineTakeMaintenanceRefusal( AsciiString &until )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.maintenanceRefused)
		return FALSE;
	s.maintenanceRefused = FALSE;
	until = s.maintenanceUntil.c_str();
	return TRUE;
}

Bool OnlineTakeModsRefusal( AsciiString &set, AsciiString &names )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.modsRefused)
		return FALSE;
	s.modsRefused = FALSE;
	set = s.modsRefusedSet.c_str();
	names = s.modsRefusedNames.c_str();
	return TRUE;
}

Bool OnlineIsCheckingFiles( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.hasPendingAuth && !InstallFiles_ready();
}

/* Only a web page: the address comes from the server, and ShellExecute would run a program path or open a
	 file:// as readily as a page. */
Bool OnlineOpenURL( const char *url )
{
	if (!url || (strncmp( url, "https://", 8 ) != 0 && strncmp( url, "http://", 7 ) != 0))
		return FALSE;
#if defined(_WIN32)
	return (INT_PTR)ShellExecuteA( NULL, "open", url, NULL, NULL, SW_SHOWNORMAL ) > 32;
#else
	return TheOnlineOpenURLHook ? (Bool)TheOnlineOpenURLHook( url ) : FALSE;
#endif
}

#if !defined(_WIN32)
OnlineOpenURLHook TheOnlineOpenURLHook = NULL;
#endif

Bool OnlineGetRelayTicket( UnsignedByte out[16] )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.authed)
		return FALSE;
	memcpy( out, s.ticket, sizeof(s.ticket) );
	return TRUE;
}

Bool OnlineGetRelayEndpoint( AsciiString &host, UnsignedShort &port )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.authed || !s.relayPort || !TheGlobalData)
		return FALSE;
	host = TheGlobalData->m_onlineHost;
	port = s.relayPort;
	return TRUE;
}

UnsignedInt OnlineGetRelayVip( void )
{
	return OnlineSession::get().vip;
}

static void askSkins( const OnlineMessage &m )
{
	OnlineSession &s = OnlineSession::get();
	if (!s.authed)
	{
		s.skinsState = ONLINE_SKINS_FAILED;
		s.skinsError = "signedout";
		return;
	}
	s.skinsState = ONLINE_SKINS_WAITING;
	s.skinsError.clear();
	s.send( m );
}

void OnlineRequestSkins( void )
{
	OnlineMessage m;
	m.setString( "t", "skins.get" );
	askSkins( m );
}

void OnlineSaveSkins( const SkinLoadout &wear )
{
	std::vector<long long> ids;
	for (Int id = 1; id <= TANK_SKIN_MAX_ID; ++id)
		if (wear[id])
			ids.push_back( id );
	OnlineMessage m;
	m.setString( "t", "skins.set" ).setInts( "skins", ids );
	askSkins( m );
}

OnlineSkinsState OnlineGetSkins( SkinLoadout &owned, AsciiString &error )
{
	const OnlineSession &s = OnlineSession::get();
	owned = s.authed ? s.skinsOwned : 0;
	error = s.authed ? s.skinsError.c_str() : "signedout";
	return s.authed ? (OnlineSkinsState)s.skinsState : ONLINE_SKINS_FAILED;
}

Int OnlineMatchSpeed( long long percent )
{
	for (Int i = 0; i < PLAYER_GAME_SPEED_COUNT; ++i)
		if (percent == PLAYER_GAME_SPEED_PERCENTS[i])
			return PLAYER_GAME_SPEED_PERCENTS[i];
	return RETAIL_GAME_SPEED_PERCENT;
}

void OnlineRequestAIMatch( const AsciiString &army, Int speed )
{
	OnlineSession &s = OnlineSession::get();
	s.aiReady.clear();
	s.aiRefusal.clear();
	s.aiVerdict.clear();		// the last match's line goes with a new one
	s.maintenanceRefused = FALSE;		// a stale refusal is not this ask's
	if (!s.authed)
	{
		s.aiState = ONLINE_AI_REFUSED;
		s.aiRefusal = "signedout";
		return;
	}
	s.aiState = ONLINE_AI_WAITING;
	// the CRCs hello sends: the server refuses a build or data that is not the release's
	OnlineMessage m;
	m.setString( "t", "ai.start" ).setString( "army", army.str() );
	m.setInt( "exe", TheGlobalData ? TheGlobalData->m_exeCRC : 0 ).setInt( "ini", TheGlobalData ? TheGlobalData->m_iniCRC : 0 );
	m.setInt( "speed", OnlineMatchSpeed( speed ) );
	s.send( m );
}

OnlineAIMatchState OnlineGetAIMatch( OnlineAIMatch &out )
{
	OnlineSession &s = OnlineSession::get();
	const OnlineAIMatchState state = (OnlineAIMatchState)s.aiState;
	out.match.clear();
	out.aiRating = 0.0f;
	out.map.clear();
	out.seed = 0;
	out.speed = RETAIL_GAME_SPEED_PERCENT;
	out.reason.clear();
	out.humans = 1;
	out.bots = 1;
	for (Int i = 0; i < ONLINE_TEAM_SEATS; ++i)
	{
		out.nick[i].clear();
		out.vip[i] = 0;
		out.army[i].clear();
	}
	if (state == ONLINE_AI_READY && s.teamReady)
	{
		// a team match: the relay match's report carries it (matchId, set as ai.ready came), not ai.result
		s.teamReady = FALSE;
		out.match = s.aiReady.getString( "matchId" ).c_str();
		const std::vector<std::string> nicks = s.aiReady.getStrings( "nicks" ), armies = s.aiReady.getStrings( "armies" );
		const std::vector<long long> vips = s.aiReady.getInts( "vips" );
		out.humans = 0;
		for (size_t i = 0; i < nicks.size() && i < (size_t)ONLINE_TEAM_SEATS; ++i)
		{
			out.nick[i] = nicks[i].c_str();
			out.vip[i] = i < vips.size() ? (UnsignedInt)vips[i] : 0;
			out.army[i] = i < armies.size() ? armies[i].c_str() : "Random";
			++out.humans;
		}
		out.bots = (Int)s.aiReady.getInt( "bots", out.humans );
		if (out.bots < 1 || out.bots > ONLINE_TEAM_SEATS)
			out.bots = out.humans;
		if (!onlineAIElo( s.aiReady, "botElo", "aiRating", out.aiRating ))
			out.aiRating = AI_RATING_MEDIUM;
		out.map = s.aiReady.getString( "map" ).c_str();
		out.seed = (Int)(UnsignedInt)s.aiReady.getInt( "seed" );
		out.speed = OnlineMatchSpeed( s.aiReady.getInt( "speed", RETAIL_GAME_SPEED_PERCENT ) );
		s.aiReady.clear();
	}
	else if (state == ONLINE_AI_READY)
	{
		s.aiMatch = s.aiReady.getString( "matchId" );
		s.aiWonMatch.clear();
		out.match = s.aiMatch.c_str();
		// the bot's Elo; a server from before sends only its strength on the old scale, which says the same
		if (!onlineAIElo( s.aiReady, "botElo", "aiRating", out.aiRating ))
			out.aiRating = AI_RATING_EASY;
		out.map = s.aiReady.getString( "map" ).c_str();
		out.seed = (Int)(UnsignedInt)s.aiReady.getInt( "seed" );
		// the server's clamp of what ai.start asked; a server from before echoes none and plays retail's pace
		out.speed = s.aiSpeed = OnlineMatchSpeed( s.aiReady.getInt( "speed", RETAIL_GAME_SPEED_PERCENT ) );
		s.aiReady.clear();
	}
	else if (state == ONLINE_AI_REFUSED)
		out.reason = s.aiRefusal.c_str();
	if (state == ONLINE_AI_READY || state == ONLINE_AI_REFUSED)
		s.aiState = ONLINE_AI_IDLE;		// handed out once
	return state;
}

Bool OnlineIsAIMatchLive( void )
{
	return !OnlineSession::get().aiMatch.empty();
}

AsciiString OnlineLiveAIMatchId( void )
{
	return OnlineSession::get().aiMatch.c_str();
}

void OnlineDropAIMatch( void )
{
	OnlineSession::get().aiMatch.clear();
}

Bool OnlineIsTeamAIMatchReady( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.teamReady && s.aiState == ONLINE_AI_READY;
}

Bool OnlineIsTeamAIMatch( void )
{
	const OnlineSession &s = OnlineSession::get();
	return !s.teamMatch.empty() && s.teamMatch == s.matchId;
}

void OnlineEndTeamAIMatch( void )
{
	OnlineSession::get().teamMatch.clear();
}

Bool OnlineTeamAIAvailable( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.teamOn && s.friendsOn && s.authed;
}

Bool OnlineInviteByNickAvailable( void )
{
	return OnlineTeamAIAvailable() && OnlineSession::get().partyNickOn;
}

Bool OnlineCoopAvailable( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.coopOn && s.authed;
}

Bool OnlineKothAvailable( void )
{
	return OnlineSession::get().kothModeOn;
}

void OnlineRequestMissions( void )
{
	if (!OnlineCoopAvailable())
		return;
	OnlineMessage m;
	m.setString( "t", "missions.get" );
	OnlineSession::get().send( m );
}

UnsignedInt OnlineGetMissionsDone( const AsciiString &campaign, Int &done )
{
	const OnlineSession &s = OnlineSession::get();
	std::map<std::string, Int>::const_iterator it = s.missionsDone.find( CampaignManager::trackOf( campaign ).str() );
	done = it != s.missionsDone.end() ? it->second : 0;
	return s.missionsSerial;
}

AsciiString OnlineGetMissionsBest( const AsciiString &campaign )
{
	const OnlineSession &s = OnlineSession::get();
	std::map<std::string, std::string>::const_iterator it = s.missionsBest.find( CampaignManager::trackOf( campaign ).str() );
	return it != s.missionsBest.end() ? AsciiString( it->second.c_str() ) : AsciiString::TheEmptyString;
}

void OnlineRequestMissionsOfFriends( const AsciiString &campaign )
{
	if (!OnlineCoopAvailable() || !OnlineFriendsAvailable())
		return;
	OnlineMessage m;
	m.setString( "t", "missions.friends" ).setString( "track", CampaignManager::trackOf( campaign ).str() );
	OnlineSession::get().send( m );
}

Int OnlineGetMissionsOfFriend( const AsciiString &campaign, Int id )
{
	const OnlineSession &s = OnlineSession::get();
	std::map<std::string, std::map<long long, Int> >::const_iterator rows = s.missionsOfFriends.find( CampaignManager::trackOf( campaign ).str() );
	if (rows == s.missionsOfFriends.end())
		return -1;
	std::map<long long, Int>::const_iterator row = rows->second.find( id );
	return row != rows->second.end() ? row->second : -1;
}

void OnlineReportMissionWon( const AsciiString &campaign, Int index, Int difficulty )
{
	OnlineSession &s = OnlineSession::get();
	const AsciiString track = CampaignManager::trackOf( campaign );
	if (!OnlineCoopAvailable() || track.isEmpty() || index < 0)
		return;
	DEBUG_LOG(("ONLINE MISSION DONE track=%s done=%d difficulty=%d\n", track.str(), index + 1, difficulty));
	OnlineMessage m;
	m.setString( "t", "mission.done" ).setString( "track", track.str() ).setInt( "done", index + 1 );
	m.setInt( "difficulty", difficulty );		// the server counts as GameDifficulty does, 0 easy to 2 hard
	s.send( m );
	// the hub shows it at once; the server's mission{} answer says the same, or more
	Int &done = s.missionsDone[ track.str() ];
	if (index + 1 > done)
		done = index + 1;
	++s.missionsSerial;
}

Bool OnlineMissionStored( const AsciiString &campaign, Int done )
{
	const OnlineSession &s = OnlineSession::get();
	std::map<std::string, Int>::const_iterator it = s.missionsStored.find( CampaignManager::trackOf( campaign ).str() );
	return it != s.missionsStored.end() && it->second >= done;
}

void OnlineSetMissionLive( Bool live )
{
	OnlineSession::get().missionLive = live;
}

Bool OnlineIsMissionLive( void )
{
	const OnlineSession &s = OnlineSession::get();
	return s.missionLive && OnlineCoopAvailable();
}

UnsignedInt OnlineGetParty( std::vector<OnlinePartyMember> &out )
{
	const OnlineSession &s = OnlineSession::get();
	out.clear();
	for (size_t i = 0; i < s.party.size(); ++i)
	{
		OnlinePartyMember p;
		p.id = (Int)s.party[i].first;
		p.nick = s.party[i].second.c_str();
		out.push_back( p );
	}
	return s.partySerial;
}

void OnlineGetRoomParty( std::vector<OnlinePartyMember> &out )
{
	out.clear();
	if (OnlineTeamAIAvailable() && OnlineSession::get().partyRoomsOn)
		OnlineGetParty( out );
}

void OnlineLeaveParty( void )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineTeamAIAvailable() || s.party.empty())
		return;
	OnlineMessage m;
	m.setString( "t", "party.leave" );
	s.send( m );
}

void OnlineSayToParty( const UnicodeString &text )
{
	OnlineSession &s = OnlineSession::get();
	if (s.party.empty() || text.isEmpty())
		return;
	OnlineMessage m;
	m.setString( "t", "party.chat" ).setString( "text", WideCharStringToMultiByte( text.str() ) );
	s.send( m );
}

UnsignedInt OnlineGetPartyChat( UnsignedInt heard, std::vector<OnlinePartyLine> &out )
{
	const OnlineSession &s = OnlineSession::get();
	const size_t fresh = min( (size_t)( s.partyLinesSaid - heard ), s.partyLines.size() );
	out.assign( s.partyLines.end() - fresh, s.partyLines.end() );
	return s.partyLinesSaid;
}

Bool OnlineTakeTeamAsk( AsciiString &match, AsciiString &fromNick )
{
	OnlineSession &s = OnlineSession::get();
	if (s.teamAsk.empty() || !OnlineTeamAIAvailable())
		return FALSE;
	match = s.teamAsk.c_str();
	fromNick = s.teamAskNick.c_str();
	s.teamAsk.clear();
	return TRUE;
}

void OnlineAnswerTeamAsk( const AsciiString &match, const AsciiString &army )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineTeamAIAvailable())
		return;
	OnlineMessage m;
	m.setString( "t", "ai.team.ok" ).setString( "matchId", match.str() ).setString( "army", army.str() );
	s.send( m );
	DEBUG_LOG(("ONLINE AI TEAM OK match=%s army=%s\n", match.str(), army.str()));
}

void OnlineQueueTeamAI( Int size, const AsciiString &army, Int speed )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineTeamAIAvailable())
		return;
	OnlineMessage m;
	m.setString( "t", "ai.team.queue" ).setInt( "size", size ).setString( "army", army.str() );
	m.setInt( "exe", TheGlobalData ? TheGlobalData->m_exeCRC : 0 ).setInt( "ini", TheGlobalData ? TheGlobalData->m_iniCRC : 0 );
	m.setInt( "speed", OnlineMatchSpeed( speed ) );
	s.send( m );
	DEBUG_LOG(("ONLINE AI TEAM QUEUE asked size=%d army=%s\n", size, army.str()));
}

void OnlineLeaveTeamAIQueue( void )
{
	OnlineSession &s = OnlineSession::get();
	if (!OnlineTeamAIAvailable() || !s.teamQueueSize)
		return;
	OnlineMessage m;
	m.setString( "t", "ai.team.unqueue" );
	s.send( m );
}

Int OnlineGetTeamAIQueue( void )
{
	return OnlineSession::get().teamQueueSize;
}

/* The party's network match: the humans in the server's order on team 0 at the relay addresses it gave, each
	 in the army that member picked, then the bots on team 1 at the rung nearest the bots' Elo as -airating seats
	 them, colours and start spots drawn from the seed.  Every member builds the same slot list from the same
	 ai.ready, which is all the agreement a network match needs; the map is a shipped one, so no map check.
	 Skins: the local seat's own, the others stock, since they are drawing only and the logic never reads them. */
Bool OnlineStartTeamAIMatch( const OnlineAIMatch &ai )
{
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap( ai.map ) : NULL;
	const Int seats = ai.humans + ai.bots;
	if (md == NULL || !md->m_isMultiplayer || md->m_numPlayers < seats || seats > MAX_SLOTS || !TheGameSpyGame || !TheGameSpyInfo)
		return FALSE;
	const OnlineSession &s = OnlineSession::get();
	Int local = -1;
	for (Int i = 0; i < ai.humans; ++i)
		if (ai.vip[i] != 0 && ai.vip[i] == s.vip)
			local = i;
	if (local < 0)
	{
		DEBUG_LOG(("ONLINE AI TEAM START no seat at vip %u\n", s.vip));
		return FALSE;
	}

	TheGameSpyGame->enterGame();
	TheGameSpyGame->setSeed( ai.seed );
	TheGameSpyGame->setGameSpeedPercent( ai.speed );		// after enterGame, whose reset puts back the native speed
	TheGameSpyGame->setLadderIP( "localhost" );
	TheGameSpyGame->setLadderPort( 0 );
	TheGameSpyGame->setMap( md->m_fileName );
	TheGameSpyGame->setMapCRC( md->m_CRC );
	TheGameSpyGame->setMapSize( md->m_filesize );

	static const SlotState RUNG_STATES[ AISKILL_COUNT ] = { SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI };
	const AISkillLevel rung = aiSkillOfRating( ai.aiRating );
	Int rating = aiRatingToHundredths( ai.aiRating );
	if (rating == aiRatingToHundredths( aiRatingOfSkill( rung ) ))
		rating = AI_RATING_NONE;		// a rung's own anchor is written as the rung alone
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSpyGameSlot *slot = TheGameSpyGame->getGameSpySlot( i );
		if (i < ai.humans)
		{
			slot->setState( SLOT_PLAYER, OnlineNickText( ai.nick[i] ), ai.vip[i] );
			const Int army = ThePlayerTemplateStore ? ThePlayerTemplateStore->getTemplateNumByName( ai.army[i] ) : -1;
			slot->setPlayerTemplate( army >= 0 ? army : RetailRandomPick() );
			slot->setNATBehavior( (FirewallHelperClass::FirewallBehaviorType)ONLINE_NAT_SIMPLE );
			slot->setSkins( i == local ? TankSkin_localLoadout() : 0 );
			slot->setLocale( "" );
			if (i == 0)
				TheGameSpyGame->setGameName( slot->getName() );
		}
		else if (i < seats)
		{
			slot->setState( RUNG_STATES[ rung ] );
			slot->setAIRating( rating );		// after setState, which drops a rating on a change of state
			slot->setPlayerTemplate( RetailRandomPick() );
		}
		else
		{
			slot->setState( SLOT_CLOSED );
			continue;
		}
		slot->setColor( -1 );
		slot->setStartPos( -1 );
		slot->setTeamNumber( i < ai.humans ? 0 : 1 );
	}
	DEBUG_LOG(("ONLINE AI TEAM START match=%s map=%s seed=%d humans=%d bots=%d aiRating=%.2f rung=%d seat=%d speed=%d\n",
		ai.match.str(), md->m_fileName.str(), ai.seed, ai.humans, ai.bots, ai.aiRating, (Int)rung, local, ai.speed));
	TheGameSpyGame->startGame( 0 );
	return TRUE;
}

void OnlineSendAITick( Int frame )
{
	OnlineSession &s = OnlineSession::get();
	const long long now = OnlineNowMs();
	// a Play vs AI match, else a Team vs AI one: the server judges either's win on these
	const std::string &match = !s.aiMatch.empty() ? s.aiMatch : OnlineIsTeamAIMatch() ? s.teamMatch : s.aiMatch;
	if (match.empty() || now - s.aiTickMs < ONLINE_AI_TICK_SECONDS * 1000LL)
		return;
	s.aiTickMs = now;
	OnlineMessage m;
	m.setString( "t", "ai.tick" ).setString( "matchId", match ).setInt( "frame", frame );
	s.send( m );
}

void OnlineSendAIResult( const OnlineAIResult &r )
{
	OnlineSession &s = OnlineSession::get();
	if (s.aiMatch.empty())
		return;
	const long long seconds = (OnlineNowMs() - s.aiReadyMs) / 1000;
	const OnlineMatchFigures &figures = r.figures;
	OnlineMessage m;
	m.setString( "t", "ai.result" ).setString( "matchId", s.aiMatch ).setString( "result", r.won ? "win" : "loss" );
	m.setInt( "seconds", seconds ).setInt( "endFrame", r.endFrame ).setInt( "blind", r.blind ).setInt( "speed", s.aiSpeed );
	m.setString( "playerArmy", r.playerArmy.str() ).setString( "aiArmy", r.aiArmy.str() );
	m.setObject( "stats", OnlineFiguresMessage( figures ) );
	s.send( m );
	DEBUG_LOG(("ONLINE AI RESULT match=%s result=%s seconds=%lld endFrame=%d blind=%d army=%s ai=%s units=%d/%d/%d"
		" structures=%d/%d/%d earned=%d\n", s.aiMatch.c_str(), r.won ? "win" : "loss", seconds, r.endFrame, r.blind,
		r.playerArmy.str(), r.aiArmy.str(), figures.unitsBuilt, figures.unitsLost, figures.unitsKilled, figures.structuresBuilt,
		figures.structuresLost, figures.structuresKilled, figures.moneyEarned));
	if (r.won)
		s.aiWonMatch = s.aiMatch;		// its recording goes up as it closes (OnlineSendReplay)
	s.aiSentMatch = s.aiMatch;		// the score screen matches the verdict against it
	s.aiMatch.clear();
}

AsciiString OnlineClaimAIMatch( void )
{
	return OnlineSession::get().aiMatch.c_str();
}

Bool OnlineGetAIVerdict( OnlineAIVerdict &out )
{
	const OnlineSession &s = OnlineSession::get();
	const OnlineMessage &m = s.aiVerdict;
	if (m.type().empty())
		return FALSE;
	out.match = m.getString( "matchId" ).c_str();
	out.rated = m.type() == "ai.rated";
	onlineAIElo( m, "eloBefore", "before", out.before );
	onlineAIElo( m, "eloAfter", "after", out.after );
	out.games = (Int)m.getInt( "games" );
	out.reason = m.getString( "reason" ).c_str();
	out.serial = s.aiVerdictSerial;
	return TRUE;
}

AsciiString OnlineGetSessionToken( void )
{
	return OnlineSession::get().token.c_str();
}

static const char *ONLINE_TOKEN_FILE = "GeneralsOnline\\OnlineTokens.ini";

AsciiString OnlineGetSavedToken( const AsciiString &login )
{
	AsciiString key = login;
	key.toLower();
	UserPreferences p;
	p.load( ONLINE_TOKEN_FILE );
	return p.getAsciiString( key, AsciiString::TheEmptyString );
}

void OnlineSaveToken( const AsciiString &login, const AsciiString &token )
{
	AsciiString key = login;
	key.toLower();
	UserPreferences p;
	p.load( ONLINE_TOKEN_FILE );
	if (token.isEmpty())
		p.erase( key );
	else
		p[key] = token;
	p.write();
}

void OnlineResume( const AsciiString &token )
{
	OnlineMessage m;
	m.setString( "t", "resume" ).setString( "token", token.str() );
	OnlineSession::get().requestAuth( m );
}
