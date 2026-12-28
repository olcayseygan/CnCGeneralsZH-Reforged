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

// FILE: StagingRoomGameInfo.cpp //////////////////////////////////////////////////////
// Generals GameSpy GameInfo-related code
// Author: Matthew D. Campbell, July 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomMapGenerator.h"
#include "Common/RandomValue.h"
#include "Common/ScoreKeeper.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/NAT.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/Online/OnlineQueues.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// GameSpyGameSlot -------------------------------------------

GameSpyGameSlot::GameSpyGameSlot()
{
	GameSlot();
	m_gameSpyLogin.clear();
	m_gameSpyLocale.clear();
	m_profileID = 0;
	m_wins = 0;
	m_losses = 0;
	m_rankPoints = 0;
	m_favoriteSide = 0;
	m_pingInt = 0;
	// Added By Sadullah Nader
	// Initializations missing and needed
	m_profileID = 0;
	m_pingStr.clear();
}

/* GetLocalChatConnectionAddress walks the SNMP MIB-II tables (inetmib1.dll and snmpapi.dll) for the
	 local end of the connection to GameSpy's chat server.  GameSpy is a dead service and only has to
	 compile and link (the B5 survey: stub it, or getifaddrs if anyone ever cares), so off Windows there
	 is no answer: localIP is 0 and the result FALSE.  PeerThread, its only live caller, uses localIP
	 without testing the result, so it is set rather than left as it came. */
#if defined(_WIN32)
// Helper Functions ----------------------------------------
/*
** Function definitions for the MIB-II entry points.
*/

BOOL (__stdcall *SnmpExtensionInitPtr)(IN DWORD dwUpTimeReference, OUT HANDLE *phSubagentTrapEvent, OUT AsnObjectIdentifier *pFirstSupportedRegion);
BOOL (__stdcall *SnmpExtensionQueryPtr)(IN BYTE bPduType, IN OUT RFC1157VarBindList *pVarBindList, OUT AsnInteger32 *pErrorStatus, OUT AsnInteger32 *pErrorIndex);
LPVOID (__stdcall *SnmpUtilMemAllocPtr)(IN DWORD bytes);
VOID (__stdcall *SnmpUtilMemFreePtr)(IN LPVOID pMem);

typedef struct tConnInfoStruct {
	unsigned int State;
	unsigned long LocalIP;
	unsigned short LocalPort;
	unsigned long RemoteIP;
	unsigned short RemotePort;
} ConnInfoStruct;

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(a[0]))
#endif

/***********************************************************************************************
 * Get_Local_Chat_Connection_Address -- Which address are we using to talk to the chat server? *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Ptr to address to return local address                                            *                                                                                             *
 *                                                                                             *
 * OUTPUT:   True if success                                                                   *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/27/00 3:24PM ST : Created                                                              *
 *=============================================================================================*/
