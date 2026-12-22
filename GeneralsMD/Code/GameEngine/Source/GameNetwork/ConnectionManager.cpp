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


#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include "Lib/WideCharFns.h"

#include "Compression.h"
#include "strtok_r.h"
#include "Common/AudioEventRTS.h"
#include "Common/CRCDebug.h"
#include "Common/Debug.h"
#include "Common/file.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"

#include "GameClient/Diplomacy.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/GameText.h"
#include "GameClient/MessageBox.h"
#include "GameNetwork/ConnectionManager.h"
#include "GameNetwork/FrameResendPolicy.h"
#include "GameNetwork/StallJudgement.h"
#include "GameNetwork/KeepAliveSchedule.h"
#include "GameNetwork/CushionMetrics.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NAT.h"
#include "zhio.h"
#include "GameNetwork/NetCommandWrapperList.h"
#include "GameNetwork/NetPacket.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/NetworkUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/VictoryConditions.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MatchMessages.h"
#include "GameClient/AllyViews.h"
#include "Platform/StrdupAsWindows.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

/**
 * Le destructor.
 */
ConnectionManager::~ConnectionManager(void)
{
	if (m_localUser != NULL) {
		m_localUser->deleteInstance();
		m_localUser = NULL;
	}

//	m_transport = NULL; // Network will delete transports; we just forget them
	if (m_transport != NULL) {
		delete m_transport;
		m_transport = NULL;
	}

	// i is used after the loop; VC6 for-scope let it escape.
	Int i;
	for (i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != NULL) {
			m_frameData[i]->deleteInstance();
			m_frameData[i] = NULL;
		}
	}

	for (i = 0; i < NUM_CONNECTIONS; ++i) {
		if (m_connections[i] != NULL) {
			m_connections[i]->deleteInstance();
			m_connections[i] = NULL;
		}
	}

	if (TheDisconnectMenu != NULL) {
		// This is done here since TheDisconnectMenu should only be there if we are in a network game.
		delete TheDisconnectMenu;
		TheDisconnectMenu = NULL;
	}

	if (m_disconnectManager != NULL) {
		delete m_disconnectManager;
		m_disconnectManager = NULL;
	}

	if (m_netCommandWrapperList != NULL) {
		m_netCommandWrapperList->deleteInstance();
		m_netCommandWrapperList = NULL;
	}

	s_fileCommandMap.clear();
	s_fileRecipientMaskMap.clear();
	for (i = 0; i < MAX_SLOTS; ++i) {
		s_fileProgressMap[i].clear();
	}
}

/**
 * Le constructor
 */
ConnectionManager::ConnectionManager(void)
{
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_frameData[i] = NULL;
		m_lastHeardFrom[i] = 0;
	}
	m_keepAliveRoundStart = 0;
	m_keepAliveNextSlot = 0;
	m_transport = NULL;
	m_disconnectManager = NULL;
	m_localAddr = 0;
	m_localPort = 0;
	m_netCommandWrapperList = NULL;
	m_localUser = NULL;
	m_localUser = newInstance(User);
	m_resendWatchFrame = 0;
	m_resendWatchSince = 0;
	m_resendLastRequest = 0;
}

/**
 * Initialize the connection manager and any subsystems.
 */
void ConnectionManager::init() 
{
//	if (m_transport == NULL) {
//		m_transport = new Transport;
//	}
//	m_transport->reset();

	// i is used after the loop; VC6 for-scope let it escape.
	UnsignedInt i;
	for (i = 0; i < NUM_CONNECTIONS; ++i) {
		m_connections[i] = NULL;
	}

	/* A fresh game means nothing is stuck yet; leaving the old stamps behind would make the
		 first blocking frame of the new match look like it had been waiting since the last one. */
	m_resendWatchFrame = 0;
	m_resendWatchSince = 0;
	m_resendLastRequest = 0;

	/* A new game starts with nobody having been heard from yet, or the silence carried over from
		 the last one would be counted against them. */
	for (i = 0; i < MAX_SLOTS; ++i) {
		m_lastHeardFrom[i] = 0;
		m_rejoinFrameFor[i] = 0;
		m_rejoinLogFor[i] = FALSE;
		m_rejoinLogFromFrame[i] = 0;
		m_rejoinLogAttemptAsked[i] = 0;
		m_rejoinLogAttemptSent[i] = -1;
		m_absentSince[i] = 0;
		m_forfeitSent[i] = FALSE;
		m_lostShown[i] = FALSE;
	}
	m_rejoining = FALSE;
	m_rejoinAccepted = FALSE;
	m_rejoinAcceptFrame = 0;
	m_rejoinRoomTaken = FALSE;
	m_rejoinRoomFrame = 0;
	m_rejoinRoomSeats = 0;
	m_rejoinRoomRouter = 0;
	m_rejoinLogSlot = MAX_SLOTS;
	m_rejoinLogPath.clear();
	m_rejoinLogArrived = FALSE;
	m_rejoinLogTo = -1;
	m_rejoinLogAtFrame = 0;
	m_rejoinLogToFrom = 0;
	m_rejoinLogToAttempt = 0;
	m_rejoinCheckpointFrame = 0;
	m_rejoinLogAttempt = 0;
	m_rejoinLogWritten = 0;
	m_rejoinLogTotal = 0;
	m_rejoinLogChunks.clear();
	m_packetFromAddr = 0;
	m_awayNoticeSeconds = -1;
	m_keepAliveRoundStart = 0;
	m_keepAliveNextSlot = 0;

	m_localSlot = -1;
	m_lastFrameTickSent = -1;
#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugSetInitFillerIndex(m_localSlot);
#endif
	m_packetRouterSlot = 0; /// @todo The LAN/WOL interface should be telling us who the packet router is based on machine specs passed around through game options.
	for (i = 0; i < MAX_SLOTS; ++i) {
		m_packetRouterFallback[i] = -1;
	}

	for (i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != NULL) {
			m_frameData[i]->deleteInstance();
			m_frameData[i] = NULL;
		}
	}

//	m_averageFps = 30;			// since 30 fps is the desired rate, we'll start off at that.
//	m_averageLatency = (Real)0.2; // 200ms seems like a good starting point.

	for (i = 0; i < MAX_SLOTS; ++i) {
		m_fpsAverages[i] = -1;
	}
	for (i = 0; i < MAX_SLOTS; ++i) {
		m_latencyAverages[i] = 0.0; // using zero since all floating point standards should be able to specify 0.0 accurately.
		m_latencyJitters[i] = 0.0;
	}
	m_smallestPacketArrivalCushion = -1;
	memset(m_cushionMeasured, 0, sizeof(m_cushionMeasured));		// frame 0 is never measured, every other frame reads unmeasured

	m_frameMetrics.init();

	TheDisconnectMenu = NEW DisconnectMenu;
	TheDisconnectMenu->init();

	m_disconnectManager = NEW DisconnectManager;
	m_disconnectManager->init();

	TheDisconnectMenu->attachDisconnectManager(m_disconnectManager);
	TheDisconnectMenu->hideScreen();

	m_netCommandWrapperList = newInstance(NetCommandWrapperList);
	m_netCommandWrapperList->init();

	s_fileCommandMap.clear();
	s_fileRecipientMaskMap.clear();
	for (i = 0; i < MAX_SLOTS; ++i) {
		s_fileProgressMap[i].clear();
	}
}

UnsignedInt ConnectionManager::getPingFrame()
{
	return (m_disconnectManager)?m_disconnectManager->getPingFrame():0;
}

Int ConnectionManager::getPingsSent()
{
	return (m_disconnectManager)?m_disconnectManager->getPingsSent():0;
}

Int ConnectionManager::getPingsRecieved()
{
	return (m_disconnectManager)?m_disconnectManager->getPingsRecieved():0;
}

Bool ConnectionManager::isPlayerConnected( Int playerID )
{
	// Callers hand this a player id straight off the wire, and m_connections holds MAX_SLOTS of
	// them.  A packet claiming to be from player 200 used to index that far past the end.
	if ( playerID < 0 || playerID >= MAX_SLOTS )
		return FALSE;

	return ( playerID == m_localSlot || (m_connections[playerID] && !m_connections[playerID]->isQuitting()) );
}

void ConnectionManager::attachTransport(Transport *transport) {
	if (m_transport != NULL) {
		delete m_transport;
		m_transport = NULL;
	}
	m_transport = transport;
}

/**
 * zero out the command counts for the given frames.  Presently this is used for
 * the start of a game since there won't be any commands for the first few frames due to runahead.
 */
void ConnectionManager::zeroFrames(UnsignedInt startingFrame, UnsignedInt numFrames) {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != NULL) {
//			DEBUG_LOG(("Calling zeroFrames on player %d, starting frame %d, numFrames %d\n", i, startingFrame, numFrames));
			m_frameData[i]->zeroFrames(startingFrame, numFrames);
		}
	}
}

/**
 * Destroy any game messages that are left over due to the run ahead.
 */
void ConnectionManager::destroyGameMessages() {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		// Need to destroy these game messages because when the game ends, there are
		// still some game messages left over because of the run ahead aspect of
		// network play.
		if (m_frameData[i] != NULL) {
			m_frameData[i]->destroyGameMessages();
		}
	}
}

/**
 * -rejoin (Network::finishRejoin): the frames this copy is about to play were never on its wire.  The
 * opening zeroed the first run-ahead's frames for every slot (parseUserList), and a zeroed frame reads as
 * ready with no orders, so a frame of the ring that lands on one of those would run without the room's.
 */
void ConnectionManager::forgetFrames() {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != NULL) {
			m_frameData[i]->reset();
		}
	}
	memset(m_cushionMeasured, 0, sizeof(m_cushionMeasured));
	m_smallestPacketArrivalCushion = -1;
	m_resendWatchFrame = 0;
	m_resendWatchSince = 0;
	m_resendLastRequest = 0;
}

/**
 * The seat coming back asks every seat, over the connections it made at the start like any seat; the seats
 * that dropped it hold no connection for it any more, so nobody acks it, and Network::feedRejoinFrame asks
 * again every couple of seconds until the router answers.
 */
void ConnectionManager::setRejoining(Bool rejoining, Int logSlot, AsciiString logPath) {
	m_rejoining = rejoining;
	m_rejoinLogSlot = logSlot;
	m_rejoinLogPath = logPath;
	m_rejoinLogArrived = FALSE;
	m_rejoinLogWritten = 0;
	m_rejoinLogTotal = 0;
	m_rejoinLogChunks.clear();
}

void ConnectionManager::askRejoinLogAgain(UnsignedInt fromFrame) {
	++m_rejoinLogAttempt;
	m_rejoinCheckpointFrame = fromFrame;
	m_rejoinLogArrived = FALSE;
	m_rejoinLogWritten = 0;
	m_rejoinLogTotal = 0;
	m_rejoinLogChunks.clear();
	if (m_rejoinLogPath.isNotEmpty()) {
		zh_remove(m_rejoinLogPath.str());
	}
	DEBUG_LOG(("ConnectionManager::askRejoinLogAgain - REJOIN attempt %u: the log from frame %u\n", m_rejoinLogAttempt, fromFrame));
}

/* The request carries the frame of the checkpoint the seat loaded in its execution frame, 0 for none, and in
	 its player index the slot it asks the log of, with the attempt above the low byte. */
void ConnectionManager::sendRejoinRequest() {
	NetDestroyPlayerCommandMsg *msg = newInstance(NetDestroyPlayerCommandMsg);
	msg->setNetCommandType(NETCOMMANDTYPE_REJOINREQUEST);
	msg->setPlayerID(m_localSlot);
	msg->setID(GenerateNextCommandID());
	msg->setExecutionFrame(m_rejoinCheckpointFrame);
	// named until the whole log is here: a seat that drops after the first chunk leaves it to be asked again
	const UnsignedInt asked = isRejoinLogComplete() ? MAX_SLOTS : (UnsignedInt)m_rejoinLogSlot;
	msg->setPlayerIndex((asked & 0xFF) | (m_rejoinLogAttempt << 8));
	DEBUG_LOG(("ConnectionManager::sendRejoinRequest - REJOIN slot %d asks to come back, the log from slot %d from frame %u, attempt %u\n",
		m_localSlot, m_rejoinLogSlot, m_rejoinCheckpointFrame, m_rejoinLogAttempt));
	sendLocalCommandDirect(msg, allSlotsBut(m_localSlot));
	msg->detach();
}

/**
 * The packet router takes a dropped seat back.  The frame is the router's next execution frame, as a
 * DestroyPlayer's is, so every seat runs the SEATREJOIN on it.  The seat is told the frame and the room
 * in a packet of its own, sent straight to its address: the router has no connection to it until then.
 * A request for a seat still in the lockstep waits for the drop; the seat keeps asking.
 */
void ConnectionManager::processRejoinRequest(NetCommandMsg *msg) {
	const Int slot = (Int)msg->getPlayerID();
	if ((slot < 0) || (slot >= MAX_SLOTS) || (slot == (Int)m_localSlot) || (TheGameInfo == NULL)) {
		return;
	}
	const GameSlot *gameSlot = TheGameInfo->getConstSlot(slot);
	if ((gameSlot == NULL) || !gameSlot->isHuman()) {
		return;
	}
	/* Only from the seat's own address: online that is the vip match.rejoining gave it, set on every seat
		 before the request can count (OnlineNoteRejoining). */
	if ((m_packetFromAddr != 0) && (m_packetFromAddr != gameSlot->getIP())) {
		DEBUG_LOG(("ConnectionManager::processRejoinRequest - REJOIN slot %d asks from %X, its address is %X; ignored\n",
			slot, m_packetFromAddr, gameSlot->getIP()));
		return;
	}
	// every seat: the one the log is asked of sends it once the room stands on the seat's frame
	const UnsignedInt asked = ((NetDestroyPlayerCommandMsg *)msg)->getPlayerIndex();
	if ((asked & 0xFF) == m_localSlot) {
		const UnsignedInt attempt = asked >> 8;
		m_rejoinLogFor[slot] = TRUE;
		m_rejoinLogFromFrame[slot] = msg->getExecutionFrame();
		m_rejoinLogAttemptAsked[slot] = attempt;
		/* Asked again by a seat already taken back, a later attempt: its checkpoint played out other than
			 recorded and it starts the match again, so the log goes once more, from the frame it names. */
		const UnsignedInt from = m_disconnectManager->seatRejoiningFrom(slot);
		if ((from != 0) && ((Int)attempt > m_rejoinLogAttemptSent[slot]) && (m_connections[slot] != NULL)) {
			m_rejoinLogFor[slot] = FALSE;
			m_rejoinLogAttemptSent[slot] = (Int)attempt;
			m_rejoinLogTo = slot;
			m_rejoinLogAtFrame = from;
			m_rejoinLogToFrom = m_rejoinLogFromFrame[slot];
			m_rejoinLogToAttempt = attempt;
			DEBUG_LOG(("ConnectionManager::processRejoinRequest - REJOIN slot %d asks for its log again from frame %u, attempt %u\n",
				slot, m_rejoinLogToFrom, attempt));
		}
	}
	if (m_localSlot != m_packetRouterSlot) {
		return;
	}
	if (m_forfeitSent[slot]) {
		DEBUG_LOG(("ConnectionManager::processRejoinRequest - REJOIN slot %d asks to come back after its side forfeited; refused\n", slot));
		return;
	}
	if ((m_rejoinFrameFor[slot] == 0) && (m_connections[slot] != NULL)) {
		/* Taken back by a router that dropped before its REJOINROOM got through: the room as it stands, from
			 its successor, for the seat still waiting on it. */
		const UnsignedInt from = m_disconnectManager->seatRejoiningFrom(slot);
		if (from != 0) {
			sendRejoinRoom(slot, from);
			return;
		}
		DEBUG_LOG(("ConnectionManager::processRejoinRequest - REJOIN slot %d asks to come back but is still in the lockstep\n", slot));
		return;
	}
	/* Taken back on F and played past F + 1: the copy that came back has frames in the room, so a copy asking
		 now (it died again) cannot be given F.  It waits for the drop like any silent seat and asks afresh. */
	if ((m_rejoinFrameFor[slot] != 0) && (TheGameLogic->getNetworkFrame() > m_rejoinFrameFor[slot] + 1)) {
		return;
	}

	if (m_rejoinFrameFor[slot] == 0) {
		m_rejoinFrameFor[slot] = TheNetwork->getExecutionFrame() + 1;
		NetDestroyPlayerCommandMsg *seat = newInstance(NetDestroyPlayerCommandMsg);
		seat->setNetCommandType(NETCOMMANDTYPE_SEATREJOIN);
		seat->setExecutionFrame(m_rejoinFrameFor[slot]);
		seat->setPlayerID(m_localSlot);
		seat->setID(GenerateNextCommandID());
		seat->setPlayerIndex(slot);
		DEBUG_LOG(("ConnectionManager::processRejoinRequest - REJOIN slot %d comes back: SEATREJOIN on frame %d, asked on frame %d\n",
			slot, m_rejoinFrameFor[slot], TheGameLogic->getNetworkFrame()));
		sendLocalCommand(seat);
		seat->detach();
	}

	// the frame alone: the room as it takes the seat back follows on F (REJOINROOM, readmitPlayer)
	NetDestroyPlayerCommandMsg *accept = newInstance(NetDestroyPlayerCommandMsg);
	accept->setNetCommandType(NETCOMMANDTYPE_REJOINACCEPT);
	accept->setExecutionFrame(m_rejoinFrameFor[slot]);
	accept->setPlayerID(m_localSlot);
	accept->setID(GenerateNextCommandID());
	accept->setPlayerIndex(0);
	NetCommandRef *ref = NEW_NETCOMMANDREF(accept);
	ref->setRelay(slotBit(slot));
	NetPacket *packet = newInstance(NetPacket);
	packet->init();
	packet->setAddress(gameSlot->getIP(), gameSlot->getPort());
	if (packet->addCommand(ref)) {
		m_transport->queueSend(packet->getAddr(), packet->getPort(), packet->getData(), packet->getLength());
	}
	packet->deleteInstance();
	ref->deleteInstance();
	accept->detach();
}

