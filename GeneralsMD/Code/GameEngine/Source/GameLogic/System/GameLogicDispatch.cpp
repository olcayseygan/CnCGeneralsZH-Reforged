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

// FILE: GameLogicDispatch.cpp ////////////////////////////////////////////////////////////////////
// Author: Mike Booth, Colin Day
// Description: Message logic to drive the game play
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Lib/WideCharFns.h"

#include "Common/ActionManager.h"
#include "Common/CRCDebug.h"
#include "Common/DrawnPath.h"
#include "Common/GameAudio.h"
#include "Common/LogicThread.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/Player.h"
#include "Common/Science.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"
#include "Common/BuildAssistant.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/StatsCollector.h"
#include "Common/Radar.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/ApocalypseDirector.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/DirectStrikeStats.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIGuard.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
/** Which builder takes a structure job: the free one nearest the site, or failing that the
	* nearest one at all.  Free = no build/repair task and not hauling supplies; a builder that
	* is merely walking somewhere counts.  Fed from the selection, or from every builder of the
	* player when no builder is selected (the control bar's stand-in builder context).  Only a
	* builder whose command set has the structure counts: a GLA worker switched to its fake
	* structures builds those and the real ones only from the other page, and a captured dozer
	* builds its own side's. */
//-------------------------------------------------------------------------------------------------
struct BuilderPick
{
	const ThingTemplate *place;
	Coord3D loc;
	Object *idle;
	Real idleDistSqr;
	Object *any;
	Real anyDistSqr;
};

static void considerBuilder( Object *candidate, BuilderPick *pick )
{
	if( candidate == NULL || candidate->isEffectivelyDead() )
		return;
	if( candidate->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || candidate->testStatus( OBJECT_STATUS_SOLD ) )
		return;
	AIUpdateInterface *ai = candidate->getAI();
	DozerAIInterface *dozer = ai ? ai->getDozerAIInterface() : NULL;
	if( dozer == NULL )
		return;
	if( !TheBuildAssistant->isPossibleToMakeUnit( candidate, pick->place ) )
		return;
	// the button the player pressed: a mission's script-only build or one an upgrade still locks is
	// not on this builder's bar, so a forged or stale order cannot raise it
	if( !TheBuildAssistant->offersPlayerBuildButton( candidate, pick->place ) )
		return;

	Real dx = candidate->getPosition()->x - pick->loc.x;
	Real dy = candidate->getPosition()->y - pick->loc.y;
	Real distSqr = dx*dx + dy*dy;
	if( distSqr < pick->anyDistSqr )
	{
		pick->any = candidate;
		pick->anyDistSqr = distSqr;
	}
	const SupplyTruckAIInterface *supply = ai->getSupplyTruckAIInterface();
	Bool hauling = supply && supply->isCurrentlyFerryingSupplies();
	if( !dozer->isAnyTaskPending() && !hauling && distSqr < pick->idleDistSqr )
	{
		pick->idle = candidate;
		pick->idleDistSqr = distSqr;
	}
}

static void considerBuilderProc( Object *obj, void *userData )
{
	considerBuilder( obj, (BuilderPick *)userData );
}

//-------------------------------------------------------------------------------------------------
/** The sidebar's repair cursor (MSG_DO_REPAIR with its second argument): of the player's builders
	* the game lets repair `target` (ActionManager::canRepairObject, what a right click with one
	* selected asks: a dozer or worker, out of any transport, the target damaged, finished, no bridge
	* or rebuild hole), the free one nearest it, failing that the nearest one at all, the lower
	* ObjectID on an equal distance.  Free as BuilderPick has it.  NULL when none can. */
//-------------------------------------------------------------------------------------------------
struct RepairPick
{
	const Object *target;
	Object *best[ 2 ];				///< [0] the free one, [1] any
	Real bestDistSqr[ 2 ];
};

static void considerRepairer( Object *obj, void *userData )
{
	RepairPick *pick = (RepairPick *)userData;
	if( obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_SOLD ) )
		return;
	AIUpdateInterface *ai = obj->getAI();
	DozerAIInterface *dozer = ai ? ai->getDozerAIInterface() : NULL;
	if( dozer == NULL || !TheActionManager->canRepairObject( obj, pick->target, CMD_FROM_PLAYER ) )
		return;

	const Real dx = obj->getPosition()->x - pick->target->getPosition()->x;
	const Real dy = obj->getPosition()->y - pick->target->getPosition()->y;
	const Real distSqr = dx*dx + dy*dy;
	const SupplyTruckAIInterface *supply = ai->getSupplyTruckAIInterface();
	const Bool free = !dozer->isAnyTaskPending() && !( supply && supply->isCurrentlyFerryingSupplies() );
	for( Int k = free ? 0 : 1; k < 2; k++ )
	{
		if( pick->best[ k ] == NULL || distSqr < pick->bestDistSqr[ k ]
				|| ( distSqr == pick->bestDistSqr[ k ] && obj->getID() < pick->best[ k ]->getID() ) )
		{
			pick->best[ k ] = obj;
			pick->bestDistSqr[ k ] = distSqr;
		}
	}
}

static Object *pickRepairBuilder( Player *player, const Object *target )
{
	RepairPick pick = { target, { NULL, NULL }, { 0.0f, 0.0f } };
	player->iterateObjects( considerRepairer, &pick );
	return pick.best[ 0 ] ? pick.best[ 0 ] : pick.best[ 1 ];
}
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/RadarCoverageBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Weapon.h"

#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GameConsole.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/Shell.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#include "GameClient/LookAtXlat.h"

#include "GameNetwork/NetworkInterface.h"


#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


#define MAX_PATH_SUBJECTS 64
static Bool theBuildPlan = false;
static Object *thePlanSubject[ MAX_PATH_SUBJECTS ];
static int thePlanSubjectCount = 0;
//static WindowLayout *background = NULL;