Bool GetLocalChatConnectionAddress(AsciiString serverName, UnsignedShort serverPort, UnsignedInt& localIP)
{
	//return false;
	/*
	** Local defines.
	*/
	enum {
		CLOSED = 1,
		LISTENING,
		SYN_SENT,
		SEN_RECEIVED,
		ESTABLISHED,
		FIN_WAIT,
		FIN_WAIT2,
		CLOSE_WAIT,
		LAST_ACK,
		CLOSING,
		TIME_WAIT,
		DELETE_TCB
	};

	enum {
		tcpConnState = 1,
		tcpConnLocalAddress,
		tcpConnLocalPort,
		tcpConnRemAddress,
		tcpConnRemPort
	};


	/*
	** Locals.
	*/
	unsigned char serverAddress[4];
	unsigned char remoteAddress[4];
	HANDLE trap_handle;
	AsnObjectIdentifier first_supported_region;
	std::vector<ConnInfoStruct> connectionVector;
	int last_field;
	int index;
	AsnInteger error_status;
	AsnInteger error_index;
	int conn_entry_type_index;
	int conn_entry_type;
	Bool found;

	/*
	** Statics.
	*/
	static char _conn_state[][32] = {
		"?",
		"CLOSED",
		"LISTENING",
		"SYN_SENT",
		"SEN_RECEIVED",
		"ESTABLISHED",
		"FIN_WAIT",
		"FIN_WAIT2",
		"CLOSE_WAIT",
		"LAST_ACK",
		"CLOSING",
		"TIME_WAIT",
		"DELETE_TCB"
	};

	DEBUG_LOG(("Finding local address used to talk to the chat server\n"));
	DEBUG_LOG(("Current chat server name is %s\n", serverName.str()));
	DEBUG_LOG(("Chat server port is %d\n", serverPort));

	/*
	** Get the address of the chat server.
	*/
	DEBUG_LOG( ("About to call gethostbyname\n"));
	struct hostent *host_info = gethostbyname(serverName.str());

	if (!host_info) {
		DEBUG_LOG( ("gethostbyname failed! Error code %d\n", WSAGetLastError()));
		return(false);
	}

	memcpy(serverAddress, &host_info->h_addr_list[0][0], 4);
	unsigned long temp = *((unsigned long*)(&serverAddress[0]));
	temp = ntohl(temp);
	*((unsigned long*)(&serverAddress[0])) = temp;

	DEBUG_LOG(("Host address is %d.%d.%d.%d\n", serverAddress[3], serverAddress[2], serverAddress[1], serverAddress[0]));

	/*
	** Load the MIB-II SNMP DLL.
	*/
	DEBUG_LOG(("About to load INETMIB1.DLL\n"));

	HINSTANCE mib_ii_dll = LoadLibrary("inetmib1.dll");
	if (mib_ii_dll == NULL) {
		DEBUG_LOG(("Failed to load INETMIB1.DLL\n"));
		return(false);
	}

	DEBUG_LOG(("About to load SNMPAPI.DLL\n"));

	HINSTANCE snmpapi_dll = LoadLibrary("snmpapi.dll");
	if (snmpapi_dll == NULL) {
		DEBUG_LOG(("Failed to load SNMPAPI.DLL\n"));
		FreeLibrary(mib_ii_dll);
		return(false);
	}

	/*
	** Get the function pointers into the .dll
	*/
	SnmpExtensionInitPtr = (int (__stdcall *)(unsigned long,void ** ,AsnObjectIdentifier *)) GetProcAddress(mib_ii_dll, "SnmpExtensionInit");
	SnmpExtensionQueryPtr = (int (__stdcall *)(unsigned char,SnmpVarBindList *,long *,long *)) GetProcAddress(mib_ii_dll, "SnmpExtensionQuery");
	SnmpUtilMemAllocPtr = (void *(__stdcall *)(unsigned long)) GetProcAddress(snmpapi_dll, "SnmpUtilMemAlloc");
	SnmpUtilMemFreePtr = (void (__stdcall *)(void *)) GetProcAddress(snmpapi_dll, "SnmpUtilMemFree");
	if (SnmpExtensionInitPtr == NULL || SnmpExtensionQueryPtr == NULL || SnmpUtilMemAllocPtr == NULL || SnmpUtilMemFreePtr == NULL) {
		DEBUG_LOG(("Failed to get proc addresses for linked functions\n"));
		FreeLibrary(snmpapi_dll);
		FreeLibrary(mib_ii_dll);
		return(false);
	}


	RFC1157VarBindList *bind_list_ptr = (RFC1157VarBindList *) SnmpUtilMemAllocPtr(sizeof(RFC1157VarBindList));
	RFC1157VarBind *bind_ptr = (RFC1157VarBind *) SnmpUtilMemAllocPtr(sizeof(RFC1157VarBind));

	/*
	** OK, here we go. Try to initialise the .dll
	*/
	DEBUG_LOG(("About to init INETMIB1.DLL\n"));
	int ok = SnmpExtensionInitPtr(GetCurrentTime(), &trap_handle, &first_supported_region);

	if (!ok) {
		/*
		** Aw crap.
		*/
		DEBUG_LOG(("Failed to init the .dll\n"));
		SnmpUtilMemFreePtr(bind_list_ptr);
		SnmpUtilMemFreePtr(bind_ptr);
		FreeLibrary(snmpapi_dll);
		FreeLibrary(mib_ii_dll);
		return(false);
	}

	/*
	** Name of mib_ii object we want to query. See RFC 1213.
	**
	** iso.org.dod.internet.mgmt.mib-2.tcp.tcpConnTable.TcpConnEntry.tcpConnState
	**  1   3   6      1      2     1   6        13          1             1
	*/
	unsigned int mib_ii_name[] = {1,3,6,1,2,1,6,13,1,1};
	unsigned int *mib_ii_name_ptr = (unsigned int *) SnmpUtilMemAllocPtr(sizeof(mib_ii_name));
	memcpy(mib_ii_name_ptr, mib_ii_name, sizeof(mib_ii_name));

	/*
	** Get the index of the conn entry data.
	*/
	conn_entry_type_index = ARRAY_SIZE(mib_ii_name) - 1;

	/*
	** Set up the bind list.
	*/
	bind_ptr->name.idLength = ARRAY_SIZE(mib_ii_name);
	// the heap copy, not the stack array: every GETNEXT frees the name it was handed and puts the
	// next one in its place, and freeing mib_ii_name corrupted the heap on the way into the lobby
	bind_ptr->name.ids = mib_ii_name_ptr;
	bind_list_ptr->list = bind_ptr;
	bind_list_ptr->len = 1;


	/*
	** We start with the tcpConnLocalAddress field.
	*/
	last_field = 1;

	/*
	** First connection.
	*/
	index = 0;

	/*
	** Suck out that tcp connection info....
	*/
	while (true) {

		if (!SnmpExtensionQueryPtr(SNMP_PDU_GETNEXT, bind_list_ptr, &error_status, &error_index)) {
		//if (!SnmpExtensionQueryPtr(ASN_RFC1157_GETNEXTREQUEST, bind_list_ptr, &error_status, &error_index)) {
			DEBUG_LOG(("SnmpExtensionQuery returned false\n"));
			SnmpUtilMemFreePtr(bind_list_ptr);
			SnmpUtilMemFreePtr(bind_ptr);
			FreeLibrary(snmpapi_dll);
			FreeLibrary(mib_ii_dll);
			return(false);
		}

		/*
		** If this is something new we aren't looking for then we are done.
		*/
		if (bind_ptr->name.idLength < ARRAY_SIZE(mib_ii_name)) {
			break;
		}

		/*
		** Get the type of info we are looking at. See RFC1213.
		**
		** 1 = tcpConnState
		** 2 = tcpConnLocalAddress
		** 3 = tcpConnLocalPort
		** 4 = tcpConnRemAddress
		** 5 = tcpConnRemPort
		**
		** tcpConnState is one of the following...
		**
		**   1  closed
		**   2  listen
		**   3  synSent
		**   4  synReceived
		**   5  established
		**   6  finWait1
		**   7  finWait2
		**   8  closeWait
		**   9  lastAck
		**   10 closing
		**   11 timeWait
		**   12 deleteTCB
		*/
		conn_entry_type = bind_ptr->name.ids[conn_entry_type_index];

		if (last_field != conn_entry_type) {
			index = 0;
			last_field = conn_entry_type;
		}

		switch (conn_entry_type) {

			/*
			** 1. First field in the entry. Need to create a new connection info struct
			** here to store this connection in.
			*/
			case tcpConnState:
			{
				ConnInfoStruct new_conn;
				new_conn.State = bind_ptr->value.asnValue.number;
				connectionVector.push_back(new_conn);
				break;
			}

			/*
			** 2. Local address field.
			*/
			case tcpConnLocalAddress:
				DEBUG_ASSERTCRASH(index < connectionVector.size(), ("Bad connection index"));
				connectionVector[index].LocalIP = *((unsigned long*)bind_ptr->value.asnValue.address.stream);
				index++;
				break;

			/*
			** 3. Local port field.
			*/
			case tcpConnLocalPort:
				DEBUG_ASSERTCRASH(index < connectionVector.size(), ("Bad connection index"));
				connectionVector[index].LocalPort = bind_ptr->value.asnValue.number;
				//connectionVector[index]->LocalPort = ntohs(connectionVector[index]->LocalPort);
				index++;
				break;

			/*
			** 4. Remote address field.
			*/
			case tcpConnRemAddress:
				DEBUG_ASSERTCRASH(index < connectionVector.size(), ("Bad connection index"));
				connectionVector[index].RemoteIP = *((unsigned long*)bind_ptr->value.asnValue.address.stream);
				index++;
				break;

			/*
			** 5. Remote port field.
			*/
			case tcpConnRemPort:
				DEBUG_ASSERTCRASH(index < connectionVector.size(), ("Bad connection index"));
				connectionVector[index].RemotePort = bind_ptr->value.asnValue.number;
				//connectionVector[index]->RemotePort = ntohs(connectionVector[index]->RemotePort);
				index++;
				break;
		}
	}

	// the name is the last one the query allocated; mib_ii_name_ptr went with the first GETNEXT
	SnmpUtilMemFreePtr(bind_ptr->name.ids);
	SnmpUtilMemFreePtr(bind_list_ptr);
	SnmpUtilMemFreePtr(bind_ptr);

	DEBUG_LOG(("Got %d connections in list, parsing...\n", connectionVector.size()));

	/*
	** Right, we got the lot. Lets see if any of them have the same address as the chat
	** server we think we are talking to.
	*/
	found = false;
	for (Int i=0; i<connectionVector.size(); ++i) {
		ConnInfoStruct connection = connectionVector[i];

		temp = ntohl(connection.RemoteIP);
		memcpy(remoteAddress, (unsigned char*)&temp, 4);

		/*
		** See if this connection has the same address as our server.
		*/
		if (!found && memcmp(remoteAddress, serverAddress, 4) == 0) {
			DEBUG_LOG(("Found connection with same remote address as server\n"));

			if (serverPort == 0 || serverPort == (unsigned int)connection.RemotePort) {

				DEBUG_LOG(("Connection has same port\n"));
				/*
				** Make sure the connection is current.
				*/
				if (connection.State == ESTABLISHED) {
					DEBUG_LOG(("Connection is ESTABLISHED\n"));
					localIP = connection.LocalIP;
					found = true;
				} else {
					DEBUG_LOG(("Connection is not ESTABLISHED - skipping\n"));
				}
			} else {
				DEBUG_LOG(("Connection has different port. Port is %d, looking for %d\n", connection.RemotePort, serverPort));
			}
		}
	}

	if (found) {
		DEBUG_LOG(("Using address 0x%8.8X to talk to chat server\n", localIP));
	}

	FreeLibrary(snmpapi_dll);
	FreeLibrary(mib_ii_dll);
	return(found);
}
#else
Bool GetLocalChatConnectionAddress(AsciiString, UnsignedShort, UnsignedInt& localIP)
{
	localIP = 0;
	return FALSE;
}
#endif