/**
 * The router's frame.  A later answer with another frame wins until the room has taken the seat back: the
 * router that named the first may have dropped before it, and its successor names a new one.
 */
void ConnectionManager::processRejoinAccept(NetCommandMsg *msg) {
	if (!m_rejoining || m_rejoinRoomTaken || (m_rejoinAccepted && m_rejoinAcceptFrame == msg->getExecutionFrame())) {
		return;
	}
	m_rejoinAccepted = TRUE;
	m_rejoinAcceptFrame = msg->getExecutionFrame();
	DEBUG_LOG(("ConnectionManager::processRejoinAccept - REJOIN router %d takes this seat back on frame %d\n",
		msg->getPlayerID(), m_rejoinAcceptFrame));
}

/// sent by the router as it runs SEATREJOIN: whoever it is then, and whoever plays from the next frame
void ConnectionManager::processRejoinRoom(NetCommandMsg *msg) {
	if (!m_rejoining || m_rejoinRoomTaken) {
		return;
	}
	m_rejoinRoomTaken = TRUE;
	m_rejoinRoomFrame = msg->getExecutionFrame();
	m_rejoinRoomSeats = ((NetDestroyPlayerCommandMsg *)msg)->getPlayerIndex();
	m_rejoinRoomRouter = msg->getPlayerID();
	m_rejoinAccepted = TRUE;
	m_rejoinAcceptFrame = m_rejoinRoomFrame;
	DEBUG_LOG(("ConnectionManager::processRejoinRoom - REJOIN the room took this seat back on frame %d, seats 0x%X, router %d\n",
		m_rejoinRoomFrame, m_rejoinRoomSeats, m_rejoinRoomRouter));
}

/* A REJOINLOG is one chunk of the log: this header, then its bytes.  Chunks end where a frame's commands start,
	 so every frame below the chunk's held count is whole once the chunk is on disk. */
struct RejoinLogChunkHeader
{
	char magic[4];							///< "RJT1"
	UnsignedInt attempt;				///< the ask it answers (askRejoinLogAgain)
	UnsignedInt offset;					///< where its bytes go in the log
	UnsignedInt held;						///< the frames the log holds whole up to its end
	UnsignedInt total;					///< the whole log's length
};
static const char REJOIN_LOG_CHUNK_MAGIC[4] = { 'R', 'J', 'T', '1' };
enum { REJOIN_LOG_CHUNK_BYTES = 48 * 1024 };

/**
 * A chunk of the replay of the seat the log was asked of, written where the feed opens it.  The chunks are
 * written in order, each with the frame count after it in the header, so the feed plays what is whole while
 * the rest is on its way; one that comes ahead of its turn waits here.
 */
void ConnectionManager::processRejoinLog(NetCommandMsg *msg) {
	if (!m_rejoining || ((Int)msg->getPlayerID() != m_rejoinLogSlot) || m_rejoinLogPath.isEmpty()) {
		return;
	}
	NetFileCommandMsg *file = (NetFileCommandMsg *)msg;
	RejoinLogChunkHeader header;
	if (file->getFileLength() < sizeof(header)) {
		return;
	}
	memcpy(&header, file->getFileData(), sizeof(header));
	if (memcmp(header.magic, REJOIN_LOG_CHUNK_MAGIC, sizeof(header.magic)) != 0 || header.attempt != m_rejoinLogAttempt) {
		DEBUG_LOG(("ConnectionManager::processRejoinLog - REJOIN a chunk of attempt %u dropped, this is attempt %u\n", header.attempt, m_rejoinLogAttempt));
		return;
	}
	if (header.offset < m_rejoinLogWritten || m_rejoinLogChunks.count(header.offset) != 0) {
		return;		// a chunk had already
	}
	const char *bytes = (const char *)file->getFileData() + sizeof(header);
	m_rejoinLogChunks[header.offset] = std::make_pair(header.held, std::vector<char>(bytes, bytes + file->getFileLength() - sizeof(header)));
	m_rejoinLogTotal = header.total;

	while (!m_rejoinLogChunks.empty() && m_rejoinLogChunks.begin()->first == m_rejoinLogWritten) {
		const UnsignedInt held = m_rejoinLogChunks.begin()->second.first;
		const std::vector<char> &data = m_rejoinLogChunks.begin()->second.second;
		FILE *out = zh_fopen(m_rejoinLogPath.str(), m_rejoinLogWritten == 0 ? "wb" : "r+b");
		if (out == NULL) {
			DEBUG_LOG(("ConnectionManager::processRejoinLog - REJOIN cannot write '%s'\n", m_rejoinLogPath.str()));
			return;
		}
		fseek(out, (long)m_rejoinLogWritten, SEEK_SET);
		const Bool written = data.empty() || fwrite(&data[0], data.size(), 1, out) == 1;
		// the frame count the feed reads, for the frames whole now
		Bool counted = m_rejoinLogWritten + data.size() > RecorderClass::replayFramesOffset() + sizeof(held)
			&& fseek(out, (long)RecorderClass::replayFramesOffset(), SEEK_SET) == 0 && fwrite(&held, sizeof(held), 1, out) == 1;
		fclose(out);
		if (!written || !counted) {
			DEBUG_LOG(("ConnectionManager::processRejoinLog - REJOIN could not write a chunk to '%s'\n", m_rejoinLogPath.str()));
			return;
		}
		m_rejoinLogWritten += (UnsignedInt)data.size();
		m_rejoinLogArrived = TRUE;
		DEBUG_LOG(("ConnectionManager::processRejoinLog - REJOIN %u of %u bytes of slot %d's replay, frames to %u whole, at %u ms\n",
			m_rejoinLogWritten, m_rejoinLogTotal, m_rejoinLogSlot, held, (UnsignedInt)Clock_Milliseconds()));
		m_rejoinLogChunks.erase(m_rejoinLogChunks.begin());
	}
}

Bool ConnectionManager::getRejoinAccept(UnsignedInt &frame) const {
	frame = m_rejoinAcceptFrame;
	return m_rejoinAccepted;
}

Bool ConnectionManager::getRejoinRoom(UnsignedInt &frame, UnsignedInt &seats, UnsignedInt &router) const {
	frame = m_rejoinRoomFrame;
	seats = m_rejoinRoomSeats;
	router = m_rejoinRoomRouter;
	return m_rejoinRoomTaken;
}

/**
 * The room as the router described it, on the frame this seat joins: a seat that left meanwhile is let go
 * without a word on the screen, the router is the router's own, and the fallback plan is what every seat
 * left of it, the seat coming back at its end (readmitPlayer appends it).
 */
void ConnectionManager::takeRejoinAccept(UnsignedInt seats, UnsignedInt router) {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((i == (Int)m_localSlot) || (seats & (1u << i))) {
			continue;
		}
		if (m_frameData[i] != NULL) {
			m_frameData[i]->deleteInstance();
			m_frameData[i] = NULL;
		}
		if (m_connections[i] != NULL) {
			DEBUG_LOG(("ConnectionManager::takeRejoinAccept - REJOIN slot %d is not in the room any more\n", i));
			m_connections[i]->deleteInstance();
			m_connections[i] = NULL;
			// ponytail: counted away from here, not from its own drop, which only the room saw; the forfeit comes late, never early
			m_absentSince[i] = max(TheGameLogic->getNetworkFrame(), (UnsignedInt)1);
		}
	}
	Int kept = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		const Int slot = (Int)m_packetRouterFallback[i];
		if ((slot >= 0) && (slot < MAX_SLOTS) && (slot != (Int)m_localSlot) && (seats & (1u << slot))) {
			m_packetRouterFallback[kept++] = slot;
		}
	}
	m_packetRouterFallback[kept++] = m_localSlot;
	while (kept < MAX_SLOTS) {
		m_packetRouterFallback[kept++] = -1;
	}
	m_packetRouterSlot = router;
	m_rejoining = FALSE;
	m_rejoinAccepted = FALSE;
	m_rejoinRoomTaken = FALSE;
	DEBUG_LOG(("ConnectionManager::takeRejoinAccept - REJOIN seats 0x%X, router %d\n", seats, router));
}

/**
 * SEATREJOIN, run by every seat on the same frame F.  The seat plays again from fromFrame, F + 1: frame F's
 * commands are already on their way to the logic, so the room's first wait on it is fromFrame, where it
 * stands until the seat has played up to there and sent its frames.  Our own frames from there on go to
 * it now; the queues that hold them have nobody else to give them to, and a resend request covers the rest.
 * Nothing in the logic hears of it: the seat's side stood on the map the whole time.
 */
void ConnectionManager::readmitPlayer(Int slot, UnsignedInt fromFrame) {
	if ((slot < 0) || (slot >= MAX_SLOTS) || (slot == (Int)m_localSlot) || (TheGameInfo == NULL)) {
		return;
	}
	GameSlot *gameSlot = TheGameInfo->getSlot(slot);
	if ((gameSlot == NULL) || !gameSlot->isHuman()) {
		return;
	}
	/* What a seat that left by the quit menu leaves behind goes when its queue empties or on its quit frame,
		 which differ from seat to seat; every seat starts it afresh here alike. */
	if (m_frameData[slot] != NULL) {
		m_frameData[slot]->deleteInstance();
		m_frameData[slot] = NULL;
	}
	if (m_connections[slot] != NULL) {
		DEBUG_LOG(("ConnectionManager::readmitPlayer - REJOIN slot %d still had a connection, made again\n", slot));
		m_connections[slot]->deleteInstance();
		m_connections[slot] = NULL;
	}

	m_connections[slot] = newInstance(Connection)();
	m_connections[slot]->init();
	m_connections[slot]->attachTransport(m_transport);
	m_connections[slot]->setUser(newInstance(User)(gameSlot->getName(), gameSlot->getIP(), gameSlot->getPort()));
	m_frameData[slot] = newInstance(FrameDataManager)(FALSE);
	m_frameData[slot]->init();
	m_frameData[slot]->reset();
	m_lastHeardFrom[slot] = Clock_Milliseconds();
	m_lostShown[slot] = FALSE;
	m_fpsAverages[slot] = -1;
	m_latencyAverages[slot] = 0.0;
	m_latencyJitters[slot] = 0.0;

	// to the end of the fallback plan, out of wherever it still stood, and the plan cut to the seats playing,
	// as takeRejoinAccept builds it on the seat coming back
	Int end = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		const Int entry = (Int)m_packetRouterFallback[i];
		if ((entry >= 0) && (entry < MAX_SLOTS) && (entry != slot) && ((entry == (Int)m_localSlot) || (m_connections[entry] != NULL))) {
			m_packetRouterFallback[end++] = entry;
		}
	}
	if (end < MAX_SLOTS) {
		m_packetRouterFallback[end++] = slot;
	}
	while (end < MAX_SLOTS) {
		m_packetRouterFallback[end++] = -1;
	}

	gameSlot->markAsReconnected();
	m_absentSince[slot] = 0;
	m_disconnectManager->seatRejoining(slot, fromFrame, this);
	DEBUG_LOG(("ConnectionManager::readmitPlayer - REJOIN slot %d is back in the lockstep from frame %d, on frame %d\n", slot, fromFrame, TheGameLogic->getNetworkFrame()));
	sendFrameDataToPlayer(slot, fromFrame);

	/* The router tells the seat the room as it stands now, on F: a seat that dropped between its answer and
		 F is not in it, and the router may be another than the one that answered. */
	if (m_localSlot == m_packetRouterSlot) {
		sendRejoinRoom(slot, fromFrame);
	}
	if (m_rejoinLogFor[slot]) {
		m_rejoinLogFor[slot] = FALSE;
		m_rejoinLogTo = slot;
		m_rejoinLogAtFrame = fromFrame;
		m_rejoinLogToFrom = m_rejoinLogFromFrame[slot];
		m_rejoinLogToAttempt = m_rejoinLogAttemptAsked[slot];
		m_rejoinLogAttemptSent[slot] = (Int)m_rejoinLogAttemptAsked[slot];
	}
}

/// REJOINROOM: the seats in the lockstep, this router, and the frame the seat was taken back on
void ConnectionManager::sendRejoinRoom(Int slot, UnsignedInt fromFrame) {
	UnsignedInt seats = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((i == (Int)m_localSlot) || ((m_frameData[i] != NULL) && !m_frameData[i]->getIsQuitting())) {
			seats |= (1u << i);
		}
	}
	NetDestroyPlayerCommandMsg *room = newInstance(NetDestroyPlayerCommandMsg);
	room->setNetCommandType(NETCOMMANDTYPE_REJOINROOM);
	room->setExecutionFrame(fromFrame - 1);
	room->setPlayerID(m_localSlot);
	room->setID(GenerateNextCommandID());
	room->setPlayerIndex(seats);
	sendLocalCommandDirect(room, slotBit(slot));
	room->detach();
}

/**
 * Our replay to the seat coming back, once our logic stands on the first frame it plays: every frame it
 * has to play is in the file then, and we write no more until it has joined.  A seat that loaded its own
 * checkpoint gets the header and the frames from that checkpoint on, the rest the whole file.  It goes in
 * chunks cut where a frame starts, each a command of its own split into wrapper pieces like a map transfer
 * and acked piece by piece, so the seat plays the first while the others are on their way.
 */
void ConnectionManager::sendPendingRejoinLog() {
	if ((m_rejoinLogTo < 0) || (TheGameLogic->getNetworkFrame() < m_rejoinLogAtFrame)) {
		return;
	}
	const Int to = m_rejoinLogTo;
	m_rejoinLogTo = -1;
	if ((m_connections[to] == NULL) || m_connections[to]->isQuitting()) {
		return;
	}
	std::vector<char> bytes;
	UnsignedInt headerBytes = 0;
	UnsignedInt held = 0;
	std::vector<RecorderClass::FrameStart> starts;
	if (!TheRecorder->buildRejoinTail(m_rejoinLogToFrom, bytes, headerBytes, starts, held) || bytes.size() <= headerBytes) {
		DEBUG_LOG(("ConnectionManager::sendPendingRejoinLog - REJOIN no replay to send slot %d ('%s')\n", to, TheRecorder->getRecordingPath().str()));
		return;
	}

	Int chunks = 0;
	UnsignedInt begin = 0;
	size_t next = 0;		// the first frame start past begin
	while (begin < bytes.size()) {
		// the chunk ends on the last frame start that fits, or on the first one past begin when none does
		while (next < starts.size() && starts[next].offset <= begin) {
			++next;
		}
		size_t end = next;
		while (end + 1 < starts.size() && starts[end + 1].offset <= begin + REJOIN_LOG_CHUNK_BYTES) {
			++end;
		}
		UnsignedInt stop = (UnsignedInt)bytes.size();
		UnsignedInt chunkHeld = held;
		if (end < starts.size() && bytes.size() > begin + REJOIN_LOG_CHUNK_BYTES) {
			stop = starts[end].offset;
			chunkHeld = starts[end].frame;
		}
		if (begin == 0) {
			memcpy(&bytes[RecorderClass::replayFramesOffset()], &chunkHeld, sizeof(chunkHeld));
		}

		RejoinLogChunkHeader header;
		memcpy(header.magic, REJOIN_LOG_CHUNK_MAGIC, sizeof(header.magic));
		header.attempt = m_rejoinLogToAttempt;
		header.offset = begin;
		header.held = chunkHeld;
		header.total = (UnsignedInt)bytes.size();
		std::vector<UnsignedByte> chunk(sizeof(header) + (stop - begin));
		memcpy(&chunk[0], &header, sizeof(header));
		memcpy(&chunk[sizeof(header)], &bytes[begin], stop - begin);

		NetFileCommandMsg *log = newInstance(NetFileCommandMsg);
		log->setNetCommandType(NETCOMMANDTYPE_REJOINLOG);
		log->setPlayerID(m_localSlot);
		log->setID(GenerateNextCommandID());
		log->setPortableFilename("rejoin.rep");
		log->setFileData(&chunk[0], (UnsignedInt)chunk.size());
		sendLocalCommandDirect(log, slotBit(to));
		log->detach();
		++chunks;
		begin = stop;
	}
	DEBUG_LOG(("ConnectionManager::sendPendingRejoinLog - REJOIN %u bytes of our replay, frames %u to %u, to slot %d in %d chunks on frame %d, attempt %u\n",
		(UnsignedInt)bytes.size(), m_rejoinLogToFrom, held, to, chunks, TheGameLogic->getNetworkFrame(), m_rejoinLogToAttempt));
}

