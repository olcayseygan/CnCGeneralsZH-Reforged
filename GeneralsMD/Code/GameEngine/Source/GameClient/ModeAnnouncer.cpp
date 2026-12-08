// The mode announcers (ModeAnnouncer.h).  Apocalypse speaks with Arnold, Direct Strike with Charlie;
// each moment is one AudioEvent in AnnouncerReforged.ini whose takes are random alternatives.
//
// Thread: LOGIC-THREAD.md.  The directors call in from the tick; every entry point defers itself to
// the tick's end (LOGIC_AFTER_TICK), so the body runs on the main thread between ticks, reads the
// local player there and plays nothing the logic can see.  Each line is logged as HEADLESS ANNOUNCER
// whoever hears it, so a headless observer run shows every moment.
//
// One voice at a time: a line waits behind the one playing, a line that waited too long is dropped,
// and the same line said again inside its cooldown is dropped at the door.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/ModeAnnouncer.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/GlobalData.h"
#include "Common/LogicThread.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"

#include <deque>
#include <map>
#include <string>

namespace
{
	enum
	{
		QUEUE_MOST = 3,							///< lines waiting behind the one playing; a fourth is dropped
		WAIT_MOST_SECONDS = 6				///< a line not started this long after its moment is stale
	};

	struct Pending
	{
		const char *line;
		UnsignedInt frame;
	};

	std::deque<Pending> theQueue;
	std::map<std::string, UnsignedInt> theLastSaid;		///< line to the logic frame it was last let in
	AudioHandle thePlaying = 0;
	UnsignedInt theStanding = 0;		///< seats holding objects at the last watchSeats, by player index
	Bool theStandingKnown = FALSE;

	Bool coolingDown( const char *line, Int cooldownSeconds, UnsignedInt now )
	{
		std::map<std::string, UnsignedInt>::iterator it = theLastSaid.find( line );
		if( it != theLastSaid.end() && now < it->second + (UnsignedInt)cooldownSeconds * LOGICFRAMES_PER_SECOND )
			return TRUE;
		theLastSaid[ line ] = now;
		return FALSE;
	}

	void enqueue( const char *line, Int cooldownSeconds, const char *why )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if( coolingDown( line, cooldownSeconds, now ) )
		{
			DEBUG_LOG(( "HEADLESS ANNOUNCER: frame %u %s (%s) dropped, said within %d s\n", now, line, why, cooldownSeconds ));
			return;
		}
		if( (Int)theQueue.size() >= QUEUE_MOST )
		{
			DEBUG_LOG(( "HEADLESS ANNOUNCER: frame %u %s (%s) dropped, %d waiting\n", now, line, why, (Int)theQueue.size() ));
			return;
		}
		DEBUG_LOG(( "HEADLESS ANNOUNCER: frame %u %s (%s)\n", now, line, why ));
		Pending p;
		p.line = line;
		p.frame = now;
		theQueue.push_back( p );
	}

	/// the seat this machine plays, NULL for an observer
	Player *localSeat( void )
	{
		Player *local = ThePlayerList != NULL ? ThePlayerList->getLocalPlayer() : NULL;
		if( local == NULL || !local->isPlayableSide() || local->isPlayerObserver() )
			return NULL;
		return local;
	}
}

//-------------------------------------------------------------------------------------------------
void ModeAnnouncer_say( const char *line, Int cooldownSeconds )
{
	LOGIC_AFTER_TICK( [=]() { ModeAnnouncer_say( line, cooldownSeconds ); } );
	if( line != NULL && TheGameLogic != NULL )
		enqueue( line, cooldownSeconds, "everyone" );
}

//-------------------------------------------------------------------------------------------------
void ModeAnnouncer_sayTo( Int playerIndex, Bool allies, const char *ours, const char *theirs, Int cooldownSeconds )
{
	LOGIC_AFTER_TICK( [=]() { ModeAnnouncer_sayTo( playerIndex, allies, ours, theirs, cooldownSeconds ); } );
	if( TheGameLogic == NULL || ThePlayerList == NULL )
		return;
	Player *player = ThePlayerList->getNthPlayer( playerIndex );
	Player *local = localSeat();
	if( player == NULL )
		return;
	if( local == NULL )
	{
		DEBUG_LOG(( "HEADLESS ANNOUNCER: frame %u player %d: %s to %s, %s to the rest; the observer hears neither\n",
								TheGameLogic->getFrame(), playerIndex, ours ? ours : "nothing", allies ? "his team" : "him", theirs ? theirs : "nothing" ));
		return;
	}
	const Bool mine = local == player || ( allies && local->getRelationship( player->getDefaultTeam() ) == ALLIES );
	const char *line = mine ? ours : theirs;
	if( line != NULL )
		enqueue( line, cooldownSeconds, mine ? "ours" : "theirs" );
}

//-------------------------------------------------------------------------------------------------
void ModeAnnouncer_watchSeats( const char *fallen, const char *allyFallen )
{
	LOGIC_AFTER_TICK( [=]() { ModeAnnouncer_watchSeats( fallen, allyFallen ); } );
	if( ThePlayerList == NULL )
		return;
	UnsignedInt standing = 0;
	for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < 32; ++i )
	{
		const Player *p = ThePlayerList->getNthPlayer( i );
		if( p != NULL && p->isPlayableSide() && !p->isPlayerObserver() && p->hasAnyObjects() )
			standing |= 1u << i;
	}
	const UnsignedInt fell = theStandingKnown ? theStanding & ~standing : 0;
	theStanding = standing;
	theStandingKnown = TRUE;
	for( Int i = 0; i < 32; ++i )
		if( fell & ( 1u << i ) )
			ModeAnnouncer_sayTo( i, FALSE, fallen, allyFallen, 0 );
}

//-------------------------------------------------------------------------------------------------
void ModeAnnouncer_update( void )
{
	if( TheGlobalData != NULL && TheGlobalData->m_disableAIContent )
	{
		theQueue.clear();
		return;
	}
	if( theQueue.empty() || TheAudio == NULL || TheGameLogic == NULL )
		return;
	if( thePlaying != 0 && TheAudio->isCurrentlyPlaying( thePlaying ) )
		return;
	thePlaying = 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	while( !theQueue.empty() )
	{
		const Pending p = theQueue.front();
		theQueue.pop_front();
		if( now > p.frame + WAIT_MOST_SECONDS * LOGICFRAMES_PER_SECOND )
		{
			DEBUG_LOG(( "HEADLESS ANNOUNCER: frame %u %s stale, dropped\n", now, p.line ));
			continue;
		}
		if( TheGlobalData->m_headless || TheGlobalData->m_announcerVolume <= 0 )
			return;
		// the Announcer slider (Options > Audio) over the line's own volume
		AudioEventRTS event( p.line );
		TheAudio->getInfoForAudioEvent( &event );
		event.setVolume( event.getVolume() * TheGlobalData->m_announcerVolume / 100.0f );
		thePlaying = TheAudio->addAudioEvent( &event );
		return;
	}
}

//-------------------------------------------------------------------------------------------------
void ModeAnnouncer_reset( void )
{
	theQueue.clear();
	theLastSaid.clear();
	thePlaying = 0;
	theStanding = 0;
	theStandingKnown = FALSE;
}