// GameSpyGameSlot ----------------------------------------

void GameSpyGameSlot::setPingString( AsciiString pingStr )
{
	m_pingStr = pingStr;
	m_pingInt = TheGameSpyInfo->getPingValue(pingStr);
}

// GameSpyStagingRoom ----------------------------------------

GameSpyStagingRoom::GameSpyStagingRoom()
{
	cleanUpSlotPointers();

	setLocalIP(0);
	m_transport = NULL;

	m_localName = "localhost";

	m_ladderIP.clear();
	m_ladderPort = 0;
	m_isQM = FALSE;		// GameInfo's ctor runs its own reset, not ours
	m_reportedWatchSeats = 0;
}

void GameSpyStagingRoom::cleanUpSlotPointers( void )
{
	for (Int i = 0; i< MAX_SLOTS; ++i)
		setSlotPointer(i, &m_GameSpySlot[i]);
}

GameSpyGameSlot * GameSpyStagingRoom::getGameSpySlot( Int index )
{
	GameSlot *slot = getSlot(index);
	DEBUG_ASSERTCRASH(slot && (slot == &(m_GameSpySlot[index])), ("Bad game slot pointer\n"));
	return (GameSpyGameSlot *)slot;
}

void GameSpyStagingRoom::init( void )
{
	GameInfo::init();
}