/// DestroyPlayer for a seat that forfeits, as the drop of a seat voted out sends it
void ConnectionManager::sendPlayerForfeit(Int slot) {
	NetDestroyPlayerCommandMsg *netmsg = newInstance(NetDestroyPlayerCommandMsg);
	netmsg->setExecutionFrame(TheNetwork->getExecutionFrame() + 1);
	netmsg->setPlayerID(m_localSlot);
	netmsg->setID(GenerateNextCommandID());
	netmsg->setPlayerIndex(slot);
	DEBUG_LOG(("ConnectionManager::sendPlayerForfeit - FORFEIT slot %d, away since frame %d, DestroyPlayer for frame %d on frame %d\n",
		slot, m_absentSince[slot], netmsg->getExecutionFrame(), TheGameLogic->getNetworkFrame()));
	sendLocalCommand(netmsg);
	netmsg->detach();
}

/// the network slots that drive a Player: its own slot, or every seat of a shared one (Captain, co-op)
static Int slotsDriving(const Player *player, Int slots[MAX_SLOTS]) {
	Int count = 0;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		if ((ThePlayerList->getSlotPlayer(slot) == player) ||
				((ThePlayerList->getSlotPlayer(slot) == NULL) && (ThePlayerList->getSlotIndex(player->getPlayerIndex()) == slot))) {
			slots[count++] = slot;
		}
	}
	return count;
}

/**
 * A seat that left the lockstep keeps its side, idle (DisconnectManager::updateDisconnectStatus).  Once
 * every enemy of a seat still playing has been away FORFEIT_FRAMES, the seats away lose: the router sends
 * their DestroyPlayer, a frame-synchronized command, so every seat, the replay and a seat coming back later
 * play it on the same frame, and the match is decided the usual way.  A seat that comes back first stops
 * the count (readmitPlayer), and one asking to come back stays (m_rejoinFrameFor).  Every seat still
 * playing shows the count down on its own screen.
 */
void ConnectionManager::updateAbsentSeats() {
	const UnsignedInt FORFEIT_FRAMES = 5 * 60 * LOGICFRAMES_PER_SECOND;
	const UnsignedInt frame = TheGameLogic->getNetworkFrame();
	Int shownSeconds = -1;
	UnicodeString shownName;
	for (Int p = 0; p < MAX_SLOTS; ++p) {
		if ((p != (Int)m_localSlot) && ((m_connections[p] == NULL) || m_connections[p]->isQuitting())) {
			continue;
		}
		AsciiString name;
		name.format("player%d", p);
		Player *present = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(name));
		if ((present == NULL) || !present->isPlayerActive()) {
			continue;
		}
		Bool anyEnemy = FALSE;
		Bool allAway = TRUE;
		UnsignedInt latest = 0;
		Int awaySlot = -1;
		for (Int i = 0; (i < ThePlayerList->getPlayerCount()) && allAway; ++i) {
			Player *other = ThePlayerList->getNthPlayer(i);
			if ((other == NULL) || (other == present) || !other->isPlayableSide() || !other->isPlayerActive() ||
					(present->getRelationship(other->getDefaultTeam()) != ENEMIES)) {
				continue;
			}
			anyEnemy = TRUE;
			// a Captain team is away only when every one of its seats is
			Int slots[MAX_SLOTS];
			const Int slotCount = slotsDriving(other, slots);
			for (Int s = 0; s < slotCount; ++s) {
				const Int slot = slots[s];
				if ((m_absentSince[slot] == 0) || (m_rejoinFrameFor[slot] != 0)) {
					allAway = FALSE;
					break;
				}
				latest = max(latest, m_absentSince[slot]);
				awaySlot = slot;
			}
			if (slotCount == 0) {
				allAway = FALSE;
			}
		}
		if (!anyEnemy || !allAway) {
			continue;
		}

		const UnsignedInt due = latest + FORFEIT_FRAMES;
		if (frame >= due) {
			if (m_localSlot == m_packetRouterSlot) {
				for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i) {
					Player *other = ThePlayerList->getNthPlayer(i);
					if ((other == NULL) || (other == present) || !other->isPlayableSide() || !other->isPlayerActive() ||
							(present->getRelationship(other->getDefaultTeam()) != ENEMIES)) {
						continue;
					}
					Int slots[MAX_SLOTS];
					const Int slotCount = slotsDriving(other, slots);
					for (Int s = 0; s < slotCount; ++s) {
						if (!m_forfeitSent[slots[s]]) {
							m_forfeitSent[slots[s]] = TRUE;
							sendPlayerForfeit(slots[s]);
						}
					}
				}
			}
		} else if (p == (Int)m_localSlot) {
			shownSeconds = (Int)((due - frame + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
			if ((awaySlot >= 0) && (TheGameInfo != NULL) && (TheGameInfo->getConstSlot(awaySlot) != NULL)) {
				shownName = TheGameInfo->getConstSlot(awaySlot)->getName();
			}
		}
	}

	// the notice: each whole minute, then at 30 and 10 seconds
	if (shownSeconds < 0) {
		m_awayNoticeSeconds = -1;
		return;
	}
	const Bool due = (m_awayNoticeSeconds < 0) || ((shownSeconds % 60 == 0) && (shownSeconds != m_awayNoticeSeconds)) ||
		((shownSeconds == 30 || shownSeconds == 10) && (shownSeconds != m_awayNoticeSeconds));
	if (due) {
		m_awayNoticeSeconds = shownSeconds;
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:RejoinAwayForfeit"), shownName.str(), shownSeconds / 60, shownSeconds % 60);
		TheInGameUI->message(UnicodeString(u"%ls"), text.str());
	}
}

/**
 * ConnectionManager::doRelay()
 * Takes what the transport received, breaks it into commands, acks and processes each one.  Nothing
 * is passed on any more: every player sends each of its commands to every other player itself.
 */
void ConnectionManager::doRelay() {
	NetPacket *packet = NULL;

	for (Int i = 0; i < MAX_MESSAGES; ++i) {
		if (m_transport->m_inBuffer[i].length != 0) {
			// This transport buffer has yet to be processed.

			// make a NetPacket out of this data so it can be broken up into individual commands.
			packet = newInstance(NetPacket)(&(m_transport->m_inBuffer[i]));

			//DEBUG_LOG(("ConnectionManager::doRelay() - got a packet with %d commands\n", packet->getNumCommands()));
			//LOGBUFFER( packet->getData(), packet->getLength() );

			// Get the command list from the packet.
			NetCommandList *cmdList = packet->getCommandList();
			NetCommandRef *cmd = cmdList->getFirstMessage();

			/* Who put this packet on the wire, as opposed to who wrote the commands in it.  An ack has
				 to reach the queue that keeps resending the copy, and that queue is the sender's.  A
				 router that remapped the sender's port still leaves its address, so when exactly one
				 connection has that address it is the sender.  Otherwise it stays MAX_SLOTS: ackCommand
				 then acks each command's author, and nobody is counted as heard from. */
			UnsignedInt senderSlot = MAX_SLOTS;
			UnsignedInt addressSlot = MAX_SLOTS;
			Int addressMatches = 0;
			Bool exactSender = FALSE;	// address and port both: only then is the author check below fair
			for (Int s = 0; s < MAX_SLOTS; ++s) {
				if ((m_connections[s] == NULL) || (m_connections[s]->getUser()->GetIPAddr() != m_transport->m_inBuffer[i].addr)) {
					continue;
				}
				if (m_connections[s]->getUser()->GetPort() == m_transport->m_inBuffer[i].port) {
					senderSlot = s;
					exactSender = TRUE;
					break;
				}
				addressSlot = s;
				++addressMatches;
			}
			if ((senderSlot == MAX_SLOTS) && (addressMatches == 1)) {
				senderSlot = addressSlot;
			}
			if (senderSlot == MAX_SLOTS) {
				static Bool s_reportedUnknownSender = FALSE;
				if (!s_reportedUnknownSender) {
					s_reportedUnknownSender = TRUE;
					DEBUG_LOG(("ConnectionManager::doRelay - a packet from %X:%d matches no player, acking its commands to their authors\n",
						m_transport->m_inBuffer[i].addr, m_transport->m_inBuffer[i].port));
				}
			}

			// Iterate through the commands in this packet and send them to the proper connections.
			while (cmd != NULL) {
				//DEBUG_LOG(("ConnectionManager::doRelay() - Looking at a command of type %s\n",
					//GetAsciiNetCommandType(cmd->getCommand()->getNetCommandType()).str()));

				/* Note that we have heard from whoever put this on the wire.  Any command will do - the
					 point is only that the player still exists.  See StallJudgement.h.  Not the authors: a
					 resend answer carries other slots' commands, and those prove nothing about them, so a
					 packet whose sender is unknown counts for nobody. */
				if (senderSlot < MAX_SLOTS) {
					m_lastHeardFrom[senderSlot] = Clock_Milliseconds();
				}

				/* Only our own bit: a relay mask naming anyone else is a peer asking us to forward for it,
					 and nobody forwards for anybody. */
				cmd->setRelay(cmd->getRelay() & slotBit(m_localSlot));

				/* Coming back, the frames on the wire are far ahead of the one played here: left unacked,
					 they wait in their senders' queues until this seat joins on the frame they belong to. */
				/* A wrapper's pieces are acked as ever, since the log comes in them: a frame-synchronized command
					 put back together from pieces while coming back is lost, and the frame's resend request after
					 the join brings it again. */
				if (m_rejoining && IsCommandSynchronized(cmd->getCommand()->getNetCommandType())) {
					cmd = cmd->getNext();
					continue;
				}

				/* The sender has to be the author.  A frame resend answer (sendSlotFrameToPlayer, a rejoin's
					 readmitPlayer included) carries other seats' frame-synchronized commands and frame infos, and a
					 big one of them goes in wrapper pieces under its author's id, so those may come from anybody
					 in the room; nothing else may, and nobody ever sends us our own commands.  Judged only on an
					 exact address and port: the address-only guess (a remapped port) would pin a rejoiner's
					 REJOINREQUEST, from a seat with no connection yet, on another player behind the same address
					 and drop it.  Anything else is judged by nobody, as before. */
				if (exactSender && (senderSlot < MAX_SLOTS)) {
					NetCommandMsg *carried = cmd->getCommand();
					const UnsignedInt author = carried->getPlayerID();
					const NetCommandType type = carried->getNetCommandType();
					const Bool mayBeAnotherSeats = IsCommandSynchronized(type) || (type == NETCOMMANDTYPE_WRAPPER);
					if ((author != senderSlot) && ((author == m_localSlot) || !mayBeAnotherSeats)) {
						static Int s_reportedForgedAuthor = 0;
						if (s_reportedForgedAuthor < 8) {
							++s_reportedForgedAuthor;
							DEBUG_LOG(("ConnectionManager::doRelay - player %d sent a %s under player %d's id, dropped\n",
								senderSlot, GetAsciiNetCommandType(type).str(), author));
						}
						cmd = cmd->getNext();
						continue;
					}
				}

				if (CommandRequiresAck(cmd->getCommand())) {
					ackCommand(cmd, m_localSlot, senderSlot);
				}
				m_packetFromAddr = m_transport->m_inBuffer[i].addr;
				if (!processNetCommand(cmd)) {
					sendRemoteCommand(cmd);
				}
				m_packetFromAddr = 0;
				cmd = cmd->getNext();
			}

			// Delete this packet since we won't be needing it anymore.
			packet->deleteInstance();
			packet = NULL;

			cmdList->deleteInstance();
			cmdList = NULL;

			// signal that this has been processed.
			m_transport->m_inBuffer[i].length = 0;
		}
	}

	NetCommandList *cmdList = m_netCommandWrapperList->getReadyCommands();
	NetCommandRef *cmd = cmdList->getFirstMessage();
	while (cmd != NULL) {
		cmd->setRelay(cmd->getRelay() & slotBit(m_localSlot));
		if (m_rejoining && IsCommandSynchronized(cmd->getCommand()->getNetCommandType())) {
			cmd = cmd->getNext();
			continue;
		}
		if (CommandRequiresAck(cmd->getCommand())) {
			ackCommand(cmd, m_localSlot);
		}
		if (!processNetCommand(cmd)) {
			sendRemoteCommand(cmd);
		}
		cmd = cmd->getNext();
	}

	// Delete this packet since we won't be needing it anymore.
	packet->deleteInstance();
	packet = NULL;

	cmdList->deleteInstance();
	cmdList = NULL;
}

/**
 * This is where the non-synchronized network commands should be processed.
 * Return TRUE when nothing more is to be done with the command, FALSE to hand it to
 * sendRemoteCommand, which files it in its author's frame data.
 */
Bool ConnectionManager::processNetCommand(NetCommandRef *ref) {
	NetCommandMsg *msg = ref->getCommand();

	if ((msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE1) ||
			(msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE2) ||
			(msg->getNetCommandType() == NETCOMMANDTYPE_ACKBOTH)) {

		processAck(msg);
		return FALSE;
	}

	// from a seat that left the lockstep, so before the test that ignores such a seat
	if (msg->getNetCommandType() == NETCOMMANDTYPE_REJOINREQUEST) {
		processRejoinRequest(msg);
		return TRUE;
	}
	if (msg->getNetCommandType() == NETCOMMANDTYPE_REJOINACCEPT) {
		processRejoinAccept(msg);
		return TRUE;
	}
	if (msg->getNetCommandType() == NETCOMMANDTYPE_REJOINROOM) {
		processRejoinRoom(msg);
		return TRUE;
	}
	if (msg->getNetCommandType() == NETCOMMANDTYPE_REJOINLOG) {
		processRejoinLog(msg);
		return TRUE;
	}

	if ((m_connections[msg->getPlayerID()] == NULL) && (msg->getPlayerID() != m_localSlot)) {
		// if this is from a player that is no longer in the game, then ignore them.
		return TRUE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_WRAPPER) {
		processWrapper(ref); // need to send the NetCommandRef since we have to construct the relay for the wrapped command.
		return FALSE;
	}

	if ((msg->getPlayerID() >= 0) && (msg->getPlayerID() < MAX_SLOTS) && (msg->getPlayerID() != m_localSlot)) {
		if (m_connections[msg->getPlayerID()] == NULL) {
			return TRUE;
		}
	}

	// Don't allow an out of date command to be sent through.
	// Its unnecessary traffic and it could cause problems.
	//
	// This was a fix for a command count bug where a command would be
	// executed, then a command for that old frame would be added to the
	// FrameData for that frame + 256, and would screw up the command count.

	if (IsCommandSynchronized(msg->getNetCommandType())) {
		if (ref->getCommand()->getExecutionFrame() < TheGameLogic->getNetworkFrame()) {
			return TRUE;
		}
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_FRAMEINFO) {
		processFrameInfo((NetFrameCommandMsg *)msg);

		// The count is stored; clearing our bit keeps sendRemoteCommand from filing the frame info
		// itself as a command, while it still measures the arrival cushion.
		ref->setRelay(ref->getRelay() & allSlotsBut(m_localSlot));
		return FALSE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_PROGRESS)
	{
		//DEBUG_LOG(("ConnectionManager::processNetCommand - got a progress net command from player %d\n", msg->getPlayerID()));
		processProgress((NetProgressCommandMsg *) msg);
		return TRUE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_TIMEOUTSTART)
	{
		DEBUG_LOG(("ConnectionManager::processNetCommand - got a TimeOut GameStart net command from player %d\n", msg->getPlayerID()));
		processTimeOutGameStart(msg);
		return FALSE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_RUNAHEADMETRICS) {
		processRunAheadMetrics((NetRunAheadMetricsCommandMsg *)msg);
		return TRUE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_KEEPALIVE) {
		return TRUE;
	}

	if ((msg->getNetCommandType() > NETCOMMANDTYPE_DISCONNECTSTART) && (msg->getNetCommandType() < NETCOMMANDTYPE_DISCONNECTEND)) {
		m_disconnectManager->processDisconnectCommand(ref, this);
		return TRUE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_DISCONNECTCHAT) {
		processDisconnectChat((NetDisconnectChatCommandMsg *)msg);
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_LOADCOMPLETE)
	{
		DEBUG_LOG(("ConnectionManager::processNetCommand - got a Load Complete net command from player %d\n", msg->getPlayerID()));
		processLoadComplete(msg);
		return FALSE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_CHAT) {
		processChat((NetChatCommandMsg *)msg);
		return FALSE;
	}

	// drawn on arrival and never relayed: every command goes straight to each player
	if (msg->getNetCommandType() == NETCOMMANDTYPE_ALLYVIEW) {
		processAllyView((NetAllyViewCommandMsg *)msg);
		return TRUE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_FILE) {
		processFile((NetFileCommandMsg *)msg);
		return FALSE;
	} 

	if (msg->getNetCommandType() == NETCOMMANDTYPE_FILEANNOUNCE) {
		processFileAnnounce((NetFileAnnounceCommandMsg *)msg);
		return FALSE;
	} 

	if (msg->getNetCommandType() == NETCOMMANDTYPE_FILEPROGRESS) {
		processFileProgress((NetFileProgressCommandMsg *)msg);
		return FALSE;
	}

	if (msg->getNetCommandType() == NETCOMMANDTYPE_FRAMERESENDREQUEST) {
		processFrameResendRequest((NetFrameResendRequestCommandMsg *)msg);
		return TRUE;
	}

	return FALSE;
}