// ------------------------------------------------------------------------------------------------
/** Issue the movement command to the object */
// ------------------------------------------------------------------------------------------------
static void doMoveTo( Object *obj, const Coord3D *pos )
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	DEBUG_ASSERTCRASH(ai, ("Attemped doMoveTo() on an Object with no AI\n"));
	if (ai)
	{
		if (theBuildPlan)
		{
			int i;

			// if this object isn't in the buildPlan set, add it
			for( i=0; i<thePlanSubjectCount; i++ )
				if (thePlanSubject[i] == obj)
					break;

			if (i == thePlanSubjectCount)
				thePlanSubject[ thePlanSubjectCount++ ] = obj;

			ai->queueWaypoint( pos );
		}
		else
		{
			ai->clearWaypointQueue();
			obj->leaveGroup();
			obj->releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.
			ai->aiMoveToPosition( pos, CMD_FROM_PLAYER );
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static void doSetRallyPoint( Object *obj, const Coord3D& pos, Object *enterTarget = NULL )
{
	Bool isLocalPlayer = obj->isLocallyControlled();

	//
	// we must be able to find a path from the object to the point they have chosen, cause setting
	// a rally point at a invalid location would suck.  To be super nice, we have to make sure
	// that every type of object that can be created from the thing setting the rally point
	// can actually find a path from the thing to the point
	//

	// to see the never-finished code to check all locomotor sets, see past revs of GUICommandTranslator.cpp -MDC

	//
	// for now, just use the basic human locomotor ... and enable the above code when Steven
	// tells me how to get the locomotor sets based on a thing template (CBD)
	//
	NameKeyType key = NAMEKEY( "BasicHumanLocomotor" );
	LocomotorSet locomotorSet;
	locomotorSet.addLocomotor( TheLocomotorStore->findLocomotorTemplate( key ) );
	// A building's middle is inside its footprint, where no path ends; each unit's own door check
	// answers for a rally point set on one, when it comes out.
	if( enterTarget == NULL && TheAI->pathfinder()->clientSafeQuickDoesPathExist( locomotorSet, obj->getPosition(), &pos ) == FALSE )
	{

		// user feedback
		if( isLocalPlayer )
		{

			// display error message to user
			TheInGameUI->message( TheGameText->fetch( "GUI:RallyPointNoPath" ) );

			// play the no can do sound
			static AudioEventRTS rallyNotSet("UnableToSetRallyPoint");
			rallyNotSet.setPosition(&pos);
			TheAudio->addAudioEvent(&rallyNotSet);

		}  // end if

		return;

	}  // end if

	// feedback to the player
	if( isLocalPlayer )
	{

		// print a message to the user
		UnicodeString info;
		info.format( TheGameText->fetch( "GUI:RallyPointSet" ), 
								 obj->getTemplate()->getDisplayName().str() );
		TheInGameUI->message( info );

		// play a sound for setting the rally point
		static AudioEventRTS rallyPointSet("RallyPointSet");
		rallyPointSet.setPosition(&pos);
		rallyPointSet.setPlayerIndex(obj->getControllingPlayer()->getPlayerIndex());
		TheAudio->addAudioEvent(&rallyPointSet);

		// mark the UI as dirty so that we re-evaluate the selection and show the rally point
		Drawable *draw = obj->getDrawable();
		if( draw && LogicThread::isSelectedForTick( draw ) )
			TheControlBar->markUIDirty();

	}  // end if

	// if this object has a ProductionExitUpdate interface, we are setting a rally point
	ExitInterface *exitInterface = obj->getObjectExitInterface();
	if( exitInterface )
	{
		// set the rally point, and what stands on it to get into (setRallyPoint forgets the last one)
		exitInterface->setRallyPoint( &pos );
		if( enterTarget )
			exitInterface->setRallyPointTarget( enterTarget->getID() );

	}

}

// ------------------------------------------------------------------------------------------------
/** The building goes back to what it was before its first rally point: whatever it makes stops
	* at the natural rally point by the door. */
// ------------------------------------------------------------------------------------------------
static void doClearRallyPoint( Object *obj )
{
	// the id came off the message, so it may name something that produces nothing
	ExitInterface *exitInterface = obj->getObjectExitInterface();
	if( exitInterface )
		exitInterface->clearRallyPoint();

	DEBUG_LOG(( "RALLY CLEAR: frame %d object %d\n", TheGameLogic->getFrame(), (Int)obj->getID() ));

	// mark the UI as dirty so that we re-evaluate the selection and take the flag down
	Drawable *draw = obj->getDrawable();
	if( obj->isLocallyControlled() && draw && LogicThread::isSelectedForTick( draw ) )
		TheControlBar->markUIDirty();

}

// ------------------------------------------------------------------------------------------------
/** A guard order's last argument is the radius the player wheeled to, one circle for the whole
	* group.  A message without it, a double-click guard or a replay recorded before it, leaves each
	* unit on its own vision-based range.  The number came over the network, so anything that is not
	* a sane distance reads as none, or as the cap. */
// ------------------------------------------------------------------------------------------------
static void setGroupGuardRadius( AIGroup *group, const GameMessage *msg, Int argIndex )
{
	Real radius = 0.0f;
	if( msg->getArgumentCount() > argIndex && msg->getArgumentDataType( argIndex ) == ARGUMENTDATATYPE_REAL )
		radius = msg->getArgument( argIndex )->real;
	if( !( radius >= 0.0f ) )		// NaN fails this too
		radius = 0.0f;
	if( radius > GUARD_RADIUS_MAX )
		radius = GUARD_RADIUS_MAX;
	DEBUG_LOG(( "GUARD RADIUS: frame %d player %d radius %.0f\n", TheGameLogic->getFrame(), msg->getPlayerIndex(), radius ));

	const VecObjectID& ids = group->getAllIDs();
	for( VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it )
	{
		Object *obj = TheGameLogic->findObjectByID( *it );
		if( obj && obj->getAIUpdateInterface() )
			obj->getAIUpdateInterface()->setGuardRadius( radius );
	}
}

static Object * getSingleObjectFromSelection(const AIGroup *currentlySelectedGroup)
{
	// an empty group is not the same as no group: the iterator below was taken from an empty
	// vector and dereferenced
	if( currentlySelectedGroup && !currentlySelectedGroup->isEmpty() )
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		DEBUG_ASSERTCRASH(selectedObjects.size() == 1, ("Trying to get single object from multiple selection!"));
		VecObjectID::const_iterator it = selectedObjects.begin();
		return TheGameLogic->findObjectByID(*it);
	}
	return NULL;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GameLogic::closeWindows( void )
{
	// every window here is the client's: a tick's call waits for its end (LOGIC-THREAD.md M6)
	LOGIC_AFTER_TICK( [this]() { closeWindows(); } );
	HideDiplomacy();
	ResetDiplomacy();
	if( TheGameConsole )
		TheGameConsole->resetCheatWindow();
	HideInGameChat();
	ResetInGameChat();
	ControlBar::callFromLogic( []{ TheControlBar->hidePurchaseScience(); TheControlBar->hideSpecialPowerShortcut(); } );
	HideQuitMenu();
	
	// hide the options menu
	NameKeyType buttonID = TheNameKeyGenerator->nameToKey( "OptionsMenu.wnd:ButtonBack" );
	GameWindow *button = TheWindowManager->winGetWindowFromId( NULL, buttonID );
	GameWindow *window = TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey("OptionsMenu.wnd:OptionsMenuParent") );
	if(window)
		TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																			(WindowMsgData)button, buttonID );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void GameLogic::clearGameData( Bool showScoreScreen )
{
	if( !isInGame() )
	{
		DEBUG_CRASH(("We tried to clear the game data when we weren't in a game"));
		return;
	}
	
	setClearingGameData( TRUE );

//	m_background = TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd");
//	DEBUG_ASSERTCRASH(m_background,("We Couldn't Load Menus/BlankWindow.wnd"));
//	m_background->hide(FALSE);
//	m_background->bringForward();
	// reset the game engine to accept data for a new game
	if(TheStatsCollector)
		TheStatsCollector->writeFileEnd();

	TheScriptActions->closeWindows(FALSE); // Close victory or defeat windows.

	// a Direct Strike match showed its own end over the world (DirectStrikeEndScreen) and goes straight back to
	// the screen it was started from, without the stock score screen
	const Bool directStrikeEnd = showScoreScreen && !isInShellGame() && TheDirectStrikeDirector->isActive();
	Bool shellGame = FALSE;
	if ((!isInShellGame() || !isInGame()) && showScoreScreen && !directStrikeEnd)
	{
		shellGame = TRUE;
		TheTransitionHandler->setGroup("FadeWholeScreen");
		TheShell->push("Menus/ScoreScreen.wnd");
		TheShell->showShell(FALSE); // by passing in false, we don't want to run the Init on the shell screen we just pushed on
		TheTransitionHandler->reverse("FadeWholeScreen");

		void FixupScoreScreenMovieWindow( void );
		FixupScoreScreenMovieWindow();
	}

	// -jumpToFrame names a frame of the match it was given for.  The shell's blank game behind the
	// score screen counts from frame 0 again and would race undrawn up to it, minutes of nothing.
	if( !isInShellGame() )
		TheWritableGlobalData->m_noDraw = 0;

	// A single-player start is two passes: the first puts the load screen up and plays its movie, the
	// next update loads the map.  Cleared in between, that start is off, and its load screen goes now:
	// the reset below closes every video stream, the load screen's own among them, and a later start
	// that found it still up drew through it and then deleted it, closing that stream a second time.
	deleteLoadScreen();
	m_startNewGame = FALSE;

	TheGameEngine->reset();
	setGameMode(GAME_NONE);
	if (directStrikeEnd)
		TheShell->showShell();	// what the score screen's OK does as it pops: the screen under it runs its init
//	m_background->bringForward();
//	if(shellGame)

	
	if (TheGlobalData->m_initialFile.isEmpty() == FALSE)
	{
		TheGameEngine->setQuitting(TRUE);
	}

	HideControlBar();
	closeWindows();

	TheMouse->setVisibility(TRUE);

	if(m_background)
	{
		m_background->destroyWindows();
		m_background->deleteInstance();
		m_background = NULL;
	}

	setClearingGameData( FALSE );
	
}

// ------------------------------------------------------------------------------------------------
/** Prepare for a new game */
// ------------------------------------------------------------------------------------------------
void GameLogic::prepareNewGame( Int gameMode, GameDifficulty diff, Int rankPoints )
{
	//Added By Sadullah Nader
	//Fix for loading game scene

	//Kris: Commented this out, but leaving it around incase it bites us later. I cleaned up the 
	//      nomenclature. Look for setLoadingMap() and setLoadingSave()
	//setGameLoading(TRUE);

	TheScriptEngine->setGlobalDifficulty(diff);

	if(!m_background)
	{
		m_background = TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd");
		DEBUG_ASSERTCRASH(m_background,("We Couldn't Load Menus/BlankWindow.wnd"));
		// as GameEngine::reset: NULL when the file could not be read; the backdrop is cosmetic
		if (m_background)
		{
			m_background->hide(FALSE);
			m_background->bringForward();
		}
	}
	if (m_background)
		m_background->getFirstWindow()->winClearStatus(WIN_STATUS_IMAGE);
	TheGameLogic->setGameMode( gameMode );
	if (!TheGlobalData->m_pendingFile.isEmpty())
	{
		TheWritableGlobalData->m_mapName = TheGlobalData->m_pendingFile;
		TheWritableGlobalData->m_pendingFile.clear();
	}

	m_rankPointsToAddAtGameStart = rankPoints;
	DEBUG_LOG(("GameLogic::prepareNewGame() - m_rankPointsToAddAtGameStart = %d\n", m_rankPointsToAddAtGameStart));

	// If we're about to start a game, hide the shell.
	if(!TheGameLogic->isInShellGame())
		TheShell->hideShell();

	m_startNewGame = FALSE;

}  // end prepareNewGame

//-------------------------------------------------------------------------------------------------
/** What each smoke signal says on an ally's screen, indexed by SignalKind.  The smoke is the sender's
	* colour, so the kind is told apart by the mark it lays on the ground.  No signal uses
	* RADAR_EVENT_UNDER_ATTACK, because Radar::tryEvent refuses a real attack warning within ten
	* seconds of one of those. */
//-------------------------------------------------------------------------------------------------
struct SignalLook
{
	RadarEventType radarEvent;
	const char *announcementLabel;
};

static const SignalLook SIGNAL_LOOKS[ SIGNAL_KIND_COUNT ] =
{
	{ RADAR_EVENT_BATTLE_PLAN,	"GUI:SignalAttackPlaced" },
	{ RADAR_EVENT_CONSTRUCTION,	"GUI:SignalDefendPlaced" },
	{ RADAR_EVENT_INFORMATION,	"GUI:SignalAttentionPlaced" },
};

/// the mark on the ground and the radar ping go together, as long as the feed's line
static const Real SIGNAL_SECONDS = 10.0f;

static const UnsignedInt SIGNAL_COOLDOWN_FRAMES = LOGICFRAMES_PER_SECOND;

//-------------------------------------------------------------------------------------------------
/** Is a signal on this frame too soon after the player's last one?  A last frame ahead of now is
	* left over from an earlier match, whose clock ran further, and holds nothing back. */
//-------------------------------------------------------------------------------------------------
Bool Signal_isThrottled( UnsignedInt now, UnsignedInt lastSignalFrame )
{
	return now >= lastSignalFrame && now - lastSignalFrame < SIGNAL_COOLDOWN_FRAMES;
}

//-------------------------------------------------------------------------------------------------
/** The heroic cheat: buildings and anything else that never ranks up are left alone. */
//-------------------------------------------------------------------------------------------------
static void makeObjectHeroic( Object *obj, void *userData )
{
	ExperienceTracker *tracker = obj->getExperienceTracker();
	if( tracker->isTrainable() )
		tracker->setVeterancyLevel( LEVEL_HEROIC );
}

//-------------------------------------------------------------------------------------------------
/** How long before its execution frame an order may have been clicked: the run-ahead, which a
	* playable link keeps well under a second. */
static const Int BLIND_ORDER_CLICK_WINDOW_FRAMES = LOGICFRAMES_PER_SECOND;

/// the target's top speed, distance a frame, 0 for anything that does not drive
static Real BlindOrder_targetSpeed( const Object *target )
{
	const AIUpdateInterface *ai = target->getAI();
	if( ai && ai->getCurLocomotor() )
		return ai->getCurLocomotor()->getMaxSpeedForCondition( BODY_PRISTINE );
	return 0.0f;
}

/** Could the issuer have seen the target when the order was clicked?  The order executes a run-ahead
	* after the click, and in that time the target can have walked out of sight.  So any cell the issuer
	* has in sight within the distance the target covers in BLIND_ORDER_CLICK_WINDOW_FRAMES, plus a
	* cell, counts as seen. */
static Bool BlindOrder_targetWasInReach( const Object *target, Int playerIndex )
{
	const Real speed = BlindOrder_targetSpeed( target );
	const Real cellSize = ThePartitionManager->getCellSize();
	const Real reach = cellSize + speed * (Real)BLIND_ORDER_CLICK_WINDOW_FRAMES;
	const Int cells = (Int)ceilf( reach / cellSize );
	Int cx, cy;
	ThePartitionManager->worldToCell( target->getPosition()->x, target->getPosition()->y, &cx, &cy );
	for( Int dy = -cells; dy <= cells; ++dy )
	{
		for( Int dx = -cells; dx <= cells; ++dx )
		{
			if( dx * dx + dy * dy > cells * cells )
				continue;
			if( ThePartitionManager->getShroudStatusForPlayer( playerIndex, cx + dx, cy + dy ) == CELLSHROUD_CLEAR )
				return TRUE;
		}
	}
	return FALSE;
}

/** Could the issuer have clicked the target's radar ring?  The client offers a fogged enemy to an
	* attack only as a ring from the last sweep (InGameUI::attackListSpot), so the ring is up to a sweep
	* plus a run-ahead older than the order; the target can have driven that far out of the circle. */
static Bool BlindOrder_targetOnRadar( const Object *target, const Player *issuer )
{
	const Real slack = BlindOrder_targetSpeed( target )
		* (Real)( RadarCoverageBehavior::sweepFrames() + BLIND_ORDER_CLICK_WINDOW_FRAMES );
	return RadarCoverageBehavior::mayShowContact( issuer, target, slack );
}

//-------------------------------------------------------------------------------------------------
/** The cheat witness's half of an order: one that names an enemy object the issuer could not have
	* seen when clicking it.  The client draws an enemy only while it is in sight or, for a structure,
	* remembered from the last time it was, so an honest click can only name one of those; a map hack
	* draws the rest and its clicks name them too.
	*
	* Fogged ground is not enough.  A network match opens fogged for everyone, every cell already
	* "seen", so the shroud alone (never seen) is never there to test: the first build of this read 0
	* on an order at a tank parked beside the enemy's command centre, across a map nobody had scouted.
	* What it asks is Object::isUnknownTo, the logic's own "neither in sight nor remembered" (ally
	* sight and reveals included, a passenger never unknown), and then whether the target can have
	* been in sight a run-ahead earlier, or on the issuer's radar as a ring the attack circle offers
	* (BlindOrder_targetOnRadar).  Never getShroudedStatus, whose "ever seen" each machine's
	* drawing notes differently.  Detection only: it decides nothing and is no part of the CRC.
	* ponytail: a target with no sight anywhere near it, so the hack it catches shows armies and bases
	* across the map, not a unit a screen past the edge of sight. */
//-------------------------------------------------------------------------------------------------
void GameLogic::witnessBlindOrder( const GameMessage *msg, const Player *issuer )
{
	Int targetArg;
	switch( msg->getType() )
	{
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		case GameMessage::MSG_DO_GUARD_OBJECT:
		case GameMessage::MSG_COMBATDROP_AT_OBJECT:		targetArg = 0; break;
		case GameMessage::MSG_DO_WEAPON_AT_OBJECT:
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT:
		case GameMessage::MSG_ENTER:									targetArg = 1; break;
		default:																			return;
	}
	if( msg->getArgumentCount() <= targetArg || msg->getArgumentDataType( targetArg ) != ARGUMENTDATATYPE_OBJECTID )
		return;

	const Object *target = findObjectByID( msg->getArgument( targetArg )->objectID );
	// with no cells at all an object reads as unknown, which is no evidence of anything
	if( target == NULL || target->friend_getPartitionData() == NULL
			|| target->friend_getPartitionData()->friend_getCoiInUseCount() == 0 )
		return;

	const Int index = issuer->getPlayerIndex();
	if( index < 0 || index >= MAX_PLAYER_COUNT || issuer->getRelationship( target->getTeam() ) != ENEMIES )
		return;

	// A tech or civilian building taken in the fog still shows its neutral face, there from the first
	// frame, and an honest click on it names what is now an enemy's.
	if( target->isKindOf( KINDOF_CAPTURABLE ) || target->isKindOf( KINDOF_TECH_BUILDING )
			|| ( target->getContain() && target->getContain()->isGarrisonable() ) )
		return;

	if( target->isUnknownTo( index ) && !BlindOrder_targetWasInReach( target, index )
			&& !BlindOrder_targetOnRadar( target, issuer ) )
	{
		++m_blindOrders[ index ];
		DEBUG_LOG(( "CHEATWITNESS: frame %d, player %d ordered %s at object %d, out of its sight\n", m_frame, index,
			GameMessage::getCommandTypeAsAsciiString( msg->getType() ).str(), (Int)target->getID() ));
	}
}

Int GameLogic::getBlindOrderCount( Int playerIndex ) const
{
	return ( playerIndex >= 0 && playerIndex < MAX_PLAYER_COUNT ) ? m_blindOrders[ playerIndex ] : 0;
}

//-------------------------------------------------------------------------------------------------
/** This message handles dispatches object command messages to the
  * appropriate objects.
	* @todo Rename this to "CommandProcessor", or similiar. */
//-------------------------------------------------------------------------------------------------
void GameLogic::logicMessageDispatcher( GameMessage *msg, AIGroup *orderedGroup )
{
#ifdef _DEBUG
	DEBUG_ASSERTCRASH(msg != NULL && msg != (GameMessage*)0xdeadbeef, ("bad msg"));
#endif

	//
	// This used to be an assertion, which is nothing at all in a release build, and the very next
	// thing the function does with a network message is thisPlayer->getCurrentSelectionAsAIGroup().
	// The index is not generated here for anything that comes from outside: a replay file supplies it
	// with a raw fread whose failure leaves the -1 it was seeded with, and a network command gets it
	// from the sending machine.  An index naming nobody is a command that cannot be carried out, so
	// drop it rather than dereference the NULL.
	//
	Player *thisPlayer = ThePlayerList->getNthPlayer( msg->getPlayerIndex() );
	if( thisPlayer == NULL )
	{
		DEBUG_CRASH( ("logicMessageDispatcher: Processing message from unknown player (player index '%d')",
			msg->getPlayerIndex()) );
		return;
	}

	/* A seat on a shared Player (a co-op mission, a Captain team): the sender's selection and hotkey
		 squads are the ones this message reads and writes, and the seat goes back to what it was however
		 the message ends.  Every other game has seat 0 alone. */
	struct SeatScope
	{
		Player *player;
		Int was;
		SeatScope( Player *p, Int seat ) : player( p ), was( p->getActiveSeat() ) { p->setActiveSeat( seat ); }
		~SeatScope() { player->setActiveSeat( was ); }
	};
	const Bool fromSeat = msg->getSlot() >= 0 && ThePlayerList->getSlotPlayer( msg->getSlot() ) == thisPlayer;
	SeatScope seatScope( thisPlayer, fromSeat ? ThePlayerList->getSeatForSlot( msg->getSlot() ) : 0 );

	// a seat that left gives no more orders; its CRCs and its leaving still count
	if (fromSeat && thisPlayer->isSeatGone( thisPlayer->getActiveSeat() )
			&& msg->getType() > GameMessage::MSG_BEGIN_NETWORK_MESSAGES && msg->getType() < GameMessage::MSG_END_NETWORK_MESSAGES
			&& msg->getType() != GameMessage::MSG_LOGIC_CRC && msg->getType() != GameMessage::MSG_SELF_DESTRUCT)
		return;

	// While paused via /pause, drop gameplay commands so nothing mutates world state until /resume.
	if (m_matchPaused)
	{
		const GameMessage::Type t = msg->getType();
		if (t != GameMessage::MSG_MATCH_PAUSE
			&& t != GameMessage::MSG_LOGIC_CRC
			&& t != GameMessage::MSG_VOTE_KICK
			&& t != GameMessage::MSG_CLEAR_GAME_DATA
			&& t != GameMessage::MSG_SELF_DESTRUCT
			&& t != GameMessage::MSG_NEW_GAME)
		{
			return;
		}
	}

	AIGroup *currentlySelectedGroup = orderedGroup;

	if (isInGame() && orderedGroup == NULL)
	{
		if (msg->getType() >= GameMessage::MSG_BEGIN_NETWORK_MESSAGES && msg->getType() <= GameMessage::MSG_END_NETWORK_MESSAGES)
		{
			/* The retaliation switch is no order and needs no selection, and its group took an AIGroup id
				 on whatever frame the message arrived.  Logic posts it, and in a solo game it waits for the
				 next client pass, so that frame is the machine's load and the ids after it moved with it. */
			if (msg->getType() != GameMessage::MSG_LOGIC_CRC && msg->getType() != GameMessage::MSG_SET_REPLAY_CAMERA
					&& msg->getType() != GameMessage::MSG_ENABLE_RETALIATION_MODE
					&& msg->getType() != GameMessage::MSG_MATCH_PAUSE)
			{
				currentlySelectedGroup = TheAI->createGroup(); // can't do this outside a game - it'll cause sync errors galore.
				CRCGEN_LOG(( "Creating AIGroup %d in GameLogic::logicMessageDispatcher()\n", (currentlySelectedGroup)?currentlySelectedGroup->getID():0 ));
				thisPlayer->getCurrentSelectionAsAIGroup(currentlySelectedGroup);

				// We can't issue commands to groups that contain units that don't belong the issuing player, so pretend like 
				// there's nothing selected. Also, if currentlySelectedGroup is empty, go ahead and delete it, so that we can skip
				// any processing on it.
				if (currentlySelectedGroup->isEmpty())
				{
					TheAI->destroyGroup(currentlySelectedGroup);
					currentlySelectedGroup = NULL;
				}

				// If there are any units that the player doesn't own, then remove them from the "currentlySelectedGroup"
				if (currentlySelectedGroup)
					if (currentlySelectedGroup->removeAnyObjectsNotOwnedByPlayer(thisPlayer))
						currentlySelectedGroup = NULL;

				if(TheStatsCollector)
					TheStatsCollector->collectMsgStats(msg);
			}
		}
	}

#ifdef DEBUG_LOGGING
	AsciiString commandName;

	commandName = msg->getCommandAsAsciiString();
	if (msg->getType() < GameMessage::MSG_BEGIN_NETWORK_MESSAGES || msg->getType() > GameMessage::MSG_END_NETWORK_MESSAGES)
	{
		commandName.concat(" (NON-LOGIC-MESSAGE!!!)");
	}
	else if (msg->getType() == GameMessage::MSG_BEGIN_NETWORK_MESSAGES)
	{
		commandName = " (CRC message!)";
	}
#if 0
	if (commandName.isNotEmpty() /*&& msg->getType() != GameMessage::MSG_FRAME_TICK*/)
	{
		DEBUG_LOG(("Frame %d: GameLogic::logicMessageDispatcher() saw a %s from player %d (%s)\n", getFrame(), commandName.str(),
			msg->getPlayerIndex(), WideCharAsUtf8( thisPlayer->getPlayerDisplayName().str() ).str()));
	}
#endif
#endif // DEBUG_LOGGING

	// process the message
	GameMessage::Type msgType = msg->getType();

	//
	// The shift queue (fork).  A queued order goes into the sender's order queue and comes back through
	// here later with its units named in orderedGroup; an order given without shift ends the list for
	// the units it went to.  An order already coming round from the queue is not looked at again.
	// See OrderQueue.h.
	//
	// counted once, when the player gives the order, never when the queue hands it on
	if( !OrderQueue_isDispatching() )
		witnessBlindOrder( msg, thisPlayer );

	if( orderedGroup == NULL && msgType != GameMessage::MSG_QUEUE_NEXT_ORDER
			&& thisPlayer->getOrderQueue()->takeMessage( msg, currentlySelectedGroup, thisPlayer ) )
		return;		// the queue destroyed the group

	// An order can take every unit out of the group - a sale, a unit boarding, a unit dying - and
	// AIGroup::remove destroys a group the moment it is empty.  After the switch the pointer is only
	// good while the AI still has a group by this id; the replay's selection copy below read a freed
	// one and crashed playback.
	const UnsignedInt selectedGroupID = currentlySelectedGroup ? currentlySelectedGroup->getID() : 0;

	switch( msgType )
	{
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_QUEUE_NEXT_ORDER:
		{
			thisPlayer->getOrderQueue()->setNextOrderMode( msg->getArgument( 0 )->integer, thisPlayer->getActiveSeat() );
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_NEW_GAME:
		{
			if( !IsReadyToStartNewGame( isInGame(), isClearingGameData(), isLoadingMap() ) )
			{
				DEBUG_CRASH( ("MSG_NEW_GAME while the last one is still going (inGame=%d, clearingData=%d, loadingMap=%d)",
					isInGame(), isClearingGameData(), isLoadingMap()) );
				break;
			}

			//DEBUG_ASSERTCRASH(msg->getArgumentCount() == 1 || msg->getArgumentCount() == 2, ("%d arguments to MSG_NEW_GAME", msg->getArgumentCount()));
			Int gameMode = msg->getArgument( 0 )->integer;
			Int rankPoints = 0;
			GameDifficulty diff = DIFFICULTY_NORMAL;
			if ( msg->getArgumentCount() >= 2 )
				diff = (GameDifficulty)msg->getArgument( 1 )->integer;
			if ( msg->getArgumentCount() >= 3 )
				rankPoints = msg->getArgument( 2 )->integer;
			
			// 0 leaves the pace alone (a replay that recorded none)
			if ( msg->getArgumentCount() >= 4 && msg->getArgument( 3 )->integer != 0 )
			{
				Int maxFPS = msg->getArgument( 3 )->integer;
				if (maxFPS < 1 || maxFPS > 1000)
					maxFPS = TheGlobalData->m_framesPerSecondLimit;
				DEBUG_LOG(("Setting max FPS limit to %d FPS\n", maxFPS));
				// the engine's pacing (LOGIC-THREAD.md hazard 24): after the tick
				LogicThread::callAfterTick( [maxFPS]() {
					TheGameEngine->setFramesPerSecondLimit(maxFPS);
					TheWritableGlobalData->m_useFpsLimit = true;
				} );
			}

			/* Seed again from the number the start was seeded with.  Every start seeds when it appends
				 this message, and the logic acts on it a pass later, after the shell map's scripts have
				 run once more on the freshly seeded stream - a draw a copy with -noshellmap, or a replay
				 started from the command line, never made.  The recorder writes this same number. */
			InitRandom( GetGameLogicRandomSeed() );

			/* The game time a tick advances, for the whole match: before the map loads, since the map's
				 objects read it from their first frame.  A start without the argument (the shell map, -file)
				 plays the native speed, as does any percent that is not one of the player's. */
			Int gameSpeedPercent = NATIVE_GAME_SPEED_PERCENT;
			if ( msg->getArgumentCount() >= 5 && GameSpeed_isAllowed( msg->getArgument( 4 )->integer ) )
				gameSpeedPercent = msg->getArgument( 4 )->integer;
			GameSpeed_set( gameSpeedPercent );
			DEBUG_LOG(("MSG_NEW_GAME: mode %d at game speed %d, %d ticks a game second\n", gameMode, gameSpeedPercent, (Int)LOGICFRAMES_PER_GAME_SECOND));

			// prepare for new game
			prepareNewGame( gameMode, diff, rankPoints );

			// start new game
			startNewGame( FALSE );

			break;

		}  // end new game

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CLEAR_GAME_DATA:
		{

#if defined(_DEBUG) || defined(_INTERNAL)
			if (TheDisplay && TheGlobalData->m_dumpAssetUsage)
				TheDisplay->dumpAssetUsage(TheGlobalData->m_mapName.str());
#endif

			if (currentlySelectedGroup)
				TheAI->destroyGroup(currentlySelectedGroup);
			currentlySelectedGroup = NULL;
			TheGameLogic->clearGameData();
			break;

		}  // end clear game data

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_META_BEGIN_PATH_BUILD:
		{
			DEBUG_LOG(("META: begin path build\n"));
			DEBUG_ASSERTCRASH(!theBuildPlan, ("mismatched theBuildPlan"));

			if (theBuildPlan == false)
			{
				theBuildPlan = true;
				thePlanSubjectCount = 0;
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_META_END_PATH_BUILD:
		{
			DEBUG_LOG(("META: end path build\n"));
			DEBUG_ASSERTCRASH(theBuildPlan, ("mismatched theBuildPlan"));

			// tell everyone who participated in the plan to move
			for( int i=0; i<thePlanSubjectCount; i++ )
			{
				AIUpdateInterface *ai = thePlanSubject[i]->getAIUpdateInterface();
				if (ai)
					ai->executeWaypointQueue();
			}

			theBuildPlan = false;
			thePlanSubjectCount = 0;

			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_SET_RALLY_POINT:
		{
			Object *obj = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			Coord3D dest = msg->getArgument( 1 )->location;
			// sanity, the player must control the object. The object id comes straight off the
			// message, and every sibling case here (MSG_CANCEL_UNIT_CREATE, MSG_DOZER_CANCEL_CONSTRUCT)
			// checks it - without it a doctored client could set rally points on enemy factories.
			if (obj && obj->getControllingPlayer() == thisPlayer)
			{
				// A third argument (issue #299, after v4.x) names a building or transport to send what
				// comes out into; an older message, a replay's included, has two.  The rally point is then
				// where the logic has it, not where the message says, and whether each unit may get in is
				// asked when it comes out.
				Object *enterTarget = NULL;
				if (msg->getArgumentCount() >= 3 && msg->getArgumentDataType( 2 ) == ARGUMENTDATATYPE_OBJECTID)
				{
					enterTarget = TheGameLogic->findObjectByID( msg->getArgument( 2 )->objectID );
					if (enterTarget == NULL || enterTarget == obj || enterTarget->getContain() == NULL || enterTarget->isEffectivelyDead())
						enterTarget = NULL;
					else
						dest = *enterTarget->getPosition();
				}
				doSetRallyPoint( obj, dest, enterTarget );
			}

			break;

		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CLEAR_RALLY_POINT:
		{
			// the same owner check MSG_SET_RALLY_POINT makes, for the same reason
			Object *obj = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			if (obj && obj->getControllingPlayer() == thisPlayer)
			{
				doClearRallyPoint( obj );
			}

			break;

		}

		//---------------------------------------------------------------------------------------------
		// A vote kick (fork): (Int player index, Bool yes) from "/kick", "/yes" or "/no" in chat.  The
		// arguments came over the network, so their shape is checked; GameLogic::processKickVote
		// decides the rest from logic state alone.
		case GameMessage::MSG_VOTE_KICK:
		{
			if( msg->getArgumentCount() < 2 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_BOOLEAN )
				break;
			processKickVote( thisPlayer, msg->getArgument( 0 )->integer, msg->getArgument( 1 )->boolean );
			break;
		}

		//---------------------------------------------------------------------------------------------
		// /pause and /resume in chat (fork): (Bool pause).
		case GameMessage::MSG_MATCH_PAUSE:
		{
			if( msg->getArgumentCount() < 1 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_BOOLEAN )
				break;
			processMatchPause( thisPlayer, msg->getArgument( 0 )->boolean );
			break;
		}

		//---------------------------------------------------------------------------------------------
		// A money transfer (fork): (Int player index, Int amount) from the Tab screen.  A player still in
		// the match may give to an ally still in it, allied both ways, never to an enemy.  The arguments
		// came over the network, so their shape and the two sides are checked here; withdraw clamps the
		// amount to what the sender holds, so nobody goes below zero and the receiver gets only what left.
		case GameMessage::MSG_TRANSFER_MONEY:
		{
			if( msg->getArgumentCount() < 2 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_INTEGER )
				break;
			const Int targetIndex = msg->getArgument( 0 )->integer;
			const Int amount = msg->getArgument( 1 )->integer;
			if( amount <= 0 || targetIndex < 0 || targetIndex >= ThePlayerList->getPlayerCount() )
				break;
			// No gifts in Direct Strike or Apocalypse: each director decides from the map, the same on every
			// machine.  The bots' own bank-to-bank sharing never sends this message and is left alone.
			if( ( TheDirectStrikeDirector != NULL && TheDirectStrikeDirector->isActive() )
					|| ( TheApocalypseDirector != NULL && TheApocalypseDirector->isActive() ) )
			{
				DEBUG_LOG(( "MONEY TRANSFER: frame %d player %d refused, mode match\n", getFrame(), thisPlayer->getPlayerIndex() ));
				break;
			}
			Player *target = ThePlayerList->getNthPlayer( targetIndex );
			if( target == thisPlayer || !thisPlayer->isPlayableSide() || !thisPlayer->isPlayerActive()
					|| !target->isPlayableSide() || !target->isPlayerActive() )
				break;
			if( thisPlayer->getRelationship( target->getDefaultTeam() ) != ALLIES
					|| target->getRelationship( thisPlayer->getDefaultTeam() ) != ALLIES )
			{
				DEBUG_LOG(( "MONEY TRANSFER: frame %d player %d refused, player %d is not an ally\n", getFrame(),
										thisPlayer->getPlayerIndex(), targetIndex ));
				break;
			}

			const UnsignedInt moved = thisPlayer->getMoney()->withdraw( (UnsignedInt)amount );
			if( moved == 0 )
				break;
			target->getMoney()->deposit( moved );

			DEBUG_LOG(( "MONEY TRANSFER: frame %d player %d gave %u to player %d, now %u and %u\n", getFrame(),
									thisPlayer->getPlayerIndex(), moved, targetIndex,
									thisPlayer->getMoney()->countMoney(), target->getMoney()->countMoney() ));
			if( TheInGameUI )
			{
				if( thisPlayer == ThePlayerList->getLocalPlayer() )
					TheInGameUI->message( "GUI:MoneyTransferSent", (Int)moved, target->getPlayerDisplayName().str() );
				else if( target == ThePlayerList->getLocalPlayer() )
					TheInGameUI->message( "GUI:MoneyTransferReceived", thisPlayer->getPlayerDisplayName().str(), (Int)moved );
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		// A chat command to the computer allies (fork): (Int AITeamRequestKind, Location) from help /
		// attack / money typed in chat.  It goes on the team board (aiPostTeamRequest); only a computer
		// personality reads it.  The kind came over the network, so it is checked here.
		case GameMessage::MSG_TEAM_REQUEST:
		{
			if( msg->getArgumentCount() < 2 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_LOCATION )
				break;
			const Int kind = msg->getArgument( 0 )->integer;
			if( kind < 0 || kind >= AIREQ_COUNT || !thisPlayer->isPlayableSide() || !thisPlayer->isPlayerActive() )
				break;
			const Coord3D pos = msg->getArgument( 1 )->location;
			const Int enemy = aiEnemyNear( thisPlayer, &pos );
			DEBUG_LOG(( "TEAM REQUEST: frame %d player %d asks %d, enemy %d at (%.0f,%.0f)\n", getFrame(),
									thisPlayer->getPlayerIndex(), kind, enemy, pos.x, pos.y ));
			aiPostTeamRequest( thisPlayer, (AITeamRequestKind)kind, enemy, &pos );
			break;
		}

		//---------------------------------------------------------------------------------------------
		// A Direct Strike purchase (fork): (Int DirectStrikeOrderKind, then that kind's integers).  Only integers
		// count, at most six after the kind (a move takes five); the director checks what they mean
		case GameMessage::MSG_DIRECTSTRIKE_ORDER:
		{
			if( msg->getArgumentCount() < 1 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER )
				break;
			Int args[ 6 ];
			Int argCount = 0;
			for( Int i = 1; i < msg->getArgumentCount() && argCount < 6; ++i )
			{
				if( msg->getArgumentDataType( i ) != ARGUMENTDATATYPE_INTEGER )
					break;
				args[ argCount++ ] = msg->getArgument( i )->integer;
			}
			TheDirectStrikeDirector->onOrder( thisPlayer, msg->getArgument( 0 )->integer, args, argCount );
			break;
		}

		//---------------------------------------------------------------------------------------------
		// The stance key (fork): every selected unit of the sender's takes the stance.  The number came
		// over the network, so only 0 and 1 mean anything
		case GameMessage::MSG_SET_STANCE:
		{
			if( currentlySelectedGroup == NULL || msg->getArgumentCount() < 1
					|| msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER )
				break;
			const Int stance = msg->getArgument( 0 )->integer;
			if( stance != 0 && stance != 1 )
				break;

			const VecObjectID& ids = currentlySelectedGroup->getAllIDs();
			for( VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it )
			{
				Object *obj = TheGameLogic->findObjectByID( *it );
				if( obj && obj->getControllingPlayer() == thisPlayer && obj->getAIUpdateInterface() )
					obj->getAIUpdateInterface()->setAggressiveStance( stance == 1 );
			}
			DEBUG_LOG(( "STANCE: frame %d player %d %s, %d selected\n", TheGameLogic->getFrame(),
									msg->getPlayerIndex(), stance == 1 ? "aggressive" : "defensive", (Int)ids.size() ));
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_WEAPON:
		{
			WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
			Int maxShotsToFire = msg->getArgument( 1 )->integer;
			
			// lock it just till the weapon is empty or the attack is "done"
			if( currentlySelectedGroup && currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
			{
				currentlySelectedGroup->groupAttackPosition( NULL, maxShotsToFire, CMD_FROM_PLAYER );
			}

			break;
		}  

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_COMBATDROP_AT_OBJECT:
		{
			Object *targetObject = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// issue command for either single object or for selected group
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupCombatDrop( targetObject, 
																								 *targetObject->getPosition(), 
																								 CMD_FROM_PLAYER );

/*
			if( sourceObject && targetObject )
			{
				AIUpdateInterface* sourceAI = sourceObject->getAIUpdateInterface();
				if (sourceAI)
				{
					sourceAI->aiCombatDrop( targetObject, *targetObject->getPosition(), CMD_FROM_PLAYER );
				}
			}
*/

			break;

		}  // end GameMessage::MSG_COMBATDROP_AT_OBJECT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_COMBATDROP_AT_LOCATION:
		{
			Coord3D targetLoc = msg->getArgument( 0 )->location;

			if( currentlySelectedGroup )
				currentlySelectedGroup->groupCombatDrop( NULL, targetLoc, CMD_FROM_PLAYER );

/*
			if( sourceObject )
			{
				AIUpdateInterface* sourceAI = sourceObject->getAIUpdateInterface();
				if (sourceAI)
				{
					sourceAI->aiCombatDrop( NULL, targetLoc, CMD_FROM_PLAYER );
				}
			}
*/

			break;

		}  // end GameMessage::MSG_COMBATDROP_AT_LOCATION

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_WEAPON_AT_OBJECT:
		{
			// Lock the weapon choice to the right weapon, then give an attack command

			WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
			Object *targetObject = TheGameLogic->findObjectByID( msg->getArgument( 1 )->objectID );
			Int maxShotsToFire = msg->getArgument( 2 )->integer;

			// sanity
			if( targetObject == NULL )
				break;
			

			// issue command for either single object or for selected group
			if( currentlySelectedGroup )
			{
					// lock it just till the weapon is empty or the attack is "done"
				if (currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
					currentlySelectedGroup->groupAttackObject( targetObject, maxShotsToFire, CMD_FROM_PLAYER );
			}  // end if, command for group
			break;

		}  // end do weapon at object

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_SWITCH_WEAPONS:
		{
			// use the selected group
			WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
			// lock until un-switched, or switched to something else.
 			if( currentlySelectedGroup )
				currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_PERMANENTLY );
			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_SET_MINE_CLEARING_DETAIL:
		{
			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->setMineClearingDetail(true);
			}
			break;
		}

		case GameMessage::MSG_ENABLE_RETALIATION_MODE:
		{
			// Turns retaliation mode on or off for the player who sent the message.  The message used
			// to carry a player index as well, and the case obeyed it - so a doctored one could set
			// anybody's retaliation mode.  Player::update only ever posts this for itself, so the index
			// was always the sender's own and the argument is gone.
			const Bool enableRetaliation = msg->getArgument( 0 )->boolean;
			if( thisPlayer )
			{
				thisPlayer->setLogicalRetaliationModeEnabled( enableRetaliation );
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_WEAPON_AT_LOCATION:
		{
			WeaponSlotType weaponSlot = (WeaponSlotType)msg->getArgument( 0 )->integer;
			Coord3D targetLoc = msg->getArgument( 1 )->location;
			Int maxShotsToFire = msg->getArgument( 2 )->integer;

			// issue command for either single object or for selected group
			if( currentlySelectedGroup )
			{
					// lock it just till the weapon is empty or the attack is "done"
				if (currentlySelectedGroup->setWeaponLockForGroup( weaponSlot, LOCKED_TEMPORARILY ))
 					currentlySelectedGroup->groupAttackPosition( &targetLoc, maxShotsToFire, CMD_FROM_PLAYER );


			}  // end if, command for group

			break;

		}  //end do weapon at location

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SPECIAL_POWER:
		{

			// first argument is the special power ID
			UnsignedInt specialPowerID = msg->getArgument( 0 )->integer;

			// Command button options -- special power may care about variance options
			UnsignedInt options = msg->getArgument( 1 )->integer;

			// check for possible specific source, ignoring selection.
			ObjectID sourceID = msg->getArgument(2)->objectID;
			Object* source = TheGameLogic->findObjectByID(sourceID);
			if (source != NULL)
			{
				if( !isPlayerCommandingOwnObject( thisPlayer, source->getControllingPlayer() ) )
				{
					DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER: a command from player %d named object %d, which it does not control",
						msg->getPlayerIndex(), (Int)sourceID) );
					break;
				}

				AIGroup* theGroup = TheAI->createGroup();
				theGroup->add(source);
				theGroup->groupDoSpecialPower( specialPowerID, options );
				TheAI->destroyGroup(theGroup);
			}
			else
			{
				//Use the selected group!
				if( currentlySelectedGroup )
				{
					currentlySelectedGroup->groupDoSpecialPower( specialPowerID, options );
				}
			}
			break;

		}  // end do special 

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION:
		{
			// first argument is the special power ID
			UnsignedInt specialPowerID = msg->getArgument( 0 )->integer;

			// Location argument 2 is destination
			Coord3D targetCoord = msg->getArgument(1)->location;

			// Angle argument 3 is the orientation of the special power (if applicable)
			Real angle = msg->getArgument(2)->real;

			// Object in way -- if applicable (some specials care, others don't)
			ObjectID objectID = msg->getArgument( 3 )->objectID;
			Object *objectInWay = TheGameLogic->findObjectByID( objectID );

			// Command button options -- special power may care about variance options
			UnsignedInt options = msg->getArgument( 4 )->integer;

			// check for possible specific source, ignoring selection.
			ObjectID sourceID = msg->getArgument(5)->objectID;
			Object* source = TheGameLogic->findObjectByID(sourceID);
			if (source != NULL)
			{
				if( !isPlayerCommandingOwnObject( thisPlayer, source->getControllingPlayer() ) )
				{
					DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_AT_LOCATION: a command from player %d named object %d, which it does not control",
						msg->getPlayerIndex(), (Int)sourceID) );
					break;
				}

				AIGroup* theGroup = TheAI->createGroup();
				theGroup->add(source);
				theGroup->groupDoSpecialPowerAtLocation( specialPowerID, &targetCoord, angle, objectInWay, options );
				TheAI->destroyGroup(theGroup);
			}
			else
			{
				//Use the selected group!
				if( currentlySelectedGroup )
				{
					currentlySelectedGroup->groupDoSpecialPowerAtLocation( specialPowerID, &targetCoord, angle, objectInWay, options );
				}
			}
			break;

		}  // end do special at location

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT:
		{
			// first argument is the special power ID
			UnsignedInt specialPowerID = msg->getArgument( 0 )->integer;

			// argument 2 is target object
			ObjectID targetID = msg->getArgument(1)->objectID;
			Object *target = TheGameLogic->findObjectByID( targetID );
			if( !target )
			{
				break;
			}

			// Command button options -- special power may care about variance options
			UnsignedInt options = msg->getArgument( 2 )->integer;
			
			// check for possible specific source, ignoring selection.
			ObjectID sourceID = msg->getArgument(3)->objectID;
			Object* source = TheGameLogic->findObjectByID(sourceID);
			if (source != NULL)
			{
				if( !isPlayerCommandingOwnObject( thisPlayer, source->getControllingPlayer() ) )
				{
					DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_AT_OBJECT: a command from player %d named object %d, which it does not control",
						msg->getPlayerIndex(), (Int)sourceID) );
					break;
				}

				AIGroup* theGroup = TheAI->createGroup();
				theGroup->add(source);
				theGroup->groupDoSpecialPowerAtObject( specialPowerID, target, options );
				TheAI->destroyGroup(theGroup);
			}
			else
			{
				if( currentlySelectedGroup )
				{
					currentlySelectedGroup->groupDoSpecialPowerAtObject( specialPowerID, target, options );
				}
			}
			break;

		}  // end do special at object
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_ATTACKMOVETO:
		{
			Coord3D dest = msg->getArgument( 0 )->location;

			// Older recordings append a boolean after the point. It is not read.
			if (currentlySelectedGroup)
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupAttackMoveToPosition( &dest, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_FORCEMOVETO:
		{
			Coord3D dest = msg->getArgument( 0 )->location;

			if (currentlySelectedGroup)
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		// MSG_DO_SALVAGE is intentionally set up to mimic the moveto.
		case GameMessage::MSG_DO_SALVAGE:
		case GameMessage::MSG_DO_MOVETO:
		{
			Coord3D dest = msg->getArgument( 0 )->location;

			if( currentlySelectedGroup )
			{
				//DEBUG_LOG(("GameLogicDispatch - got a MSG_DO_MOVETO command\n"));
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupMoveToPosition( &dest, false, CMD_FROM_PLAYER );
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_ADD_WAYPOINT:
		{
			Coord3D dest = msg->getArgument( 0 )->location;

			if( currentlySelectedGroup )
			{
				//DEBUG_LOG(("GameLogicDispatch - got a MSG_DO_MOVETO command\n"));
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupMoveToPosition( &dest, true, CMD_FROM_PLAYER );
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_GUARD_POSITION:
		{
			Coord3D loc = msg->getArgument( 0 )->location;
			GuardMode gm = (GuardMode)msg->getArgument( 1 )->integer;
			if (currentlySelectedGroup)
			{
				setGroupGuardRadius( currentlySelectedGroup, msg, 2 );
				currentlySelectedGroup->groupGuardPosition(&loc, gm, CMD_FROM_PLAYER);
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		//
		// Hold position (fork). MSG_DO_GUARD_POSITION guards ONE point with the whole group, which
		// makes everyone walk to it; hold position means each unit guards where it already stands,
		// so the position is resolved here, per member.
		//
		case GameMessage::MSG_DO_HOLD_POSITION:
		{
			GuardMode gm = (GuardMode)msg->getArgument( 0 )->integer;
			if (currentlySelectedGroup)
			{
				const VecObjectID& ids = currentlySelectedGroup->getAllIDs();
				for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
				{
					Object *obj = TheGameLogic->findObjectByID( *it );
					if (!obj || obj->getControllingPlayer() != thisPlayer)
						continue;

					AIUpdateInterface *ai = obj->getAIUpdateInterface();
					if (ai)
					{
						ai->setGuardRadius( 0.0f );
						ai->aiGuardPosition( obj->getPosition(), gm, CMD_FROM_PLAYER );
					}
				}
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		//
		// Auto garrison (fork).  Each soldier looks around the spot he stands on, in group order, so
		// the men already sent count against the seats the next one is offered.
		//
		case GameMessage::MSG_DO_AUTO_GARRISON:
		{
			if (currentlySelectedGroup == NULL)
				break;

			const VecObjectID ids = currentlySelectedGroup->getAllIDs();
			for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
			{
				Object *obj = TheGameLogic->findObjectByID( *it );
				if (!obj || obj->getControllingPlayer() != thisPlayer || !obj->isKindOf( KINDOF_INFANTRY ) || obj->isContained() || !obj->getAIUpdateInterface())
					continue;

				obj->releaseWeaponLock( LOCKED_TEMPORARILY );	// as MSG_ENTER does
				obj->getAIUpdateInterface()->startGarrisonSearch();
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		//
		// Auto repair (fork).  Each unit goes to its own nearest building that mends it; aiFindMender
		// finds none for a unit at full health.
		//
		case GameMessage::MSG_DO_AUTO_REPAIR:
		{
			if (currentlySelectedGroup == NULL)
				break;

			const VecObjectID ids = currentlySelectedGroup->getAllIDs();
			for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
			{
				Object *obj = TheGameLogic->findObjectByID( *it );
				if (!obj || obj->getControllingPlayer() != thisPlayer || obj->isContained() || !obj->getAIUpdateInterface())
					continue;

				Object *mender = aiFindMender( thisPlayer, obj, CMD_FROM_PLAYER );
				if (mender == NULL)
					continue;

				DEBUG_LOG(( "AUTO REPAIR: frame %d '%s' %d heads for '%s' %d\n", getFrame(), obj->getTemplate()->getName().str(),
										obj->getID(), mender->getTemplate()->getName().str(), mender->getID() ));
				if (TheActionManager->canGetRepairedAt( obj, mender, CMD_FROM_PLAYER ))
					obj->getAIUpdateInterface()->aiGetRepaired( mender, CMD_FROM_PLAYER );
				else
					obj->getAIUpdateInterface()->aiGetHealed( mender, CMD_FROM_PLAYER );
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		//
		// Formation move (fork).  The player drags a line and the selection spreads itself along
		// it, one unit per station, which is the one thing the removed group movement work was
		// trying to do for them and could not: where the units end up is now drawn rather than
		// guessed at.  The stations are handed out in the order the units already stand along the
		// line, so nobody crosses anybody on the way in, and the whole thing is resolved here so
		// the message is the drawn curve instead of a list of orders.
		//
		case GameMessage::MSG_DO_FORMATION_MOVETO:
		case GameMessage::MSG_DO_FORMATION_ATTACKMOVETO:
		case GameMessage::MSG_DO_FORMATION_FORCEATTACK:
		case GameMessage::MSG_DO_FORMATION_GUARD:
		{
			if (currentlySelectedGroup == NULL)
				break;

			const Bool attackAlong = (msg->getType() == GameMessage::MSG_DO_FORMATION_ATTACKMOVETO);
			const Bool fireAlong = (msg->getType() == GameMessage::MSG_DO_FORMATION_FORCEATTACK);
			const Bool guardAlong = (msg->getType() == GameMessage::MSG_DO_FORMATION_GUARD);

			// the curve the cursor traced, however many corners the player's hand put in it
			std::vector<Coord3D> path;
			const Int pointCount = msg->getArgumentCount();
			for (Int p = 0; p < pointCount; p++)
				path.push_back( msg->getArgument( p )->location );

			if (path.size() < 2)
				break;

			std::vector<Object *> movers;
			std::vector<Object *> tunnelRiders;
			const VecObjectID& ids = currentlySelectedGroup->getAllIDs();
			for (VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it)
			{
				Object *obj = TheGameLogic->findObjectByID( *it );
				if (!obj || obj->getControllingPlayer() != thisPlayer)
					continue;
				if (obj->isKindOf( KINDOF_IMMOBILE ) || obj->getAIUpdateInterface() == NULL)
					continue;
				// a rider cannot walk to a station.  one already on a tunnel trip takes the far end
				// of the line; putting it in the stations would place it by the mouth it is sitting
				// in, and the order would end the trip.  a garrison may still fire at or guard its own.
				if (obj->isDisabledByType( DISABLED_HELD ) && !fireAlong && !guardAlong)
				{
					if (obj->getAIUpdateInterface()->hasTunnelTrip())
						tunnelRiders.push_back( obj );
					continue;
				}
				movers.push_back( obj );
			}

			if (movers.empty() && tunnelRiders.empty())
				break;

			// arc length up to each point, so a station is a distance along the whole curve and not a
			// fraction of one segment - a hand-drawn line has segments of every size
			std::vector<Real> arc;
			buildPathArcLengths( path, arc );

			const Real span = arc.back();
			if (span < 1.0f)
				break;

			if (!movers.empty())
			{
				orderAlongPath( movers, path, arc );

				currentlySelectedGroup->releaseWeaponLockForGroup( LOCKED_TEMPORARILY );

				const Int count = movers.size();
				for (Int i = 0; i < count; i++)
				{
					// one unit stands where the curve ends, everyone else divides it evenly
					const Real t = (count == 1) ? 1.0f : ((Real)i / (Real)(count - 1));

					Coord3D station;
					pointAlongPath( path, arc, span * t, &station );
					station.z = TheTerrainLogic->getGroundHeight( station.x, station.y );

					if (guardAlong)
					{
						movers[ i ]->getAIUpdateInterface()->setGuardRadius( 0.0f );
						movers[ i ]->getAIUpdateInterface()->aiGuardPosition( &station, GUARDMODE_GUARD_WITHOUT_PURSUIT, CMD_FROM_PLAYER );
					}
					else if (fireAlong)
						movers[ i ]->getAIUpdateInterface()->aiAttackPosition( &station, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
					else if (attackAlong)
						movers[ i ]->getAIUpdateInterface()->aiAttackMoveToPosition( &station, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
					else
						movers[ i ]->getAIUpdateInterface()->aiMoveToPosition( &station, CMD_FROM_PLAYER );
				}
			}

			// one point off the message, the same on every machine.  the far end of the line, not a
			// station measured from the mouth.
			if (!tunnelRiders.empty())
			{
				Coord3D release = path.back();
				release.z = TheTerrainLogic->getGroundHeight( release.x, release.y );
				for (std::vector<Object *>::iterator rider = tunnelRiders.begin(); rider != tunnelRiders.end(); ++rider)
				{
					AIUpdateInterface *ai = (*rider)->getAIUpdateInterface();
					if (ai == NULL || !ai->hasTunnelTrip())
						continue;
					const TunnelTripEnd end = (attackAlong && (*rider)->isAbleToAttack())
						? TUNNEL_TRIP_ATTACK_MOVE : TUNNEL_TRIP_MOVE;
					ai->redirectTunnelTrip( &release, end, CMD_FROM_PLAYER );
				}
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_GUARD_OBJECT:
		{
			Object* obj = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			if (!obj)
				break;

			GuardMode gm = (GuardMode)msg->getArgument( 1 )->integer;
			if (currentlySelectedGroup)
			{
				setGroupGuardRadius( currentlySelectedGroup, msg, 2 );
				currentlySelectedGroup->groupGuardObject(obj, gm, CMD_FROM_PLAYER);
			}

			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_STOP:
		{
			if (currentlySelectedGroup)
			{
				currentlySelectedGroup->groupIdle(CMD_FROM_PLAYER);
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SCATTER:
		{
			if (currentlySelectedGroup)
			{
				currentlySelectedGroup->groupScatter(CMD_FROM_PLAYER);
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CREATE_FORMATION:
		{
			if (currentlySelectedGroup)
			{
				currentlySelectedGroup->groupCreateFormation(CMD_FROM_PLAYER);
			}

			break;
		}
		
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CLEAR_INGAME_POPUP_MESSAGE:
		{
		
			if( TheInGameUI )
			{
				TheInGameUI->clearPopupMessageData();
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_CHEER:
		{
			//All selected units play cheer animation.
			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->groupCheer( CMD_FROM_PLAYER );
			}
			break;
		}
		
#if defined(_DEBUG) || defined(_INTERNAL) || defined (_ALLOW_DEBUG_CHEATS_IN_RELEASE)
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DEBUG_KILL_SELECTION:
		{
			//All selected units die
			if( currentlySelectedGroup )
			{
				const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
				for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
				{
					Object *obj = findObjectByID(*it);
					if (obj)
					{
						obj->kill();
					}
				}
			}
			break;
		}
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DEBUG_HURT_OBJECT:
		{
			Object* objToHurt = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			if (objToHurt)
			{
				DamageInfo damageInfo;
				damageInfo.in.m_damageType = DAMAGE_UNRESISTABLE;
				damageInfo.in.m_deathType = DEATH_NORMAL;
				damageInfo.in.m_sourceID = INVALID_ID;
				damageInfo.in.m_amount = objToHurt->getBodyModule()->getMaxHealth() / 10.0f;
				objToHurt->attemptDamage( &damageInfo );
			}
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DEBUG_KILL_OBJECT:
		{
			Object* objToHurt = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			if (objToHurt)
			{
				objToHurt->kill();
			}
			break;
		}
#endif




#ifdef ALLOW_SURRENDER
		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SURRENDER:
		{
			//All selected units surrender
			if( currentlySelectedGroup )
			{
				Object* objWeSurrenderedTo = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
				Bool surrender = msg->getArgument( 1 )->boolean;
				currentlySelectedGroup->groupSurrender( objWeSurrenderedTo, surrender, CMD_FROM_PLAYER );
			}
			break;
		}
#endif

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_ENTER:
		{
			Object *enter = TheGameLogic->findObjectByID( msg->getArgument( 1 )->objectID );

			// sanity
			if( enter == NULL )
				break;

			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupEnter( enter, CMD_FROM_PLAYER );
			}

			break;

		}  // end GameMessage::MSG_ENTER

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_EXIT:
		{
			Object *objectWantingToExit = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
			Object *objectContainingExiter = getSingleObjectFromSelection(currentlySelectedGroup);

			// sanity
			if( objectWantingToExit == NULL )
				break;

			if( objectContainingExiter == NULL )
				break;

			// sanity, the player must actually control this object
			if( objectWantingToExit->getControllingPlayer() != thisPlayer )
				break;
			
			objectWantingToExit->releaseWeaponLock(LOCKED_TEMPORARILY);	// release any temporary locks.

			// exit whatever objectWantingToExit is INSIDE of
			AIUpdateInterface *ai = objectWantingToExit->getAIUpdateInterface();
			if( ai )
				ai->aiExit( objectContainingExiter, CMD_FROM_PLAYER );
			// Just like Enter, Exit needs to know the thing to exit.  This can no longer be assumed because of the Tunnel system.
			// If you do not specify the thing to Exit, it will Exit the thing it thinks it is in.  For a tunnel network,
			// that will be the specific Tunnel it entered.  (Scripts can talk directly to the guy to say Get Out Regardless)

			break;

		}  // end GameMessage::MSG_EXIT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_EVACUATE:
		{
			// issue command for either single object or for selected group
//			AIGroup *group = TheAI->findGroup( *selectedGroupID );
			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.

				// evacuate message is for the selected group.  A location is where a vehicle transport's
				// Evacuate was pointed: those drive or fly there and unload, the rest empty where they stand
				const Bool hasSpot = msg->getArgumentCount() > 0
					&& msg->getArgumentDataType( 0 ) == ARGUMENTDATATYPE_LOCATION;
				const Coord3D *at = hasSpot ? &msg->getArgument( 0 )->location : NULL;
				currentlySelectedGroup->groupEvacuate( CMD_FROM_PLAYER, at );

// no, this is bad, don't do here, do when POSTING message
//			pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_EVACUATE );

			}  // end if, command for group

			break;

		}  // end GameMessage::MSG_EVACUATE

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_EXECUTE_RAILED_TRANSPORT:
		{
		
			// issue command to currently selected objects
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupExecuteRailedTransport( CMD_FROM_PLAYER );

			break;

		}  // end GameMessage::MSG_EXECUTE_RAILED_TRANSPORT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_INTERNET_HACK:
		{
//			ObjectID sourceID = msg->getArgument( 0 )->objectID;
			if( currentlySelectedGroup )
			{
				currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
				currentlySelectedGroup->groupHackInternet( CMD_FROM_PLAYER );
			}
			break;
		}

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_GET_REPAIRED:
		{
			Object *repairDepot = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// sanity
			if( repairDepot == NULL )
				break;

			// tell the currently selected group to go get repaired
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupGetRepaired( repairDepot, CMD_FROM_PLAYER );

			break;

		}  // end get repaired

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_DOCK:
		{
			Object *dockBuilding = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// sanity
			if( dockBuilding == NULL )
				break;

			// tell the currently selected group to go get repaired
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupDock( dockBuilding, CMD_FROM_PLAYER );

			break;

		}  // end get repaired

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_GET_HEALED:
		{
			Object *healDest = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// sanity
			if( healDest == NULL )
				break;

			// tell the currently selected group to enter the building for healing
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupGetHealed( healDest, CMD_FROM_PLAYER );

			break;

		}  // end get repaired

		// --------------------------------------------------------------------------------------------
		// One argument, the target: the selected builders go, as they always did.  A second one, a
		// Boolean TRUE, is the sidebar's repair cursor: the selection is left alone and the logic sends
		// one builder of the sender's own (pickRepairBuilder) to his own structure.  Any other shape is
		// dropped.  The arguments came over the network, so their shape is checked.
		case GameMessage::MSG_DO_REPAIR:
		{
			if( msg->getArgumentCount() == 2 )
			{
				if( msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_OBJECTID
						|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_BOOLEAN || !msg->getArgument( 1 )->boolean )
					break;
				Object *target = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
				if( target == NULL || target->getControllingPlayer() != thisPlayer || target->isEffectivelyDead()
						|| !target->isKindOf( KINDOF_STRUCTURE ) )
					break;
				Object *builder = pickRepairBuilder( thisPlayer, target );
				if( builder != NULL )
					builder->getAI()->aiRepair( target, CMD_FROM_PLAYER );
				break;
			}
			if( msg->getArgumentCount() != 1 )
				break;

			Object *repairTarget = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// sanity
			if( repairTarget == NULL )
				break;

			//
			// tell the currently selected group of objects to go repair the target object, note
			// that only one of them will actually go ahead and do the repair
			//
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupRepair( repairTarget, CMD_FROM_PLAYER );

			break;

		}  // end get repaired

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_RESUME_CONSTRUCTION:
		{
			Object *constructTarget = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// sanity
			if( constructTarget == NULL )
				break;

			//
			// tell the currently selected group of objects to resume construction on
			// the target object, note that only one of them will go off and resume construction
			// on the target
			//
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupResumeConstruction( constructTarget, CMD_FROM_PLAYER );

// no, this is bad, don't do here, do when POSTING message
//		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), msg->getType() );

			break;

		}  // end resume construction
		
		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION:
		{
			const Coord3D *loc = &msg->getArgument( 0 )->location;
			SpecialPowerType spType = (SpecialPowerType)msg->getArgument( 1 )->integer;

			ObjectID sourceID = msg->getArgument(2)->objectID;
			Object* source = TheGameLogic->findObjectByID(sourceID);
			if (source != NULL)
			{
				if( !isPlayerCommandingOwnObject( thisPlayer, source->getControllingPlayer() ) )
				{
					DEBUG_CRASH( ("MSG_DO_SPECIAL_POWER_OVERRIDE_DESTINATION: a command from player %d named object %d, which it does not control",
						msg->getPlayerIndex(), (Int)sourceID) );
					break;
				}

				AIGroup* theGroup = TheAI->createGroup();
				theGroup->add(source);
				theGroup->groupOverrideSpecialPowerDestination( spType, loc, CMD_FROM_PLAYER );
				TheAI->destroyGroup(theGroup);
			}
			else
			{
				if( currentlySelectedGroup )
				{
					currentlySelectedGroup->groupOverrideSpecialPowerDestination( spType, loc, CMD_FROM_PLAYER );
				}
			}

			// This case had no break and fell into MSG_DO_ATTACK_OBJECT, which reads argument 0 as an
			// object id - here that argument is a Coord3D, so the union handed findObjectByID the raw
			// float bits of the x coordinate.
			break;

		}  // end override special power destination

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		{
			Object *enemy = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// Check enemy, as it is possible that he died this frame.
			if (enemy)
			{
				AIGroup *attackers = currentlySelectedGroup;
				AIGroup *named = NULL;

				// The second id is the one unit this shot is for, written by the attack circle. A
				// message with only the target still means the whole selection. The queue re-enters
				// here with a group that is already that one unit; a message that arrives on the full
				// selection has to be narrowed here or it focus-fires.
				if( msg->getArgumentCount() >= 2 )
				{
					const ObjectID attackerID = msg->getArgument( 1 )->objectID;
					Object *attacker = TheGameLogic->findObjectByID( attackerID );
					if( attacker == NULL || !isPlayerCommandingOwnObject( thisPlayer, attacker->getControllingPlayer() ) )
					{
						if( attacker != NULL )
						{
							DEBUG_CRASH( ("MSG_DO_ATTACK_OBJECT: a command from player %d named object %d, which it does not control",
								msg->getPlayerIndex(), (Int)attackerID) );
						}
						break;
					}

					if( attackers == NULL || attackers->getCount() != 1 || !attackers->isMember( attacker ) )
					{
						named = TheAI->createGroup();
						named->add( attacker );
						attackers = named;
					}
				}

				if (attackers)
				{

					// how many units the order actually reached, against how many the player had
					// selected on their own screen: the two disagreeing is what "only one of them
					// went" looks like from the outside
					DEBUG_LOG(("attack order: %d units on %s\n", attackers->getCount(),
										 enemy->getTemplate()->getName().str()));

					attackers->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
					attackers->groupAttackObject( enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );

				}

				if( named )
					TheAI->destroyGroup( named );

			}

			break;

		}  // end GameMessage::MSG_DO_ATTACK_GROUND_OBJECT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
		{
			Object *enemy = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			// Check enemy, as it is possible that he died this frame.
			if (enemy) 
			{
				if (currentlySelectedGroup)
				{
					currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);	// release any temporary locks.
					currentlySelectedGroup->groupForceAttackObject( enemy, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
				}

			}

			break;

		}  // end GameMessage::MSG_DO_ATTACK_GROUND_OBJECT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
		{
			const Coord3D *pos = &msg->getArgument( 0 )->location;

			if (currentlySelectedGroup)
			{

				/////////////////////////////////////////////////////////////////////
				//Lorenzen sez: unclear, yet how to solve this for all cases
				//Kris: This code was added to allow the toxin tractor to force attack
				//      while contaminating. When this change was made, it was causing
				//      rangers and scud launchers to reset to primary weapon mode whenever
				//      force attacking while not idle. I fixed this by enforcing the 
				//      temporary and permanent modes that are already set when attempting
				//      the new lock. In this case, the temp lock attempt will fail whenever
				//      a permanent lock is in effect, thus fixing the ranger and scud and
				//      allowing the tox tractor to work as well.
				Bool forceAttackRequiresPrimaryWeapon = !currentlySelectedGroup->isIdle();
				if ( forceAttackRequiresPrimaryWeapon )
				{
					currentlySelectedGroup->setWeaponLockForGroup( PRIMARY_WEAPON, LOCKED_TEMPORARILY );
					currentlySelectedGroup->groupAttackPosition( pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
					currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
				}
				else
				///////////////////////////////////////////////////////////////////
				{
					currentlySelectedGroup->releaseWeaponLockForGroup(LOCKED_TEMPORARILY);
					currentlySelectedGroup->groupAttackPosition( pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
				}

			
			}

			break;

		}  // end GameMessage::MSG_DO_ATTACK_GROUND_OBJECT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_QUEUE_UPGRADE:
		{
			const UpgradeTemplate *upgradeT = TheUpgradeCenter->findUpgradeByKey( (NameKeyType)(msg->getArgument( 1 )->integer) );
			if (!upgradeT)	// sanity
				break;

			//
			// Argument 0 is the building the command bar picked to research this. It matters for a
			// multi-selection: a player upgrade is researched exactly once, so handing the whole
			// group to `queueUpgrade` below always lands it on the first member of the selection -
			// the first one to pass the affordability check withdraws the money and every other
			// member then fails it. That is why clicking four upgrades on four selected barracks
			// stacked all four on one of them. The bar already chose the least loaded building;
			// honour that choice whenever the player controls the named object, and fall back to
			// the old group-wide path otherwise. An object upgrade is bought per building, and the
			// bar now sends one message per building it wants it on, so the group-wide path must
			// not fire for those either - it would queue N messages on N buildings each.
			// The named object is authorized by the ownership check below and the revalidation
			// after it, not by being in the selection.
			//
			Object *producer = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			if( producer && producer->getControllingPlayer() == thisPlayer )
			{
				// same revalidation AIGroup::queueUpgrade does per member, to stop cheaters
				if( !TheUpgradeCenter->canAffordUpgrade( producer->getControllingPlayer(), upgradeT, FALSE ) )
					break;
				if( upgradeT->getUpgradeType() == UPGRADE_TYPE_OBJECT &&
						( producer->hasUpgrade( upgradeT ) || !producer->affectedByUpgrade( upgradeT ) ) )
					break;
				if( !producer->canProduceUpgrade( upgradeT ) )
					break;
				ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
				if( pu == NULL || pu->canQueueUpgrade( upgradeT ) == CANMAKE_QUEUE_FULL )
					break;

				pu->queueUpgrade( upgradeT );
				break;
			}

			if (currentlySelectedGroup)
				currentlySelectedGroup->queueUpgrade( upgradeT );

			break;

		}  // end queue upgrade

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CANCEL_UPGRADE:
		{
			// as above: an explicit producer means the click came from somewhere other than that
			// building's own command bar, and the ownership check below authorizes it
			Object *producer = msg->getArgumentCount() > 1
												 ? TheGameLogic->findObjectByID( msg->getArgument( 1 )->objectID )
												 : getSingleObjectFromSelection(currentlySelectedGroup);
			const UpgradeTemplate *upgradeT = TheUpgradeCenter->findUpgradeByKey( (NameKeyType)(msg->getArgument( 0 )->integer) );

			// sanity
			if( producer == NULL || upgradeT == NULL )
				break;

			// the player must actually control the producer object
			if( producer->getControllingPlayer() != thisPlayer )
				break;

			// producer must have a production update
				ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
				if( pu == NULL )
				break;

			// cancel the upgrade
			pu->cancelUpgrade( upgradeT );

			break;

		}  // end cancel upgrade

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_QUEUE_UNIT_CREATE:
		{
			Object *producer = NULL;
			const ThingTemplate *whatToCreate;

			// get data from the message.  Argument 1 was a production ID the build button minted
			// from the factory's counter, which moved the counter on the sender's machine only, so
			// the next ID a script or a flight deck minted there differed from everyone else's.  The
			// ID is minted below, in logic, on every machine alike.
			whatToCreate = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );

			// an explicit producer (multi-select build) must be one of the selected objects
			if( msg->getArgumentCount() > 2 && currentlySelectedGroup )
			{
				ObjectID producerID = msg->getArgument( 2 )->objectID;
				const VecObjectID& ids = currentlySelectedGroup->getAllIDs();
				if( std::find( ids.begin(), ids.end(), producerID ) != ids.end() )
					producer = TheGameLogic->findObjectByID( producerID );
			}
			else
				producer = getSingleObjectFromSelection(currentlySelectedGroup);

			// sanity
			if ( producer == NULL || whatToCreate == NULL )
				break;

			// get the production interface for the producer
			ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
			if( pu == NULL )
			{

				DEBUG_ASSERTCRASH( 0, ("MSG_QUEUE_UNIT_CREATE: Producer '%s' doesn't have a unit production interface\n", 
															producer->getTemplate()->getName().str()) );
				break;

			}  // end if

			// queue the build
			pu->queueCreateUnit( whatToCreate, pu->requestUniqueUnitID() );

			break;

		}  // end GameMessage::MSG_QUEUE_UNIT_CREATE

		//-------------------------------------------------------------------------------------------------
		// Group panel (fork): (Int template ID, Int squad 0-9).  No factory travels with it: the logic
		// picks one among the sender's that can queue the unit now (Player::findFactoryForGroupUnit),
		// and the unit joins that hotkey squad when it comes out.  A squad with nobody in it takes
		// nothing.  Squad -1 is the command bar's unit tabs: no squad, the unit comes out to the
		// factory's rally point as any other, and the factory with the shortest queue takes it.
		// An optional third argument, ObjectID factory, is the sidebar's factory picker: squad -1 only,
		// the sender's own factory, and it must take the unit now (Player::factoryTakesGroupUnit) or the
		// order is dropped, with no fallback to another factory.  Two arguments play as they always did.
		// The arguments came over the network, so their shape is checked.
		case GameMessage::MSG_QUEUE_UNIT_FOR_GROUP:
		{
			const Int argCount = msg->getArgumentCount();
			if( thisPlayer == NULL || argCount < 2 || argCount > 3
					|| msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_INTEGER
					|| ( argCount == 3 && msg->getArgumentDataType( 2 ) != ARGUMENTDATATYPE_OBJECTID ) )
				break;

			const ThingTemplate *whatToCreate = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );
			const Int hotkey = msg->getArgument( 1 )->integer;
			if( whatToCreate == NULL || whatToCreate->isKindOf( KINDOF_STRUCTURE )
					|| ( hotkey != -1 && !isValidHotkeySquadIndex( hotkey ) ) )
				break;
			// the sender's seat's squad (Player::squadTag): the hotkey number itself outside a shared Player
			const Int squad = hotkey == -1 ? -1 : thisPlayer->getActiveSquadTag( hotkey );

			Object *factory = NULL;
			if( argCount == 3 )
			{
				if( squad != -1 )
					break;
				factory = TheGameLogic->findObjectByID( msg->getArgument( 2 )->objectID );
				if( !thisPlayer->factoryTakesGroupUnit( factory, whatToCreate ) )
					break;
			}
			else
			{
				Coord3D centre;
				if( squad != -1 && !thisPlayer->getHotkeySquadCentroid( squad, &centre ) )
					break;

				factory = thisPlayer->findFactoryForGroupUnit( whatToCreate, squad != -1 ? &centre : NULL );
				if( factory == NULL )
					break;
			}

			ProductionUpdateInterface *pu = factory->getProductionUpdateInterface();
			pu->queueCreateUnit( whatToCreate, pu->requestUniqueUnitID(), squad );
			break;

		}  // end GameMessage::MSG_QUEUE_UNIT_FOR_GROUP

		//---------------------------------------------------------------------------------------------
		// An airlift power's load (fork): (Int special power ID, Location, ObjectID source, then Int
		// template ID, Int count pairs) from its panel.  The arguments came over the network, so their
		// shape is checked; the power checks the rest from logic state again, the science, the
		// countdown, the factories and the money, as any other fire of a power does
		// (OCLSpecialPower::doAirliftOrder).
		case GameMessage::MSG_DO_AIRLIFT_ORDER:
		{
			const Int argCount = msg->getArgumentCount();
			if( thisPlayer == NULL || argCount < 5 || ( argCount - 3 ) % 2 != 0 || argCount > 3 + 2 * 32
					|| msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_LOCATION
					|| msg->getArgumentDataType( 2 ) != ARGUMENTDATATYPE_OBJECTID )
				break;

			const SpecialPowerTemplate *power = TheSpecialPowerStore->findSpecialPowerTemplateByID( msg->getArgument( 0 )->integer );
			const Coord3D target = msg->getArgument( 1 )->location;
			Object *source = TheGameLogic->findObjectByID( msg->getArgument( 2 )->objectID );
			if( power == NULL || source == NULL || source->isEffectivelyDead() || source->getControllingPlayer() != thisPlayer )
				break;
			if( power->getRequiredScience() != SCIENCE_INVALID && !thisPlayer->hasScience( power->getRequiredScience() ) )
				break;
			OCLSpecialPower *airlift = OCLSpecialPower::findAirlift( source, power );
			if( airlift == NULL || !TheActionManager->canDoSpecialPowerAtLocation( source, &target, CMD_FROM_PLAYER, power, NULL, 0 ) )
			{
				DEBUG_LOG(( "AIRLIFT: frame %u player %d order refused: no airlift, not ready, or no drop at (%.0f,%.0f)\n",
										getFrame(), thisPlayer->getPlayerIndex(), target.x, target.y ));
				break;
			}

			// one line a unit type, in the panel's order; a type named twice adds up
			OCLSpecialPower::AirliftOrder order;
			Bool shaped = TRUE;
			for( Int a = 3; a + 1 < argCount && shaped; a += 2 )
			{
				shaped = msg->getArgumentDataType( a ) == ARGUMENTDATATYPE_INTEGER && msg->getArgumentDataType( a + 1 ) == ARGUMENTDATATYPE_INTEGER;
				const ThingTemplate *thing = shaped ? TheThingFactory->findByTemplateID( msg->getArgument( a )->integer ) : NULL;
				const Int count = shaped ? msg->getArgument( a + 1 )->integer : 0;
				shaped = thing != NULL && count > 0 && count <= 1000;
				if( !shaped )
					break;
				OCLSpecialPower::AirliftOrder::iterator same = order.begin();
				while( same != order.end() && same->thing != thing )
					++same;
				if( same != order.end() )
					same->count = min( same->count + count, 1000 );
				else
				{
					OCLSpecialPower::AirliftLine line;
					line.thing = thing;
					line.count = count;
					order.push_back( line );
				}
			}
			if( shaped )
				airlift->doAirliftOrder( &target, order );
			break;

		}  // end GameMessage::MSG_DO_AIRLIFT_ORDER

		//-------------------------------------------------------------------------------------------------
		case GameMessage::MSG_CANCEL_UNIT_CREATE:
		{
			Object *producer = NULL;
			ProductionID productionID = (ProductionID)msg->getArgument( 0 )->integer;

			//
			// An explicit producer travels with the message when the click did not come from the
			// selected building's own bar - a multi-selection's queue, or the global production
			// strip, which cancels on a building the player never selected. The ownership check
			// below is what authorizes it; membership of the current selection is not required.
			//
			if( msg->getArgumentCount() > 1 )
				producer = TheGameLogic->findObjectByID( msg->getArgument( 1 )->objectID );
			else
				producer = getSingleObjectFromSelection(currentlySelectedGroup);
			
			// sanity
			if( producer == NULL )
				break;
				
			// sanity, the player must control the producer			
			if( producer->getControllingPlayer() != thisPlayer )
				break;

			// get the unit production interface
			ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
			if( pu == NULL )
				break;			// break, not return: the tail of this function destroys currentlySelectedGroup

			// cancel the production
			pu->cancelUnitCreate( productionID );

			break;

		}  // end GameMessage::MSG_CANCEL_UNIT_CREATE

		//-------------------------------------------------------------------------------------------------
		// Production repeat (fork): (Int template ID, objectID producer, Bool on).  The arguments came
		// over the network, so their shape is checked, the producer must be the sender's, and a unit
		// goes on repeat only where the factory could build it.  Turning one off is always allowed.
		case GameMessage::MSG_SET_REPEAT_UNIT:
		{
			if( msg->getArgumentCount() < 3 || msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_INTEGER
					|| msg->getArgumentDataType( 1 ) != ARGUMENTDATATYPE_OBJECTID
					|| msg->getArgumentDataType( 2 ) != ARGUMENTDATATYPE_BOOLEAN )
				break;

			const ThingTemplate *unit = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );
			Object *producer = TheGameLogic->findObjectByID( msg->getArgument( 1 )->objectID );
			const Bool on = msg->getArgument( 2 )->boolean;
			if( unit == NULL || producer == NULL || producer->getControllingPlayer() != thisPlayer )
				break;

			ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
			if( pu == NULL )
				break;
			if( on && !TheBuildAssistant->isPossibleToMakeUnit( producer, unit ) )
				break;

			pu->setRepeatUnit( unit, on );
			DEBUG_LOG(( "REPEAT: frame %d player %d %s %s on %s (%d)\n", TheGameLogic->getFrame(), msg->getPlayerIndex(),
									on ? "repeats" : "stops repeating", unit->getName().str(),
									producer->getTemplate()->getName().str(), producer->getID() ));
			break;

		}  // end GameMessage::MSG_SET_REPEAT_UNIT

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DOZER_CONSTRUCT:
		case GameMessage::MSG_DOZER_CONSTRUCT_LINE:
		{
			// shift on the placement: the builder goes when its list gets there (read before any break,
			// so a refused placement does not leave the mark for the next message)
			const Bool queued = thisPlayer->getOrderQueue()->takeNextOrderMode( thisPlayer->getActiveSeat() ) != ORDER_QUEUE_NONE;

			const ThingTemplate *place;
			Coord3D loc;
			Real angle;

			// get player, what to place, and location
			place = TheThingFactory->findByTemplateID( msg->getArgument( 0 )->integer );
			loc = msg->getArgument( 1 )->location;
			angle = msg->getArgument( 2 )->real;

			//
			// the job goes to the idle builder nearest the site - among the selected builders,
			// or, with no builder selected (the stand-in builder command bar), among all the
			// player's builders.  A builder already on a job is only taken when no idle one exists.
			//
			BuilderPick pick;
			pick.place = place;
			pick.loc = loc;
			pick.idle = pick.any = NULL;
			pick.idleDistSqr = pick.anyDistSqr = 1e30f;

			//
			// The sidebar's builder pick (fork): one ObjectID after the fixed arguments names the builder
			// to take the job, selected or not.  It came over the network, so it is only taken when it
			// is a builder this player owns that can put this up (considerBuilder, and the control check
			// below); anything else drops the order.  Without it, the old pick.
			//
			const Int fixedArgs = msg->getType() == GameMessage::MSG_DOZER_CONSTRUCT_LINE ? 4 : 3;
			const Int argCount = msg->getArgumentCount();
			if( argCount > fixedArgs )
			{
				if( argCount != fixedArgs + 1 || msg->getArgumentDataType( fixedArgs ) != ARGUMENTDATATYPE_OBJECTID || place == NULL )
					break;
				considerBuilder( TheGameLogic->findObjectByID( msg->getArgument( fixedArgs )->objectID ), &pick );
				if( pick.any == NULL )
					break;
			}
			else if( currentlySelectedGroup )
			{
				const VecObjectID& ids = currentlySelectedGroup->getAllIDs();
				for( VecObjectID::const_iterator it = ids.begin(); it != ids.end(); ++it )
					considerBuilder( TheGameLogic->findObjectByID( *it ), &pick );
			}
			if( pick.any == NULL && thisPlayer )
				thisPlayer->iterateObjects( considerBuilderProc, &pick );
			Object *constructorObject = pick.idle ? pick.idle : pick.any;

			if( place == NULL || constructorObject == NULL )
				break;  //These are not crashes, as the object may have died before this message came in

			// sanity, the player must control the builder
			if( constructorObject->getControllingPlayer() != thisPlayer )
				break;

			//
			// Re-check prerequisites and money on the logic side. This used to go straight to
			// buildObjectNow, whose Money::withdraw clamps to the balance - so a client that
			// skipped the UI's own check could put up structures it had not paid for.
			//
			if( TheBuildAssistant->canMakeUnit( constructorObject, place ) != CANMAKE_OK )
				break;

			//
			// And re-check the ground, which nobody was checking here at all.  The client asks
			// before it sends, and the answer it gets is several frames old by the time the order
			// arrives - on a network game, as old as the link is slow.  So two structures ordered
			// onto the same spot in that window both found it empty and both went up, one inside
			// the other; holding shift on a bad connection did it every time.  Asked here, the
			// first one is already standing when the second order lands.
			//
			// Only the ground: no pathfind and no shroud, because those two answer differently a
			// third of a second apart and refusing an order for that would be a new bug.  The line
			// build checks every tile after the first for itself (buildTiledLocations).
			//
			// The trainer's build anywhere asks only that it lands on the map and inside nothing else
			const Bool anywhere = thisPlayer->hasCheat( CHEAT_BUILD_ANYWHERE );
			if( TheBuildAssistant->isLocationLegalToBuild( &loc, place, angle,
																										( anywhere ? 0 : BuildAssistant::TERRAIN_RESTRICTIONS ) |
																										BuildAssistant::NO_OBJECT_OVERLAP,
																										constructorObject, NULL ) != LBC_OK )
				break;

			//
			// and puts it up finished on the spot, paid for, the builder left where it stands: the
			// computer player's instant structure (AIPlayer::buildStructureNow), in the side the
			// builder's button names
			//
			if( anywhere && msg->getType() == GameMessage::MSG_DOZER_CONSTRUCT )
			{
				const ThingTemplate *what = TheBuildAssistant->findBuildButtonTemplate( constructorObject, place );
				Object *site = TheBuildAssistant->buildObjectNow( NULL, what, &loc, angle, thisPlayer );
				if( site )
				{
					thisPlayer->getMoney()->withdraw( what->calcCostToBuild( thisPlayer ) );
					site->clearStatus( MAKE_OBJECT_STATUS_MASK2( OBJECT_STATUS_UNDER_CONSTRUCTION, OBJECT_STATUS_RECONSTRUCTING ) );
					site->updateUpgradeModules();
				}
			}
			else if( msg->getType() == GameMessage::MSG_DOZER_CONSTRUCT )
			{

				//
				// With shift the plan still goes down and is paid for now, so the spot is held, but the
				// builder is not taken off what it is doing: its order queue gets a step to go and put
				// this one up, after whatever is on its list.  Several placed in a row are built one after
				// the other in the order they were placed, instead of the newest pulling it away.
				//
				Object *site = TheBuildAssistant->buildObjectNow( constructorObject, place, &loc, angle,
																													constructorObject->getControllingPlayer(), !queued );
				if( queued && site != NULL && site->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
					thisPlayer->getOrderQueue()->queueConstruction( site, constructorObject, thisPlayer );

			}  // end if
			else
			{
				Coord3D locEnd;

				// get the end of the line location in the world
				locEnd = msg->getArgument( 3 )->location;

				// place the line of structures, the end location being present will make it happen
				TheBuildAssistant->buildObjectLineNow( constructorObject, place, &loc, &locEnd, angle, 
																							 constructorObject->getControllingPlayer() );

			}  // end else

			// place the sound for putting a building down

			static AudioEventRTS placeBuilding(AsciiString("PlaceBuilding"));
			placeBuilding.setObjectID(constructorObject->getID());
			TheAudio->addAudioEvent( &placeBuilding );


// no, this is bad, don't do here, do when POSTING message
//		pickAndPlayUnitVoiceResponse( TheInGameUI->getAllSelectedDrawables(), msg->getType() );

			break;

		}  // end build start

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DOZER_CANCEL_CONSTRUCT:
		{

			// get the building to cancel construction on
			Object *building = getSingleObjectFromSelection(currentlySelectedGroup);
			if( building == NULL )
				break;

			// the player sending this message must actually control this building
			if( building->getControllingPlayer() != thisPlayer )
				break;
			
			// Check to make sure it is actually under construction
			if( !building->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) )
				break;

			// OK, refund the money to the player, unless it is a rebuilding Hole.
			if( !building->testStatus(OBJECT_STATUS_RECONSTRUCTING))
			{
				Money *money = thisPlayer->getMoney();
				UnsignedInt amount = building->getTemplate()->calcCostToBuild( thisPlayer );
				money->deposit( amount );
			}

			//
			// Destroy the building ... killing the
			// building will automatically cause the dozer also cancel its own building 
			// behavior and it will go on its merry way doing other assigned tasks
			//
			building->kill();

			break;

		}  // end cancel dozer construction

		// --------------------------------------------------------------------------------------------
		// With no argument it sells what is selected, as it always did.  An optional ObjectID is the
		// sidebar's sell cursor: that one structure and not the selection, only the sender's own and
		// only one the bar would offer Sell on (AIGroup::mayPlayerSell); anything else drops the order.
		case GameMessage::MSG_SELL:
		{
			const Int argCount = msg->getArgumentCount();
			if( argCount == 1 )
			{
				if( msg->getArgumentDataType( 0 ) != ARGUMENTDATATYPE_OBJECTID )
					break;
				Object *target = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );
				if( target == NULL || target->getControllingPlayer() != thisPlayer || target->isEffectivelyDead()
						|| target->testStatus( OBJECT_STATUS_SOLD ) || !AIGroup::mayPlayerSell( target ) )
					break;
				TheBuildAssistant->sellObject( target );
				break;
			}
			if( argCount != 0 )
				break;

			// use the selected group
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupSell( CMD_FROM_PLAYER );

			break;

		}  // end sell

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_TOGGLE_OVERCHARGE:
		{

			// use the selected group
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupToggleOvercharge( CMD_FROM_PLAYER );

			break;

		}  // end toggle overcharge

#ifdef ALLOW_SURRENDER
		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_PICK_UP_PRISONER:
		{
			Object *prisoner = TheGameLogic->findObjectByID( msg->getArgument( 0 )->objectID );

			if( prisoner )
			{

				// use selected group
				if( currentlySelectedGroup )
					currentlySelectedGroup->groupPickUpPrisoner( prisoner, CMD_FROM_PLAYER );

			}  // end if

			break;

		}  // end pick up prisoner
#endif

#ifdef ALLOW_SURRENDER
		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_RETURN_TO_PRISON:
		{

			// use selected group
			if( currentlySelectedGroup )
				currentlySelectedGroup->groupReturnToPrison( NULL, CMD_FROM_PLAYER );

			break;

		}  // end return to prison
#endif

		//---------------------------------------------------------------------------------------------
		// No sound does exactly the same logical processing as the usual message. Just double them up.
		case GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND:
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
		{
			Bool createNewGroup = msg->getArgument( 0 )->boolean;
			Player *player = ThePlayerList->getNthPlayer(msg->getPlayerIndex());

			if (player == NULL) {
				DEBUG_CRASH(("GameLogicDispatch - MSG_CREATE_SELECTED_GROUP had an invalid player nubmer"));
				break;
			}

			Bool firstObject = TRUE;

			for (Int i = 1; i < msg->getArgumentCount(); ++i) {
				Object *obj = TheGameLogic->findObjectByID( msg->getArgument( i )->objectID );
				if (!obj) {
					continue;
				}
				// a Direct Strike wave unit is the director's alone: no player's order reaches it, whatever a client sends
				if (TheDirectStrikeDirector->isActive() && !obj->isSelectable()) {
					continue;
				}

				TheGameLogic->selectObject(obj, createNewGroup && firstObject, player->getPlayerMask());
				firstObject = FALSE;
			}
			
			break;

		}  // end build start

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP:
		{
			Player *player = ThePlayerList->getNthPlayer(msg->getPlayerIndex());

			if (player == NULL) {
				DEBUG_CRASH(("GameLogicDispatch - MSG_CREATE_SELECTED_GROUP had an invalid player nubmer"));
				break;
			}

			for (Int i = 0; i < msg->getArgumentCount(); ++i) {
				ObjectID objID = msg->getArgument(i)->objectID;
				Object *objToRemove = TheGameLogic->findObjectByID(objID);
				if (!objToRemove) {
					continue;
				}
				
				TheGameLogic->deselectObject(objToRemove, player->getPlayerMask());
			}

			break;

		}  // end MSG_REMOVE_FROM_SELECTED_GROUP

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_DESTROY_SELECTED_GROUP:
		{
			Player *player = ThePlayerList->getNthPlayer(msg->getPlayerIndex());
			if (player != NULL)
			{
				player->setCurrentlySelectedAIGroup(NULL);
			}

			break;

		}  // end build start

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_SELECTED_GROUP_COMMAND:
		{

			break;

		}  // end selected group command
		
		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_PLACE_BEACON:
		{
			// how many does this player have active?
			Coord3D pos = msg->getArgument( 0 )->location;
			Region3D r;
			TheTerrainLogic->getExtent(&r);
			if (!r.isInRegionNoZ(&pos))
				pos = TheTerrainLogic->findClosestEdgePoint(&pos);
			const PlayerTemplate *beaconOwnerTemplate = thisPlayer->getPlayerTemplate();
			const ThingTemplate *thing = beaconOwnerTemplate ? TheThingFactory->findTemplate( beaconOwnerTemplate->getBeaconTemplate() ) : NULL;
			if (thing && !TheVictoryConditions->hasSinglePlayerBeenDefeated(thisPlayer))
			{
				Int count;
				thisPlayer->countObjectsByThingTemplate( 1, &thing, false, &count );
				DEBUG_LOG(("Player already has %d beacons active\n", count));
				if (count >= TheMultiplayerSettings->getMaxBeaconsPerPlayer())
				{
					if (thisPlayer == ThePlayerList->getLocalPlayer())
					{
						// tell the user
						TheInGameUI->message( TheGameText->fetch("GUI:TooManyBeacons") );

						// play a sound
						static AudioEventRTS aSound("BeaconPlacementFailed");
						aSound.setPosition(&pos);
						aSound.setPlayerIndex(thisPlayer->getPlayerIndex());
						TheAudio->addAudioEvent(&aSound);
					}

					break;
				}
				Object *object = TheThingFactory->newObject( thing, thisPlayer->getDefaultTeam() );
				object->setPosition( &pos );
				object->setProducer(NULL);
				// a beacon is an attack request to the computer allies (the team board, fork)
				aiPostTeamRequest( thisPlayer, AIREQ_ATTACK, aiEnemyNear( thisPlayer, &pos ), &pos );

				if (thisPlayer->getRelationship( ThePlayerList->getLocalPlayer()->getDefaultTeam() ) == ALLIES || ThePlayerList->getLocalPlayer()->isPlayerObserver())
				{
					// tell the user
					UnicodeString s;
					s.format(TheGameText->fetch("GUI:BeaconPlaced"), thisPlayer->getPlayerDisplayName().str());
					TheInGameUI->playerMessage( thisPlayer, s );

					// play a sound
					static AudioEventRTS aSound("BeaconPlaced");
					aSound.setPlayerIndex(thisPlayer->getPlayerIndex());
					aSound.setPosition(&pos);
					TheAudio->addAudioEvent(&aSound);

					// beacons are a rare event; play a nifty radar event thingie
					TheRadar->createEvent( object->getPosition(), RADAR_EVENT_INFORMATION );
					
					if (ThePlayerList->getLocalPlayer()->getRelationship(thisPlayer->getDefaultTeam()) == ALLIES)
						TheEva->setShouldPlay(EVA_BeaconDetected);

					TheControlBar->markUIDirty(); // check if we should grey out the button
				}
				else
				{

					Int updateCount = 0;
					static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");
					ClientUpdateModule ** clientModules = object->getDrawable()->getClientUpdateModules();
					if (clientModules)
					{
						while (*clientModules)
						{
							if ((*clientModules)->getModuleNameKey() == nameKeyClientUpdate)
							{
								(*(BeaconClientUpdate **)clientModules)->hideBeacon();
								++updateCount;
							}

							++clientModules;
						}
					}
					DEBUG_ASSERTCRASH(updateCount == 1, ("Saw %d update modules for the beacon!", updateCount));

				}
			}
			else
			{
				// tell the user
				TheInGameUI->message( TheGameText->fetch("GUI:BeaconPlacementFailed") );

				// play a sound
				static AudioEventRTS aSound("BeaconPlacementFailed");
				aSound.setPosition(&pos);
				aSound.setPlayerIndex(thisPlayer->getPlayerIndex());
				TheAudio->addAudioEvent(&aSound);
			}
			break;
		} // end beacon placement

		// --------------------------------------------------------------------------------------------
		// A smoke signal is a picture and a line of text on the machines allowed to see it, and
		// nothing else: no object is made and no logic state moves, so a machine that draws it and a
		// machine that does not stay in step.
		case GameMessage::MSG_PLACE_SIGNAL:
		{
			Int kind = msg->getArgument( 1 )->integer;
			if( kind < 0 || kind >= SIGNAL_KIND_COUNT )
				break;

			// one a second per player, held here rather than at the key so every machine applies it
			// to every sender, including one that was built without it
			static UnsignedInt lastSignalFrame[ MAX_PLAYER_COUNT ];
			Int senderIndex = thisPlayer->getPlayerIndex();
			if( Signal_isThrottled( getFrame(), lastSignalFrame[ senderIndex ] ) )
				break;
			lastSignalFrame[ senderIndex ] = getFrame();

			Player *localPlayer = ThePlayerList->getLocalPlayer();
			Bool mutualAllies = thisPlayer->getRelationship( localPlayer->getDefaultTeam() ) == ALLIES &&
				localPlayer->getRelationship( thisPlayer->getDefaultTeam() ) == ALLIES;
			if( thisPlayer != localPlayer && !mutualAllies && !localPlayer->isPlayerObserver() )
				break;

			const SignalLook &look = SIGNAL_LOOKS[ kind ];
			Coord3D pos = msg->getArgument( 0 )->location;

			// the mark on the ground, no smoke (the owner had the coloured column taken out, 2026-11-29),
			// gone on the frame the radar's mark dies
			TheInGameUI->addSignalMark( (SignalKind)kind, pos, clientPlayerColor( thisPlayer ),
				getFrame() + (UnsignedInt)( LOGICFRAMES_PER_SECOND * SIGNAL_SECONDS ) );

			// the signal's own mark on the radar, in the sender's colour: its types are borrowed (the
			// radar tells the three apart by them), and a "defend" is no finished building
			TheRadar->createPlayerEvent( thisPlayer, &pos, look.radarEvent, SIGNAL_SECONDS, RADAR_MARK_SIGNAL );

			UnicodeString announcement;
			announcement.format( TheGameText->fetch( look.announcementLabel ), thisPlayer->getPlayerDisplayName().str() );
			TheInGameUI->playerMessage( thisPlayer, announcement );

			static AudioEventRTS signalSound( "BeaconPlaced" );
			signalSound.setPlayerIndex( thisPlayer->getPlayerIndex() );
			signalSound.setPosition( &pos );
			TheAudio->addAudioEvent( &signalSound );
			break;
		}

		// --------------------------------------------------------------------------------------------
		// The console's cheats come through here rather than acting from the console, so a replay of
		// a game that used them records them and plays back the same.  A network game never takes one.
		case GameMessage::MSG_CHEAT:
		{
			// Refused in a network game, and so in its playback too, or a cheat every machine
			// ignored during the match would be applied when the replay of it plays.  The recorded
			// mode, not isMultiplayer(): the recorder counts a skirmish as multiplayer.
			const Int originalMode = (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK)
															 ? TheRecorder->getGameMode() : getGameMode();
			const Bool networkGame = originalMode == GAME_LAN || originalMode == GAME_INTERNET;

			/* The debug win key's and the -control socket's victory (that one sent online only on a test server):
				 every seat of a co-op mission takes it on the same frame through the command list, as it takes the
				 map's own victory script.  A network game takes it only in a co-op mission. */
			if( (CheatKind)msg->getArgument( 0 )->integer == CHEAT_MISSION_VICTORY )
			{
				if( !networkGame || isCoopMission() )
					TheScriptEngine->debugVictory();
				break;
			}
			if( networkGame )
				break;

			CheatKind kind = (CheatKind)msg->getArgument( 0 )->integer;
			Int amount = msg->getArgument( 1 )->integer;
			switch( kind )
			{
				case CHEAT_MONEY:
					thisPlayer->getMoney()->deposit( amount );
					break;

				case CHEAT_GENERAL_POINTS:
					thisPlayer->addSciencePurchasePoints( amount );
					break;

				case CHEAT_RANK_UP:
					thisPlayer->setRankLevel( thisPlayer->getRankLevel() + amount );
					break;

				case CHEAT_HEROIC:
					thisPlayer->iterateObjects( makeObjectHeroic, NULL );
					break;

				case CHEAT_REVEAL_MAP:
					ThePartitionManager->revealMapForPlayerPermanently( thisPlayer->getPlayerIndex() );
					break;

				case CHEAT_INFINITE_POWER:
					thisPlayer->toggleCheat( kind );
					thisPlayer->onPowerBrownOutChange( !thisPlayer->getEnergy()->hasSufficientPower() );
					break;

				case CHEAT_NO_COOLDOWN:
				case CHEAT_GOD_MODE:
				case CHEAT_INSTANT_BUILD:
				case CHEAT_ONE_HIT_KILL:
				case CHEAT_BUILD_ANYWHERE:
					thisPlayer->toggleCheat( kind );
					break;

				case CHEAT_SPAWN_UNITS:
				{
					if( msg->getArgumentCount() < 4 )
						break;
					Int count = amount;
					if( count < 1 ) count = 1;
					if( count > 200 ) count = 200;
					const Coord3D center = msg->getArgument( 2 )->location;
					const UnsignedShort tmplID = (UnsignedShort)msg->getArgument( 3 )->integer;
					const ThingTemplate *tmpl = TheThingFactory ? TheThingFactory->findByTemplateID( tmplID ) : NULL;
					if( tmpl == NULL )
						break;
					Team *team = thisPlayer->getDefaultTeam();
					if( team == NULL )
						break;
					Real spacing = tmpl->getTemplateGeometryInfo().getBoundingCircleRadius() * 2.3f;
					if( spacing < 24.0f )
						spacing = 24.0f;
					Int cols = 1;
					while( cols * cols < count )
						++cols;
					const Int rows = (count + cols - 1) / cols;
					for( Int i = 0; i < count; ++i )
					{
						const Int col = i % cols;
						const Int row = i / cols;
						Coord3D pos;
						pos.x = center.x + ( (Real)col - (Real)(cols - 1) * 0.5f ) * spacing;
						pos.y = center.y + ( (Real)row - (Real)(rows - 1) * 0.5f ) * spacing;
						pos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight( pos.x, pos.y ) : center.z;
						Object *obj = TheThingFactory->newObject( tmpl, team );
						if( obj )
						{
							obj->setPosition( &pos );
							obj->setOrientation( 0.0f );
						}
					}
					break;
				}

				// a point in hand on the way in, so the general's button lights; purchases then spend none
				case CHEAT_UNLIMITED_POINTS:
					thisPlayer->toggleCheat( kind );
					if( thisPlayer->hasCheat( kind ) && thisPlayer->getSciencePurchasePoints() < 1 )
						thisPlayer->addSciencePurchasePoints( 1 );
					break;

				/* The logic half of takeControlOfPlayer, a message so the recording has it: the AIPlayer
					 goes, the keyboard seat moves, and every object looks again, or the base just left goes
					 dark behind you - a building's looking mask was worked out when it was built. */
				case CHEAT_TAKE_CONTROL:
				{
					Player *target = ThePlayerList->getNthPlayer( amount );
					if( target == NULL )
						break;
					target->setPlayerType( PLAYER_HUMAN, FALSE );
					ThePlayerList->setKeyboardPlayer( target );
					for( Object *obj = getFirstObject(); obj; obj = obj->getNextObject() )
						obj->handlePartitionCellMaintenance();
					if( target == ThePlayerList->getLocalPlayer() )
						ThePartitionManager->refreshShroudForLocalPlayer();
					break;
				}
			}
			break;
		}

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_REMOVE_BEACON:
		{
	
			AIGroup *allSelectedObjects = NULL;
			allSelectedObjects = TheAI->createGroup();
			thisPlayer->getCurrentSelectionAsAIGroup(allSelectedObjects); // need to act on all objects, so we can hide teammates' beacons.
			if( allSelectedObjects )
			{
				const VecObjectID& selectedObjects = allSelectedObjects->getAllIDs();
				for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
				{
					Object *beacon = findObjectByID(*it);
					// the selection can hold a civilian's or a neutral thing, whose player has no template and no beacon
					const PlayerTemplate *beaconOwnerTemplate = beacon ? beacon->getControllingPlayer()->getPlayerTemplate() : NULL;
					if (beaconOwnerTemplate)
					{
						const ThingTemplate *thing = TheThingFactory->findTemplate( beaconOwnerTemplate->getBeaconTemplate() );
						if (thing && thing->isEquivalentTo(beacon->getTemplate()))
						{
							if (beacon->getControllingPlayer() == thisPlayer)
							{
								TheGameLogic->destroyObject(beacon); // the owner is telling it to go away.  such is life.

								TheControlBar->markUIDirty(); // check if we should un-grey out the button
							}
							else if (thisPlayer == ThePlayerList->getLocalPlayer())
							{
								Drawable *beaconDrawable = beacon->getDrawable();
								if (beaconDrawable)
								{

									static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");
									ClientUpdateModule ** clientModules = beaconDrawable->getClientUpdateModules();
									if (clientModules)
									{
										while (*clientModules)
										{
											if ((*clientModules)->getModuleNameKey() == nameKeyClientUpdate)
												(*(BeaconClientUpdate **)clientModules)->hideBeacon();

											++clientModules;
										}
									}
								}
							}
						}
					}
				}
				if (allSelectedObjects->isEmpty())
				{
					TheAI->destroyGroup(allSelectedObjects);
					allSelectedObjects = NULL;
				}
			}
			break;
		} // end beacon removal

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_SET_BEACON_TEXT:
		{
			if( currentlySelectedGroup )
			{
				const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
				for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
				{
					Object *beacon = findObjectByID(*it);
					if (beacon)
					{
						Drawable *beaconDrawable = beacon->getDrawable();
						if (beaconDrawable)
						{
							UnicodeString s;
							for( int i=0; i<msg->getArgumentCount(); i++ )
							{
								s.concat( msg->getArgument(i)->wChar );
							}

							if (s.isEmpty())
								beaconDrawable->clearCaptionText();
							else
								beaconDrawable->setCaptionText(s);
						}
					}
				}
			}
			break;
		} // end beacon text

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_SELF_DESTRUCT:
		{
			/* Last seat standing (COOP-MISSIONS.md, CAPTAIN-MODE.md): a seat that quits or forfeits leaves the
				 side to its mates, and the shared Player gives up only when every seat has gone. */
			if (fromSeat && thisPlayer->getSeatCount() > 1)
			{
				const Int seat = ThePlayerList->getSeatForSlot( msg->getSlot() );
				const Bool allGone = thisPlayer->markSeatGone( seat );
				DEBUG_LOG(("Shared side: seat %d (slot %d) left on frame %d%s\n", seat, msg->getSlot(), m_frame,
					allGone ? ", the last one: the side gives up" : ", its mates play on"));
				if (!allGone)
					break;
			}
			// Direct Strike: his units die with him, his team's buildings go to a teammate (DirectStrikeStats.h)
			const Bool directStrike = TheDirectStrikeDirector->isActive();
			if (directStrike)
				TheDirectStrikeStats->onPlayerLeft(thisPlayer);
			thisPlayer->surrender(msg->getArgument(0)->boolean && !directStrike);
			// There is no reason to do any notification here, it now takes place in the victory conditions.
			// bonehead.
			break;
		}

		// --------------------------------------------------------------------------------------------
		case GameMessage::MSG_SET_REPLAY_CAMERA:
		{
			// Where this player's camera is, out of a replay or over the network from a match going on.
			// Only a watcher's camera is ever moved by it, and that is the observer camera's to do on
			// its own frame when it is following this player; the logic only passes it on.
			ViewLocation loc;
			const Coord3D &pos = msg->getArgument( 0 )->location;
			loc.init( pos.x, pos.y, pos.z, msg->getArgument( 1 )->real, msg->getArgument( 2 )->real, msg->getArgument( 3 )->real );
			const Int playerIndex = thisPlayer->getPlayerIndex();
			const Mouse::MouseCursor cursor = (Mouse::MouseCursor)(msg->getArgument( 4 )->integer);
			const ICoord2D mousePos = msg->getArgument( 5 )->pixel;

			/* All of it is the watcher's camera and pointer, which the render reads while the tick runs
				 beside it: the cursor change rebuilds the pointer's text and picture, so it waits for the
				 tick's end like every other client call the tick makes. */
			LogicThread::callAfterTick( [playerIndex, loc, cursor, mousePos]() {
				TheObserverCamera.notePlayerView( playerIndex, loc );

				// a replay shows the recorded player's pointer too, while the watcher is not using his own
				if (TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK && TheObserverCamera.getMode() == OBSERVER_CAMERA_PLAYER
						&& TheObserverCamera.getFollowedPlayerIndex() == playerIndex && !TheLookAtTranslator->hasMouseMovedRecently())
				{
					TheMouse->setCursor( cursor );
					TheMouse->setPosition( mousePos.x, mousePos.y );
					TheLookAtTranslator->setCurrentPos( mousePos );
				}
			} );
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_CREATE_TEAM0:
		case GameMessage::MSG_CREATE_TEAM1:
		case GameMessage::MSG_CREATE_TEAM2:
		case GameMessage::MSG_CREATE_TEAM3:
		case GameMessage::MSG_CREATE_TEAM4:
		case GameMessage::MSG_CREATE_TEAM5:
		case GameMessage::MSG_CREATE_TEAM6:
		case GameMessage::MSG_CREATE_TEAM7:
		case GameMessage::MSG_CREATE_TEAM8:
		case GameMessage::MSG_CREATE_TEAM9:
		{
			Int playerIndex = msg->getPlayerIndex();
			Player *player = ThePlayerList->getNthPlayer(playerIndex);
			DEBUG_ASSERTCRASH(player != NULL, ("Could not find player for create team message"));

			if (player == NULL)
			{
				break;
			}

			player->processCreateTeamGameMessage(msg->getType() - GameMessage::MSG_CREATE_TEAM0, msg);
			break;
		} // end create team command

		case GameMessage::MSG_SELECT_TEAM0:
		case GameMessage::MSG_SELECT_TEAM1:
		case GameMessage::MSG_SELECT_TEAM2:
		case GameMessage::MSG_SELECT_TEAM3:
		case GameMessage::MSG_SELECT_TEAM4:
		case GameMessage::MSG_SELECT_TEAM5:
		case GameMessage::MSG_SELECT_TEAM6:
		case GameMessage::MSG_SELECT_TEAM7:
		case GameMessage::MSG_SELECT_TEAM8:
		case GameMessage::MSG_SELECT_TEAM9:
		{
			Int playerIndex = msg->getPlayerIndex();
			Player *player = ThePlayerList->getNthPlayer(playerIndex);
			DEBUG_ASSERTCRASH(player != NULL, ("Could not find player for select team message"));

			if (player == NULL)
			{
				break;
			}

			player->processSelectTeamGameMessage(msg->getType() - GameMessage::MSG_SELECT_TEAM0, msg);
			break;
		}

		case GameMessage::MSG_ADD_TEAM0:
		case GameMessage::MSG_ADD_TEAM1:
		case GameMessage::MSG_ADD_TEAM2:
		case GameMessage::MSG_ADD_TEAM3:
		case GameMessage::MSG_ADD_TEAM4:
		case GameMessage::MSG_ADD_TEAM5:
		case GameMessage::MSG_ADD_TEAM6:
		case GameMessage::MSG_ADD_TEAM7:
		case GameMessage::MSG_ADD_TEAM8:
		case GameMessage::MSG_ADD_TEAM9:
		{
			Int playerIndex = msg->getPlayerIndex();
			Player *player = ThePlayerList->getNthPlayer(playerIndex);
			DEBUG_ASSERTCRASH(player != NULL, ("Could not find player for add team message"));

			if (player == NULL)
			{
				break;
			}

			player->processAddTeamGameMessage(msg->getType() - GameMessage::MSG_ADD_TEAM0, msg);
			break;
		}


		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_LOGIC_CRC:
		{
			if (TheNetwork)
			{
				Int slotIndex = -1;
				// a co-op mission's or a Captain team's seats share one Player and its name: the slot says who sent it
				if (isSharedSeatGame())
					slotIndex = msg->getSlot();
				else
				for (Int i=0; i<MAX_SLOTS; ++i)
				{
					if (thisPlayer->getPlayerType() == PLAYER_HUMAN && TheNetwork->getPlayerName(i) == thisPlayer->getPlayerDisplayName())
					{
						slotIndex = i;
						break;
					}
				}

				if (slotIndex < 0 || !TheNetwork->isPlayerConnected(slotIndex))
					break;

				if (thisPlayer->isLocalPlayer())
				{
#if defined(_DEBUG) || defined(_INTERNAL)
					// don't even put this in release, cause someone might hack it.
					if (!TheDebugIgnoreSyncErrors)
					{
#endif
						m_shouldValidateCRCs = TRUE;
#if defined(_DEBUG) || defined(_INTERNAL)
					}
#endif
				}

				UnsignedInt newCRC = msg->getArgument(0)->integer;
				//DEBUG_LOG(("Recieved CRC of %8.8X from %ls on frame %d\n", newCRC,
					//thisPlayer->getPlayerDisplayName().str(), m_frame));
				// by the frame it was computed on (argument 2): one execution frame can carry several (GameLogic.cpp, MSG_LOGIC_CRC)
				const UnsignedInt crcFrame = (UnsignedInt)msg->getArgument(2)->integer;
				// by slot when seats are shared, where two slots share the player index (processCommandList)
				m_cachedCRCs[crcFrame][isSharedSeatGame() ? slotIndex : msg->getPlayerIndex()] = newCRC;
			}
			else if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK)
			{
				UnsignedInt newCRC = msg->getArgument(0)->integer;
				//DEBUG_LOG(("Saw CRC of %X from player %d.  Our CRC is %X.  Arg count is %d\n",
					//newCRC, thisPlayer->getPlayerIndex(), getCRC(), msg->getArgumentCount()));

				TheRecorder->handleCRCMessage(newCRC, thisPlayer->getPlayerIndex(), (msg->getArgument(1)->boolean), msg->getSlot());
			}
			break;

		}  // end CRC message

		//---------------------------------------------------------------------------------------------
		case GameMessage::MSG_PURCHASE_SCIENCE:
		{
			// the store's place, not the ScienceType: that is a NameKey, numbered per process
			ScienceType science = TheScienceStore->getScienceFromMessageID( msg->getArgument( 0 )->integer );

			// sanity
			if( science == SCIENCE_INVALID )
				break;
			
			thisPlayer->attemptToPurchaseScience(science);

			break;

		}  // end pick specialized science

	}  // end switch

	if( currentlySelectedGroup && TheAI->findGroup( selectedGroupID ) == NULL )
		currentlySelectedGroup = NULL;

	/**/ /// @todo: multiplayer semantics
	if (currentlySelectedGroup && orderedGroup == NULL && TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK && TheGlobalData->m_useCameraInReplay && LogicThread::clientBlock().observerLookAt == thisPlayer /*&& !TheRecorder->isMultiplayer()*/)
	{
		const VecObjectID& selectedObjects = currentlySelectedGroup->getAllIDs();
		TheInGameUI->deselectAllDrawables();
		for (VecObjectID::const_iterator it = selectedObjects.begin(); it != selectedObjects.end(); ++it)
		{
			const Object *obj = findObjectByID(*it);
			if (obj)
			{
				Drawable *draw = obj->getDrawable();
				if (draw)
					TheInGameUI->selectDrawable(draw);
			}
		}
	}
	/**/

	if( currentlySelectedGroup != NULL )
	{
		TheAI->destroyGroup(currentlySelectedGroup);
	}

}  // end logicMessageDispatches