void GameSpyStagingRoom::setPingString( AsciiString pingStr )
{
	m_pingStr = pingStr;
	m_pingInt = TheGameSpyInfo->getPingValue(pingStr);
}

Bool GameSpyStagingRoom::amIHost( void ) const
{
	DEBUG_ASSERTCRASH(m_inGame, ("Looking for game slot while not in game"));
	if (!m_inGame)
		return false;

	return getConstSlot(0)->isPlayer(m_localName);
}

void GameSpyStagingRoom::resetAccepted( void )
{
	GameInfo::resetAccepted();

	if (amIHost())
	{
		/*
		peerStateChanged(TheGameSpyChat->getPeer());
		m_hasBeenQueried = false;
		DEBUG_LOG(("resetAccepted() called peerStateChange()\n"));
		*/
	}
}

Int GameSpyStagingRoom::getLocalSlotNum( void ) const
{
	DEBUG_ASSERTCRASH(m_inGame, ("Looking for local game slot while not in game"));
	if (!m_inGame)
		return -1;

	AsciiString localName = TheGameSpyInfo->getLocalName();

	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = getConstSlot(i);
		if (slot == NULL) {
			continue;
		}
		if (slot->isPlayer(localName))
			return i;
	}
	return -1;
}

void GameSpyStagingRoom::startGame(Int gameID)
{
	DEBUG_ASSERTCRASH(m_inGame, ("Starting a game while not in game"));
	DEBUG_LOG(("GameSpyStagingRoom::startGame - game id = %d\n", gameID));
	DEBUG_ASSERTCRASH(m_transport == NULL, ("m_transport is not NULL when it should be"));
	DEBUG_ASSERTCRASH(TheNAT == NULL, ("TheNAT is not NULL when it should be"));

	UnsignedInt localIP = TheGameSpyInfo->getInternalIP();
	setLocalIP(localIP);

	if (TheNAT != NULL) {
		delete TheNAT;
		TheNAT = NULL;
	}

	// fill in GS-specific info
	Int numHumans = 0;
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if (m_GameSpySlot[i].isHuman())
		{
			++numHumans;
			const AsciiString gsName = OnlineNickBytes( m_GameSpySlot[i].getName() );
			m_GameSpySlot[i].setLoginName( gsName );

			if (m_isQM)
			{
				if (getLocalSlotNum() == i)
					m_GameSpySlot[i].setProfileID(TheGameSpyInfo->getLocalProfileID());  // hehe - we know our own.  the rest, they'll tell us.
			}
			else
			{
				PlayerInfoMap *pInfoMap = TheGameSpyInfo->getPlayerInfoMap();
				PlayerInfoMap::iterator it = pInfoMap->find(gsName);
				if (it != pInfoMap->end())
				{
					m_GameSpySlot[i].setProfileID(it->second.m_profileID);
					m_GameSpySlot[i].setLocale(it->second.m_locale);
					m_GameSpySlot[i].setSlotRankPoints(it->second.m_rankPoints);
					m_GameSpySlot[i].setFavoriteSide(it->second.m_side);
				}
				else if (!OnlineIsEnabled())		// -online: a Team vs AI party member sits in no lobby room, so it has no row
				{
					DEBUG_CRASH(("No player info for %s", gsName.str()));
				}
			}
		}
	}

	/* -online: every machine is a relay vip already (the login's relay.ok gave ours, the server's player
		 records gave the others'), so there is no path to negotiate.  Every copy uses the game's own
		 logical port, the one launchGame binds without a NAT. */
	if (OnlineIsEnabled())
	{
		for (Int i=0; i<MAX_SLOTS; ++i)
		{
			if (m_GameSpySlot[i].isHuman())
			{
				m_GameSpySlot[i].setPort(8888);
				const UnsignedInt ip = m_GameSpySlot[i].getIP();
				DEBUG_LOG(("ONLINE LAUNCH slot=%d vip=%d.%d.%d.%d\n", i, ip >> 24, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff));
			}
		}
		// what every seat starts under, for online_check.py to set the host's line beside the guest's
		DEBUG_LOG(("ONLINE OPTIONS prorules=%d unitlimit=%d stats=%d speed=%d map=%s\n", (Int)getProRules(),
			(Int)getUnitLimit(), (Int)getUseStats(), getGameSpeedPercent(), getMap().str()));
		launchGame();
		if (TheGameSpyInfo)
			TheGameSpyInfo->leaveStagingRoom();
		return;
	}