void ConnectionManager::processFrameResendRequest(NetFrameResendRequestCommandMsg *msg) {
	// first make sure this is a valid slot
	Int playerID = msg->getPlayerID();
	if ((playerID < 0) || (playerID >= MAX_SLOTS)) {	
		return;
	}

	// make sure this player is still in our game.
	if ((m_connections[playerID] == NULL) || (m_connections[playerID]->isQuitting() == TRUE)) {
		return;
	}

	sendFrameDataToPlayer(playerID, msg->getFrameToResend());
}

/**
 * We have received a wrapper for a command too big to fit in a packet.
 */
void ConnectionManager::processWrapper(NetCommandRef *ref) 
{
	NetWrapperCommandMsg *wrapperMsg = (NetWrapperCommandMsg *)(ref->getCommand());
	UnsignedShort commandID = wrapperMsg->getWrappedCommandID();
	DEBUG_LOG(("ConnectionManager::processWrapper() - wrapped commandID is %d, commandID is %d\n",
		commandID, wrapperMsg->getID()));
	Int origProgress = 0;
	FileCommandMap::iterator fcIt = s_fileCommandMap.find(commandID);
	if (fcIt != s_fileCommandMap.end())
	{
		origProgress = s_fileProgressMap[m_localSlot][commandID];
	}
	DEBUG_LOG(("ConnectionManager::processWrapper() - origProgress[%d] == %d for command %d\n",
		m_localSlot, origProgress, commandID));

	m_netCommandWrapperList->processWrapper(ref);

	if (fcIt != s_fileCommandMap.end())
	{
		Int newProgress = m_netCommandWrapperList->getPercentComplete(commandID);
		DEBUG_LOG(("ConnectionManager::processWrapper() - newProgress[%d] == %d for command %d\n",
			m_localSlot, newProgress, commandID));
		if (newProgress > origProgress && newProgress < 100)
		{
			DEBUG_LOG(("ConnectionManager::processWrapper() - sending a NetFileProgressCommandMsg\n"));
			s_fileProgressMap[m_localSlot][commandID] = newProgress;

			SlotMask progressMask = allSlotsBut(m_localSlot);
			NetFileProgressCommandMsg *msg = newInstance(NetFileProgressCommandMsg);
			msg->setPlayerID(m_localSlot);
			msg->setID(0);
			if (DoesCommandRequireACommandID(msg->getNetCommandType()))
			{
				msg->setID(GenerateNextCommandID());
			}
			msg->setFileID(commandID);
			msg->setProgress(newProgress);
			sendLocalCommand(msg, progressMask);
			processFileProgress(msg);
			msg->detach();
		}
	}
}

/**
 * A client has sent us their run ahead metrics, lets store them away for future calculations.
 */
void ConnectionManager::processRunAheadMetrics(NetRunAheadMetricsCommandMsg *msg) 
{
	UnsignedInt player = msg->getPlayerID();
	if ((player >= 0) && (player < MAX_SLOTS) && (isPlayerConnected(player))) {
		// a figure off the wire, and the router sizes everyone's run-ahead on it: held to what a link can be
		m_latencyAverages[player] = sanitizeLatencySample(msg->getAverageLatency(), MAX_PLAUSIBLE_LATENCY_SECONDS);
		m_latencyJitters[player] = sanitizeLatencySample(msg->getLatencyJitter(), MAX_PLAUSIBLE_JITTER_SECONDS);
		m_fpsAverages[player] = msg->getAverageFps();
		//DEBUG_LOG(("ConnectionManager::processRunAheadMetrics - player %d, fps = %d, latency = %f\n", player, msg->getAverageFps(), msg->getAverageLatency()));
		if (m_fpsAverages[player] > ConvertRetailFramesWall(100)) {
			// limit the reported frame rate average to 100 retail frames.  This is done because if a
			// user alt-tab's out of the game their frame rate climbs to in the neighborhood of
			// 300, that was deemed "ugly" by the powers that be.
			m_fpsAverages[player] = ConvertRetailFramesWall(100);
		}
	}
}

void ConnectionManager::processDisconnectChat(NetDisconnectChatCommandMsg *msg) 
{
	UnicodeString unitext;
	UnicodeString name;
	UnsignedByte playerID = msg->getPlayerID();
	if (playerID == m_localSlot) {
		name = m_localUser->GetName();
	} else if (isPlayerConnected(playerID)) {
		name = m_connections[playerID]->getUser()->GetName();
	}
	unitext.format(u"[%ls] %ls", name.str(), msg->getText().str());
//	DEBUG_LOG(("ConnectionManager::processDisconnectChat - got message from player %d, message is %ls\n", playerID, unitext.str()));
	TheDisconnectMenu->showChat(unitext); // <-- need to implement this
}

void ConnectionManager::processChat(NetChatCommandMsg *msg) 
{
	UnicodeString unitext;
	UnicodeString name;
	UnsignedByte playerID = msg->getPlayerID();
	// From the wire, and used below to index m_connections and to ask TheGameInfo for a slot.
	if (playerID >= MAX_SLOTS) {
		return;
	}
	//DEBUG_LOG(("processChat(): playerID = %d\n", playerID));
	if (playerID == m_localSlot) {
		name = m_localUser->GetName();
		//DEBUG_LOG(("connection is NULL, using %ls\n", name.str()));
	} else if (((m_connections[playerID] != NULL) && (m_connections[playerID]->isQuitting() == FALSE))) {
		name = m_connections[playerID]->getUser()->GetName();
		//DEBUG_LOG(("connection is non-NULL, using %ls\n", name.str()));
	}
	unitext.format(u"[%ls] %ls", name.str(), msg->getText().str());
//	DEBUG_LOG(("ConnectionManager::processChat - got message from player %d (mask %8.8X), message is %ls\n", playerID, msg->getPlayerMask(), unitext.str()));
	
	AsciiString playerName;
	playerName.format("player%d", msg->getPlayerID());
	Player *player = ThePlayerList->findPlayerWithNameKey( TheNameKeyGenerator->nameToKey( playerName ) );
	if (!player)
	{
		TheInGameUI->message(UnicodeString(u"%ls"), unitext.str());
		return;
	}
	
	Bool fromObserver = !player->isPlayerActive();
	Bool amIObserver = !ThePlayerList->getLocalPlayer()->isPlayerActive();
	Bool canSeeChat = amIObserver || !fromObserver && !TheGameInfo->getConstSlot(playerID)->isMuted();
	
	if ( (slotBit(m_localSlot) & msg->getPlayerMask() ) && canSeeChat  )
	{
		// a player still in the match whom the line was not sent to: it went to his allies.  A watcher's goes to
		// everyone and is hidden above
		Bool toAllies = FALSE;
		for (Int slot = 0; slot < MAX_SLOTS; ++slot)
		{
			if (TheGameInfo->getConstSlot(slot)->isHuman() && !(msg->getPlayerMask() & slotBit(slot)))
				toAllies = !fromObserver;
		}
		TheInGameUI->chatMessage(player, msg->getText(), toAllies);

		// feedback for received chat messages in-game
		AudioEventRTS audioEvent("GUICommunicatorIncoming");
		TheAudio->addAudioEvent(&audioEvent);
	}
}

void ConnectionManager::processFile(NetFileCommandMsg *msg) 
{
#ifdef _INTERNAL
	UnicodeString log;
	log.format(u"Saw file transfer: '%hs' of %d bytes from %d", msg->getPortableFilename().str(), msg->getFileLength(), msg->getPlayerID());
	DEBUG_LOG(("%s\n", WideCharAsUtf8( log.str() ).str()));
#endif

	AsciiString realFileName = msg->getRealFilename();

	// Only the host sends map files, and only after announcing each one to the players who need it
	// (FileTransfer.cpp).  A file nobody announced, under another name, or for somebody else, is a
	// peer writing to our disk on its own say-so.
	FileCommandMap::iterator announced = s_fileCommandMap.find(msg->getID());
	FileMaskMap::iterator recipients = s_fileRecipientMaskMap.find(msg->getID());
	if (msg->getPlayerID() != 0 || announced == s_fileCommandMap.end() || announced->second != realFileName ||
			recipients == s_fileRecipientMaskMap.end() || (recipients->second & slotBit(m_localSlot)) == 0)
	{
		DEBUG_LOG(("ConnectionManager::processFile - '%s' from player %d was never announced to us, dropped\n",
			realFileName.str(), msg->getPlayerID()));
		return;
	}

	if (!IsSafeTransferPath(msg->getPortableFilename()) || !IsSafeTransferPath(realFileName))
	{
		DEBUG_LOG(("ConnectionManager::processFile - refused '%s'\n", realFileName.str()));
		return;
	}

	if (TheFileSystem->doesFileExist(realFileName.str()))
	{
		DEBUG_LOG(("File exists already!\n"));
		//return;
	}

	UnsignedByte *buf = msg->getFileData();
	Int len = msg->getFileLength();

	// uncompress Targas
#ifdef COMPRESS_TARGAS
	Bool deleteBuf = FALSE;
	if (msg->getFilename().endsWith(".tga") && CompressionManager::isDataCompressed(buf, len))
	{
		Int uncompLen = CompressionManager::getUncompressedSize(buf, len);
		UnsignedByte *uncompBuffer = NEW UnsignedByte[uncompLen];
		Int actualLen = CompressionManager::decompressData(buf, len, uncompBuffer, uncompLen);
		if (actualLen == uncompLen)
		{
			DEBUG_LOG(("Uncompressed Targa after map transfer\n"));
			deleteBuf = TRUE;
			buf = uncompBuffer;
			len = uncompLen;
		}
		else
		{
			DEBUG_LOG(("Failed to uncompress Targa after map transfer\n"));
			delete[] uncompBuffer; // failed to decompress, so just use the source
		}
	}
#endif // COMPRESS_TARGAS

	// the bytes are still in memory here, so check them before any of them reach the disk
	if (!IsValidTransferFileContent(realFileName, buf, (UnsignedInt)len))
	{
		DEBUG_LOG(("ConnectionManager::processFile - '%s' is not what it says it is, dropped\n",
			realFileName.str()));
#ifdef COMPRESS_TARGAS
		if (deleteBuf)
		{
			delete[] buf;
			buf = NULL;
		}
#endif // COMPRESS_TARGAS
		return;
	}

	File *fp = TheFileSystem->openFile(realFileName.str(), File::CREATE | File::BINARY | File::WRITE);
	if (fp)
	{
		fp->write(buf, len);
		fp->close();
		fp = NULL;
		DEBUG_LOG(("Wrote %d bytes to file %s!\n",len,realFileName.str()));

	}
	else
	{
		DEBUG_LOG(("Cannot open file! '%s' could not be created (errno %d)\n", realFileName.str(), errno));
	}

	DEBUG_LOG(("ConnectionManager::processFile() - sending a NetFileProgressCommandMsg\n"));
	
	Int commandID = msg->getID();
	Int newProgress = 100;

	s_fileProgressMap[m_localSlot][commandID] = newProgress;

	SlotMask progressMask = allSlotsBut(m_localSlot);
	NetFileProgressCommandMsg *progressMsg = newInstance(NetFileProgressCommandMsg);
	progressMsg->setPlayerID(m_localSlot);
	progressMsg->setID(0);
	if (DoesCommandRequireACommandID(progressMsg->getNetCommandType()))
	{
		progressMsg->setID(GenerateNextCommandID());
	}
	progressMsg->setFileID(commandID);
	progressMsg->setProgress(newProgress);
	sendLocalCommand(progressMsg, progressMask);
	processFileProgress(progressMsg);
	progressMsg->detach();

#ifdef COMPRESS_TARGAS
	if (deleteBuf)
	{
		delete[] buf;
		buf = NULL;
	}
#endif // COMPRESS_TARGAS
}

void ConnectionManager::processFileAnnounce(NetFileAnnounceCommandMsg *msg) 
{
	DEBUG_LOG(("ConnectionManager::processFileAnnounce() - expecting '%s' (%s) in command %d\n", msg->getPortableFilename().str(), msg->getRealFilename().str(), msg->getFileID()));
	// the host (slot 0) is the one who transfers maps; an announce from anyone else would let
	// processFile accept a file the host never sent
	if (msg->getPlayerID() != 0) {
		DEBUG_LOG(("ConnectionManager::processFileAnnounce() - player %d is not the host, ignored\n", msg->getPlayerID()));
		return;
	}
	s_fileCommandMap[msg->getFileID()] = msg->getRealFilename();
	s_fileRecipientMaskMap[msg->getFileID()] = msg->getPlayerMask();
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if ( slotBit(i) & msg->getPlayerMask() )
		{
			s_fileProgressMap[i][msg->getFileID()] = 0;
		}
		else
		{
			s_fileProgressMap[i][msg->getFileID()] = 100; // they don't need to get it, so they're already done.
		}
	}
}

void ConnectionManager::processFileProgress(NetFileProgressCommandMsg *msg) 
{
	DEBUG_LOG(("ConnectionManager::processFileProgress() - command %d is at %d%%\n",
		msg->getFileID(), msg->getProgress()));

	// s_fileProgressMap is an array of MAX_SLOTS maps and this index arrives in the packet.
	// (The file id inside it is a map key, so that one cannot run off anything.)
	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}

	Int oldProgress = s_fileProgressMap[playerID][msg->getFileID()];

	s_fileProgressMap[playerID][msg->getFileID()] = max(oldProgress, msg->getProgress());
}

void ConnectionManager::processProgress( NetProgressCommandMsg *msg )
{
	TheGameLogic->processProgress(msg->getPlayerID(), msg->getPercentage());
}

void ConnectionManager::processLoadComplete( NetCommandMsg *msg )
{
	TheGameLogic->processProgressComplete(msg->getPlayerID());
}

void ConnectionManager::processTimeOutGameStart( NetCommandMsg *msg )
{
	TheGameLogic->timeOutGameStart();
}

/**
 * Another client has sent us the command count for a new frame.
 */
void ConnectionManager::processFrameInfo(NetFrameCommandMsg *msg) {
	//stupid frame info, why don't you process yourself?

	UnsignedInt playerID = msg->getPlayerID();

	if ((playerID >= 0) && (playerID < MAX_SLOTS)) {
		if (m_frameData[playerID] != NULL) {
//			DEBUG_LOG(("ConnectionManager::processFrameInfo - player %d, frame %d, command count %d, received on frame %d\n", playerID, msg->getExecutionFrame(), msg->getCommandCount(), TheGameLogic->getNetworkFrame()));
			m_frameData[playerID]->setFrameCommandCount(msg->getExecutionFrame(), msg->getCommandCount(), msg->getID());
		}
	}
}

/**
 * We just got a stage 1 ack from someone.  So we should remove it from the connection that sent it so
 * it doesn't keep resending it.
 */
void ConnectionManager::processAckStage1(NetCommandMsg *msg) {
#if defined(_DEBUG) || defined(_INTERNAL)
	Bool doDebug = (msg->getNetCommandType() == NETCOMMANDTYPE_DISCONNECTFRAME) ? TRUE : FALSE;
#endif

	UnsignedByte playerID = msg->getPlayerID();
	NetCommandRef *ref = NULL;

#if defined(_DEBUG) || defined(_INTERNAL)
	if (doDebug == TRUE) {
		DEBUG_LOG(("ConnectionManager::processAck - processing ack for command %d from player %d\n", ((NetAckStage1CommandMsg *)msg)->getCommandID(), playerID));
	}
#endif
	
	if ((playerID >= 0) && (playerID < NUM_CONNECTIONS)) {
		if (m_connections[playerID] != NULL) {
			ref = m_connections[playerID]->processAck(msg);
		}
	} else {
		DEBUG_ASSERTCRASH((playerID >= 0) && (playerID < NUM_CONNECTIONS), ("ConnectionManager::processAck - %d is an invalid player number"));
	}

	if (ref != NULL) {
		ref->deleteInstance();
		ref = NULL;
	}
}

/**
 * An ack from someone.  Stage 2 meant "everyone the router passed it to has it", and with nobody
 * passing anything on there is no stage 2: the one ack each receiver sends clears our queue to it.
 */
void ConnectionManager::processAck(NetCommandMsg *msg) {
	if ((msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE1) || (msg->getNetCommandType() == NETCOMMANDTYPE_ACKBOTH)) {
		processAckStage1(msg);
	}
}

