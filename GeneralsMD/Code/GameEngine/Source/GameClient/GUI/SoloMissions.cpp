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

// FILE: SoloMissions.cpp /////////////////////////////////////////////////////////////////////////
//
// The offline game's Missions page (SoloShell.h): the online one (MissionsPage.h) with what is won on this computer
// (MissionRecord.h).  Nothing in it is locked.  The second seat is somebody's on the LAN.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GlobalData.h"
#include "Common/MissionRecord.h"
#include "Common/SkirmishBattleHonors.h"
#include "Common/SkirmishPreferences.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameText.h"
#include "GameClient/MissionsPage.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/OnlineProfilePage.h"
#include "GameClient/SoloLan.h"
#include "GameClient/SoloShell.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/Online/OnlineQueues.h"

static MissionRecord *s_record = NULL;		///< while the page is there
static AsciiString s_name;								///< as homeName reads it
static const Image *s_face = NULL;				///< his last army's
static Bool s_isStarted = FALSE;					///< the mission is about to load

static MissionsFacts readFacts( void )
{
	MissionsFacts facts;
	facts.mayPick = TRUE;
	facts.rowsFoot = PLAY_BOTTOM;
	facts.serverPing = -1;
	MissionSeat &mine = facts.seats[ 0 ];
	mine.isTaken = mine.isMine = mine.isReady = TRUE;
	mine.nick = s_name;
	mine.face = s_face;
	return facts;
}

static Int won( const AsciiString &campaign, AsciiString &best )
{
	best = s_record->getBest( campaign );
	return MissionRecord::firstToWin( best, best.getLength() );
}

static Int openMissions( const AsciiString &, Int count )
{
	return count;
}

static void picked( const CoopPick & )
{
	// nobody follows him
}

static void lookAt( Int )
{
	// the only seat taken is his own
}

/// the picked mission for two: a room of it on the LAN
static void drawUnderSeats( const OnlineBoard &board, Real right, Real top, Real )
{
	enum { HEAD_AT = 22, WORDS_AT = 50, LINE = 23, LINES = 4, KEY_UNDER = 2, KEY_TALL = 42 };
	board.head( 0, top + HEAD_AT, "GUI:SoloForTwo" );
	const std::vector<UnicodeString> &words = homeLines( TheGameText->fetch( "GUI:SoloForTwoWords" ), homeFont( HOME_TAB_TEXT ), homePx( right ), LINES );
	for (size_t i = 0; i < words.size(); ++i)
		board.words( 0, top + WORDS_AT + i * LINE, words[ i ], HOME_TAB_TEXT, UIStyle::INK );
	const Real key = top + WORDS_AT + words.size() * LINE + KEY_UNDER;
	homeKey( board.pane, board.at( 0, key, right, key + KEY_TALL ), TheGameText->fetch( "GUI:SoloOpenOnLan" ), soloLanMission, 0, !TheGlobalData->m_noMultiplayer, HOME_TAB_TEXT );
}

static const MissionsActions ACTIONS = { won, openMissions, picked, lookAt, drawUnderSeats };

static void pressStart( Int )
{
	s_isStarted = TRUE;
	MissionRecord::notePlayed( missionsPagePick().campaign );
	missionsPageStart();
}

static Bool isWaiting( void )
{
	return s_isStarted;
}

static void drawPage( GameWindow *pane, WinInstanceData * )
{
	homePaneBegin( pane );
	homeStandOn( TRUE );
	homeHead( FALSE );
	missionsPageDraw( pane, readFacts() );
	homeMainKey( pane, homePlayBox(), UIStyle::capitals( TheGameText->fetch( "GUI:DirectStrikeStart" ) ), TheGameText->fetch( "GUI:MissionAlone" ), pressStart,
		!s_isStarted, TRUE, UIStyle::MENU_TEXT_BOX_TITLE );
	homeStandOn( FALSE );
}

/// the page opens on the campaign the home offers, the one he started or won a mission of last
static void followRecord( void )
{
	const AsciiString last = s_record->getLastCampaign();
	Campaign *campaign = TheCampaignManager->findCampaign( last );
	if (campaign == NULL)
		return;
	CoopPick pick = missionsPagePick();
	pick.kind = GameInfo::COOP_KIND_CAMPAIGN;
	pick.campaign = last;
	pick.general = -1;
	for (Int general = 0; campaign->isChallengeCampaign() && general < NUM_GENERALS; ++general)
		if (last.compareNoCase( TheChallengeGenerals->getChallengeGenerals()[ general ].getCampaign() ) == 0)
		{
			pick.kind = GameInfo::COOP_KIND_CHALLENGE;
			pick.general = general;
		}
	missionsPageFollow( pick );
}

void SoloMissionsInit( WindowLayout *layout, void * )
{
	s_isStarted = FALSE;
	s_record = NEW MissionRecord;
	s_name = OnlineNickBytes( SkirmishPreferences().getUserName() );
	s_face = homeArmyPicture( soloLastArmy() );
	followRecord();
	missionsPageOpen( ACTIONS );

	SoloPage page = {};
	page.master = "SoloMissions.wnd";
	page.parent = "SoloMissionsParent";
	page.tab = UIStyle::SOLO_TAB_MISSIONS;
	page.draw = drawPage;
	page.busy = isWaiting;
	soloOpen( layout, page );
}

void SoloMissionsUpdate( WindowLayout *layout, void * )
{
	if (!s_isStarted)
		soloTick( layout );
}

void SoloMissionsShutdown( WindowLayout *layout, void * )
{
	soloClose( layout );
	delete s_record;
	s_record = NULL;
}