//#if defined(_DEBUG) || defined(_INTERNAL)
	// with a route there is no firewall to negotiate: the connections already stand
	if (numHumans < 2 || TheTransportRoute != NULL)
	{
		launchGame();
		if (TheGameSpyInfo)
			TheGameSpyInfo->leaveStagingRoom();
	}
	else
//#endif defined(_DEBUG) || defined(_INTERNAL)
	{
		TheNAT = NEW NAT();
		TheNAT->attachSlotList(m_slot, getLocalSlotNum(), m_localIP);
		TheNAT->establishConnectionPaths();
	}
}

AsciiString GameSpyStagingRoom::generateGameSpyGameResultsPacket( void )
{
	Int i;
	Int endFrame = TheVictoryConditions->getEndFrame();
	Int localSlotNum = getLocalSlotNum();
	Int winningTeam = -1;
	Int numHumans = 0;
	Int numPlayers = 0;
	Int numAIs = 0;
	Int numTeamsAtGameEnd = 0;
	Int lastTeamAtGameEnd = -1;
	for (i=0; i<MAX_SLOTS; ++i)
	{
		AsciiString playerName;
		playerName.format("player%d", i);
		Player *p = ThePlayerList->findPlayerWithNameKey(NAMEKEY(playerName));
		if (p)
		{
			++numHumans;
			if (TheVictoryConditions->hasAchievedVictory(p))
			{
				winningTeam = getSlot(i)->getTeamNumber();
			}

			// check if he lasted
			GameSlot *slot = getSlot(i);
			if (!slot->disconnected())
			{
				if (slot->getTeamNumber() != lastTeamAtGameEnd || numTeamsAtGameEnd == 0)
				{
					lastTeamAtGameEnd = slot->getTeamNumber();
					++numTeamsAtGameEnd;
				}
			}
		}
		else
		{
			if (m_GameSpySlot[i].isAI())
				++numAIs;
		}
	}
	numPlayers = numHumans + numAIs;

	AsciiString mapName;
	for (i=0; i<getMap().getLength(); ++i)
	{
		char c = getMap().getCharAt(i);
		if (c == '\\')
			c = '/';
		mapName.concat(c);
	}

	AsciiString results;
	results.format("\\seed\\%d\\hostname\\%s\\mapname\\%s\\numplayers\\%d\\duration\\%d\\gamemode\\exiting\\localplayer\\%d",
		getSeed(), m_GameSpySlot[0].getLoginName().str(), mapName.str(), numPlayers, endFrame, localSlotNum);

	Int playerID = 0;
	for (i=0; i<MAX_SLOTS; ++i)
	{
		AsciiString playerName;
		playerName.format("player%d", i);
		Player *p = ThePlayerList->findPlayerWithNameKey(NAMEKEY(playerName));
		if (p)
		{
			GameSpyGameSlot *slot = &(m_GameSpySlot[i]);
			AsciiString playerName = (slot->isHuman())?slot->getLoginName():"AIPlayer";
			Int gsPlayerID = slot->getProfileID();
			Bool disconnected = slot->disconnected();

			AsciiString result = "loss";
			if (disconnected)
				result = "discon";
			else if (TheNetwork->sawCRCMismatch())
				result = "desync";
			else if (TheVictoryConditions->hasAchievedVictory(p))
				result = "win";

			AsciiString side = p->getPlayerTemplate()->getSide();
			if (side == "America")
				side = "USA";  //conform to GameSpy

			AsciiString playerStr;
			playerStr.format("\\player_%d\\%s\\pid_%d\\%d\\team_%d\\%d\\result_%d\\%s\\side_%d\\%s",
				playerID, playerName.str(), playerID, gsPlayerID, playerID, slot->getTeamNumber(),
				playerID, result.str(), playerID, side.str());
			results.concat(playerStr);

			++playerID;
		}
	}

	return results;
}