/**
 * A player has just left our game. Delete their connection and frame data manager.
 * return codes are:
 * PLAYERLEAVECODE_UNKNOWN - player didn't have a valid slot number.
 * PLAYERLEAVECODE_CLIENT - someone in the game that wasn't us or the packet router.
 * PLAYERLEAVECODE_LOCAL - We are leaving the game, we could also be the packet router.
 * PLAYERLEAVECODE_PACKETROUTER - The packet router left the game.
 *
 * If we are leaving and are also the packet router, it will return the PLAYERLEAVECODE_LOCAL return code.
 */
PlayerLeaveCode ConnectionManager::processPlayerLeave(NetPlayerLeaveCommandMsg *msg) {
	UnsignedByte playerID = msg->getLeavingPlayerID();
	/* Only a seat says it leaves (handleLocalPlayerLeaving): a leave naming another seat, or no seat, is
		 refused on every machine alike, since every machine runs the same command on the same frame. */
	if ((playerID >= MAX_SLOTS) || ((UnsignedInt)playerID != msg->getPlayerID())) {
		DEBUG_LOG(("ConnectionManager::processPlayerLeave() - player %d says player %d leaves, refused\n", msg->getPlayerID(), playerID));
		return PLAYERLEAVECODE_UNKNOWN;
	}
	if ((playerID != m_localSlot) && (m_connections[playerID] != NULL)) {
		DEBUG_LOG(("ConnectionManager::processPlayerLeave() - setQuitting() on player %d on frame %d\n", playerID, TheGameLogic->getNetworkFrame()));
		m_connections[playerID]->setQuitting();
	}
	DEBUG_ASSERTCRASH(m_frameData[playerID]->getIsQuitting() == FALSE, ("Player %d is already quitting", playerID));
	if ((playerID != m_localSlot) && (m_frameData[playerID] != NULL) && (m_frameData[playerID]->getIsQuitting() == FALSE)) {
		DEBUG_LOG(("ConnectionManager::processPlayerLeave - setQuitFrame on player %d for frame %d\n", playerID, TheGameLogic->getNetworkFrame()+1));
		m_frameData[playerID]->setQuitFrame(TheGameLogic->getNetworkFrame() + FRAMES_TO_KEEP + 1);
	}

	if (playerID == m_localSlot)
	{
		// we're leaving, so mark our connections and frame datas to go away.
		for (Int i=0; i<MAX_SLOTS; ++i)
		{
			if (m_connections[i])
			{
				m_connections[i]->clearCommandsExceptFrom(m_localSlot);
				m_connections[i]->setQuitting();
			}
		}
	}

	PlayerLeaveCode code = disconnectPlayer(playerID);
	DEBUG_LOG(("ConnectionManager::processPlayerLeave() - just disconnected player %d with ret code %d\n", playerID, code));

	PopulateInGameDiplomacyPopup();
	return code;
}

UnsignedInt ConnectionManager::getPacketRouterFallbackSlot(Int packetRouterNumber) {
	if ((packetRouterNumber >= 0) && (packetRouterNumber < MAX_SLOTS)) {
		return m_packetRouterFallback[packetRouterNumber];
	}
	return MAX_SLOTS;
}

UnsignedInt ConnectionManager::getPacketRouterSlot() {
	return m_packetRouterSlot;
}

Bool ConnectionManager::areAllQueuesEmpty(void) {
	Bool retval = TRUE;
	for (Int i = 0; (i < MAX_SLOTS) && retval; ++i) {
		if (m_connections[i] != NULL) {
			if (m_connections[i]->isQueueEmpty() == FALSE) {
				//DEBUG_LOG(("ConnectionManager::areAllQueuesEmpty() - m_connections[%d] is not empty\n", i));
				//m_connections[i]->debugPrintCommands();
				retval = FALSE;
			}
		}
	}

	return retval;
}

Bool ConnectionManager::canILeave() {
	return areAllQueuesEmpty();
}

/**
 * The local player is leaving. Tell the local player as well as the other players
 * to remove this player at the specified frame.
 */
void ConnectionManager::handleLocalPlayerLeaving(UnsignedInt frame) {
	NetPlayerLeaveCommandMsg *msg = newInstance(NetPlayerLeaveCommandMsg);

	msg->setLeavingPlayerID(m_localSlot);
	msg->setExecutionFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setPlayerID(m_localSlot);

	DEBUG_LOG(("ConnectionManager::handleLocalPlayerLeaving - Local player leaving on frame %d\n", frame));
	DEBUG_ASSERTCRASH(m_packetRouterSlot >= 0, ("ConnectionManager::handleLocalPlayerLeaving, packet router is %d, illegal value.", m_packetRouterSlot));

	sendLocalCommand(msg);

	msg->detach();
}

/**
 * We just got a message that needs to be ack'd, so ack it!
 */
void ConnectionManager::ackCommand(NetCommandRef *ref, UnsignedInt localSlot, UnsignedInt senderSlot) {
	NetCommandMsg *msg = ref->getCommand();

	/* The ack goes back to whoever put this copy on the wire: the queue that keeps resending it is
		 theirs.  With every player sending straight to every other, that is the author, except for a
		 frame resend answer, which carries other slots' commands on the sender's own connection.  EA
		 acked everything to the packet router, the one queue every copy sat in when all traffic went
		 through it; acked there now, no queue would ever clear and the match could not end
		 (areAllQueuesEmpty).  Nobody passes a command on, so one ack says it all: no stage 2.  A
		 command put back together from wrapper pieces has no connection of its own; its author
		 stands in, and no queue holds it under that id anyway. */
	UnsignedInt target = senderSlot;
	if ((target >= MAX_SLOTS) || (m_connections[target] == NULL)) {
		target = msg->getPlayerID();
	}
	if ((target >= MAX_SLOTS) || (m_connections[target] == NULL)) {
		return;
	}

	NetAckBothCommandMsg *ackmsg = newInstance(NetAckBothCommandMsg)(msg);
	ackmsg->setPlayerID(localSlot); // Tell the player who this ack is coming from.
	m_connections[target]->sendNetCommandMsg(ackmsg, slotBit(target));
	ackmsg->detach();
}

/**
 * A command from another player: file it in its author's frame data, and measure how early the
 * frame it completes arrived.
 */
void ConnectionManager::sendRemoteCommand(NetCommandRef *msg) {
	if (msg->getCommand() == NULL) {
		return;
	}

	/* The per-command and per-frame lines of the network code are DEBUG_LOG_DEV: in a Release log
		 they were nearly all of it, 60 MB in a 100 s three-player match, and most of the 0.5-19 GB logs
		 players sent.  The Debug build still writes them. */
	DEBUG_LOG_DEV(("ConnectionManager::sendRemoteCommand - sending net command %d of type %s from player %d, relay is 0x%llx\n",
		msg->getCommand()->getID(), GetAsciiNetCommandType(msg->getCommand()->getNetCommandType()).str(), msg->getCommand()->getPlayerID(), (unsigned long long)msg->getRelay()));

	SlotMask relay = msg->getRelay();
	// The sender id is in the packet and m_frameData holds MAX_SLOTS entries.
	const UnsignedInt senderID = msg->getCommand()->getPlayerID();
	FrameDataManager *senderFrameData = (senderID < MAX_SLOTS) ? m_frameData[senderID] : NULL;
	if ((relay & (slotBit(m_localSlot))) && (senderFrameData != NULL)) {
		if (IsCommandSynchronized(msg->getCommand()->getNetCommandType())) {
			DEBUG_LOG_DEV(("ConnectionManager::sendRemoteCommand - adding net command of type %s to player %d for frame %d\n", GetAsciiNetCommandType(msg->getCommand()->getNetCommandType()).str(), msg->getCommand()->getPlayerID(), msg->getCommand()->getExecutionFrame()));
			senderFrameData->addNetCommandMsg(msg->getCommand());
		}
	}

	/* Do some metrics to find the minimum packet arrival cushion: how early the frame became ready,
		 measured once, by the arrival that completed it - see arrivalMeasuresCushion for why once.  A
		 remote arrival is always what completes a frame: our own frame data counts itself complete on
		 every add (FrameDataManager::addNetCommandMsg and resetFrame), so our own frame tick never is.
		 Bounded before allCommandsReady, which resets a frame it finds over-full. */
	const UnsignedInt cushionFrame = msg->getCommand()->getExecutionFrame();
	if (IsCommandSynchronized(msg->getCommand()->getNetCommandType()) &&
			arrivalMeasuresCushion(m_cushionMeasured, cushionFrame, TheGameLogic->getNetworkFrame(), MAX_FRAMES_AHEAD)) {
//		DEBUG_LOG(("ConnectionManager::sendRemoteCommand - about to call allCommandsReady\n"));
		if (allCommandsReady(cushionFrame, TRUE)) {
			markCushionMeasured(m_cushionMeasured, cushionFrame);
			Int cushion = frameCushion(msg->getCommand()->getExecutionFrame(), TheGameLogic->getNetworkFrame());
			if (((UnsignedInt)cushion < m_smallestPacketArrivalCushion) || (m_smallestPacketArrivalCushion == -1)) {
				m_smallestPacketArrivalCushion = cushion;
			}
			m_frameMetrics.addCushion(cushion);
//			DEBUG_LOG(("Adding %d to cushion for frame %d\n", cushion, msg->getCommand()->getExecutionFrame()));
		}
	}
}

/**
 * ConnectionManager::update
 * Update the connections. Tell them to do the receive and send.  Also relay
 * commands to their final destinations as necessary.
 */
void ConnectionManager::update(Bool isInGame) {
//
// 1. do this
// 2. do that
// 3. do something else
// 4. blow something up
// 5. bust some cap
//

	if ((m_localAddr == 0) || (m_localPort == 0)) {
		// we don't have a local address or port yet, this is bad.
		DEBUG_ASSERTCRASH((m_localAddr != 0) && (m_localPort != 0), ("ConnectionManager doesn't have a local address."));
		return;
	}

	m_transport->doRecv();

	if (isInGame) {
		m_disconnectManager->update(this);
	}

	// take the packets from the transport, break them up into commands, and give them to the appropriate connections.
	doRelay();

	// send any necessary keep-alive packets.
	doKeepAlive();

	for (Int i = 0; i < NUM_CONNECTIONS; ++i) {
		if (m_connections[i] != NULL) {
			/*
			if (m_connections[i]->isQueueEmpty() == FALSE) {
//				DEBUG_LOG(("ConnectionManager::update - calling doSend on connection %d\n", i));
			}
			*/

			m_connections[i]->doSend();

			if (m_connections[i]->isQuitting() && m_connections[i]->isQueueEmpty())
			{
				DEBUG_LOG(("ConnectionManager::update - deleting connection for slot %d\n", i));
				m_connections[i]->deleteInstance();
				m_connections[i] = NULL;
			}
		}

		if ((m_frameData[i] != NULL) && (m_frameData[i]->getIsQuitting() == TRUE)) {
			if (m_frameData[i]->getQuitFrame() == TheGameLogic->getNetworkFrame()) {
				DEBUG_LOG(("ConnectionManager::update - deleting frame data for slot %d on quitting frame %d\n", i, m_frameData[i]->getQuitFrame()));
				m_frameData[i]->deleteInstance();
				m_frameData[i] = NULL;
			}
		}
	}

	m_transport->doSend();
}

void ConnectionManager::updateRunAhead(Int oldRunAhead, Int frameRate, Bool didSelfSlug, Int nextExecutionFrame) {
	static time_t lasttimesent = 0;
	time_t curTime = Clock_Milliseconds();

	if ((lasttimesent == 0) || ((curTime - lasttimesent) > TheGlobalData->m_networkRunAheadMetricsTime)) {
		/* Our worst round trip to any other player.  Each command goes straight from its author to
			 every player, so our slowest link is the longest trip any of our commands makes, and the
			 router takes the worst of everybody's (getMaximumLatency).  The connections' own srtt,
			 which skips acks for copies sent twice; the FrameMetrics figure it replaces timed only the
			 trip to the router.  A link with no sample yet counts as the 0.2 s that figure started from,
			 or one fast link measured early would speak for a slow one still unmeasured. */
		const Real UNMEASURED_LINK_SECONDS = 0.2f;
		Real worst = 0.0f;
		/* And our worst rttvar, which sizes the run-ahead's jitter margin (computeRunAhead).  An
			 unmeasured link gets what Jacobson/Karels seeds a first sample with, half the round trip. */
		Real worstJitter = 0.0f;
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			if ((m_connections[i] == NULL) || m_connections[i]->isQuitting()) {
				continue;
			}
			Bool measured = m_connections[i]->hasLatencySample();
			Real seconds = measured
				? sanitizeLatencySample(m_connections[i]->getSmoothedLatencyMS() / 1000.0f, MAX_PLAUSIBLE_LATENCY_SECONDS)
				: UNMEASURED_LINK_SECONDS;
			if (seconds > worst) {
				worst = seconds;
			}
			Real jitter = measured
				? sanitizeLatencySample(m_connections[i]->getLatencyVarianceMS() / 1000.0f, MAX_PLAUSIBLE_JITTER_SECONDS)
				: sanitizeLatencySample(UNMEASURED_LINK_SECONDS / 2.0f, MAX_PLAUSIBLE_JITTER_SECONDS);
			if (jitter > worstJitter) {
				worstJitter = jitter;
			}
		}
		m_latencyAverages[m_localSlot] = worst;
		m_latencyJitters[m_localSlot] = worstJitter;

		// FrameMetrics measures the logic frame rate again (it briefly measured the display rate,
		// see FrameMetrics::doPerFrameMetrics), so EA's original rule applies once more: a
		// self-slug is a *voluntary* slowdown to let the room catch up, not this machine running
		// out of capacity.  Reporting the slugged rate as our capability would feed the slowdown
		// back into minFps and shrink the run-ahead that the slug was buying margin for.  EA left
		// this half commented out for the other seats, so only the packet router's own slug was
		// forgiven and the room was commanded down to a frame or two under 30 on every lossy link.
		if (didSelfSlug) {
			m_fpsAverages[m_localSlot] = frameRate;
		} else {
			m_fpsAverages[m_localSlot] = m_frameMetrics.getAverageFPS();
		}

		/* EA sent these to the packet router alone, so only the router knew who was slow.  Everyone
			 gets them now, the router's own included, and the Tab screen shows each player's ping and
			 frame rate on every machine. */
		NetRunAheadMetricsCommandMsg *metrics = newInstance(NetRunAheadMetricsCommandMsg);
		metrics->setPlayerID(m_localSlot);
		metrics->setID(GenerateNextCommandID());
		metrics->setAverageLatency(m_latencyAverages[m_localSlot]);
		metrics->setLatencyJitter(m_latencyJitters[m_localSlot]);
		metrics->setAverageFps(m_fpsAverages[m_localSlot]);
		sendLocalCommand(metrics, allSlotsBut(m_localSlot));
		metrics->detach();

		if (m_localSlot == m_packetRouterSlot) {
			// We are the packet router, time to compute a new run ahead for this game.
			Int minFps;
			Int minFpsPlayer;
			getMinimumFps(minFps, minFpsPlayer);
			DEBUG_LOG(("ConnectionManager::updateRunAhead - max latency = %f, max jitter = %f, min fps = %d, min fps player = %d old FPS = %d\n", getMaximumLatency(), getMaximumJitter(), minFps, minFpsPlayer, frameRate));
			/* EA kept the current rate whenever the reported minimum was within 10 % below it, to stop
				 the measurement's own rounding from ratcheting the room down a frame at a time.  The
				 probe below does that job (a reported 29 is probed straight back to 30) and the two
				 together oscillate: the band swallows a genuinely slow player for as long as the probe
				 keeps the rate within 10 % of them, so a room held at 12 by one machine walked
				 12-13-14-15-12 for ever.  One mechanism, not two. */
			// the ceiling is the match's speed, the native tick on every machine alike
			minFps = settleRoomFrameRate(minFps, getMatchFps());
			DEBUG_LOG(("ConnectionManager::updateRunAhead - minFps after adjustment is %d\n", minFps));

			/* The rate everybody is actually told to run at.  Deliberately a step above the slowest
				 reported rate: a machine pinned at the room's rate reports exactly that rate back, so
				 without the step the reported minimum can never rise and one player's hitch pins the
				 room for the rest of the match - see CushionMetrics.h.  The run-ahead below is sized
				 on the settled rate rather than this one: it is the room's honest measured speed, and
				 sizing a safety window on the rate we are hoping for is how the window comes up short. */
			Int commandedFps = probeRoomFrameRate(minFps, getMatchFps());
			// the rate crosses the wire as an UnsignedByte, and -fps is in logic frames now (twice retail)
			if (commandedFps > UCHAR_MAX)
				commandedFps = UCHAR_MAX;
			Int newRunAhead = computeRunAhead(getMaximumLatency(), getMaximumJitter(), minFps,
				TheGlobalData->m_networkRunAheadSlack, MIN_RUNAHEAD, MAX_FRAMES_AHEAD / 2);

			NetRunAheadCommandMsg *msg = newInstance(NetRunAheadCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
				msg->setID(GenerateNextCommandID());
			}

			// needs to be set to the greater of getExecutionFrame and TheGameLogic->getNetworkFrame() + oldRunAhead
			// This prevents the case of...
			// run ahead starts at 30
			// run ahead changes to 10 at frame 31 (the command was created on frame 1)
			// run ahead changes to 10 at frame 56 (the command was created on frame 46)
			// notice that 56 is within the previous run ahead of 30 which has triggered
			// the frame command count being set for frames 1 through 60 since run ahead
			// didn't change for the first time till frame 31.  This creates an extra command
			// for frame 56 that isn't accounted for in the frame command count that is sent
			// out in the NetFrameCommandMsg.  sheesh.
			if (nextExecutionFrame > (TheGameLogic->getNetworkFrame() + oldRunAhead)) {
				msg->setExecutionFrame(nextExecutionFrame);
			} else {
				msg->setExecutionFrame(TheGameLogic->getNetworkFrame() + oldRunAhead);
			}

			msg->setRunAhead(newRunAhead);
			msg->setFrameRate(commandedFps);
			DEBUG_LOG(("ConnectionManager::updateRunAhead - new run ahead = %d frames, new frame rate = %d, execution frame %d\n", newRunAhead, commandedFps, msg->getExecutionFrame()));
			sendLocalCommand(msg, allSlotsBut(minFpsPlayer)); // Send the packet to everyone but the lowest FPS player.

			NetRunAheadCommandMsg *msg2 = newInstance(NetRunAheadCommandMsg);
			msg2->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg2->getNetCommandType())) {
				/*
				 * Ok there needs to be a big friggin comment about this change...
				 * What happens is that the two run ahead commands get sent to different players
				 * using different command ID's.  So player 1 has the run ahead command as command x
				 * and player 2 has the command as command x+1.  This is all good except when it comes
				 * to players being disconnected.  With the new disconnect scheme player 1 could potentially
				 * send his run ahead command to player 2 (or the other way around) to let player 2 catch
				 * up to him.  So if player 2 has his run ahead command as x+1 and now he gets player 1's
				 * command list with the run ahead command listed as command x, he won't see them as being
				 * the same command and will now think he has two different run ahead commands for that frame
				 * and thus his command list will have an extra command and he will never be able to recover.
				 * So to fix this we have to use the same command ID for both run ahead commands.  That way
				 * when the commands are copied places for the disconnect screen they will be seen as the
				 * same command, and all will be good.
				 */
//				msg2->setID(GenerateNextCommandID());
				msg2->setID(msg->getID());
			}
			if (nextExecutionFrame > (TheGameLogic->getNetworkFrame() + oldRunAhead)) {
				msg2->setExecutionFrame(nextExecutionFrame);
			} else {
				msg2->setExecutionFrame(TheGameLogic->getNetworkFrame() + oldRunAhead);
			}

			/* EA gave this step to the slowest player alone; it now goes to everyone, so the two
				 messages carry the same rate.  They stay split because the recipients still have to be
				 split - see the command ID note above, which is about disconnect recovery, not about
				 the frame rate.  (The step used to be capped at a hardcoded 30 while the settled rate
				 was capped at FramesPerSecondLimit, so a room configured above 30 slowed its slowest
				 player down to 30 while everybody else ran faster.) */
			msg2->setRunAhead(newRunAhead);
			msg2->setFrameRate(commandedFps);

			sendLocalCommand(msg2, slotBit(minFpsPlayer));

			msg->detach();
			msg2->detach();
		}
		lasttimesent = curTime;
	}
}

Real ConnectionManager::getMaximumLatency() {
	Bool connected[MAX_SLOTS];
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		connected[i] = isPlayerConnected(i);
	}
	return roomWorstLatency(m_latencyAverages, connected, MAX_SLOTS);
}

Real ConnectionManager::getMaximumJitter() {
	Bool connected[MAX_SLOTS];
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		connected[i] = isPlayerConnected(i);
	}
	return roomWorstLatency(m_latencyJitters, connected, MAX_SLOTS);
}

void ConnectionManager::getMinimumFps(Int &minFps, Int &minFpsPlayer) {
	minFps = -1;
	minFpsPlayer = -1;
//	DEBUG_LOG(("ConnectionManager::getMinimumFps -"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((m_connections[i] != NULL) || (i == m_localSlot)) {
//			DEBUG_LOG((" %d: %d,", i, m_fpsAverages[i]));
			if (m_fpsAverages[i] != -1) {
				if ((minFps == -1) || (m_fpsAverages[i] < minFps)) {
					minFps = m_fpsAverages[i];
					minFpsPlayer = i;
				}
			}
		}
	}
//	DEBUG_LOG(("\n"));
}

/**
 * The smallest cushion measured over the current window, or a negative number if nothing has been
 * measured yet.  This used to return UnsignedInt while FrameMetrics returns Int, so the "no sample
 * yet" sentinel came out the other side as four billion frames of margin - see CushionMetrics.h.
 */
Int ConnectionManager::getMinimumCushion() {
	return m_frameMetrics.getMinimumCushion();
}

/**
 * The commands for the given frame are all ready, time to send out our command count for that frame.
 */
void ConnectionManager::processFrameTick(UnsignedInt frame) {
	if ((m_frameData[m_localSlot] == NULL) || (m_frameData[m_localSlot]->getIsQuitting() == TRUE)) {
		// if the local frame data stuff is NULL, we must be leaving the game.
		return;
	}
	UnsignedShort commandCount = m_frameData[m_localSlot]->getCommandCount(frame);
	NetFrameCommandMsg *msg = newInstance(NetFrameCommandMsg);
	msg->setExecutionFrame(frame);
	msg->setCommandCount(commandCount);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setPlayerID(m_localSlot);

	m_frameMetrics.doPerFrameMetrics(frame);
	if ((Int)frame > m_lastFrameTickSent)
		m_lastFrameTickSent = (Int)frame;

	DEBUG_LOG_DEV(("ConnectionManager::processFrameTick - sending frame info for frame %d, ID %d, command count %d\n", frame, msg->getID(), commandCount));

	sendLocalCommand(msg, allSlotsBut(m_localSlot));

	msg->detach();
}

/**
 * Set the local address.
 */
void ConnectionManager::setLocalAddress(UnsignedInt ip, UnsignedInt port) {
	DEBUG_LOG(("ConnectionManager::setLocalAddress() - local address is %X:%d\n", ip, port));
	m_localAddr = ip;
	m_localPort = port;
}

/**
 * Initialize the transport object
 */
void ConnectionManager::initTransport() {
	DEBUG_ASSERTCRASH((m_transport == NULL), ("m_transport already exists when trying to init it."));
	DEBUG_LOG(("ConnectionManager::initTransport - Initializing Transport\n"));
	if (m_transport != NULL) {
		delete m_transport;
		m_transport = NULL;
	}
	m_transport = new Transport;
	m_transport->reset();
	m_transport->init(m_localAddr, m_localPort);
}

/**
 * This is where the commands from the local client are sent to the other clients in
 * the game.  This is also where the local commands are put into the frame data for
 * future execution.
 */
void ConnectionManager::sendLocalGameMessage(GameMessage *msg, UnsignedInt frame) {
	UnsignedShort currentID = 0;
	if (DoesCommandRequireACommandID(NETCOMMANDTYPE_GAMECOMMAND)) {
		currentID = GenerateNextCommandID();
	}

	NetCommandMsg *netmsg = newInstance(NetGameCommandMsg)(msg);
	netmsg->setExecutionFrame(frame);
	netmsg->setPlayerID(m_localSlot);
	netmsg->setID(currentID);

	sendLocalCommand(netmsg);

	netmsg->detach();
}

/**
 * This is a NetCommandMsg that originated on the local computer.  Send it to everyone specified in
 * the relay field, straight to each of them, and file it for ourselves when our own bit is set.
 *
 * EA sent a non-router player's commands once, to the packet router, which passed a copy to each
 * other player: two hops for every order, and online, where both go through the relay, four legs
 * of wire instead of two.  Every player has always held a connection to every other (parseUserList),
 * so each command now goes straight to each player.  The router keeps the jobs that need one
 * voice: the run-ahead, the disconnect and destroy-player commands, succession.
 */
void ConnectionManager::sendLocalCommandDirect(NetCommandMsg *msg, SlotMask relay) {
	msg->attach();

	if (((relay & (slotBit(m_localSlot))) != 0) && (m_frameData[m_localSlot] != NULL)) {
		if (IsCommandSynchronized(msg->getNetCommandType()) == TRUE) {
			DEBUG_LOG_DEV(("ConnectionManager::sendLocalCommandDirect - adding net command of type %s to player %d for frame %d\n", GetAsciiNetCommandType(msg->getNetCommandType()).str(), msg->getPlayerID(), msg->getExecutionFrame()));
			m_frameData[m_localSlot]->addNetCommandMsg(msg);
		}
	}

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((relay & (slotBit(i))) != 0) {
			if ((m_connections[i] != NULL) && (m_connections[i]->isQuitting() == FALSE)) {
				SlotMask temprelay = slotBit(i);
				m_connections[i]->sendNetCommandMsg(msg, temprelay);
				DEBUG_LOG_DEV(("ConnectionManager::sendLocalCommandDirect - Sending direct command %d of type %s to player %d\n", msg->getID(), GetAsciiNetCommandType(msg->getNetCommandType()).str(), i));
			}
		}
	}

	msg->detach();
}

Int commandsReadyDebugSpewage = 0;

/**
 * Returns true if all the commands for the given frame are ready to be executed.
 */
/**
 * How many frames the room could play right now without waiting, counted from fromFrame.  A read
 * only: allCommandsReady asks for a resend when it finds a frame in a bad state, and this is for a
 * readout, which must not change what goes on the wire.
 */
UnsignedInt ConnectionManager::countFramesReady(UnsignedInt fromFrame, UnsignedInt maxFrames) {
	for (UnsignedInt ready = 0; ready < maxFrames; ++ready) {
		const UnsignedInt frame = fromFrame + ready;
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			if ((m_frameData[i] == NULL) || m_frameData[i]->getIsQuitting()) {
				continue;
			}
			if (m_frameData[i]->getFrameCommandCount(frame) != m_frameData[i]->getCommandCount(frame)) {
				return ready;
			}
		}
	}
	return maxFrames;
}

Bool ConnectionManager::allCommandsReady(UnsignedInt frame, Bool justTesting /* = FALSE */) {
	Bool retval = TRUE;
	/* Read after the loop, and the loop can exit before ever assigning it. */
	FrameDataReturnType frameRetVal = FRAMEDATA_READY;
	Int notReadyPlayer = -1;
//	retval = FALSE;  // ****for testing purposes only!!!!!!****
	// i is used after the loop; VC6 for-scope let it escape.
	Int i;
	for (i = 0; (i < MAX_SLOTS) && retval; ++i) {
		if ((m_frameData[i] != NULL) && (m_frameData[i]->getIsQuitting() == FALSE)) {
/*
			if (!(m_frameData[i]->allCommandsReady(frame, (frame != commandsReadyDebugSpewage) && (justTesting == FALSE)))) {
				if ((frame != commandsReadyDebugSpewage) && (justTesting == FALSE)) {
					DEBUG_LOG(("ConnectionManager::allCommandsReady, frame %d player %d not ready.\n", frame, i));
					commandsReadyDebugSpewage = frame;
				}
				retval = FALSE;
			} else {
//				DEBUG_LOG(("ConnectionManager::allCommandsReady, frame %d player %d is ready.\n", frame, i));
			}
*/

			frameRetVal = m_frameData[i]->allCommandsReady(frame, (frame != commandsReadyDebugSpewage) && (justTesting == FALSE));
			if (frameRetVal == FRAMEDATA_NOTREADY) {
				notReadyPlayer = i;
				retval = FALSE;
			} else if (frameRetVal == FRAMEDATA_RESEND) {
				requestFrameDataResend(i, frame);
				retval = FALSE;
			}
		}
	}

	if (frameRetVal == FRAMEDATA_RESEND) {
		// this frame's data is really screwed up, we need to clean it out so it can be resent to us.
		for (i = 0; i < MAX_SLOTS; ++i) {
			if ((m_frameData[i] != NULL) && (i != m_localSlot)) {
				m_frameData[i]->resetFrame(frame, FALSE);
			}
		}
	}

	/* A frame that never got its FRAMEINFO stays NOTREADY for ever on its own - FrameData escalates
		 to FRAMEDATA_RESEND only when it holds more commands than were announced, never when the
		 announcement is the thing that was lost.  Ask for it.  See FrameResendPolicy.h for why the
		 wait is the connection's own retry timeout rather than a constant. */
	if ((notReadyPlayer >= 0) && (justTesting == FALSE)) {
		time_t now = Clock_Milliseconds();

		if (frame != m_resendWatchFrame) {
			m_resendWatchFrame = frame;
			m_resendWatchSince = now;
			m_resendLastRequest = 0;			// nothing asked for this frame yet
		}

		UnsignedInt stalledMS = (UnsignedInt)(now - m_resendWatchSince);
		UnsignedInt sinceLastRequestMS = (m_resendLastRequest == 0)
			? stalledMS
			: (UnsignedInt)(now - m_resendLastRequest);

		/* The frame, the request and its answer all travel the one link between us and the player we
			 wait on, so that link's timeout is the wait.  Unmeasured, a link sits at its 2000 ms ceiling,
			 which made a stall at the very start of a match wait two seconds before asking; the floor
			 stands in until the first ack has timed it.  Asking is cheap. */
		UnsignedInt retryTimeoutMS = FRAME_RESEND_MIN_TIMEOUT_MS;
		Connection *direct = m_connections[notReadyPlayer];
		if ((direct != NULL) && direct->hasLatencySample()) {
			retryTimeoutMS = direct->getRetryTimeMS();
		}

		/* Ask everyone the frame is still missing from, not only the first.  The loop above stops at
			 the first player that is not ready, so with three or more seats a frame lost from two of
			 them was asked for one seat at a time, the second only after the first had answered and a
			 whole new wait had run out: 1.5 to 3 seconds frozen on frame 60 at the start of every lossy
			 three-player match.  The players before notReadyPlayer were ready, or the loop would have
			 stopped on them. */
		if (shouldRequestFrameResend(stalledMS, sinceLastRequestMS, retryTimeoutMS)) {
			for (i = notReadyPlayer; i < MAX_SLOTS; ++i) {
				if ((m_frameData[i] == NULL) || m_frameData[i]->getIsQuitting() ||
						(m_frameData[i]->getFrameCommandCount(frame) == m_frameData[i]->getCommandCount(frame))) {
					continue;
				}
				DEBUG_LOG(("ConnectionManager::allCommandsReady - frame %d still missing from player %d after %d ms, asking again (retry timeout %d ms)\n",
					frame, i, stalledMS, retryTimeoutMS));
				requestFrameDataResend(i, frame);
			}
			m_resendLastRequest = now;
		}
	}

	if ((retval == TRUE) && (justTesting == FALSE)) {
		m_disconnectManager->allCommandsReady(TheGameLogic->getNetworkFrame(), this);
		retval = m_disconnectManager->allowedToContinue(); // allow the disconnect manager to keep us on this frame
																											// in case we are waiting for a new packet router or something.
	}

	return retval;
}

void ConnectionManager::handleAllCommandsReady(void)
{
	m_disconnectManager->allCommandsReady(TheGameLogic->getNetworkFrame(), this, FALSE);
}


/**
 * Only call this after making sure that all the commands are there for this frame.
 * After calling this the commands for this frame will be removed from the connection.
 *
 * BGC - To account for the case where the host disconnects without sending the
 *       same commands to all players, we now have to keep around the last 'run ahead'
 *       frames so we can potentially send those commands to the other players in the
 *       game so they can catch up.
 */
NetCommandList *ConnectionManager::getFrameCommandList(UnsignedInt frame) 
{
	NetCommandList *retlist = newInstance(NetCommandList);
	retlist->init();

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != NULL) {
			retlist->appendList(m_frameData[i]->getFrameCommandList(frame));
			if (frame > FRAMES_TO_KEEP) {
				m_frameData[i]->resetFrame(frame - FRAMES_TO_KEEP);	// After getting the commands for that frame from this
													// FrameDataManager object, we need to tell it that we're
													// done with the messages for that frame.
				DEBUG_LOG_DEV(("getFrameCommandList - called reset frame on player %d for frame %d\n", i, frame - FRAMES_TO_KEEP));
			}
		}
	}

	return retlist; // retlist deallocated by calling function.
}

void ConnectionManager::setFrameGrouping(time_t frameGrouping) {
	// EA halved this on the packet router, which passed everyone's commands on.  Nobody does now.
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != NULL) {
			m_connections[i]->setFrameGrouping(frameGrouping);
		}
	}
}

/*
void ConnectionManager::determineRouterFallbackPlan() {
	memset(m_packetRouterFallback, 0, sizeof(m_packetRouterFallback));
	Int curnum = 1;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != NULL) {
			m_packetRouterFallback[i] = curnum;
			if (curnum == 1) {
				m_packetRouterSlot = i;
			}
			++curnum;
		}
	}
}
*/