AsciiString GameSpyStagingRoom::generateLadderGameResultsPacket( void )
{
	Int i;
	Int endFrame = TheVictoryConditions->getEndFrame();
	Int localSlotNum = getLocalSlotNum();
	Bool sawGameEnd = (endFrame > 0);
	Int winningTeam = -1;
	Int numPlayers = 0;
	Int numTeamsAtGameEnd = 0;
	Int lastTeamAtGameEnd = -1;
	Player* p[MAX_SLOTS];
	for (i=0; i<MAX_SLOTS; ++i)
	{
		AsciiString playerName;
		playerName.format("player%d", i);
		p[i] = ThePlayerList->findPlayerWithNameKey(NAMEKEY(playerName));
		if (p[i])
		{
			++numPlayers;
			if (TheVictoryConditions->hasAchievedVictory(p[i]))
			{
				winningTeam = getSlot(i)->getTeamNumber();
			}

			// check if he lasted
			GameSlot *slot = getSlot(i);
			if (!slot->disconnected())
			{
				if (slot->getTeamNumber() != lastTeamAtGameEnd || numTeamsAtGameEnd == 0)
				{
					lastTeamAtGameEnd = slot->getTeamNumber();
					++numTeamsAtGameEnd;
				}
			}
		}
	}

	AsciiString results;
	// endFrame is duration again under its own name: the online service compares it across reports
	results.format("seed=%d,slotNum=%d,sawDesync=%d,sawGameEnd=%d,winningTeam=%d,disconEnd=%d,duration=%d,endFrame=%d,numPlayers=%d,isQM=%d,map=%s",
		getSeed(), localSlotNum, TheNetwork->sawCRCMismatch(), sawGameEnd, winningTeam, (numTeamsAtGameEnd < 2),
		endFrame, endFrame, numPlayers, m_isQM, TheGameState->realMapPathToPortableMapPath(getMap()).str());

	AsciiString tempStr;
	tempStr.format("ladderIP=%s,ladderPort=%d", getLadderIP().str(), getLadderPort());
	results.concat(tempStr);

	Int playerID = 0;
	for (i=0; i<MAX_SLOTS; ++i)
	{
		AsciiString playerName;
		playerName.format("player%d", i);
		if (p[i])
		{
			GameSpyGameSlot *slot = &(m_GameSpySlot[i]);
			ScoreKeeper *keeper = p[i]->getScoreKeeper();
			AsciiString playerName = slot->getLoginName();
			Int gsPlayerID = slot->getProfileID();
			PSPlayerStats stats = TheGameSpyPSMessageQueue->findPlayerStatsByID(gsPlayerID);
			Int fps = TheNetwork->getAverageFPS();
			Int unitsKilled = keeper->getTotalUnitsDestroyed();
			Int unitsLost = keeper->getTotalUnitsLost();
			Int unitsBuilt = keeper->getTotalUnitsBuilt();
			Int buildingsKilled = keeper->getTotalBuildingsDestroyed();
			Int buildingsLost = keeper->getTotalBuildingsLost();
			Int buildingsBuilt = keeper->getTotalBuildingsBuilt();
			Int earnings = keeper->getTotalMoneyEarned();
			Int techCaptured = keeper->getTotalTechBuildingsCaptured();
			Bool disconnected = slot->disconnected();

			AsciiString playerStr;
			playerStr.format(",player%d=%s,playerID%d=%d,locale%d=%d",
				playerID, playerName.str(), playerID, gsPlayerID, playerID, stats.locale);
			results.concat(playerStr);
			playerStr.format(",unitsKilled%d=%d,unitsLost%d=%d,unitsBuilt%d=%d",
				playerID, unitsKilled, playerID, unitsLost, playerID, unitsBuilt);
			results.concat(playerStr);
			playerStr.format(",buildingsKilled%d=%d,buildingsLost%d=%d,buildingsBuilt%d=%d",
				playerID, buildingsKilled, playerID, buildingsLost, playerID, buildingsBuilt);
			results.concat(playerStr);
			playerStr.format(",fps%d=%d,cash%d=%d,capturedTech%d=%d,discon%d=%d,side%d=%s",
				playerID, fps, playerID, earnings, playerID, techCaptured, playerID, disconnected, playerID, p[i]->getPlayerTemplate()->getSide().str());
			results.concat(playerStr);

			++playerID;
		}
	}

	// Add a trailing size value (so the server can ensure it got the entire packet)
	results.concat(",size=");
	int resultsLen = results.getLength()+10;
	AsciiString tail;
	tail.format("%10.10d", resultsLen);
	results.concat(tail);

	return results;
}