void ConnectionManager::doKeepAlive() {
	time_t curTime = Clock_Milliseconds();

	if (m_keepAliveRoundStart == 0) {
		m_keepAliveRoundStart = curTime;
		m_keepAliveNextSlot = 0;
	}

	/* EA counted whole seconds against MAX_SLOTS here, in two function statics, which made the
		 interval a hardcoded 7-8 s and left NetworkKeepAliveDelay parsed, logged and never read.
		 The round is the knob now, bounded - see KeepAliveSchedule.h. */
	UnsignedInt roundMS = keepAliveRoundMS( TheGlobalData->m_networkKeepAliveDelay );
	UnsignedInt elapsedMS = (UnsignedInt)(curTime - m_keepAliveRoundStart);
	Int due = keepAliveSlotsDue( elapsedMS, roundMS, MAX_SLOTS );

	while (m_keepAliveNextSlot < due) {
		if (m_connections[m_keepAliveNextSlot] != NULL) {
			NetKeepAliveCommandMsg *msg = newInstance(NetKeepAliveCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
				msg->setID(GenerateNextCommandID());
			}
//			DEBUG_LOG(("ConnectionManager::doKeepAlive - sending keep alive message to player %d\n", m_keepAliveNextSlot));
			sendLocalCommandDirect(msg, slotBit(m_keepAliveNextSlot));
			msg->detach();
		}
		++m_keepAliveNextSlot;
	}

	if (keepAliveRoundIsOver( elapsedMS, roundMS )) {
		m_keepAliveNextSlot = 0;
		m_keepAliveRoundStart = curTime;
	}
}

void ConnectionManager::showPlayerLine(Int slot, const char *label) {
	UnicodeString unicodeName = getPlayerName(slot);
	if (unicodeName.getLength() == 0) {
		return;
	}
	UnicodeString line;
	line.format( TheGameText->fetch( label ), unicodeName.str() );
	AsciiString slotName;
	slotName.format( "player%d", slot );
	Player *player = ThePlayerList->findPlayerWithNameKey( TheNameKeyGenerator->nameToKey( slotName ) );
	const Bool hasLeft = strcmp( label, "Network:PlayerLeftGame" ) == 0;
	if( player == NULL )
		TheInGameUI->message( UnicodeString( u"%ls" ), line.str() );
	else if( !hasLeft || !MatchMessages_note( NOTE_LEFT, player ) )
		TheInGameUI->playerMessage( player, line );

	// People are boneheads. Also play a sound
	static AudioEventRTS leftGameSound("GUIMessageReceived");
	TheAudio->addAudioEvent(&leftGameSound);
}

/* A seat that went quiet reads "lost connection" because it can come back; when its side is destroyed after
	 that (the 5-minute forfeit) it has left for good, and says so then. */
void ConnectionManager::notePlayerGone(Int slot) {
	if ((slot < 0) || (slot >= MAX_SLOTS) || !m_lostShown[slot]) {
		return;
	}
	m_lostShown[slot] = FALSE;
	showPlayerLine(slot, "Network:PlayerLeftGame");
}

PlayerLeaveCode ConnectionManager::disconnectPlayer(Int slot, Bool mayComeBack) {
	// Need to do the deletion of the slot's connection and frame data here.
	PlayerLeaveCode retval = PLAYERLEAVECODE_CLIENT;
	DEBUG_LOG(("ConnectionManager::disconnectPlayer - disconnecting slot %d on frame %d\n", slot, TheGameLogic->getNetworkFrame()));

	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return PLAYERLEAVECODE_UNKNOWN;
	}
	m_rejoinFrameFor[slot] = 0;		// a seat that comes back after this is a new return, on a new frame
	if ((slot != (Int)m_localSlot) && (m_absentSince[slot] == 0)) {
		m_absentSince[slot] = max(TheGameLogic->getNetworkFrame(), (UnsignedInt)1);		// every seat drops it on one frame
	}

	if (TheGameInfo)
	{
		GameSlot *gSlot = TheGameInfo->getSlot( slot );
		if (gSlot && !gSlot->lastFrameInGame())
		{
			DEBUG_LOG(("ConnectionManager::disconnectPlayer(%d) - slot is last in the game on frame %d\n",
				slot, TheGameLogic->getNetworkFrame()));
			gSlot->setLastFrameInGame(TheGameLogic->getNetworkFrame());
		}
	}

	if (m_connections[slot]) {
		showPlayerLine(slot, mayComeBack ? "Network:PlayerLostConnection" : "Network:PlayerLeftGame");
		m_lostShown[slot] = mayComeBack;
	}

	if ((m_frameData[slot] != NULL) && (m_frameData[slot]->getIsQuitting() == FALSE)) {
		DEBUG_LOG(("ConnectionManager::disconnectPlayer - deleting player %d frame data\n", slot));
		m_frameData[slot]->deleteInstance();
		m_frameData[slot] = NULL;
	}

	if (m_connections[slot] != NULL && !m_connections[slot]->isQuitting()) {
		DEBUG_LOG(("ConnectionManager::disconnectPlayer - deleting player %d connection\n", slot));
		m_connections[slot]->deleteInstance();
		m_connections[slot] = NULL;
	}

//	if (playerID == m_localSlot) {
//		TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
//	}

	if (slot == m_packetRouterSlot) {
		// The same walk as getNextPacketRouterSlot, and it used to run off the end of the plan in the
		// same way - see nextPacketRouterSlot in CushionMetrics.cpp.  MAX_SLOTS out means the plan is
		// exhausted, which every reader of m_packetRouterSlot already tests for.
		m_packetRouterSlot = nextPacketRouterSlot(m_packetRouterFallback, MAX_SLOTS, m_packetRouterSlot);
		DEBUG_LOG(("Packet router left.  New packet router is slot %d\n", m_packetRouterSlot));
		retval = PLAYERLEAVECODE_PACKETROUTER;
	}
	if (m_localSlot == slot) {
		DEBUG_LOG(("Disconnecting self\n"));
		retval = PLAYERLEAVECODE_LOCAL;
	}

	// Take the player out of the fallback plan
	Int fallbackindex = 0;
	while ((fallbackindex < MAX_SLOTS) && (m_packetRouterFallback[fallbackindex] != slot)) {
		++fallbackindex;
	}

	for (Int i = fallbackindex; i < MAX_SLOTS-1; ++i) {
		m_packetRouterFallback[i] = m_packetRouterFallback[i+1];
	}
	m_packetRouterFallback[MAX_SLOTS-1] = -1;

	return retval;
}

void ConnectionManager::quitGame() {
	// Need to do the NetDisconnectPlayerCommandMsg creation and sending here.
	NetDisconnectPlayerCommandMsg *disconnectMsg = newInstance(NetDisconnectPlayerCommandMsg);
	disconnectMsg->setDisconnectSlot(m_localSlot);
	disconnectMsg->setPlayerID(m_localSlot);
	// Every other machine reads this to know which frame we left on; quitting through the
	// disconnection menu was the one route that never filled it in.
	disconnectMsg->setDisconnectFrame(TheGameLogic->getNetworkFrame());
	if (DoesCommandRequireACommandID(disconnectMsg->getNetCommandType())) {
		disconnectMsg->setID(GenerateNextCommandID());
	}
	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - about to send disconnect command\n"));
	sendLocalCommandDirect(disconnectMsg, allSlotsBut(m_localSlot));

	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - about to flush connections\n"));
	flushConnections(); // need to do this so our packet actually gets sent before the connections are deleted.
	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - done flushing connections\n"));

	disconnectMsg->detach();

	disconnectLocalPlayer();
}

void ConnectionManager::disconnectLocalPlayer() {
	// kill the frame data and the connections for all the other players.
	DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer()\n"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (i != m_localSlot) {
			disconnectPlayer(i);
		}
	}
}

/**
 * Takes all the commands that are ready to send and sends them right now.
 */
void ConnectionManager::flushConnections() {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != NULL) {
//			DEBUG_LOG(("ConnectionManager::flushConnections - flushing connection to player %d\n", i));
			/*
			if (m_connections[i]->isQueueEmpty()) {
//				DEBUG_LOG(("ConnectionManager::flushConnections - connection queue empty\n"));
			}
			*/
			m_connections[i]->doSend();
		}
	}

	if (m_transport != NULL) {
		m_transport->doSend();
	}
}

UnsignedInt ConnectionManager::getLocalPlayerID() {
	return m_localSlot;
}

UnicodeString ConnectionManager::getPlayerName(Int playerNum) {
	UnicodeString retval;
	if( playerNum == m_localSlot ) {
		retval = m_localUser->GetName();
	}	else if (((m_connections[playerNum] != NULL) && (m_connections[playerNum]->isQuitting() == FALSE))) {
		retval = m_connections[playerNum]->getUser()->GetName();
	}
	return retval;
}

/**
 * Take a user list and make connections and frame data manager objects for each of the players.
 * For now, this is also how we'll determine the packet router fallback plan.
 */
void ConnectionManager::parseUserList(const GameInfo *game)
{
	if (!game)
		return;

	// every machine reads the same game options, so every machine starts the room at the same speed:
	// the native tick, or fewer at the host's slow pick (0.5x, 0.75x), which run-ahead never climbs past
	m_frameMetrics.setMatchFps(GameEngine_roomFramesPerSecond(game->getGameSpeedPercent()));

	Int i;
	Int numUsers = 0;
	m_localSlot = -1;
	DEBUG_LOG(("Local slot is %d\n", game->getLocalSlotNum()));
	for (i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);	// badness, but since we cast right back to const, we should be ok
		if (slot->isHuman())
		{
			if (game->getLocalSlotNum() == i)
			{
				m_localSlot = i;
   			m_localUser->setName(slot->getName());
			}

			if (m_localSlot != i)
			{
				m_connections[i] = newInstance(Connection)();
				m_connections[i]->init();
				m_connections[i]->attachTransport(m_transport);
//				UnsignedShort port = (TheNAT)?TheNAT->getSlotPort(i):8088;
				UnsignedShort port = slot->getPort();
				m_connections[i]->setUser(newInstance(User)(slot->getName(), slot->getIP(), port));
				m_frameData[i] = newInstance(FrameDataManager)(FALSE);
				DEBUG_LOG(("Remote user is at %X:%d\n", slot->getIP(), slot->getPort()));
			}
			else
			{
				DEBUG_LOG(("Local user is %d (%X:%d)\n", m_localSlot, slot->getIP(), slot->getPort()));
				m_frameData[i] = newInstance(FrameDataManager)(TRUE);
			}
			m_frameData[i]->init();
			m_frameData[i]->reset();

			m_packetRouterFallback[numUsers] = i;

			++numUsers;

		}
	}

	// The router is the head of the fallback plan, which is what EA's own commented-out
	// determineRouterFallbackPlan did.  init() hardcodes slot 0 instead, and slot 0 is only in the
	// plan at all if slot 0 holds a human player - otherwise the router was a slot nobody relays for,
	// and the first succession then walked a plan the router was not in.  Built from the shared slot
	// list, so every machine computes the same head without exchanging anything.
	m_packetRouterSlot = m_packetRouterFallback[0];
#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugSetInitFillerIndex(m_localSlot);
#endif

	/*
	if ( numUsers < 2 || m_localSlot == -1 )
	{
		DEBUG_CRASH(("FAILED parseUserList - network game won't work as expected\n"));
		return;
	}

	char * list = strdupAsWindows(buf);
	char *listPtr = list;
	if (!list)
		return;

	User users[MAX_SLOTS];
	int localUser = -1;
	int i;

	for (i=0; i<MAX_SLOTS; i++)
	{
		users[i].setName("");
	}

	char *userStr, *nameStr, *addrStr, *portStr;
	AsciiString addrAsciiStr;

	char *listPos;

	DEBUG_LOG(("ConnectionManager::parseUserList - looking for local user at %d.%d.%d.%d:%d\n",
		(m_localAddr >> 24) & 0xff,
		(m_localAddr >> 16) & 0xff,
		(m_localAddr >> 8) & 0xff,
		m_localAddr & 0xff,
		m_localPort));

	int numUsers = 0;
	while ( (userStr=strtok_r(listPtr, ",", &listPos)) != NULL )
	{
		listPtr = NULL;
		char *pos = NULL;

		nameStr = strtok_r(userStr, "@", &pos);
		addrStr = strtok_r(NULL, "@:", &pos);
		portStr = strtok_r(NULL, ": ", &pos);

		if (!portStr || numUsers >= MAX_SLOTS)
		{
			DEBUG_LOG(("ConnectionManager::parseUserList - (numUsers = %d) FAILED parseUserList with list [%s]\n", numUsers, buf));
			return;
		}

		addrAsciiStr = addrStr;
		UnsignedInt addr = ResolveIP(addrAsciiStr);
		UnsignedInt port = atoi(portStr);

//		if ((m_localAddr != addr) || (m_localPort != port)) {
		if (loginName.compare(nameStr) != 0) {
			m_connections[numUsers] = newInstance(Connection)();
			m_connections[numUsers]->init();
			m_connections[numUsers]->attachTransport(m_transport);
			m_connections[numUsers]->setUser(newInstance(User)(nameStr, addr, port));

			m_frameData[numUsers] = newInstance(FrameDataManager)(FALSE);

			DEBUG_LOG(("ConnectionManager::parseUserList - User %d is %s\n", numUsers, nameStr));
		} else {
			m_localSlot = numUsers;
			m_localUser.setName(nameStr);

			DEBUG_LOG(("ConnectionManager::parseUserList - User %d is %s\n", numUsers, nameStr));
			DEBUG_LOG(("Local user is %d\n", m_localSlot));

			m_frameData[numUsers] = newInstance(FrameDataManager)(TRUE);
		}
		m_frameData[numUsers]->init();
		m_frameData[numUsers]->reset();

		m_packetRouterFallback[numUsers] = numUsers;

		numUsers++;
	}

	if (numUsers < 2 || m_localSlot == -1)
	{
		DEBUG_LOG(("ConnectionManager::parseUserList - FAILED (local user = %d, num players = %d) with list [%s]\n", m_localSlot, numUsers, buf));
		return;
	}

	if (list != NULL) {
		free(list); // from the strdup above.
		list = NULL;
	}
	*/
}

/**
 * Return the number of incoming bytes per second averaged over 30 sec.
 */