/* -online: the ladder packet's fields as OnlineSendReport takes them.  The players are the human seats in
	 slot order, which is the match's player order on the server (a Quick Match seats the matched ids in
	 order), so winningTeam is the winner's index among them rather than EA's team number.  The service sends
	 a match's report once however often this runs; `from` only names the caller in the log. */
void GameSpyStagingRoom::sendOnlineReport( const char *from )
{
	if (!OnlineIsEnabled() || !TheVictoryConditions || !TheNetwork)
		return;
	OnlineReport report;
	report.seed = getSeed();
	report.endFrame = (Int)TheVictoryConditions->getEndFrame();
	report.duration = report.endFrame;
	report.sawGameEnd = report.endFrame > 0;
	report.sawDesync = TheNetwork->sawCRCMismatch();
	report.surrendered = FALSE;		// a surrender is a defeat here, and the winner already says so
	report.map = getMap();				// a Quick Match's generated map: the server never learns its name otherwise
	report.speed = GameSpeed_ofRoomPick( getGameSpeedPercent() );	// the game speed played: a slow room pick is retail's on a slower clock
	report.figures = OnlineMatchFigures( ThePlayerList->getLocalPlayer()->getScoreKeeper() );
	report.winningTeam = -1;
	report.numPlayers = 0;
	Int teamsLeft = 0;
	Int lastTeam = -1;
	Int reportIndexOfSlot[MAX_SLOTS];
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		reportIndexOfSlot[i] = -1;
		AsciiString playerName;
		playerName.format("player%d", i);
		Player *p = ThePlayerList->findPlayerWithNameKey(NAMEKEY(playerName));
		if (!p || !m_GameSpySlot[i].isHuman())
			continue;
		const Int n = report.numPlayers++;
		reportIndexOfSlot[i] = n;
		if (report.winningTeam < 0 && TheVictoryConditions->hasAchievedVictory(p))
			report.winningTeam = n;
		report.discon[n] = m_GameSpySlot[i].disconnected();
		report.side[n] = p->getPlayerTemplate()->getSide();
		report.blind[n] = TheGameLogic->getBlindOrderCount(p->getPlayerIndex());
		if (!report.discon[n] && (teamsLeft == 0 || m_GameSpySlot[i].getTeamNumber() != lastTeam))
		{
			lastTeam = m_GameSpySlot[i].getTeamNumber();
			++teamsLeft;
		}
	}
	report.disconEnd = teamsLeft < 2;
	// the odd players come as player indices; the report names players by their place among the humans
	const std::vector<Int> &odd = TheGameLogic->getCrcOddPlayers();
	for (size_t k = 0; k < odd.size() && report.numCrcOdd < MAX_SLOTS; ++k)
	{
		const Int slot = ThePlayerList->getSlotIndex(odd[k]);
		if (slot >= 0 && slot < MAX_SLOTS && reportIndexOfSlot[slot] >= 0)
			report.crcOdd[report.numCrcOdd++] = reportIndexOfSlot[slot];
	}
	/* The score screen's call runs while clearGameData takes the objects down, so hasAchievedVictory finds
		 nobody standing and its winner reads -1.  It is only ever sent when the match ended undecided (a
		 desync, or a defeated player leaving early), where -1 is the truth; after an endframe report
		 OnlineSendReport drops it, and the log says so rather than printing a report that never left. */
	if (OnlineSendReport( report ))
		DEBUG_LOG(("ONLINE REPORT sent from=%s seed=%d endFrame=%d winner=%d desync=%d crcOdd=%d\n", from, report.seed,
			report.endFrame, report.winningTeam, (Int)report.sawDesync, report.numCrcOdd));
	else
		DEBUG_LOG(("ONLINE REPORT not sent from=%s: no match, or its report already went\n", from));
}

/* A beaten player's report is due at once, for he may leave long before the end, but only once no ally is left either:
	 it says it saw no end, which the service counts as a loss, and an ally may still win the game for both.  With one
	 left it goes from the end, or from his score screen if he leaves first. */
Bool GameSpyStagingRoom::isLocalSideBeaten( void )
{
	if (m_isQM || getCoopKind() > 0 || OnlineIsTeamAIMatch() || !TheVictoryConditions || !TheVictoryConditions->isLocalDefeat())
		return FALSE;
	const Int mine = ThePlayerList->getSlotIndex( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
	const Int team = mine >= 0 && mine < MAX_SLOTS ? m_GameSpySlot[mine].getTeamNumber() : -1;
	for (Int i = 0; i < MAX_SLOTS && team >= 0; ++i)
	{
		AsciiString playerName;
		playerName.format( "player%d", i );
		Player *ally = i != mine && m_GameSpySlot[i].getTeamNumber() == team ? ThePlayerList->findPlayerWithNameKey( NAMEKEY( playerName ) ) : NULL;
		if (ally && !ally->isPlayerObserver() && !TheVictoryConditions->hasSinglePlayerBeenDefeated( ally ))
			return FALSE;
	}
	return TRUE;
}

void GameSpyStagingRoom::launchGame( void )
{
	setGameInProgress(TRUE);
	
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		const GameSpyGameSlot *slot = getGameSpySlot(i);
		if (slot->isHuman())
		{
			if (TheGameSpyInfo->didPlayerPreorder(slot->getProfileID()))
				markPlayerAsPreorder(i);
		}
	}

	// Set up the game network
	AsciiString user;
	AsciiString userList;
	DEBUG_ASSERTCRASH(TheNetwork == NULL, ("For some reason TheNetwork isn't NULL at the start of this game.  Better look into that."));

	if (TheNetwork != NULL) {
		delete TheNetwork;
		TheNetwork = NULL;
	}

	// Time to initialize TheNetwork for this game.
	TheNetwork = NetworkInterface::createNetwork();
	TheNetwork->init();
	
	TheNetwork->setLocalAddress(getLocalIP(), (TheNAT)?TheNAT->getSlotPort(getLocalSlotNum()):8888);
	if (TheNAT)
		TheNetwork->attachTransport(TheNAT->getTransport());
	else
		TheNetwork->initTransport();

	TheNetwork->parseUserList(this);


	if (TheGameLogic->isInGame()) {
		TheGameLogic->clearGameData();
	}

	Bool filesOk = DoAnyMapTransfers(this);

	// see if we really have the map.  if not, back out.
	TheMapCache->updateCache();
	const MapMetaData *startMap = TheMapCache->findMap(getMap());
	// A generated map is built here from its name and the file system serves that build over any copy
	// that arrived, so the host's MC= is all there is to check it against: a copy that came out
	// different would split the match at the first CRC check. The room refuses to start on one; this
	// catches a start that raced it.
	const Bool mapDiffers = startMap != NULL && !amIHost() && isGeneratedMapPath(getMap())
		&& startMap->m_CRC != getMapCRC();
	if (!filesOk || startMap == NULL || mapDiffers)
	{
		DEBUG_LOG(("After transfer, we didn't really have the map (generated map CRC %X, host's %X).  Bailing...\n",
			startMap ? startMap->m_CRC : 0, getMapCRC()));
		if (TheNetwork != NULL) {
			delete TheNetwork;
			TheNetwork = NULL;
		}
		UnicodeString text = TheGameText->fetch("GUI:CouldNotTransferMap");
		if (mapDiffers)
			text.format(TheGameText->fetch("GUI:LocalPlayerMapDiffers"), startMap->m_displayName.str());
		GSMessageBoxOk(TheGameText->fetch("GUI:Error"), text);

		void PopBackToLobby( void );
		PopBackToLobby();
		return;
	}


	// shutdown the top, but do not pop it off the stack
//		TheShell->hideShell();
	// setup the Global Data with the Map and Seed
	TheWritableGlobalData->m_pendingFile = TheGameSpyGame->getMap();

	// send a message to the logic for a new game
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument(GAME_INTERNET);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);	// not used; there so the speed can go last
	msg->appendIntegerArgument(0);
	GameEngine_appendNewGameRates( msg, getGameSpeedPercent() );	// the host's pick in a custom room (native unless moved), the server's settled one in a Quick Match

	TheWritableGlobalData->m_useFpsLimit = false;

	// Set the random seed
	InitRandom( getSeed() );
	DEBUG_LOG(("InitRandom( %d )\n", getSeed()));

	// mark us as "Loading" in the buddy list
	BuddyRequest req;
	req.buddyRequestType = BuddyRequest::BUDDYREQUEST_SETSTATUS;
	req.arg.status.status = GP_PLAYING;
	strcpy(req.arg.status.statusString, "Loading");
	strlcpy(req.arg.status.locationString, WideCharStringToMultiByte(TheGameSpyGame->getGameName().str()).c_str(), ARRAY_SIZE(req.arg.status.locationString));
	TheGameSpyBuddyMessageQueue->addRequest(req);

	if (TheNAT != NULL) {
		delete TheNAT;
		TheNAT = NULL;
	}
}

void GameSpyStagingRoom::reset(void)
{
	/* A room is a custom game until the Quick Match marks it, after the enterGame that called this.
		 Without it the flag outlived the match on TheGameSpyGame, and the next room hosted or joined on
		 the same sign-in scored as ranked.  Before GameInfo::reset, which takes the game speed from it. */
	m_isQM = FALSE;
	m_modSet.clear();
	m_modNames.clear();
	m_kind.clear();
	GameInfo::reset();
}