Real ConnectionManager::getIncomingBytesPerSecond( void )
{
	if (m_transport)
		return m_transport->getIncomingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of incoming packets per second averaged over the last 30 sec.
 */
Real ConnectionManager::getIncomingPacketsPerSecond( void )
{
	if (m_transport)
		return m_transport->getIncomingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of outgoing bytes per second averaged over the last 30 sec.
 */
Real ConnectionManager::getOutgoingBytesPerSecond( void )
{
	if (m_transport)
		return m_transport->getOutgoingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of outgoing packets per second averaged over the last 30 sec.
 */
Real ConnectionManager::getOutgoingPacketsPerSecond( void )
{
	if (m_transport) {
		return m_transport->getOutgoingPacketsPerSecond();
	} else {
	  return 0.0;
	}
}

/**
 * Return the number of bytes not from generals clients received per second averaged over the last 30 sec.
 */
Real ConnectionManager::getUnknownBytesPerSecond( void )
{
	if (m_transport)
		return m_transport->getUnknownBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number ov packets not from generals clients received per second averaged over the last 30 sec.
 */
Real ConnectionManager::getUnknownPacketsPerSecond( void )
{
	if (m_transport)
		return m_transport->getUnknownPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * Return the smallest packet arrival cushion since this was last called.
 */
UnsignedInt ConnectionManager::getPacketArrivalCushion() {
	UnsignedInt retval = m_smallestPacketArrivalCushion;
	m_smallestPacketArrivalCushion = -1;
	return retval;
}

void ConnectionManager::sendChat(UnicodeString text, SlotMask playerMask, UnsignedInt executionFrame)
{
	NetChatCommandMsg *msg = newInstance(NetChatCommandMsg);
	msg->setText(text);
	msg->setPlayerMask(playerMask);
	msg->setPlayerID(m_localSlot);
	msg->setID(0);
	msg->setExecutionFrame(executionFrame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType()))
	{
		msg->setID(GenerateNextCommandID());
	}
	DEBUG_LOG(("Chat message has ID of %d, mask of %llX, text of %s\n", msg->getID(), (unsigned long long)msg->getPlayerMask(), WideCharAsUtf8( msg->getText().str() ).str()));

	sendLocalCommand(msg, allSlotsBut(m_localSlot));
	processChat(msg);

	msg->detach();
}

/**
 * The local cursor and camera to the players in the mask.  Nothing acks this and nothing resends it:
 * a lost one is replaced by the next a tenth of a second later.  The caller builds the mask from the
 * local player's own alliances, so an enemy is never sent one; the receiver checks again.
 */
void ConnectionManager::sendAllyView(const Short *coords, SlotMask playerMask)
{
	NetAllyViewCommandMsg *msg = newInstance(NetAllyViewCommandMsg);
	for (Int c = 0; c < NetAllyViewCommandMsg::COORD_COUNT; ++c) {
		msg->setCoord(c, coords[c]);
	}
	msg->setPlayerID(m_localSlot);
	msg->setID(0);
	msg->setExecutionFrame(0);

	sendLocalCommand(msg, playerMask & allSlotsBut(m_localSlot));

	msg->detach();
}

void ConnectionManager::processAllyView(NetAllyViewCommandMsg *msg)
{
	Short coords[NetAllyViewCommandMsg::COORD_COUNT];
	for (Int c = 0; c < NetAllyViewCommandMsg::COORD_COUNT; ++c) {
		coords[c] = msg->getCoord(c);
	}
	AllyViews_note(msg->getPlayerID(), coords);
}

void ConnectionManager::sendDisconnectChat(UnicodeString text) {
	NetDisconnectChatCommandMsg *msg = newInstance(NetDisconnectChatCommandMsg);
	msg->setPlayerID(m_localSlot);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setText(text);

	sendLocalCommandDirect(msg, allSlotsBut(m_localSlot));
	processDisconnectChat(msg);
}

UnsignedShort ConnectionManager::sendFileAnnounce(AsciiString path, SlotMask playerMask)
{
	File *theFile = TheLocalFileSystem->openFile(path.str());
	if (!theFile || !theFile->size())
	{
		UnicodeString log;
		log.format(u"Not sending file '%hs' to %llX\n", path.str(), (unsigned long long)playerMask);
		DEBUG_LOG(("%s\n", WideCharAsUtf8( log.str() ).str()));
		if (TheLAN)
			TheLAN->OnChat(UnicodeString(u"sendFile"), 0, log, LANAPI::LANCHAT_SYSTEM);
		return 0;
	}

	theFile->close();

	SlotMask announceMask = allSlotsBut(m_localSlot);
	NetFileAnnounceCommandMsg *announceMsg = newInstance(NetFileAnnounceCommandMsg);
	announceMsg->setPlayerID(m_localSlot);
	if (DoesCommandRequireACommandID(announceMsg->getNetCommandType()) == TRUE) {
		announceMsg->setID(GenerateNextCommandID());
	}
	announceMsg->setRealFilename(path);
	announceMsg->setPlayerMask(playerMask);
	UnsignedShort fileID = GenerateNextCommandID();
	announceMsg->setFileID(fileID);
	DEBUG_LOG(("ConnectionManager::sendFileAnnounce() - creating announce message with ID of %d from %d to mask %llX for '%s' going to %llX as command %d\n",
		announceMsg->getID(), announceMsg->getPlayerID(), (unsigned long long)announceMask, announceMsg->getRealFilename().str(),
		(unsigned long long)announceMsg->getPlayerMask(), announceMsg->getFileID()));

	processFileAnnounce(announceMsg); // set up things for the host

	DEBUG_LOG(("Sending file announce to %llX\n", (unsigned long long)announceMask));
	sendLocalCommand(announceMsg, announceMask);
	announceMsg->detach();

	return fileID;
}

void ConnectionManager::sendFile(AsciiString path, SlotMask playerMask, UnsignedShort commandID)
{
	File *theFile = TheLocalFileSystem->openFile(path.str());
	if (!theFile || !theFile->size())
	{
		UnicodeString log;
		log.format(u"Not sending file '%hs' to %llX\n", path.str(), (unsigned long long)playerMask);
		DEBUG_LOG(("%s\n", WideCharAsUtf8( log.str() ).str()));
		if (TheLAN)
			TheLAN->OnChat(UnicodeString(u"sendFile"), 0, log, LANAPI::LANCHAT_SYSTEM);
		return;
	}

	Int len = theFile->size();
	char *buf = theFile->readEntireAndClose();

	// compress Targas
#ifdef COMPRESS_TARGAS
	char *compressedBuf = NULL;
	Int compressedLen = path.endsWith(".tga")?CompressionManager::getMaxCompressedSize(len, CompressionManager::getPreferredCompression()):0;
	Int compressedSize = 0;
	if (compressedLen)
		compressedSize = CompressionManager::compressData(CompressionManager::getPreferredCompression(),
		buf, len, compressedBuf, compressedLen);

	if (compressedBuf && !compressedSize)
	{
		delete[] compressedBuf;
		compressedBuf = NULL;
	}
#endif // COMPRESS_TARGAS

	NetFileCommandMsg *fileMsg = newInstance(NetFileCommandMsg);
	fileMsg->setPlayerID(m_localSlot);
	fileMsg->setID(commandID);
	fileMsg->setRealFilename(path);
#ifdef COMPRESS_TARGAS
	if (compressedBuf)
	{
		DEBUG_LOG(("Compressed '%s' from %d to %d (%g%%) before transfer\n", path.str(), len, compressedSize,
			(Real)compressedSize/(Real)len*100.0f));
		fileMsg->setFileData((unsigned char *)compressedBuf, compressedSize);
	}
	else
#endif // COMPRESS_TARGAS
	{
		fileMsg->setFileData((unsigned char *)buf, len);
	}

	DEBUG_LOG(("ConnectionManager::sendFile() - creating file message with ID of %d for '%s' going to %llX from %d, size of %d\n",
		fileMsg->getID(), fileMsg->getRealFilename().str(), (unsigned long long)playerMask, fileMsg->getPlayerID(), fileMsg->getFileLength()));

	delete[] buf;
	buf = NULL;
#ifdef COMPRESS_TARGAS
	if (compressedBuf)
	{
		delete[] compressedBuf;
		compressedBuf = NULL;
	}
#endif // COMPRESS_TARGAS

	DEBUG_LOG(("Sending file: '%s', len %d, to %llX\n", path.str(), len, (unsigned long long)playerMask));

	sendLocalCommand(fileMsg, playerMask);

	fileMsg->detach();
}

Int ConnectionManager::getFileTransferProgress(Int playerID, AsciiString path)
{
	FileCommandMap::iterator commandIt = s_fileCommandMap.begin();
	while (commandIt != s_fileCommandMap.end())
	{
		//DEBUG_LOG(("ConnectionManager::getFileTransferProgress(%s): looking at existing transfer of '%s'\n",
		//	path.str(), commandIt->second.str()));
		if (commandIt->second == path)
		{
			return s_fileProgressMap[playerID][commandIt->first];
		}
		++commandIt;
	}
	//DEBUG_LOG(("Falling back to 0, since we couldn't find the map\n"));
	DEBUG_LOG(("ConnectionManager::getFileTransferProgress: path %s not found\n",path.str()));
	return 0;
}


void ConnectionManager::voteForPlayerDisconnect(Int slot) {
	if (m_disconnectManager != NULL) {
		m_disconnectManager->voteForPlayerDisconnect(slot, this);
	}
}

Int ConnectionManager::getNumPlayers()
{
	Int retval = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (isPlayerConnected(i)) {
			++retval;
		}
	}

	return retval;
}

void ConnectionManager::updateLoadProgress( Int progress )
{
	NetProgressCommandMsg *msg = newInstance(NetProgressCommandMsg);
	msg->setPercentage( progress );
	msg->setPlayerID( m_localSlot );
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	processProgress(msg);
	sendLocalCommand(msg, allSlotsBut(m_localSlot));

	msg->detach();
}

void ConnectionManager::loadProgressComplete()
{
	NetCommandMsg *msg = newInstance(NetCommandMsg);
	msg->setPlayerID( m_localSlot );
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setNetCommandType(NETCOMMANDTYPE_LOADCOMPLETE);
	processLoadComplete(msg);
	sendLocalCommand(msg, allSlotsBut(m_localSlot));

	msg->detach();
}

void ConnectionManager::sendTimeOutGameStart()
{
	NetCommandMsg *msg = newInstance(NetCommandMsg);
	msg->setPlayerID( m_localSlot );
	msg->setNetCommandType(NETCOMMANDTYPE_TIMEOUTSTART);
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	processTimeOutGameStart(msg);
	sendLocalCommand(msg, allSlotsBut(m_localSlot));

	msg->detach();
}

Bool ConnectionManager::isPacketRouter( void )
{
	return m_localSlot == m_packetRouterSlot;
}

Int ConnectionManager::getAverageFPS( void )
{
	return m_frameMetrics.getAverageFPS();
}

Int ConnectionManager::getSlotAverageFPS(Int slot) {
	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return -1;
	}
	return m_fpsAverages[slot];
}

/// the slot's last reported round trip, in seconds: its worst link to any other player, or 0
Real ConnectionManager::getSlotAverageLatency(Int slot) {
	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return 0.0f;
	}
	return m_latencyAverages[slot];
}

/// the player whose frame rate sets the room's speed, as the packet router picks him, or -1 when
/// he keeps up with the match anyway
Int ConnectionManager::getSlowestSlot( void ) {
	Int minFps;
	Int minFpsPlayer;
	getMinimumFps(minFps, minFpsPlayer);
	// nobody is holding the room back while everyone keeps within 10 % of the match's speed; a frame
	// or two of jitter under the cap would otherwise light a different player every half second
	if (minFps * 10 >= getMatchFps() * 9) {
		return -1;
	}
	return minFpsPlayer;
}

/**
 * How long since anything at all arrived that originated with this player.  Zero for a slot we
 * have no connection to, and for one we have never heard from - in both cases there is nothing
 * to hold against them.
 */
UnsignedInt ConnectionManager::getTimeSinceLastPacketFrom( Int slot ) const
{
	if ((slot < 0) || (slot >= MAX_SLOTS))
		return 0;
	if (m_connections[slot] == NULL)
		return 0;
	if (m_lastHeardFrom[slot] == 0)
		return 0;

	time_t now = Clock_Milliseconds();
	if (now <= m_lastHeardFrom[slot])
		return 0;

	return (UnsignedInt)(now - m_lastHeardFrom[slot]);
}

/**
 * The longest any connected player has gone without sending us anything.  This is the number that
 * separates "the game is slow" from "somebody has gone away" - see StallJudgement.h.
 */
UnsignedInt ConnectionManager::getWorstSilenceMS( void ) const
{
	UnsignedInt worst = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (i == (Int)m_localSlot)
			continue;					// we always hear ourselves

		UnsignedInt silence = getTimeSinceLastPacketFrom( i );
		if (silence > worst)
			worst = silence;
	}
	return worst;
}

#if defined(_DEBUG) || defined(_INTERNAL)
void ConnectionManager::debugPrintConnectionCommands() {
	DEBUG_LOG(("ConnectionManager::debugPrintConnectionCommands - begin commands\n"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != NULL) {
			DEBUG_LOG(("ConnectionManager::debugPrintConnectionCommands - commands for connection %d\n", i));
			m_connections[i]->debugPrintCommands();
		}
	}
	DEBUG_LOG(("ConnectionManager::debugPrintConnectionCommands - end commands\n"));
}
#endif

void ConnectionManager::notifyOthersOfCurrentFrame(Int frame) {
	NetDisconnectFrameCommandMsg *msg = newInstance(NetDisconnectFrameCommandMsg);

	msg->setPlayerID(m_localSlot);
	msg->setDisconnectFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

	DEBUG_LOG(("ConnectionManager::notifyOthersOfCurrentFrame - sending disconnect frame of %d, command ID = %d\n", frame, msg->getID()));
	sendLocalCommandDirect(msg, allSlotsBut(m_localSlot));
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	ref->setRelay(slotBit(m_localSlot));
	m_disconnectManager->processDisconnectCommand(ref, this);
	ref->deleteInstance();

	msg->detach();

	DEBUG_LOG(("ConnectionManager::notifyOthersOfCurrentFrame - start screen on debug stuff\n"));
#if defined(_DEBUG) || defined(_INTERNAL)
	debugPrintConnectionCommands();
#endif
}

void ConnectionManager::notifyOthersOfNewFrame(UnsignedInt frame) {
	NetDisconnectScreenOffCommandMsg *msg = newInstance(NetDisconnectScreenOffCommandMsg);

	msg->setPlayerID(m_localSlot);
	msg->setNewFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

	sendLocalCommandDirect(msg, allSlotsBut(m_localSlot));
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	ref->setRelay(slotBit(m_localSlot));
	m_disconnectManager->processDisconnectCommand(ref, this);
	ref->deleteInstance();

	msg->detach();
}

void ConnectionManager::sendFrameDataToPlayer(UnsignedInt playerID, UnsignedInt startingFrame) {
	DEBUG_LOG(("ConnectionManager::sendFrameDataToPlayer - sending frame data to player %d starting with frame %d\n", playerID, startingFrame));
	for (UnsignedInt frame = startingFrame; frame < TheGameLogic->getNetworkFrame(); ++frame) {
		sendSingleFrameToPlayer(playerID, frame);
	}

	/* EA stopped at the frame this machine is on, which is enough for a player who fell behind and
		 nothing for one on the same frame: when both machines lose the other's frame info for the
		 frame they are both on, each asks, each finds nothing below its own frame to send, and the
		 match hangs until the disconnect screen.  -latAvg 120 -packetloss 5 did it at frame 30 on the
		 retail pacing as well as with the network catch-up.  Our own frames from here up to the last
		 one announced are final - processFrameTick only runs once no command can land on that frame
		 any more - so those go too.  Other players' frames past ours are not ours to vouch for. */
	const Int firstUnplayed = ((Int)startingFrame > (Int)TheGameLogic->getNetworkFrame()) ? (Int)startingFrame : (Int)TheGameLogic->getNetworkFrame();
	for (Int frame = firstUnplayed; frame <= m_lastFrameTickSent; ++frame) {
		sendSlotFrameToPlayer(playerID, m_localSlot, frame);
	}
	DEBUG_LOG(("ConnectionManager::sendFrameDataToPlayer - done sending commands to player %d\n", playerID));
}

void ConnectionManager::sendSingleFrameToPlayer(UnsignedInt playerID, UnsignedInt frame) {
	if (frameIsTooOldToResend(TheGameLogic->getNetworkFrame(), frame, FRAMES_TO_KEEP)) {
		DEBUG_LOG(("ConnectionManager::sendSingleFrameToPlayer - player %d requested frame %d when we are on frame %d, this is too far in the past.\n", playerID, frame, TheGameLogic->getNetworkFrame()));
		return;
	}

	DEBUG_LOG(("ConnectionManager::sendFrameDataToPlayer - sending data for frame %d\n", frame));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((m_frameData[i] != NULL) && (i != playerID)) { // no need to send his own commands to him.
			sendSlotFrameToPlayer(playerID, i, frame);
		}
	}
}

/** One slot's commands for one frame, then its frame info, the way sendSingleFrameToPlayer always
		sent every slot's. */
void ConnectionManager::sendSlotFrameToPlayer(UnsignedInt playerID, UnsignedInt slot, UnsignedInt frame) {
	SlotMask relay = slotBit(playerID);

	NetCommandList *list = m_frameData[slot]->getFrameCommandList(frame);
	if (list != NULL) {
		NetCommandRef *ref = list->getFirstMessage();
		while (ref != NULL) {
			DEBUG_LOG(("ConnectionManager::sendFrameDataToPlayer - sending command %d from player %d to player %d using relay 0x%llx\n", ref->getCommand()->getID(), slot, playerID, (unsigned long long)relay));
			sendLocalCommandDirect(ref->getCommand(), relay);
			ref = ref->getNext();
		}
	}
	/* A command is known by its author and id together, and ours is the only id counter we own.  EA
		 stamped another slot's frame info with an id from that counter, and the counters run nearly in
		 step, so the copy could carry the very id of a command that slot really had in flight: the
		 receiver's ack then cleared that command from a queue still owing it, and a packet holding both
		 kept one.  Another slot's frame info goes out under the id its author gave it, and not at all
		 when it never reached us, since then we have no count to vouch for either. */
	Int frameInfoID = (slot == m_localSlot) ? (Int)GenerateNextCommandID() : m_frameData[slot]->getFrameInfoID(frame);
	if (frameInfoID < 0) {
		return;
	}
	UnsignedInt frameCommandCount = m_frameData[slot]->getFrameCommandCount(frame);
	NetFrameCommandMsg *msg = newInstance(NetFrameCommandMsg);
	msg->setExecutionFrame(frame);
	msg->setCommandCount(frameCommandCount);
	msg->setID((UnsignedShort)frameInfoID);
	msg->setPlayerID(slot);
	DEBUG_LOG(("ConnectionManager::sendFrameDataToPlayer - sending frame info from player %d to player %d for frame %d with command count %d and ID %d and relay 0x%llx\n", slot, playerID, msg->getExecutionFrame(), msg->getCommandCount(), msg->getID(), (unsigned long long)relay));
	sendLocalCommandDirect(msg, relay);
	msg->detach();
}

UnsignedInt ConnectionManager::getNextPacketRouterSlot(UnsignedInt playerID) {
	return nextPacketRouterSlot(m_packetRouterFallback, MAX_SLOTS, playerID);
}

void ConnectionManager::requestFrameDataResend(Int playerID, UnsignedInt frame) {
	NetFrameResendRequestCommandMsg *msg = newInstance(NetFrameResendRequestCommandMsg);
	msg->setPlayerID(m_localSlot);
	msg->setFrameToResend(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

	if (isPlayerConnected(playerID) == FALSE) {
		playerID = 0;
		while ((playerID < MAX_SLOTS) && (isPlayerConnected(playerID) == FALSE)) {
			++playerID;
		}
	}

	if (playerID < MAX_SLOTS) {
		sendLocalCommandDirect(msg, slotBit(playerID));
	}

	msg->detach();
}