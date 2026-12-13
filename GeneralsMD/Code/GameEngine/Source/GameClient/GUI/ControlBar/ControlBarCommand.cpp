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

// FILE: ControlBarCommand.cpp ////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   Methods specific to the control bar unit commands
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/OptionsCatalog.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "Common/BuildAssistant.h"
#include "Common/GameEngine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Module/MobNexusContain.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/Module/VeterancyGainCreate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Weapon.h"

#include "GameClient/InGameUI.h"
#include "GameClient/Drawable.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/HotKey.h"
#include "GameClient/Image.h"
#include "GameClient/GroupPanel.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"

extern void SidebarCard_setQueueProgress( Real progress );	// ControlBarSidebarLayout.cpp

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static GameWindow *commandWindows[ MAX_COMMANDS_PER_SET ];
Bool commandWindowsInitialized = FALSE;
/** Translucent black scrim swept off the cameo as production progresses.
	*
	* It is drawn with the *inverse* clock - covered at 0%, fully uncovered at 100% - and that is the
	* whole point. The forward clock (`W3DDisplay::drawRectClock`) early-outs on `percent < 1` and
	* draws nothing at all, so an upgrade you had just clicked looked exactly like one you had not:
	* the queue entry existed, the money was spent, and the button gave back no sign of it until the
	* first percent ticked over. Starting covered means the click shows on screen the instant it
	* lands, and the cameo reads as "uncovering" rather than "filling up with black". */
static Color BuildClockColor = GameMakeColor(0,0,0,120);

//-------------------------------------------------------------------------------------------------
/** Logic frames to the whole seconds they will really take, rounded up and never down to zero: a
	* button that still has work left on it must not read "0s".
	*
	* Real seconds, not "logic frames over thirty". The logic rate is a knob in this fork (the game
	* speed keys move it between 5 and 200), and a build time is a promise about how long you will
	* be waiting - so at double speed a 20s barracks has to read 10s, and in a match that has sunk to
	* a third of its rate it has to read 60s. The rate is the one measured over the last second, not
	* the one asked for (`GameEngine::getLogicFramesPerSecond`). `LOGICFRAMES_PER_SECOND` is
	* only the fallback for the frames before the engine has a rate at all. */
//-------------------------------------------------------------------------------------------------
Int ControlBar_secondsFromFramesAt( Real frames, Int logicFps )
{
	if( frames <= 0.0f )
		return 0;

	if( logicFps <= 0 )
		logicFps = LOGICFRAMES_PER_SECOND;

	Int seconds = (Int)( frames / logicFps + 0.999f );
	return seconds < 1 ? 1 : seconds;
}

Int ControlBar_secondsFromFrames( Real frames )
{
	return ControlBar_secondsFromFramesAt( frames,
										TheGameEngine ? TheGameEngine->getLogicFramesPerSecond() : 0 );
}

//-------------------------------------------------------------------------------------------------
/** Seconds one queue entry still needs, worked out as the production list over the radar does:
	* its build time for the producer's owner, less the share already done. */
//-------------------------------------------------------------------------------------------------
Int ControlBar_productionSecondsLeft( const ProductionEntry *entry, Player *owner )
{
	Int buildFrames = 0;
	if( entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject() != NULL )
		buildFrames = entry->getProductionObject()->calcTimeToBuild( owner );
	else if( entry->getProductionType() == PRODUCTION_UPGRADE && entry->getProductionUpgrade() != NULL )
		buildFrames = entry->getProductionUpgrade()->calcTimeToBuild( owner );

	return ControlBar_secondsFromFrames( buildFrames * ( 1.0f - entry->getPercentComplete() / 100.0f ) );
}

//-------------------------------------------------------------------------------------------------
/** Is any selected building of the local player's researching or holding 'upgrade' in its queue?
	* Hands back the queue entry when the upgrade is the one being worked on right now (that is the
	* one that has progress to show), and NULL when it is merely waiting its turn. */
//-------------------------------------------------------------------------------------------------
static Bool findUpgradeInSelection( const UpgradeTemplate *upgrade, const ProductionEntry **head )
{
	if( head )
		*head = NULL;

	if( upgrade == NULL || TheInGameUI == NULL || ThePlayerList == NULL )
		return FALSE;

	Bool found = FALSE;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		Object *obj = (*it)->getObject();
		if( obj == NULL || obj->getControllingPlayer() != ThePlayerList->getLocalPlayer() )
			continue;

		ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		if( pu == NULL || pu->isUpgradeInQueue( upgrade ) == FALSE )
			continue;

		found = TRUE;

		const ProductionEntry *first = pu->firstProduction();
		if( head && first && first->getProductionType() == PRODUCTION_UPGRADE &&
				first->getProductionUpgrade() == upgrade )
		{
			*head = first;
			break;			// this one is actually working on it, no better answer to be had
		}
	}

	return found;
}
// STATIC DATA STORAGE ////////////////////////////////////////////////////////////////////////////
ControlBar::ContainEntry ControlBar::m_containData[ MAX_COMMANDS_PER_SET ];

//-------------------------------------------------------------------------------------------------
/** Note, this iterate callback assumes that the inventory exit buttons appear in a
	* continuous order in the layout of the command set */
//-------------------------------------------------------------------------------------------------
struct PopulateInvButtonData
{
	Int currIndex;					 ///< index that represents the control we're talking about
	Int maxIndex;					   ///< this is the last valid control we can use
	GameWindow **controls;   ///< the controls
	Object *transport;			 ///< the transport
};

//-------------------------------------------------------------------------------------------------
/** Used for the callback iterator on transport contents to do the actual GUI fill */
//-------------------------------------------------------------------------------------------------
void ControlBar::populateInvDataCallback( Object *obj, void *userData )
{
	PopulateInvButtonData *data = (PopulateInvButtonData *)userData;

	//
	// if we're beyond the max the GUI can support, design needs to change the parameters
	// of the transport object to carry less things
	//
	if( data->currIndex > data->maxIndex )
	{

		DEBUG_ASSERTCRASH( 0, ("There is not enough GUI slots to hold the # of items inside a '%s'\n", 
													data->transport->getTemplate()->getName().str()) );
		return;

	}  // end if

	// get the window control that we're going to put our smiling faces in
	GameWindow *control = data->controls[ data->currIndex ];
	DEBUG_ASSERTCRASH( control, ("populateInvDataCallback: Control not found\n") );

	// assign our control and object id to the transport data
	m_containData[ data->currIndex ].control = control;
	m_containData[ data->currIndex ].objectID = obj->getID();
	data->currIndex++;

	// fill out the control enabled, hilite, and pushed images
	const Image *image;
	image = obj->getTemplate()->getButtonImage();
	GadgetButtonSetEnabledImage( control, image );

	//No longer used
	//image = TheMappedImageCollection->findImageByName( obj->getTemplate()->getInventoryImageName( INV_IMAGE_HILITE ) );
	//GadgetButtonSetHiliteImage( control, image );
	//image = TheMappedImageCollection->findImageByName( obj->getTemplate()->getInventoryImageName( INV_IMAGE_PUSHED ) );
	//GadgetButtonSetHiliteSelectedImage( control, image );

	//Show the contained object's veterancy symbol!
	image = calculateVeterancyOverlayForObject( obj );
	GadgetButtonDrawOverlayImage( control, image );

	// enable the control
	control->winEnable( TRUE );

}  // end populateInvDataCallback

//-------------------------------------------------------------------------------------------------
/** Transports have an extra special manipulation of the user interface.  They get to look
	* at the available command set, and any of the commands that are TransportExit commands *AND*
	* there is actually an object to represent that slot contained in the transport, the
	* inventory picture of the contained object will be displayed in the window control for
	* that TransportExit command.  Also, transports will HIDE any TransportExit controls found
	* in the command set that represent slots that *DO NOT EXIST* for the transport (that is,
	* the transport can only hold 4 things, but the GUI has buttons for 8 things).  For slots
	* that are empty but present in the transport the UI will show a disabled button to show
	* the user that there is an open "slot" */
//-------------------------------------------------------------------------------------------------
void ControlBar::doTransportInventoryUI( Object *transport, const CommandSet *commandSet )
{
/// @todo srj -- remove hard-coding here, please
	//static const CommandButton *exitCommand = findCommandButton( "Command_TransportExit" );
		
	// sanity
	if( transport == NULL || commandSet == NULL )
		return;

	// get the transport contain module
	ContainModuleInterface *contain = transport->getContain();
	
	// sanity
	if( contain == NULL )
		return;

	// how many slots do we have inside the transport
	Int transportMax = contain->getContainMax();

	//
	// first, hide any windows in 'm_commandWindows' that correspond to TransportExit commands
	// within the 'commandSet' that are overflow slots (the ui could be showing more inventory
	// exit button slots than there are slots in the transport)
	//
	// The extra slots bit means that a tank that takes up three slots will make two transport
	// buttons disappear off the end to show he takes up more room.
	transportMax = transportMax - contain->getExtraSlotsInUse();

	Int firstInventoryIndex = -1;
	Int lastInventoryIndex = -1;
	Int inventoryCommandCount = 0;

	const CommandButton *commandButton;
	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		// our implementation doesn't necessarily make use of the max possible command buttons
		if (! m_commandWindows[ i ]) continue;

		// get command button
		commandButton = commandSet->getCommandButton(i);

		// is this an inventory exit command
		if( commandButton && commandButton->getCommandType() == GUI_COMMAND_EXIT_CONTAINER )
		{

			// record the index of the control for the first inventory exit command we found
			if( firstInventoryIndex == -1 )
				firstInventoryIndex = i;

			//
			// since we're assuming all inventory exit commands appear in a continuous order,
			// we need to also need to keep track of what is the last valid inventory commadn index
			//
			lastInventoryIndex = i;

			// increment our count of available inventory exit commands found for the set
			inventoryCommandCount++;

			// show the window, but disable by default unless something is actually loaded in there
			m_commandWindows[ i ]->winHide( FALSE );
			m_commandWindows[ i ]->winEnable( FALSE );

      
///////// poopy

			//Clear any potential veterancy rank, or else we'll see it when it's empty!
			GadgetButtonDrawOverlayImage( m_commandWindows[ i ], NULL );
			
			//Unmanned vehicles don't have any commands available -- in fact they are hidden!
 			if( transport->isDisabledByType( DISABLED_UNMANNED ) )
 			{
 				m_commandWindows[ i ]->winHide( TRUE );
 			}

      
     //  is this where we set the cameos disabled when container is subdued?

			// if we've counted more UI spots than the transport can hold, hide this command window
			if( inventoryCommandCount > transportMax )
				m_commandWindows[ i ]->winHide( TRUE );

			//
			// set the inventory exit command into the window (even if it's one of the hidden ones
			// it's OK cause we'll never see it to click it
			//
			setControlCommand( m_commandWindows[ i ], commandButton );

		}  // end if

	}  // end for i
	
	// After Every change to the m_commandWIndows, we need to show fill in the missing blanks with the images
	// removed from multiplayer branch
	//showCommandMarkers();

	//
	// now, iterate the contained items of the transport and for each one we find we will
	// populate a user interface button with its inventory picture and store the inventory
	// data inside the control bar so we can respond to the button when its clicked
	//
	if( lastInventoryIndex >= 0 )  // just for sanity
	{
		PopulateInvButtonData data;

		data.controls = m_commandWindows;
		data.currIndex = firstInventoryIndex;
		data.maxIndex = lastInventoryIndex;
		data.transport = transport;
		contain->iterateContained( populateInvDataCallback, &data, FALSE );

	}  // end if

	//
	// save the last recorded inventory count so we know when we have to redo the gui when
	// something exits or enters
	//
	m_lastRecordedInventoryCount = contain->getContainCount();

}  // end doTransportInventoryUI

//-------------------------------------------------------------------------------------------------
/** The buildings tab gathers the structures of every builder the player has.  With only the player's
	* own side's builders it is the stand-in's bar as it always was.  A captured or foreign builder
	* turns it into a list paged over the grid as the unit tabs are: the stand-in's structures in its
	* set's order, then every other side's that is not already there (GroupPanel_isSameBuild, so the
	* player's own copy of a shared one stays), each remembered with its builder.  Availability is read
	* on that builder and it is the placement's source; MSG_DOZER_CONSTRUCT then gives the job only to
	* a builder whose bar has the structure, so nothing in the logic changes. */
//-------------------------------------------------------------------------------------------------
struct ForeignBuildCell
{
	const GameWindow *win;					///< NULL: the cell is the stand-in's own
	const CommandButton *button;
	ObjectID builder;
};
static ForeignBuildCell s_foreignBuild[ MAX_COMMANDS_PER_SET ];

/// the buildings tab list's length at its last fill, 0 when it was the stand-in's plain bar
static size_t s_buildingsTabCount = 0;

struct ForeignBuildSearch
{
	Object *standIn;
	std::vector< GroupPanelBuildable > *list;
	std::vector< ObjectID > *builders;
};

static void gatherForeignBuilds( Object *obj, void *userData )
{
	ForeignBuildSearch *s = (ForeignBuildSearch *)userData;
	if( obj == s->standIn || obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION )
			|| obj->testStatus( OBJECT_STATUS_SOLD ) || obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_DISABLED )
			|| obj->testScriptStatusBit( OBJECT_STATUS_SCRIPT_UNPOWERED ) || obj->isDisabledByType( DISABLED_UNMANNED ) )
		return;
	AIUpdateInterface *ai = obj->getAI();
	if( ai == NULL || ai->getDozerAIInterface() == NULL )
		return;
	// the player's own side's other builders carry the stand-in's buildings (a GLA worker on its
	// fakes page is the stand-in's switch away, not another side)
	if( GroupPanel_isOwnSide( obj->getTemplate(), obj->getControllingPlayer() ) )
		return;
	const CommandSet *set = TheControlBar->findCommandSet( obj->getCommandSetString() );
	if( set == NULL )
		return;

	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( button == NULL || button->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT
				|| button->getThingTemplate() == NULL || BitTest( button->getOptions(), SCRIPT_ONLY ) )
			continue;
		Bool shown = FALSE;
		for( size_t j = 0; j < s->list->size() && !shown; j++ )
			shown = (*s->list)[ j ].button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT
				&& GroupPanel_isSameBuild( (*s->list)[ j ].button, button );
		if( shown )
			continue;
		const GroupPanelBuildable added = { button->getThingTemplate(), button, COMMAND_AVAILABLE };
		s->list->push_back( added );
		s->builders->push_back( obj->getID() );
	}
}

/// the buildings tab's paged list, or none when no captured or foreign builder adds to the stand-in's
static void gatherBuildingsTabList( std::vector< GroupPanelBuildable > &list, std::vector< ObjectID > &builders )
{
	Drawable *draw = TheControlBar->findStandInBuilder( FALSE );
	Object *standIn = draw ? draw->getObject() : NULL;
	const CommandSet *set = standIn ? TheControlBar->findCommandSet( standIn->getCommandSetString() ) : NULL;
	if( set == NULL )
		return;

	// what the stand-in's bar on this tab carries (populateCommand): its structures and the GLA
	// worker's switch to the fakes
	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = set->getCommandButton( i );
		if( button == NULL || BitTest( button->getOptions(), SCRIPT_ONLY ) || !TheControlBar->hasCommandWindow( i ) )
			continue;
		if( ( button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT && button->getThingTemplate() != NULL )
				|| ControlBar_namedCommandPlace( button->getName().str() ) == COMMAND_PLACE_FAKE_STRUCTURES )
		{
			const GroupPanelBuildable own = { button->getThingTemplate(), button, COMMAND_AVAILABLE };
			list.push_back( own );
			builders.push_back( INVALID_ID );
		}
	}

	const size_t own = list.size();
	ForeignBuildSearch search = { standIn, &list, &builders };
	standIn->getControllingPlayer()->iterateObjects( gatherForeignBuilds, &search );
	if( list.size() == own )
	{
		list.clear();
		builders.clear();
	}
}

Object *ControlBar_foreignBuilder( const GameWindow *win )
{
	if( win == NULL )
		return NULL;
	for( Int i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const ForeignBuildCell &cell = s_foreignBuild[ i ];
		if( cell.win != win || GadgetButtonGetData( const_cast< GameWindow * >( win ) ) != (void *)cell.button )
			continue;
		Object *builder = TheGameLogic->findObjectByID( cell.builder );
		return builder != NULL && !builder->isEffectivelyDead() && builder->isLocallyControlled() ? builder : NULL;
	}
	return NULL;
}

//-------------------------------------------------------------------------------------------------
/** Reforged Mobile Classic @port 13/12/2026 Can this object be given a force-attack order at all?

	Not Object::isAbleToAttack() on its own: that answers "is anything stopping it from
	attacking right now" and is TRUE for an object with no weapon whatsoever, which would put
	the button on a dozer.  A real weapon is required -- on the object, or on a passenger its
	container lets fire out (a garrisoned building, an Overlord bunker, a Humvee with infantry
	in it).  Game logic relies on isAbleToAttack(), so the UI walks the weapon slots itself. */
//-------------------------------------------------------------------------------------------------
static Bool hasForceAttackWeapon( const Object *obj )
{
	// Object::hasAnyDamageWeapon() counts DAMAGE_DISARM, which is what a USA dozer clears mines
	// with; a force-attack button on it would be no attack at all.
	for( Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot )
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)slot );
		if( weapon && weapon->isDamageWeapon() && weapon->getDamageType() != DAMAGE_DISARM )
			return TRUE;
	}
	return FALSE;
}

static Bool canBeOrderedToForceAttack( const Object *obj )
{
	if( !obj->isAbleToAttack() )
		return FALSE;
	if( hasForceAttackWeapon( obj ) )
		return TRUE;

	const ContainModuleInterface *contain = obj->getContain();
	if( contain == NULL || contain->getContainCount() == 0 )
		return FALSE;
	const ContainedItemsList *passengers = contain->getContainedItemsList();
	if( passengers == NULL )
		return FALSE;
	for( ContainedItemsList::const_iterator it = passengers->begin(); it != passengers->end(); ++it )
	{
		const Object *passenger = *it;
		if( passenger && hasForceAttackWeapon( passenger ) && contain->isPassengerAllowedToFire( passenger->getID() ) )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Reforged Mobile Classic @port 13/12/2026 The touch order buttons the current selection can
	use, in the order they are laid out: force attack (a weapon), waypoints (something that
	moves).  Only the local player's own objects count: an order is only ever given to those.
	Returns how many were written to out. */
//-------------------------------------------------------------------------------------------------
Int ControlBar::collectTouchOrderButtons( const CommandButton *out[], Int maxCount ) const
{
	if( TheInGameUI == NULL )
		return 0;

	Bool canAttack = FALSE;
	Bool canMove = FALSE;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if( selected == NULL )
		return 0;
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const Drawable *draw = *it;
		const Object *obj = draw ? draw->getObject() : NULL;
		if( obj == NULL || !obj->isLocallyControlled() || obj->isKindOf( KINDOF_IGNORED_IN_GUI ) )
			continue;
		if( canBeOrderedToForceAttack( obj ) )
			canAttack = TRUE;
		if( obj->isMobile() && !obj->isKindOf( KINDOF_STRUCTURE ) )
			canMove = TRUE;
	}

	const CommandButton *wanted[ 2 ];
	wanted[ 0 ] = canAttack ? m_touchForceAttackButton : NULL;
	wanted[ 1 ] = canMove ? m_touchWaypointButton : NULL;

	Int count = 0;
	for( Int b = 0; b < (Int)ARRAY_SIZE( wanted ) && count < maxCount; ++b )
		if( wanted[ b ] != NULL )
			out[ count++ ] = wanted[ b ];
	return count;
}

//-------------------------------------------------------------------------------------------------
/** Reforged Mobile Classic @port 13/12/2026 Put the touch order buttons (see
	collectTouchOrderButtons) on the command bar that was just populated.

	commandSet is the set the bar was filled from: the single selection's own, or in a
	multi-selection the focused type's representative, which is what this fork's multi-select
	shows (populateMultiSelect), so there is no separate common-command table to consult here.

	A slot is free only if the SET leaves it empty, not merely if its window is hidden right now:
	a transport's passenger slots are hidden while nobody is inside, and a button parked there
	would be displaced the moment someone boards.  Free slots are taken from the end of the grid
	backwards, and nothing already on the bar is ever covered.

	Reforged Mobile Classic @todo the reference port also puts an arrow in the last cell and a
	second page of orders when they do not all fit (transports, builders).  Not ported yet: with
	no free slot the buttons simply stay off the bar. */
//-------------------------------------------------------------------------------------------------
void ControlBar::addTouchOrderButtons( const CommandSet *commandSet )
{
	// an open command tab covers the grid and repopulates it when it closes; the sidebar is the
	// build list, not the command grid (its own touch handling is separate)
	if( m_commandTab != COMMAND_TAB_NONE || m_sidebarLayout )
		return;

	const CommandButton *wanted[ 2 ];
	const Int count = collectTouchOrderButtons( wanted, ARRAY_SIZE( wanted ) );
	if( count == 0 )
		return;

	Int freeSlots[ MAX_COMMANDS_PER_SET ];
	Int freeCount = 0;
	for( Int i = MAX_COMMANDS_PER_SET - 1; i >= 0 && freeCount < count; --i )
	{
		if( m_commandWindows[ i ] == NULL )
			continue;
		if( commandSet != NULL && commandSet->getCommandButton( i ) != NULL )
			continue;
		freeSlots[ freeCount++ ] = i;
	}
	if( freeCount < count )
		return;

	for( Int b = 0; b < count; ++b )
	{
		GameWindow *win = m_commandWindows[ freeSlots[ b ] ];
		win->winHide( FALSE );
		win->winEnable( TRUE );
		setControlCommand( win, wanted[ b ] );
	}
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::populateCommand( Object *obj )
{
	const CommandSet *commandSet;
	Int i;
	Player *player = obj->getControllingPlayer();

	// reset contain data
	resetContainData();

	// reset the build queue data
	resetBuildQueueData();

	// get command set
	commandSet = TheControlBar->findCommandSet( obj->getCommandSetString() );

	// if no command set match is found hide all the buttons
	if( commandSet == NULL )
	{

		// hide all the buttons
		for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
			if (m_commandWindows[ i ])
			{
				m_commandWindows[ i ]->winHide( TRUE );
			}

		// nothing left to do
		return;

	}  // end if

	// transports do extra special things with the user interface buttons
	if( obj->getContain()  &&  obj->getContain()->isDisplayedOnControlBar() )
		doTransportInventoryUI( obj, commandSet );

	// no cell is another builder's until the buildings tab below says so
	for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
		s_foreignBuild[ i ].win = NULL;

	// what goes in each slot: the command set, slot for slot, a script only button and a slot with
	// no window left empty
	const CommandButton *slot[ MAX_COMMANDS_PER_SET ];
	for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		const CommandButton *button = commandSet->getCommandButton( i );
		slot[ i ] = ( m_commandWindows[ i ] && button && !BitTest( button->getOptions(), SCRIPT_ONLY ) ) ? button : NULL;
		// the sidebar is the build list: a factory's units and a builder's structures stay off the strip
		// (its builder chips pick the dozer); the builder's other orders, repair, disarm and the rest, stay
		if( slot[ i ] != NULL && m_sidebarLayout
				&& ( slot[ i ]->getCommandType() == GUI_COMMAND_UNIT_BUILD || slot[ i ]->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT ) )
			slot[ i ] = NULL;
	}

	// a builder standing in for an empty selection offers its buildings, not its orders: nobody
	// asked that dozer to go and clear mines
	if( m_standInBuilderID != INVALID_DRAWABLE_ID && obj->getDrawable()
			&& obj->getDrawable()->getID() == m_standInBuilderID )
	{
		// the buildings tab can stand over a real selection, and an order button there (Stop and the
		// like) goes to the selected units: it carries the builds, and the GLA worker's switch to the
		// fakes, which is bought on the worker by its ID, and nothing else
		const Bool buildsOnly = m_commandTab == COMMAND_TAB_BUILDINGS;
		for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
		{
			if( slot[ i ] == NULL )
				continue;
			const Int named = ControlBar_namedCommandPlace( slot[ i ]->getName().str() );
			if( named == COMMAND_PLACE_CLEAR_MINES
					|| ( buildsOnly && slot[ i ]->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT && named != COMMAND_PLACE_FAKE_STRUCTURES ) )
				slot[ i ] = NULL;
		}

		// the tab is every builder's: with a captured or foreign one it pages the whole list
		if( buildsOnly )
		{
			std::vector< GroupPanelBuildable > list;
			std::vector< ObjectID > builders;
			gatherBuildingsTabList( list, builders );
			s_buildingsTabCount = list.size();
			if( !list.empty() )
			{
				populateCommandTab( TRUE );
				updateContextCommand();
				return;
			}
		}
	}

	// the order of the bar's upgrades, which the command bar grid keys X C V B N
	{
		Int types[ MAX_COMMANDS_PER_SET ];
		for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
			types[ i ] = ( m_commandWindows[ i ] && slot[ i ] ) ? slot[ i ]->getCommandType() : GUI_COMMAND_NONE;
		HotKeyManager::commandBarUpgradeRanks( types, MAX_COMMANDS_PER_SET, m_commandUpgradeRank );
	}

	// populate the button with commands defined
	const CommandButton *commandButton;
	for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		// our implementation doesn't necessarily make use of the max possible command buttons
		if (! m_commandWindows[ i ]) continue;

		// get command button
		commandButton = slot[ i ];

		// if button is not present, just hide the window
		if( commandButton == NULL )
		{

			// hide window on interface
			m_commandWindows[ i ]->winHide( TRUE );

		}  // end if
		else
		{

			//Script only command -- don't show it in the UI.
			if( BitTest( commandButton->getOptions(), SCRIPT_ONLY ) )
			{
				m_commandWindows[ i ]->winHide( TRUE );
				continue;
			}
			//
			// inventory exit commands were a special case already taken care above ... we needed
			// to iterage through the containment for transport objects and fill out any available
			// inventory exit buttons on the UI
			//
			if( commandButton->getCommandType() != GUI_COMMAND_EXIT_CONTAINER )
			{

				// make sure the window is not hidden
				m_commandWindows[ i ]->winHide( FALSE );

				// enable by default
				m_commandWindows[ i ]->winEnable( TRUE );

				// populate the visible button with data from the command button
				setControlCommand( m_commandWindows[ i ], commandButton );

				//
				// commands that require sciences we don't have are hidden so they never show up
				// cause we can never pick "another" general technology throughout the game
				//
				if( BitTest( commandButton->getOptions(), NEED_SPECIAL_POWER_SCIENCE ) )
				{
					const SpecialPowerTemplate *power = commandButton->getSpecialPowerTemplate();

					if( power && power->getRequiredScience() != SCIENCE_INVALID )
					{
						if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE && 
								commandButton->getCommandType() != GUI_COMMAND_PLAYER_UPGRADE &&
								commandButton->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE )
						{
							if( player->hasScience( power->getRequiredScience() ) == FALSE )
							{
								//Hide the power
								m_commandWindows[ i ]->winHide( TRUE );
							}
							else
							{
								//The player does have the special power! Now determine if the images require
								//enhancement based on upgraded versions. This is determined by the command
								//button specifying a vector of sciences in the command button.
								Int bestIndex = -1;
								ScienceType science;
								for( Int scienceIndex = 0; scienceIndex < commandButton->getScienceVec().size(); ++scienceIndex )
								{
									science = commandButton->getScienceVec()[ scienceIndex ];
									
									//Keep going until we reach the end or don't have the required science!
									if( player->hasScience( science ) )
									{
										bestIndex = scienceIndex;
									}
									else
									{
										break;
									}
								}

								if( bestIndex != -1 )
								{
									//Now get the best sciencetype.
									science = commandButton->getScienceVec()[ bestIndex ];

									const CommandSet *commandSet1;
									const CommandSet *commandSet3;
									const CommandSet *commandSet8;
									Int i;

									// get command set
									if( !player || !player->getPlayerTemplate() 
											|| player->getPlayerTemplate()->getPurchaseScienceCommandSetRank1().isEmpty()
											|| player->getPlayerTemplate()->getPurchaseScienceCommandSetRank3().isEmpty()
											|| player->getPlayerTemplate()->getPurchaseScienceCommandSetRank8().isEmpty() )
									{
										continue;
									}
									commandSet1 = TheControlBar->findCommandSet( player->getPlayerTemplate()->getPurchaseScienceCommandSetRank1() ); 
									commandSet3 = TheControlBar->findCommandSet( player->getPlayerTemplate()->getPurchaseScienceCommandSetRank3() ); 
									commandSet8 = TheControlBar->findCommandSet( player->getPlayerTemplate()->getPurchaseScienceCommandSetRank8() ); 

									if( !commandSet1 || !commandSet3 || !commandSet8 )
									{
										continue;
									}

									Bool found = FALSE;
									for( i = 0; !found && i < MAX_COMMANDS_PER_SET; i++ )
									{
										const CommandButton *command = commandSet1->getCommandButton( i );
										if( command && command->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE )
										{
											//All purchase sciences specify a single science.
											if( command->getScienceVec().empty() )
											{
												DEBUG_CRASH( ("Commandbutton %s is a purchase science button without any science! Please add it.", command->getName().str() ) );
											}
											else if( command->getScienceVec()[0] == science )
											{
												commandButton->copyImagesFrom( command, TRUE );
												commandButton->copyButtonTextFrom( command, FALSE, TRUE );
												found = TRUE;
												break;
											}
										}
									}
									for( i = 0; !found && i < MAX_COMMANDS_PER_SET; i++ )
									{
										const CommandButton *command = commandSet3->getCommandButton( i );
										if( command && command->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE )
										{
											//All purchase sciences specify a single science.
											if( command->getScienceVec().empty() )
											{
												DEBUG_CRASH( ("Commandbutton %s is a purchase science button without any science! Please add it.", command->getName().str() ) );
											}
											else if( command->getScienceVec()[0] == science )
											{
												commandButton->copyImagesFrom( command, TRUE );
												commandButton->copyButtonTextFrom( command, FALSE, TRUE );
												found = TRUE;
												break;
											}
										}
									}
									for( i = 0; !found && i < MAX_COMMANDS_PER_SET; i++ )
									{
										const CommandButton *command = commandSet8->getCommandButton( i );
										if( command && command->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE )
										{
											//All purchase sciences specify a single science.
											if( command->getScienceVec().empty() )
											{
												DEBUG_CRASH( ("Commandbutton %s is a purchase science button without any science! Please add it.", command->getName().str() ) );
											}
											else if( command->getScienceVec()[0] == science )
											{
												commandButton->copyImagesFrom( command, TRUE );
												commandButton->copyButtonTextFrom( command, FALSE, TRUE );
												found = TRUE;
												break;
											}
										}
									}
								}
							}
						}
					}

				}  // end if			
						
			}  // end else

		}  // end else

	}  // end for i

	// After Every change to the m_commandWIndows, we need to show fill in the missing blanks with the images
	// removed from multiplayer branch
	//showCommandMarkers();


	//
	// for objects that have a production exit interface, we may have a rally point set.
	// if we do, we want to show that rally point in the world
	//
	ExitInterface *exit = obj->getObjectExitInterface();
	if( exit )
	{

		//
		// if a rally point is set, show the rally point, if we don't have it set hide any rally
		// point we might have visible.  One just sent and not yet run by logic is shown at once
		//
		const Coord3D *predicted = TheInGameUI->getPredictedRallyPoint( obj->getID() );
		showRallyPoint( predicted ? predicted : exit->getRallyPoint() );

	}  // end if

	// Reforged Mobile Classic @port 13/12/2026 the touch order buttons go into the cells the set
	// left empty, after it has filled the rest
	addTouchOrderButtons( commandSet );

	//
	// to avoid a one frame delay where windows may become enabled/disabled, run the update
	// at once to get it all in the correct state immediately
	//
	updateContextCommand();

}  // end populateCommand

//-------------------------------------------------------------------------------------------------
/** reset transport data */
//-------------------------------------------------------------------------------------------------
void ControlBar::resetContainData( void )
{
	Int i;

	for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{

		m_containData[ i ].control = NULL;
		m_containData[ i ].objectID = INVALID_ID;

	}  // end for i

}  // end resetTransportData

//-------------------------------------------------------------------------------------------------
/** reset the build queue data we use to die queue entires to control */
//-------------------------------------------------------------------------------------------------
void ControlBar::resetBuildQueueData( void )
{
	Int i;

	for( i = 0; i < MAX_BUILD_QUEUE_BUTTONS; i++ )
	{

		m_queueData[ i ].control = NULL;
		m_queueData[ i ].type = PRODUCTION_INVALID;
		m_queueData[ i ].productionID = PRODUCTIONID_INVALID;
		m_queueData[ i ].upgradeToResearch = NULL;

	}  // end for i

}  // end resetBuildQueue

//-------------------------------------------------------------------------------------------------
/** attach the ButtonQueueNN windows to m_queueData and wipe every button back to its empty,
	* disabled state.  Shared by the production build queue and the multi-select unit list,
	* which reuse the same windows. */
//-------------------------------------------------------------------------------------------------
void ControlBar::resetBuildQueueButtons( void )
{
	static NameKeyType buildQueueIDs[ MAX_BUILD_QUEUE_BUTTONS ];
	static Bool idsInitialized = FALSE;
	Int i;

	// reset the build queue data
	resetBuildQueueData();

	// get name key ids for the build queue buttons
	if( idsInitialized == FALSE )
	{
		AsciiString buttonName;

		for( i = 0; i < MAX_BUILD_QUEUE_BUTTONS; i++ )
		{

			buttonName.format( "ControlBar.wnd:ButtonQueue%02d", i + 1 );
			buildQueueIDs[ i ] = TheNameKeyGenerator->nameToKey( buttonName );

		}  // end for i

		idsInitialized = TRUE;

	}  // end if

	// get window pointers to all the buttons for the build queue
	for( i = 0; i < MAX_BUILD_QUEUE_BUTTONS; i++ )
	{

		// get window commented out cause I believe we already set this.  We'll see in a few minutes
		m_queueData[ i ].control = TheWindowManager->winGetWindowFromId( m_contextParent[ CP_BUILD_QUEUE ],
																																		 buildQueueIDs[ i ] );

		// disable window by default
		m_queueData[ i ].control->winEnable( FALSE );

		//Clear the status because this button doesn't use it -- and if it's set, it'll
		//become invisible meaning the image that was there will be showed.
		m_queueData[ i ].control->winClearStatus( WIN_STATUS_USE_OVERLAY_STATES );

		// set the text of the window to nothing by default
		GadgetButtonSetText( m_queueData[ i ].control, UnicodeString( u"" ) );

		//Clear any potential veterancy rank, or else we'll see it when it's empty!
		GadgetButtonDrawOverlayImage( m_queueData[ i ].control, NULL );

		//Clear any multi-select focus border left behind
		GadgetButtonSetBorder( m_queueData[ i ].control, GAME_COLOR_UNDEFINED, FALSE );
		GadgetButtonSetCount( m_queueData[ i ].control, 0 );

	}  // end for i

}  // end resetBuildQueueButtons

//-------------------------------------------------------------------------------------------------
UnsignedInt getQueueCap( const ProductionUpdateInterface *pu )
{
	return MIN( pu->getMaxQueueEntries(), (UnsignedInt)MAX_BUILD_QUEUE_BUTTONS );
}

//-------------------------------------------------------------------------------------------------
/** The build queue, EA's: the first MAX_BUILD_QUEUE_BUTTONS entries of the producer's queue
	* on the queue buttons, each a cancel of its own entry. */
//-------------------------------------------------------------------------------------------------
void ControlBar::populateBuildQueue( Object *producer )
{
	static const CommandButton *cancelUnitCommand = findCommandButton( "Command_CancelUnitCreate" );
	static const CommandButton *cancelUpgradeCommand = findCommandButton( "Command_CancelUpgradeCreate" );

	resetBuildQueueButtons();

	ProductionUpdateInterface *pu = producer->getProductionUpdateInterface();
	Int windowIndex = 0;
	for( const ProductionEntry *production = pu->firstProduction();
			 production && windowIndex < MAX_BUILD_QUEUE_BUTTONS;
			 production = pu->nextProduction( production ), windowIndex++ )
	{
		GameWindow *control = m_queueData[ windowIndex ].control;
		control->winEnable( TRUE );
		control->winSetStatus( WIN_STATUS_USE_OVERLAY_STATES );
		if( production->getProductionType() == PRODUCTION_UNIT )
		{
			setControlCommand( control, cancelUnitCommand );
			m_queueData[ windowIndex ].type = PRODUCTION_UNIT;
			m_queueData[ windowIndex ].productionID = production->getProductionID();
			GadgetButtonSetEnabledImage( control, production->getProductionObject()->getButtonImage() );
			GadgetButtonDrawOverlayImage( control, calculateVeterancyOverlayForThing( production->getProductionObject() ) );
		}
		else
		{
			setControlCommand( control, cancelUpgradeCommand );
			m_queueData[ windowIndex ].type = PRODUCTION_UPGRADE;
			m_queueData[ windowIndex ].upgradeToResearch = production->getProductionUpgrade();
			GadgetButtonSetEnabledImage( control, production->getProductionUpgrade()->getButtonImage() );
		}
	}

	m_displayedQueueCount = pu->getProductionCount();

}  // end populateBuildQueue

//-------------------------------------------------------------------------------------------------
/** The queue stands where the portrait does while the producer has anything in it, the first
	* entry's build clock on its button, and the portrait comes back when it empties. */
//-------------------------------------------------------------------------------------------------
void ControlBar::updateBuildQueue( Object *obj, ProductionUpdateInterface *pu )
{
	GameWindow *queue = m_contextParent[ CP_BUILD_QUEUE ];
	Bool busy = pu && pu->firstProduction() != NULL;

	// the sidebar's tray holds one thing: a production building's queue, while it has one, before its
	// upgrades (hidden each pass, as the portrait shows them again); a unit's upgrades before its queue
	if( busy && m_sidebarLayout )
	{
		const Bool building = obj != NULL && obj->isKindOf( KINDOF_STRUCTURE );
		for( Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS; i++ )
		{
			GameWindow *upgrade = m_rightHUDUpgradeCameos[ i ];
			if( upgrade == NULL || upgrade->winIsHidden() )
				continue;
			if( building )
				upgrade->winHide( TRUE );
			else
				busy = FALSE;
		}
	}

	if( !busy )
	{
		if( queue->winIsHidden() == FALSE )
		{
			// the portrait back, and under the sidebar the building's upgrades back in the tray
			queue->winHide( TRUE );
			setPortraitByObject( obj );
		}
		return;
	}

	// the portrait is put back by anything that re-evaluates the selection, so it is taken off
	// every frame the queue stands in its place, as EA did.  The sidebar's queue stands in the card's
	// row under the portrait, which stays
	if( !m_sidebarLayout )
		setPortraitByObject( NULL );
	if( queue->winIsHidden() )
	{
		queue->winHide( FALSE );
		populateBuildQueue( obj );
	}
	else if( pu->getProductionCount() != m_displayedQueueCount )
		populateBuildQueue( obj );

	// the sidebar's tray tile shows the head's progress as a bar at its foot (drawn by the card), the
	// Classic queue its scheme's clock
	if( m_sidebarLayout )
		SidebarCard_setQueueProgress( pu->firstProduction()->getPercentComplete() / 100.0f );
	else
		GadgetButtonDrawInverseClock( m_queueData[ 0 ].control, pu->firstProduction()->getPercentComplete(), m_buildUpClockColor,
																	ControlBar_productionSecondsLeft( pu->firstProduction(), obj->getControllingPlayer() ) );

}  // end updateBuildQueue


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::updateContextCommand( void )
{
 	Object *obj = NULL;
	Int i;

	// get object
	if( m_currentSelectedDrawable )
		obj = m_currentSelectedDrawable->getObject();

	// the buildings tab follows the player's builders: one of another side captured, made or lost
	// pages its list in or out
	if( m_commandTab == COMMAND_TAB_BUILDINGS && m_currentSelectedDrawable != NULL
			&& m_currentSelectedDrawable->getID() == m_standInBuilderID )
	{
		std::vector< GroupPanelBuildable > list;
		std::vector< ObjectID > builders;
		gatherBuildingsTabList( list, builders );
		if( list.size() != s_buildingsTabCount )
			markUIDirty();
	}

	//
	// the contents of objects are ususally showed on the UI, when those contents change
	// we always to update the UI
	//
	ContainModuleInterface *contain = obj ? obj->getContain() : NULL;
	if( contain && contain->getContainMax() > 0 && 
			m_lastRecordedInventoryCount != contain->getContainCount() )
	{

		// record this ast the last known number
		m_lastRecordedInventoryCount = contain->getContainCount();

		// re-evaluate the UI because something has changed
		evaluateContextUI();
					
	}  // end if, transport

	// get production update for those objects that have one
	ProductionUpdateInterface *pu = obj ? obj->getProductionUpdateInterface() : NULL;

	// a lone producer with something queued shows its queue where its portrait was, as the game
	// shipped
	if( m_currContext == CB_CONTEXT_COMMAND )
		updateBuildQueue( obj, pu );
	else if( m_contextParent[ CP_BUILD_QUEUE ]->winIsHidden() == FALSE )
	{
		m_contextParent[ CP_BUILD_QUEUE ]->winHide( TRUE );
		setPortraitByObject( obj );
	}

	// evaluate each command on whether or not it should be enabled
	for( i = 0; i < MAX_COMMANDS_PER_SET; i++ )
	{
		GameWindow *win;
		const CommandButton *command;

		// our implementation doesn't necessarily make use of the max possible command buttons
		if (! m_commandWindows[ i ]) continue;

		// get the window
		win = m_commandWindows[ i ];

		// only consider commands for windows that are actually shown
		//`tbd: fix the bug here, that is that if we don't change the unit, we won't attempt to show 
		// these.
		if( win->winIsHidden() == TRUE )
			continue;

		// get the command from the control
		command = (const CommandButton *)GadgetButtonGetData(win);
		//command = (const CommandButton *)win->winGetUserData();
		if( command == NULL )
			continue;

		//
		// the clock survives until it is taken off, so every pass starts with a clean button and
		// whatever is still running below puts its own clock back on
		//
		GadgetButtonClearClock( win );
		win->winClearStatus( WIN_STATUS_CANCEL_WHEN_DISABLED | WIN_STATUS_DRAW_DISABLED );

		// the spinning repeat mark: some selected factory builds this unit on repeat
		const Bool repeating = command->getCommandType() == GUI_COMMAND_UNIT_BUILD &&
													 selectionRepeatsUnit( command->getThingTemplate() );
		GadgetButtonSetRepeat( win, repeating );

		//
		// a unit build button wears a radial fill over the cameo while its unit is the one being
		// built, and right-click cancels the last one queued
		//
		if( command->getCommandType() == GUI_COMMAND_UNIT_BUILD && pu )
		{
			//
			// a queue belongs to one building. With several producers selected the bar shows the
			// representative's queue, which is a lie about the rest of the selection, so the radial
			// fill stays off (and right-click cancel is refused, see
			// ControlBar::cancelLastQueuedUnit).  The queue is counted on the queue buttons over the
			// portrait, not on the button.
			//
			if( m_currContext != CB_CONTEXT_MULTI_SELECT )
			{
				Int queued = 0;
				for( const ProductionEntry *p = pu->firstProduction(); p; p = pu->nextProduction( p ) )
					if( p->getProductionType() == PRODUCTION_UNIT &&
							p->getProductionObject() == command->getThingTemplate() )
						queued++;
				if( queued > 0 && obj->isLocallyControlled() )
					win->winSetStatus( WIN_STATUS_CANCEL_WHEN_DISABLED );

				const ProductionEntry *first = pu->firstProduction();
				if( first && first->getProductionType() == PRODUCTION_UNIT &&
						first->getProductionObject() == command->getThingTemplate() )
					GadgetButtonDrawInverseClock( win, first->getPercentComplete(), BuildClockColor,
																				ControlBar_productionSecondsLeft( first, obj->getControllingPlayer() ) );
			}
		}

		//
		// an upgrade button wears the same radial fill while its upgrade is the one being
		// researched. An upgrade is never queued twice on one building, so there is no count badge
		// to go with it. The producer is looked for across the whole selection, not just on the
		// representative: with four barracks selected the one actually paying for the upgrade is
		// rarely the one the bar is drawn from, and the button showed no progress at all.
		//
		Bool upgradeQueuedHere = FALSE;
		if( command->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE ||
				command->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE )
		{
			const ProductionEntry *entry = NULL;
			Bool queuedHere = findUpgradeInSelection( command->getUpgradeTemplate(), &entry );

			if( queuedHere )
			{
				upgradeQueuedHere = TRUE;
				if( entry )
					GadgetButtonDrawInverseClock( win, entry->getPercentComplete(), BuildClockColor,
																				ControlBar_productionSecondsLeft( entry, obj->getControllingPlayer() ) );
				else
					/* queued but not started - no percentage to show, so show the full scrim. Without
						 it a waiting upgrade is indistinguishable from one that was never ordered. */
					GadgetButtonDrawInverseClock( win, 0, BuildClockColor );
			}
		}

// LORENZEN COMMENTED THIS OUT 8/11
    // Reason: ExitCameos can be greyed out when the container object gets subdued 

//		// ignore transport/structure inventory commands, they are handled elsewhere
//		if( command->getCommandType() == GUI_COMMAND_EXIT_CONTAINER )
//		{
//			win->winSetStatus( WIN_STATUS_ALWAYS_COLOR ); //Don't let these buttons render in grayscale ever!
//			continue;
//		}
//		else
		{
			win->winClearStatus( WIN_STATUS_NOT_READY );
			win->winClearStatus( WIN_STATUS_ALWAYS_COLOR );
		}

		// is the command available - to any of the selected, not just to the representative; a
		// buildings tab cell another side's builder fills, to that builder
		Object *foreign = ControlBar_foreignBuilder( win );
		CommandAvailability availability = foreign ? getCommandAvailability( command, foreign, win )
			: getGroupCommandAvailability( command, obj, win );

		// enable/disable the window control
		switch( availability )
		{
			case COMMAND_HIDDEN:
				win->winHide( TRUE );
				break;
			case COMMAND_RESTRICTED:
				win->winEnable( FALSE );
				break;
			case COMMAND_NOT_READY:
				win->winEnable( FALSE );
				win->winSetStatus( WIN_STATUS_NOT_READY );
				break;
			case COMMAND_CANT_AFFORD:
				win->winEnable( FALSE );
				win->winSetStatus( WIN_STATUS_ALWAYS_COLOR );
				break;
			default:
				win->winEnable( TRUE );
				break;
		}

		//
		// The button an upgrade is cancelled from is the button that upgrade is bought from, and a
		// disabled window never sees a mouse message at all (GameWindow::winPointInChild skips it),
		// so the one thing you could not right-click was the upgrade you wanted to take back.
		// Leave it enabled and merely colourless while it is being researched; a left click on it
		// costs nothing, ProductionUpdate::queueUpgrade refuses to queue the same upgrade twice.
		//
		if( upgradeQueuedHere && availability != COMMAND_HIDDEN )
		{
			win->winEnable( TRUE );
			win->winSetStatus( WIN_STATUS_ALWAYS_COLOR );
		}

		// the same for a unit on repeat that cannot be built right now, whatever the reason (money,
		// a lost prerequisite, the cap, a full queue, an unpowered factory): Ctrl+Alt click has to
		// reach the button to stop it, and a plain click is refused by the build path below with
		// the message it already has. Build buttons come back RESTRICTED far more often than
		// CANT_AFFORD (getCommandAvailability), so testing CANT_AFFORD alone left repeat stuck on.
		// Enabled, it would draw in full colour, so it is drawn as the disabled button it stands for.
		if( repeating && ( availability == COMMAND_CANT_AFFORD || availability == COMMAND_RESTRICTED ) )
		{
			win->winEnable( TRUE );
			win->winSetStatus( WIN_STATUS_DRAW_DISABLED );
		}

		//Determine by the production type of this button, whether or not the created object
		//will have a veterancy rank
		if( command->getCommandType() != GUI_COMMAND_EXIT_CONTAINER )
		{
			//Already handled for contained members -- see ControlBar::populateButtonProc()
			const Image *image = calculateVeterancyOverlayForThing( command->getThingTemplate() );
			GadgetButtonDrawOverlayImage( win, image );
		}
    
		//
		// for check-like commands we will keep the push button "pushed" or "unpushed" depending
		// on the current running status of the command
		//
		if( BitTest( command->getOptions(), CHECK_LIKE ))
		{

			// sanity, check like commands should have windows that are check like as well
			DEBUG_ASSERTCRASH( BitTest( win->winGetStatus(), WIN_STATUS_CHECK_LIKE ),	
												 ("updateContextCommand: Error, gadget window for command '%s' is not check-like!\n",
												 command->getName().str()) );

			if( availability == COMMAND_ACTIVE )
				GadgetCheckLikeButtonSetVisualCheck( win, TRUE );
			else
				GadgetCheckLikeButtonSetVisualCheck( win, FALSE );

		}  // end if

	}  // end for i
	
	// After Every change to the m_commandWIndows, we need to show fill in the missing blanks with the images
	// removed from multiplayer branch
	//showCommandMarkers();

//	// if we have a build tooltip layout, update it with the new data.
//	repopulateBuildTooltipLayout(); 

}  // end updatecontextCommand

//-------------------------------------------------------------------------------------------------
const Image* ControlBar::calculateVeterancyOverlayForThing( const ThingTemplate *thingTemplate )
{
	VeterancyLevel level = LEVEL_REGULAR;

	if( !thingTemplate )
	{
		return NULL;
	}

	Player *player = ThePlayerList->getLocalPlayer();
	if( !player )
	{
		return NULL;
	}

	//See if the thingTemplate has a VeterancyGainCreate
	//This is HORROR CODE and needs to be optimized!
	const VeterancyGainCreateModuleData *data = NULL;
	AsciiString modName;
	const ModuleInfo& mi = thingTemplate->getBehaviorModuleInfo();
	for( Int modIdx = 0; modIdx < mi.getCount(); ++modIdx )
	{
		modName = mi.getNthName(modIdx);
		if( !modName.compare( "VeterancyGainCreate" ) )
		{
			data = (const VeterancyGainCreateModuleData*)mi.getNthData( modIdx );

			//It does, so see if the player has that upgrade
			if( data )
			{ 
				//If no science is specified, he gets it automatically (or check the science).
				if( data->m_scienceRequired == SCIENCE_INVALID || player->hasScience( data->m_scienceRequired ) )
				{
					//We do! So now check to see what the veterancy level would be.
					if( data->m_startingLevel > level )
					{
						level = data->m_startingLevel;
					}
				}
			}
		}
	}

	//Return the appropriate image (including NULL if no veterancy levels)
	switch( level )
	{
		case LEVEL_VETERAN:
			return m_rankVeteranIcon;
		case LEVEL_ELITE:
			return m_rankEliteIcon;
		case LEVEL_HEROIC:
			return m_rankHeroicIcon;
	}
	return NULL;;
}

//-------------------------------------------------------------------------------------------------
const Image* ControlBar::calculateVeterancyOverlayForObject( const Object *obj )
{
	if( !obj )
	{
		return NULL;
	}

	VeterancyLevel level = obj->getVeterancyLevel();

	//Return the appropriate image (including NULL if no veterancy levels)
	switch( level )
	{
		case LEVEL_VETERAN:
			return m_rankVeteranIcon;
		case LEVEL_ELITE:
			return m_rankEliteIcon;
		case LEVEL_HEROIC:
			return m_rankHeroicIcon;
	}
	return NULL;;
}

//-------------------------------------------------------------------------------------------------
static Int getRappellerCount(Object* obj)
{
	Int num = 0;
	const ContainedItemsList* items = obj->getContain() ? obj->getContain()->getContainedItemsList() : NULL;
	if (items)
	{
		for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it )
		{
			if ((*it)->isKindOf(KINDOF_CAN_RAPPEL))
			{
				++num;
			}
		}
	}
	return num;
}

//-------------------------------------------------------------------------------------------------
/** Ask a whole multi-selection whether it can do this, instead of asking its representative.
	*
	* The command bar picks one member of the focused type group to drive the context
	* (ControlBar::setMultiSelectFocus), and every button was judged against that one object. Select
	* four barracks where the first already has its upgrade and the button greys out, even though
	* three of them are waiting to buy it - and clicking it would have gone to the first one anyway.
	*
	* So: take the best availability any member of the selection can offer, and hand back the
	* member that offered it so processCommandUI can send the order there. The focused type is asked
	* first, so the member handed back is one the player is looking at whenever it can do the job.
	* Outside a multi-selection this is exactly getCommandAvailability on the one selected object. */
//-------------------------------------------------------------------------------------------------
CommandAvailability ControlBar::getGroupCommandAvailability( const CommandButton *command,
																														 Object *obj,
																														 GameWindow *win,
																														 Object **ableObj ) const
{
	if( ableObj )
		*ableObj = obj;

	CommandAvailability best = getCommandAvailability( command, obj, win );

	//
	// Hidden means the command does not belong on this bar at all - a different answer in kind
	// from "this one cannot right now" - so a hidden representative stays hidden. Everything else
	// is a matter of degree and the most permissive answer in the selection wins.
	//
	if( best == COMMAND_AVAILABLE || best == COMMAND_HIDDEN )
		return best;

	//
	// only a multi-selection has more than one object to ask. The other contexts that can hold
	// several selected drawables (an angry mob, whose nexus stands in for its members) send the
	// order to the representative no matter what, so lighting a button off another member there
	// would offer a click that goes nowhere.
	//
	if( m_currContext != CB_CONTEXT_MULTI_SELECT || TheInGameUI == NULL )
		return best;

	//
	// The focused type goes first so the order the button is sent to stays the one the player is
	// looking at, but the scan does not stop there: four airfields with one of them full is a
	// selection that can still take a plane, and asking only the focused type - or worse, only the
	// representative - greyed the button out over the one factory that happened to be full. The
	// click path (processCommandUI, GUI_COMMAND_UNIT_BUILD) already spreads the batch over every
	// selected factory that can take it, so the button has to be lit whenever any of them can.
	//
	const ThingTemplate *focused = ( m_multiSelectFocus >= 0 && m_multiSelectFocus < m_multiSelectGroupCount )
																 ? m_multiSelectGroupTemplate[ m_multiSelectFocus ] : NULL;

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( Int pass = 0; pass < 2; pass++ )
	{
		for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
		{
			Drawable *draw = *it;
			if( draw == NULL )
				continue;

			// pass 0 is the focused type, pass 1 is everything else
			const Bool sameType = ( focused == NULL || draw->getTemplate() == focused );
			if( ( pass == 0 ) != sameType )
				continue;

			Object *other = draw->getObject();
			if( other == NULL || other == obj )
				continue;

			CommandAvailability avail = getCommandAvailability( command, other, win );
			if( avail == COMMAND_HIDDEN )
				continue;			// it is on the bar for the selection; this member just cannot say

			if( commandAvailabilityRank( avail ) > commandAvailabilityRank( best ) )
			{
				best = avail;
				if( ableObj )
					*ableObj = other;
				if( best == COMMAND_AVAILABLE )
					return best;
			}
		}

		// with no focused type the first pass already walked the whole selection
		if( focused == NULL )
			break;
	}

	return best;

}  // end getGroupCommandAvailability

//-------------------------------------------------------------------------------------------------
/** What's the status between 'obj' and the 'command' at present.  Can we do it?  Are
	* we already doing it?  Can ya dig it? */
//-------------------------------------------------------------------------------------------------
CommandAvailability ControlBar::getCommandAvailability( const CommandButton *command, 
																												Object *obj, 
																												GameWindow *win,
																												GameWindow *applyToWin,
																												Bool forceDisabledEvaluation ) const
{
	if(	command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT 
			|| command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT )
	{
		// A shortcut whose SpecialPower named a power that does not exist (INI::parseSpecialPowerTemplate)
		// stands for nothing:
		// it is hidden like a shortcut with no building behind it.
		if (ThePlayerList && ThePlayerList->getLocalPlayer() && command->getSpecialPowerTemplate())
			obj = ThePlayerList->getLocalPlayer()->findMostReadyShortcutSpecialPowerOfType( command->getSpecialPowerTemplate()->getSpecialPowerType() );
		else
			obj = NULL;
	}

	//If we modify the button (like a gadget clock overlay), then sometimes we may wish to apply it to a specific different button.
	//But if we don't specify anything (default), then make them the same.
	if( !applyToWin )
	{
		applyToWin = win;
	}

	if (obj == NULL)
		return COMMAND_HIDDEN;	// probably better than crashing....

	Player *player = obj->getControllingPlayer();

	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_DISABLED) || obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED))
	{
		// if the object status is disabled or unpowered, you cannot do anything to it.
		return COMMAND_HIDDEN;
	}
	
	//Unmanned vehicles don't have any commands available -- in fact they are hidden!
 	if( obj->isDisabledByType( DISABLED_UNMANNED ) )
 	{
 		return COMMAND_HIDDEN;
 	}

	//It's possible for command buttons to be a single use only type of a button -- like detonating a nuke from a convoy truck.
	if( obj->hasSingleUseCommandBeenUsed() )
	{
		return COMMAND_RESTRICTED;
	}
	
	if( BitTest( command->getOptions(), MUST_BE_STOPPED ) )
	{
		//This button can only be activated when the unit isn't moving!
		AIUpdateInterface *ai = obj->getAI();
		if( ai && ai->isMoving() )
		{
			return COMMAND_RESTRICTED;
		}
	}
 
	//Other disabled objects are unable to use buttons -- so gray them out.
	Bool disabled = obj->isDisabled();
	
	// if we are only disabled by being underpowered, and this button doesn't care, well, fix it
	if (disabled
			&& BitTest(command->getOptions(), IGNORES_UNDERPOWERED) 
			&& obj->getDisabledFlags().test(DISABLED_UNDERPOWERED)
			&& obj->getDisabledFlags().count() == 1)
	{
		disabled = false;
	}

 	if (disabled && !forceDisabledEvaluation)
 	{

		GUICommandType commandType = command->getCommandType();
		if( commandType != GUI_COMMAND_SELL && 
				commandType != GUI_COMMAND_EVACUATE &&
				commandType != GUI_COMMAND_EXIT_CONTAINER && 
				commandType != GUI_COMMAND_BEACON_DELETE && 
				commandType != GUI_COMMAND_SET_RALLY_POINT && 
				commandType != GUI_COMMAND_STOP && 
				commandType != GUI_COMMAND_SWITCH_WEAPON )
		{
			if( getCommandAvailability( command, obj, win, applyToWin, TRUE ) == COMMAND_HIDDEN )
			{
				return COMMAND_HIDDEN;
			}
 			return COMMAND_RESTRICTED;
		}
 	}

	// if the command requires an upgrade and we don't have it we can't do it
	if( BitTest( command->getOptions(), NEED_UPGRADE ) )
	{
		const UpgradeTemplate *upgradeT = command->getUpgradeTemplate();
		if (upgradeT)
		{
			// upgrades come in the form of player upgrades and object upgrades
			if( upgradeT->getUpgradeType() == UPGRADE_TYPE_PLAYER )
			{
				if( player->hasUpgradeComplete( upgradeT ) == FALSE )
					return COMMAND_RESTRICTED;
			}
			else if( upgradeT->getUpgradeType() == UPGRADE_TYPE_OBJECT && 
							 obj->hasUpgrade( upgradeT ) == FALSE )
			{
				return COMMAND_RESTRICTED;
			}
		}
	}

	ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
	if( pu && pu->firstProduction() && BitTest( command->getOptions(), NOT_QUEUEABLE ) )
	{
		//This button is designated so that it is incapable of building this upgrade/object
		//when anything is in the production queue.
		return COMMAND_RESTRICTED;
	}

	//
	// The queue is shown on the nine build-queue buttons, so they are the cap (getQueueCap).
	//
	// >=, not ==: a shift-click queues several at once, so an exact-equality test stopped firing
	// once the count stepped past the cap.
	//
	Bool queueMaxed = pu ? ( pu->getProductionCount() >= getQueueCap( pu ) ) : FALSE;

	switch( command->getCommandType() )
	{
		case GUI_COMMAND_DOZER_CONSTRUCT:
		{
      const ThingTemplate * whatToBuild = command->getThingTemplate();
			// if the command is a dozer construct task and the object dozer is building anything
			// this command is not available
			if(whatToBuild)
			{
				BuildableStatus bStatus = whatToBuild->getBuildable();
				if (bStatus == BSTATUS_NO || (bStatus == BSTATUS_ONLY_BY_AI && obj->getControllingPlayer()->getPlayerType() != PLAYER_COMPUTER))
					return COMMAND_HIDDEN;
			}

			// sanity, non dozer object
			if( obj->isKindOf( KINDOF_DOZER ) == FALSE )
				return COMMAND_RESTRICTED;

			// get the dozer ai update interface
			DozerAIInterface* dozerAI = NULL;
			if( obj->getAIUpdateInterface() == NULL )
				return COMMAND_RESTRICTED;

			dozerAI = obj->getAIUpdateInterface()->getDozerAIInterface();

			DEBUG_ASSERTCRASH( dozerAI != NULL, ("Something KINDOF_DOZER must have a Dozer-like AIUpdate") );
			if( dozerAI == NULL )
				return COMMAND_RESTRICTED;

			//
			// A builder already on a job used to grey out every structure button it had, so
			// queueing the next building meant waiting for it or picking another dozer by hand.
			// The button stays live: MSG_DOZER_CONSTRUCT hands the job to the idle builder
			// nearest the site and only re-tasks a busy one when there is no idle one.
			//

			// return whether or not the player can build this thing
			if( player->canBuild( whatToBuild ) == FALSE )
				return COMMAND_RESTRICTED;

			if( !player->canAffordBuild( whatToBuild ) )
			{
				return COMMAND_RESTRICTED;//COMMAND_CANT_AFFORD;
			}
      

			break;
		}  

		case GUI_COMMAND_SELL:
		{
			// if this is a sell command, is the object marked as "This cannot be sold?"
			// if so, remove the button, otherwise, its available
			if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSELLABLE))
				return COMMAND_HIDDEN;

    //since the container can be subdued, , M Lorenzen 8/11
      if ( obj->isDisabledByType( DISABLED_SUBDUED ) )
        return COMMAND_RESTRICTED;

			break;
		}

		case GUI_COMMAND_UNIT_BUILD:
		{
			// command is a unit build
			if(command->getThingTemplate())
			{
				BuildableStatus bStatus = command->getThingTemplate()->getBuildable();
				if (bStatus == BSTATUS_NO || (bStatus == BSTATUS_ONLY_BY_AI && obj->getControllingPlayer()->getPlayerType() != PLAYER_COMPUTER))
					return COMMAND_HIDDEN;
			}

			if( queueMaxed )
			{
				return COMMAND_RESTRICTED;
			}

			// return whether or not the player can build this thing
			//NOTE: Player::canBuild() only checks prerequisites!
			if( player->canBuild( command->getThingTemplate() ) == FALSE )
				return COMMAND_RESTRICTED;

			CanMakeType makeType = TheBuildAssistant->canMakeUnit( obj, command->getThingTemplate() );
			if( makeType == CANMAKE_MAXED_OUT_FOR_PLAYER || makeType == CANMAKE_PARKING_PLACES_FULL )
			{
				//Disable the button if the player has a max amount of these units in build queue or existance.
				return COMMAND_RESTRICTED;
			}
			if( makeType == CANMAKE_NO_MONEY )
			{
				return COMMAND_RESTRICTED; //COMMAND_CANT_AFFORD;
			}

			break;
		}  

		case GUI_COMMAND_PLAYER_UPGRADE:
		{
			if( queueMaxed || !canResearchWithStatus( obj->getStatusBits() ) )
			{
				return COMMAND_RESTRICTED;
			}
			// if we can build it, we must also NOT already have it or be building it
			if( player->hasUpgradeComplete( command->getUpgradeTemplate() ) == TRUE ||
					player->hasUpgradeInProduction( command->getUpgradeTemplate() ) == TRUE )
				return COMMAND_CANT_AFFORD;//COMMAND_RESTRICTED;

			// if this is an upgrade create we must be able to build it.
			if( TheUpgradeCenter->canAffordUpgrade( player, command->getUpgradeTemplate() ) == FALSE )
				return COMMAND_RESTRICTED;//COMMAND_CANT_AFFORD;

			for( Int i = 0; i < command->getScienceVec().size(); i++ )
			{
				ScienceType st = command->getScienceVec()[ i ];
				if( !player->hasScience( st ) )
				{
					return COMMAND_RESTRICTED;
				}
			}
			break;
		} 

		case GUI_COMMAND_OBJECT_UPGRADE:
		{
			if( queueMaxed || !canResearchWithStatus( obj->getStatusBits() ) )
			{
				return COMMAND_RESTRICTED;
			}
			// no production update, can't possibly do this command
			if( pu == NULL )
			{
				DEBUG_CRASH(("Objects that have Object-Level Upgrades must also have ProductionUpdate. Just cuz."));
				return COMMAND_RESTRICTED;
			}

			//
			// if this object already has this upgrade, or is researching it already in the queue
			// we will disable the button so you can't build another one
			//
			if( obj->hasUpgrade( command->getUpgradeTemplate() ) == TRUE ||
					pu->isUpgradeInQueue( command->getUpgradeTemplate() ) == TRUE ||
					obj->affectedByUpgrade( command->getUpgradeTemplate() ) == FALSE )
				return COMMAND_CANT_AFFORD;//COMMAND_RESTRICTED;

			if( TheUpgradeCenter->canAffordUpgrade( player, command->getUpgradeTemplate() ) == FALSE )
				return COMMAND_RESTRICTED;//COMMAND_CANT_AFFORD;

			for( Int i = 0; i < command->getScienceVec().size(); i++ )
			{
				ScienceType st = command->getScienceVec()[ i ];
				if( !player->hasScience( st ) )
				{
					return COMMAND_RESTRICTED;
				}
			}
			break;
		} 

		case GUI_COMMAND_FIRE_WEAPON:
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();

			// no ai, can't possibly fire weapon
			if( ai == NULL )
				return COMMAND_RESTRICTED;

			// ask the ai if the weapon is ready to fire
			const Weapon* w = obj->getWeaponInWeaponSlot( command->getWeaponSlot() );

			// changed this to Log rather than Crash, because this can legitimately happen now for
			// dozers and workers with mine-clearing stuff... (srj)
			//DEBUG_ASSERTLOG( w, ("Unit %s's CommandButton %s is trying to access weaponslot %d, but doesn't have a weapon there in its FactionUnit ini entry.\n", 
			//	obj->getTemplate()->getName().str(), command->getName().str(), (Int)command->getWeaponSlot() ) );
			
			UnsignedInt now = TheGameLogic->getFrame();

			/// @Kris -- We need to show the button as always available for anything with a 0 clip reload time.
			if( w && w->getClipReloadTime( obj ) == 0 )
			{
				return COMMAND_AVAILABLE;
			}

			if( w == NULL																	// No weapon
				|| w->getStatus() != READY_TO_FIRE					// Weapon not ready
				|| w->getPossibleNextShotFrame() == now			// Weapon ready, but could fire this exact frame (handle button flicker since it may be going to fire anyway)
/// @todo srj -- not sure why this next check is necessary, but the Comanche missile buttons will flicker without it. figure out someday.
/// @todo ml  -- and note: that the "now-1" below causes zero-clip-reload weapons to never be ready, so I added this
/// If you make changes to this code, make sure that the DragonTank's firewall weapon can be retargeted while active,
/// that is, while the tank is squirting out flames all over the floor, you can click the firewall button (or "F"), 
/// and re-target the firewall without having to stop or move in-betwen.. Thanks for reading 
				|| (w->getPossibleNextShotFrame()==now-1) 	
				)
			{
				if ( w != NULL )
				{
					// only draw the clock when reloading a clip, not when merely between shots, since that's usually a tiny amount of time
					if ( w->getStatus() == RELOADING_CLIP)
					{
						Int percent = w->getPercentReadyToFire() * 100;
						GadgetButtonDrawInverseClock( applyToWin, percent, m_buildUpClockColor,
																					ControlBar_secondsFromFrames( (Real)w->getPossibleNextShotFrame() - (Real)now ) );
					}
					return COMMAND_NOT_READY;
				}
				else
				{
					// if this is a mine-clearing button but we don't have the right weaponset,
					// just declare it available... we'll switch weaponsets when the time comes
					if (
						(command->getOptions() & USES_MINE_CLEARING_WEAPONSET) != 0
						&& !obj->testWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL)
					)
					{
						return COMMAND_AVAILABLE;
					}

					// no weapon in the slot means "gray me out"
					return COMMAND_RESTRICTED;
				}
			} 

			break;
		}

		case GUI_COMMAND_GUARD:
		case GUI_COMMAND_GUARD_WITHOUT_PURSUIT:
		case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY:
			// always available
			break;	

		case GUI_COMMAND_COMBATDROP:
		{
			if( getRappellerCount(obj) <= 0 )
				return COMMAND_RESTRICTED;
			break;
		}

		case GUI_COMMAND_EXIT_CONTAINER:
		{
			
			//
			// this method is really used as a per frame update to see if we should enable
			// disable a control ... inventory of objects shows as buttons have that enable
			// disable logic handled elsewhere, where if the contained count of the entire
			// container changes the UI is completely repopulated
			//

    //since the container can be subdued, the above is no longer true, M Lorenzen 8/11
      if ( obj->isDisabledByType( DISABLED_SUBDUED ) )
        return COMMAND_RESTRICTED;

			break;
		} 

		case GUI_COMMAND_EVACUATE:
		{

			// if we have no contained objects we can't evacuate anything
			if( !obj->getContain() || obj->getContain()->getContainCount() <= 0 )
				return COMMAND_RESTRICTED;

      if ( obj->isDisabledByType( DISABLED_SUBDUED ) )
        return COMMAND_RESTRICTED;


			break;
		}  

		case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT:
		{
			DockUpdateInterface *dui = obj->getDockUpdateInterface();

			// if the dock is closed or not present this command is invalid
			if( dui == NULL || dui->isDockOpen() == FALSE )
				return COMMAND_RESTRICTED;
			break;
		}  

		case GUI_COMMAND_SPECIAL_POWER:
		case GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT:
		case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT:
		case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT:
		{
			// sanity
			DEBUG_ASSERTCRASH( command->getSpecialPowerTemplate() != NULL,
												 ("The special power in the command '%s' is NULL\n", command->getName().str()) );

			// a silo whose missile is silenced has no such power at all, and no fire button
			if( SuperweaponMissileSilencedInMatch( command->getSpecialPowerTemplate()->getSpecialPowerType() ) )
				return COMMAND_HIDDEN;

			// get special power module from the object to execute it
			SpecialPowerModuleInterface *mod = obj->getSpecialPowerModule( command->getSpecialPowerTemplate() );

			if( mod == NULL )
			{
				// sanity ... we must have a module for the special power, if we don't somebody probably
				// forgot to put it in the object
				DEBUG_CRASH(( "Object %s does not contain special power module (%s) to execute.  Did you forget to add it to the object INI?\n",
											obj->getTemplate()->getName().str(), command->getSpecialPowerTemplate()->getName().str() ));

				// ...and in a release build that assert is nothing, so control used to fall out of
				// this chain and report the button as available - a power the object cannot even
				// perform was drawn ready to fire. There is nothing behind it, so hide it.
				return COMMAND_HIDDEN;
			}

			// Pro Rules: the power is there and the button stays dead
			if( ProRulesRefuseSpecialPower( obj->getControllingPlayer(), command->getSpecialPowerTemplate()->getSpecialPowerType() ) )
				return COMMAND_RESTRICTED;

			if( mod->isReady() == FALSE )
			{
				Int percent =  mod->getPercentReady() * 100;

				// a power held back by something other than its timer (disabled, out of power) is ready
				// by the clock already, and says no seconds
				const UnsignedInt now = TheGameLogic->getFrame();
				const Int seconds = mod->getReadyFrame() > now ? ControlBar_secondsFromFrames( (Real)( mod->getReadyFrame() - now ) ) : -1;
				GadgetButtonDrawInverseClock( applyToWin, percent, m_buildUpClockColor, seconds );
				return COMMAND_NOT_READY;
			}
			else if( SpecialAbilityUpdate *spUpdate = obj->findSpecialAbilityUpdate( command->getSpecialPowerTemplate()->getSpecialPowerType() ) )
			{
				if( spUpdate && spUpdate->isPowerCurrentlyInUse( command ) )
				{
					return COMMAND_RESTRICTED;
				}
			}
			else if( mod->getSpecialPowerTemplate()->getSpecialPowerType() == SPECIAL_CHANGE_BATTLE_PLANS )
			{
				static NameKeyType key_BattlePlanUpdate = NAMEKEY( "BattlePlanUpdate" );
				BattlePlanUpdate *update = (BattlePlanUpdate*)obj->findUpdateModule( key_BattlePlanUpdate );
				if( update && update->getCommandOption() & command->getOptions() )
				{
					return COMMAND_ACTIVE;
				}
			}

			break;
		}  

		case GUI_COMMAND_TOGGLE_OVERCHARGE:
		{
			OverchargeBehaviorInterface *obi;
			// search object behavior mdoules
			for( BehaviorModule **bmi = obj->getBehaviorModules(); *bmi; ++bmi )
			{
				// we're looking for the overcharge interface
				obi = (*bmi)->getOverchargeBehaviorInterface();
				if( obi )
				{
					if( obi->isOverchargeActive() )
						return COMMAND_ACTIVE;
				} 
			}  
			break;
		} 

		// switch weapon command
		case GUI_COMMAND_SWITCH_WEAPON:
		{
			// ask the ai which weapon is in the current slot
			const Weapon* w = obj->getWeaponInWeaponSlot( command->getWeaponSlot() );

			DEBUG_ASSERTCRASH( w, ("Unit %s's CommandButton %s is trying to access weaponslot %d, but doesn't have a weapon there in its FactionUnit ini entry.", 
				obj->getTemplate()->getName().str(), command->getName().str(), (Int)command->getWeaponSlot() ) );
			
			if( w == NULL)
				return COMMAND_RESTRICTED;

			const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
			for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
			{
				Drawable *draw = *it;
				if( draw && draw->getObject() && draw->getObject()->isLocallyControlled() && draw->getObject()->getCurrentWeapon())
				{
					WeaponSlotType wslot = draw->getObject()->getCurrentWeapon()->getWeaponSlot();
					if (wslot != command->getWeaponSlot())
						return COMMAND_AVAILABLE;
				}
			}
			
			return COMMAND_ACTIVE;
		}
		
		case GUI_COMMAND_HACK_INTERNET:
		{
			AIUpdateInterface *ai = obj->getAI();
			if( ai )
			{
				HackInternetAIInterface *hackAI = ai->getHackInternetAIInterface();
				if( hackAI && hackAI->isHackingPackingOrUnpacking() )
				{
					return COMMAND_RESTRICTED;
				}
			}
			return COMMAND_AVAILABLE;
		}
		
		case GUI_COMMAND_STOP:
		{
			if( !BitTest( command->getOptions(), OPTION_ONE ) )
			{
				return COMMAND_AVAILABLE;
			}

			//We're dealing with a strategy center stop button. Only show the button
			//if we're in bombardment mode (to stop the artillery cannon).
			static NameKeyType key_BattlePlanUpdate = NAMEKEY( "BattlePlanUpdate" );
			BattlePlanUpdate *bpUpdate = (BattlePlanUpdate*)obj->findUpdateModule( key_BattlePlanUpdate );
			if( bpUpdate && bpUpdate->getActiveBattlePlan() != PLANSTATUS_BOMBARDMENT )
			{
				return COMMAND_RESTRICTED;
			}
			return COMMAND_AVAILABLE;
		}
		
		case GUI_COMMAND_SELECT_ALL_UNITS_OF_TYPE:
		{
			//We can *always* select a unit :)
			return COMMAND_AVAILABLE;
		}

		case GUI_COMMAND_FORCE_ATTACK:
		{
			// Reforged Mobile Classic @port 13/12/2026 The touch force-attack button is check-like:
			// COMMAND_ACTIVE keeps it drawn pressed while InGameUI's mode is on, and the mode is
			// re-read here every frame so the look always follows the flag (the same mechanism
			// Overcharge uses).
			if( TheInGameUI && TheInGameUI->isInForceAttackMode() )
				return COMMAND_ACTIVE;
			return COMMAND_AVAILABLE;
		}

		case GUI_COMMAND_WAYPOINTS:
		{
			// Reforged Mobile Classic @port 13/12/2026 the same for the touch waypoint button (Alt)
			if( TheInGameUI && TheInGameUI->isInWaypointMode() )
				return COMMAND_ACTIVE;
			return COMMAND_AVAILABLE;
		}
	}
	
	// all is well with the command
	return COMMAND_AVAILABLE;

}  // end getCommandAvailability

//-------------------------------------------------------------------------------------------------
// The command bar's tabs.  Three push buttons in a code-made parent, the way GroupPanel.cpp makes
// its build tray, standing in a row on the command grid's top edge at its left end; ControlBar.wnd
// and the command sets are left alone, since the INI is in the multiplayer checksum.  Their
// pictures are borrowed from the idle worker, idle vehicle and idle aircraft buttons, which every
// scheme already dresses, so they follow the side.  Everything here is client side: the logic only
// hears of a unit tab's click as MSG_QUEUE_UNIT_FOR_GROUP with no squad, and picks the factory.
//-------------------------------------------------------------------------------------------------
static Int commandTabParentId( void )
{
	static const Int id = (Int)TheNameKeyGenerator->nameToKey( "ControlBar:CommandTabs" );
	return id;
}

static void drawNoCommandTabParent( GameWindow *window, WinInstanceData *instData )
{
}

/// the push button's own draw, kept when the tab buttons take drawCommandTab in its place
static GameWinDrawFunc s_commandTabButtonDraw = NULL;

/// Per tab, set every frame by updateCommandTabButtons: the code-drawn ring on the open tab, only
/// while it wears the idle buttons' borrowed pictures, whose pushed state is a faint tint.  A
/// scheme's own tab art never gets it: its P (or O) image is the open look, lit in the side's colour,
/// and the ring's blue fought China's red and GLA's orange.
static Bool s_commandTabRing[ ControlBar::COMMAND_TAB_COUNT ] = { TRUE, TRUE, TRUE };

/// A tab button draws as a push button, and the open one then gets an outline two pixels wide in the
/// build buttons' border colour, inside the button's own rect so it keeps its clearance, when
/// s_commandTabRing says so.  Fills, whose pixels are exact.
static void drawCommandTab( GameWindow *window, WinInstanceData *instData )
{
	if( s_commandTabButtonDraw )
		s_commandTabButtonDraw( window, instData );
	const Int tab = (Int)(intptr_t)GadgetButtonGetData( window ) - 1;
	if( tab < 0 || tab >= ControlBar::COMMAND_TAB_COUNT || tab != TheControlBar->getCommandTab() || !s_commandTabRing[ tab ] )
		return;
	enum { RING = 2 };
	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );
	if( size.x <= 2 * RING || size.y <= 2 * RING )
		return;
	const Color ring = TheControlBar->getBuildBorderColor();
	TheDisplay->drawFillRect( pos.x, pos.y, size.x, RING, ring );
	TheDisplay->drawFillRect( pos.x, pos.y + size.y - RING, size.x, RING, ring );
	TheDisplay->drawFillRect( pos.x, pos.y + RING, RING, size.y - 2 * RING, ring );
	TheDisplay->drawFillRect( pos.x + size.x - RING, pos.y + RING, RING, size.y - 2 * RING, ring );
}

static WindowMsgHandledType commandTabSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GBM_SELECTED )
		return GameWinDefaultSystem( window, msg, mData1, mData2 );

	// the tab's number plus one rides in the button's data
	const Int tab = (Int)(intptr_t)GadgetButtonGetData( (GameWindow *)mData1 ) - 1;
	if( tab >= 0 && tab < ControlBar::COMMAND_TAB_COUNT )
		TheControlBar->toggleCommandTab( tab );
	return MSG_HANDLED;
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::getCommandGridRect( IRegion2D *rect ) const
{
	Bool any = FALSE;
	for( Int slot = 0; slot < MAX_COMMANDS_PER_SET; slot++ )
	{
		GameWindow *win = m_commandWindows[ slot ];
		if( win == NULL )
			continue;
		ICoord2D pos, size;
		win->winGetScreenPosition( &pos.x, &pos.y );
		win->winGetSize( &size.x, &size.y );
		if( !any )
		{
			rect->lo = pos;
			rect->hi.x = pos.x + size.x;
			rect->hi.y = pos.y + size.y;
			any = TRUE;
			continue;
		}
		rect->lo.x = min( rect->lo.x, pos.x );
		rect->lo.y = min( rect->lo.y, pos.y );
		rect->hi.x = max( rect->hi.x, pos.x + size.x );
		rect->hi.y = max( rect->hi.y, pos.y + size.y );
	}
	return any;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::toggleCommandTab( Int tab )
{
	// the Classic layout (HUD_LAYOUT_RETAIL) has no tabs to open
	if( tab < 0 || tab >= COMMAND_TAB_COUNT || !hudLayoutHasCommandTabs( TheGlobalData->m_hudLayout ) )
		return;

	// a structure on the cursor belongs to the bar it was picked from
	TheInGameUI->placeBuildAvailable( NULL, NULL );
	TheInGameUI->setGUICommand( NULL );

	m_commandTab = ( m_commandTab == tab ) ? COMMAND_TAB_NONE : tab;
	m_commandTabColumn = 0;
	markUIDirty();
	DEBUG_LOG(( "COMMAND TAB %d pressed, now %d open\n", tab, m_commandTab ));
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::commandTabCovers( const GameWindow *win ) const
{
	if( m_commandTab == COMMAND_TAB_NONE || win == NULL )
		return FALSE;
	for( Int slot = 0; slot < MAX_COMMANDS_PER_SET; slot++ )
		if( m_commandWindows[ slot ] == win )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void ControlBar::closeCommandTab( void )
{
	if( m_commandTab == COMMAND_TAB_NONE )
		return;
	m_commandTab = COMMAND_TAB_NONE;
	m_commandTabColumn = 0;
	markUIDirty();
}

//-------------------------------------------------------------------------------------------------
void ControlBar::updateCommandTabButtons( void )
{
	Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	const Bool playing = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInReplayGame()
		&& player != NULL && player->isPlayerActive() && !m_isObserverCommandBar;
	if( !playing )
		closeCommandTab();

	// the scheme's seats, when its painting has them: then the tabs stay in them wherever the bar is,
	// slid or minimised, and hide only with the bar itself
	IRegion2D seatTab[ COMMAND_TAB_COUNT ], seatPlate;
	const Bool seated = m_controlBarSchemeManager != NULL && m_controlBarSchemeManager->getCommandTabSeats( seatTab, &seatPlate );
	IRegion2D grid;
	const Bool haveGrid = getCommandGridRect( &grid );
	// the sidebar has its own tabs (ControlBarSidebar.h): these hide and close under it, and the
	// Classic layout has none (drawPainting leaves their socket off the bar too)
	const Bool shown = playing && !m_sidebarLayout && hudLayoutHasCommandTabs( TheGlobalData->m_hudLayout ) && m_contextParent[ CP_MASTER ] != NULL && !m_contextParent[ CP_MASTER ]->winIsHidden()
		&& !TheInGameUI->isQuitMenuVisible() && ( seated || ( haveGrid && grid.lo.y < (Int)TheDisplay->getHeight() ) );

	GameWindow *parent = m_commandTabParent;
	if( parent != NULL && TheWindowManager->winGetWindowFromId( NULL, commandTabParentId() ) != parent )
		parent = m_commandTabParent = NULL;
	if( !shown )
	{
		if( parent != NULL )
			parent->winHide( TRUE );
		// a tab nobody can see would keep the grid's keys dead (pressCommandButton) with nothing on
		// screen to say why: the bar hidden or slid away, the quit menu up.  It closes, and the keys
		// come back with the bar
		closeCommandTab();
		return;
	}

	static const char *const tooltips[ COMMAND_TAB_COUNT ] =
	{
		"GUI:CommandTabBuildings", "GUI:CommandTabGround", "GUI:CommandTabAircraft"
	};
	static const Int tabMetas[ COMMAND_TAB_COUNT ] =
	{
		GameMessage::MSG_META_TOGGLE_COMMAND_TAB_BUILDINGS, GameMessage::MSG_META_TOGGLE_COMMAND_TAB_GROUND,
		GameMessage::MSG_META_TOGGLE_COMMAND_TAB_AIRCRAFT
	};

	// made on first use, and again whenever the window manager has thrown them away
	if( parent == NULL )
	{
		// ABOVE: the row stands inside ControlBarParent's full-width rectangle, and the window manager
		// gives the pointer to the first top-level window holding it, ABOVE ones first; without it a
		// layout made after the tabs (the frame rebuilt, a popup's winBringToTop) would take their
		// hover, tooltip and clicks
		parent = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_HIDDEN | WIN_STATUS_ABOVE, 0, 0, 1, 1, commandTabSystem );
		if( parent == NULL )
			return;
		parent->winSetWindowId( commandTabParentId() );
		parent->winSetDrawFunc( drawNoCommandTabParent );
		parent->winSetInputFunc( GameWinBlockInput );
		for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
		{
			WinInstanceData inst;
			inst.init();
			BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
			GameWindow *button = TheWindowManager->gogoGadgetPushButton( parent,
				WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, 0, 0, 1, 1, &inst, NULL, TRUE );
			m_commandTabButtons[ tab ] = button;
			if( button == NULL )
				continue;
			GadgetButtonSetData( button, (void *)(intptr_t)( tab + 1 ) );
			GadgetButtonSetAltSound( button, "GUICommandBarClick" );
			if( button->winGetDrawFunc() != drawCommandTab )
			{
				s_commandTabButtonDraw = button->winGetDrawFunc();
				button->winSetDrawFunc( drawCommandTab );
			}
		}
		m_commandTabParent = parent;
	}

	// each tab's name and the key the command map gives it now, so a key moved on Options > Hotkeys in
	// a match (HotKeyManager::reloadKeys) shows from the next frame; rewritten only when it changed
	for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
	{
		GameWindow *button = m_commandTabButtons[ tab ];
		if( button == NULL )
			continue;
		const UnicodeString tip = ControlBar_withMetaKey( TheGameText->fetch( tooltips[ tab ] ), tabMetas[ tab ] );
		if( tip.compare( button->winGetInstanceData()->getTooltipText() ) != 0 )
		{
			button->winSetTooltip( tip );
			AsciiString logged;
			logged.translate( tip );
			DEBUG_LOG(( "COMMAND TAB %d tooltip \"%s\"\n", tab, logged.str() ));
		}
	}

	//
	// Seated: the plate and each tab where the scheme's painting has them, through drawPainting's own
	// arithmetic (the piece of the bar the rect's middle falls in, that piece's design-to-screen, and
	// the frame's travel since layoutPanels), so the buttons land on the painted seats at every HUD
	// size and ride with the bar when it slides or is minimised.  The parent covers the plate and
	// swallows its clicks.  Otherwise the computed row.
	//
	IRegion2D row, place[ COMMAND_TAB_COUNT ];
	if( seated )
	{
		ICoord2D frameNow;
		m_contextParent[ CP_MASTER ]->winGetScreenPosition( &frameNow.x, &frameNow.y );
		struct Seat
		{
			static void toScreen( const IRegion2D &design, Int dx, Int dy, IRegion2D *out )
			{
				const Int piece = ControlBarHudPieceForDesignX( 0.5f * ( design.lo.x + design.hi.x ) );
				ControlBarPanelDesignToScreen( piece, &design, TheDisplay->getWidth(), TheDisplay->getHeight(), out );
				out->lo.x += dx;
				out->hi.x += dx;
				out->lo.y += dy;
				out->hi.y += dy;
			}
		};
		const Int dx = frameNow.x - m_panelOrigin.x;
		const Int dy = frameNow.y - m_panelOrigin.y;
		Seat::toScreen( seatPlate, dx, dy, &row );
		for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
		{
			IRegion2D screen;
			Seat::toScreen( seatTab[ tab ], dx, dy, &screen );
			// a seat the plate does not cover still gets its clicks: the parent grows to hold it
			row.lo.x = min( row.lo.x, screen.lo.x );
			row.lo.y = min( row.lo.y, screen.lo.y );
			row.hi.x = max( row.hi.x, screen.hi.x );
			row.hi.y = max( row.hi.y, screen.hi.y );
			place[ tab ] = screen;
		}
		for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
		{
			place[ tab ].lo.x -= row.lo.x;
			place[ tab ].hi.x -= row.lo.x;
			place[ tab ].lo.y -= row.lo.y;
			place[ tab ].hi.y -= row.lo.y;
		}
	}
	else
		layoutCommandTabRow( grid, &row, place );

	// the row where it stands now: a bar minimised or sliding takes the seats with it off the screen's
	// foot.  With no tab wholly on screen there is nothing to see or press, so the row hides and an
	// open tab closes, as when the bar is hidden (its keys would stay dead with no tab in sight)
	Bool anyOnScreen = FALSE;
	for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
	{
		const Int lx = row.lo.x + place[ tab ].lo.x, ly = row.lo.y + place[ tab ].lo.y;
		const Int hx = row.lo.x + place[ tab ].hi.x, hy = row.lo.y + place[ tab ].hi.y;
		if( lx >= 0 && ly >= 0 && hx <= (Int)TheDisplay->getWidth() && hy <= (Int)TheDisplay->getHeight() && hx > lx && hy > ly )
			anyOnScreen = TRUE;
	}
	if( !anyOnScreen )
	{
		parent->winHide( TRUE );
		closeCommandTab();
		return;
	}

	parent->winSetPosition( row.lo.x, row.lo.y );
	parent->winSetSize( row.hi.x - row.lo.x, row.hi.y - row.lo.y );

	// the scheme's own tab art, <S>ProTab<Kind> with H, P, I and O; a scheme naming none (Classic)
	// lends the idle buttons' pictures
	static const NameKeyType sources[ COMMAND_TAB_COUNT ] =
	{
		NAMEKEY( "ControlBar.wnd:ButtonIdleWorker" ),
		NAMEKEY( "ControlBar.wnd:ButtonIdleVehicle" ),
		NAMEKEY( "ControlBar.wnd:ButtonIdleAircraft" ),
	};
	for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
	{
		GameWindow *button = m_commandTabButtons[ tab ];
		if( button == NULL )
			continue;
		button->winSetPosition( place[ tab ].lo.x, place[ tab ].lo.y );
		button->winSetSize( place[ tab ].hi.x - place[ tab ].lo.x, place[ tab ].hi.y - place[ tab ].lo.y );

		const Image *up, *hilite, *pushed, *disabled, *openImage = NULL;
		const Image *const *own = m_controlBarSchemeManager ? m_controlBarSchemeManager->getCommandTabImages( tab ) : NULL;
		if( own )
		{
			up = own[ 0 ];
			hilite = own[ 1 ] ? own[ 1 ] : own[ 0 ];
			pushed = own[ 2 ] ? own[ 2 ] : hilite;
			disabled = own[ 3 ] ? own[ 3 ] : own[ 0 ];
			openImage = own[ ControlBarScheme::COMMAND_TAB_OPEN ];
		}
		else
		{
			GameWindow *source = TheWindowManager->winGetWindowFromId( NULL, sources[ tab ] );
			if( source == NULL )
				continue;
			up = source->winGetEnabledImage( 0 );
			hilite = source->winGetHiliteImage( 0 );
			pushed = source->winGetHiliteImage( 1 );
			disabled = source->winGetDisabledImage( 0 );
		}
		if( pushed == NULL )
			pushed = hilite;
		s_commandTabRing[ tab ] = own == NULL;
		// the open tab stays down: the scheme's open picture, else the pushed one, hovered or not
		const Bool open = m_commandTab == tab;
		const Image *down = openImage ? openImage : pushed;
		GadgetButtonSetEnabledImage( button, open && down ? down : up );
		GadgetButtonSetHiliteImage( button, open && down ? down : hilite );
		GadgetButtonSetHiliteSelectedImage( button, open && down ? down : pushed );
		GadgetButtonSetDisabledImage( button, disabled );
	}
	parent->winHide( FALSE );
}

//-------------------------------------------------------------------------------------------------
void ControlBar::layoutCommandTabRow( const IRegion2D &grid, IRegion2D *row, IRegion2D *place )
{
	//
	// The row stands outside the bar, on the painting's top edge at its left shoulder: left-aligned
	// with the grid, its foot a few pixels over the centre steel, its top no higher than the money
	// plate's and its right end clear of it.  The painting is scheme images with no mask, so its edges
	// are read off the input blockers the scheme lays over its own steel (BlockProduction over the
	// centre plate, BlockMoney over the money plate, ControlBarProReforged.ini), which are windows of
	// the bar and travel with it: every side, HUD size and a minimised bar.  A scheme without them
	// falls back on the power bar's top and the money readout.  28 pixels a tab at 1080, scaled as the
	// HUD is.
	//
	enum { TAB_SIDE_AT_1080 = 28, TAB_LEAST = 8 };
	const Real hud = ControlBarHudScale() / ControlBarHudScaleFor( 1920, 1080 );
	Int side = max( (Int)TAB_LEAST, REAL_TO_INT_FLOOR( TAB_SIDE_AT_1080 * hud + 0.5f ) );
	Int gap = max( 2, side / 7 );
	const Int air = max( 2, REAL_TO_INT_FLOOR( 3.0f * hud + 0.5f ) );
	const Int left = grid.lo.x;
	const Int reach = grid.hi.y - grid.lo.y;		///< how far above the grid a blocker may start and still be the bar's top

	// a shown window's screen rectangle, FALSE for none
	struct Rect
	{
		static Bool of( NameKeyType id, IRegion2D *r )
		{
			GameWindow *win = TheWindowManager->winGetWindowFromId( NULL, id );
			if( win == NULL || win->winIsHidden() )
				return FALSE;
			ICoord2D size;
			win->winGetScreenPosition( &r->lo.x, &r->lo.y );
			win->winGetSize( &size.x, &size.y );
			r->hi.x = r->lo.x + size.x;
			r->hi.y = r->lo.y + size.y;
			return size.x > 0 && size.y > 0;
		}
	};

	// the centre steel's top: the production blocker where it stands over the grid's first column
	// just above the grid, else the power bar's top, else the grid's
	static const NameKeyType productionBlockId = NAMEKEY( "ControlBar.wnd:ControlBarProBlockInputProduction" );
	static const NameKeyType powerId = NAMEKEY( "ControlBar.wnd:PowerWindow" );
	IRegion2D r;
	Int barTop = grid.lo.y;
	if( Rect::of( productionBlockId, &r ) && r.lo.x <= left && r.hi.x > left
			&& r.lo.y <= grid.lo.y && r.lo.y >= grid.lo.y - reach )
		barTop = r.lo.y;
	else if( Rect::of( powerId, &r ) && r.lo.y < grid.lo.y && r.lo.y >= grid.lo.y - reach )
		barTop = r.lo.y;

	// the money plate: its blocker where it stands right of the row and rises over the bar's top,
	// else the readout's own window
	static const NameKeyType moneyBlockId = NAMEKEY( "ControlBar.wnd:ControlBarProBlockInputMoney" );
	static const NameKeyType moneyId = NAMEKEY( "ControlBar.wnd:MoneyDisplay" );
	Int rightLimit = grid.hi.x;
	Int moneyTop = -1;
	if( ( Rect::of( moneyBlockId, &r ) && r.lo.x > left && r.lo.y < barTop )
			|| ( Rect::of( moneyId, &r ) && r.lo.x > left ) )
	{
		rightLimit = min( rightLimit, r.lo.x - air );
		moneyTop = r.lo.y;
	}

	// shrink to the room there is, across and up
	const Int wanted = COMMAND_TAB_COUNT * side + ( COMMAND_TAB_COUNT - 1 ) * gap;
	if( left + wanted > rightLimit )
	{
		side = max( (Int)TAB_LEAST, ( rightLimit - left - ( COMMAND_TAB_COUNT - 1 ) * gap ) / COMMAND_TAB_COUNT );
		gap = max( 2, side / 7 );
	}
	const Int foot = barTop - air;
	if( moneyTop >= 0 && moneyTop < foot && foot - side < moneyTop )
		side = max( (Int)TAB_LEAST, foot - moneyTop );
	row->lo.x = left;
	row->lo.y = foot - side;
	row->hi.x = left + COMMAND_TAB_COUNT * side + ( COMMAND_TAB_COUNT - 1 ) * gap;
	row->hi.y = foot;
	for( Int tab = 0; tab < COMMAND_TAB_COUNT; tab++ )
	{
		place[ tab ].lo.x = tab * ( side + gap );
		place[ tab ].lo.y = 0;
		place[ tab ].hi.x = place[ tab ].lo.x + side;
		place[ tab ].hi.y = side;
	}
}

//-------------------------------------------------------------------------------------------------
/** A unit tab's page into the command windows.  Full after a context switch (the hotkeys were just
	* reset and every button is set again); otherwise, once a logic tick, only the states, and a page
	* whose buttons changed under it (a factory built, lost or upgraded) has the UI rebuilt instead. */
//-------------------------------------------------------------------------------------------------
void ControlBar_commandTabScroll( Int count, Int cells, Int rows, Bool arrows, Int *perView, Int *lastColumn )
{
	// a list that fits takes every cell; one that does not gives two to the arrows (a grid of fewer
	// than three cells has no room for them and only the wheel scrolls it)
	*perView = ( arrows && count > cells && cells >= 3 ) ? cells - 2 : cells;
	// a column a step: the last column is the first whose view reaches the list's end
	const Int past = count - *perView;
	*lastColumn = ( past > 0 && rows > 0 ) ? ( past + rows - 1 ) / rows : 0;
}

Int ControlBar_commandTabStep( Int column, Int step, Int lastColumn, Bool *back, Bool *on )
{
	const Int to = max( 0, min( column + step, lastColumn ) );
	*back = to > 0;
	*on = to < lastColumn;
	return to;
}

//-------------------------------------------------------------------------------------------------
/** The open unit tab's list, in gathering order */
//-------------------------------------------------------------------------------------------------
static void gatherCommandTabList( Int tab, std::vector< GroupPanelBuildable > &list, std::vector< ObjectID > &builders )
{
	list.clear();
	builders.clear();
	// the buildings tab's list exists only while another side's builder adds to it
	if( tab == ControlBar::COMMAND_TAB_BUILDINGS )
	{
		gatherBuildingsTabList( list, builders );
		return;
	}
	const Bool aircraft = tab == ControlBar::COMMAND_TAB_AIRCRAFT;
	std::vector< GroupPanelBuildable > all;
	GroupPanel_gatherBuildable( ThePlayerList->getLocalPlayer(), all );
	for( size_t i = 0; i < all.size(); i++ )
		if( ( all[ i ].thing->isKindOf( KINDOF_AIRCRAFT ) ? TRUE : FALSE ) == aircraft )
			list.push_back( all[ i ] );
}

//-------------------------------------------------------------------------------------------------
/** The grid's two rightmost cells, the top row's last and the bottom row's last, by where the
	* windows stand on screen: the arrows' seats.  FALSE when they are not two different cells. */
//-------------------------------------------------------------------------------------------------
Bool ControlBar::findCommandTabArrowSlots( Int *next, Int *prev ) const
{
	*next = *prev = -1;
	Int rightX = 0, nextY = 0, prevY = 0;
	for( Int slot = 0; slot < MAX_COMMANDS_PER_SET; slot++ )
	{
		GameWindow *win = m_commandWindows[ slot ];
		if( win == NULL )
			continue;
		ICoord2D pos;
		win->winGetScreenPosition( &pos.x, &pos.y );
		if( *next < 0 || pos.x > rightX )
		{
			rightX = pos.x;
			*next = *prev = slot;
			nextY = prevY = pos.y;
		}
		else if( pos.x == rightX )
		{
			if( pos.y < nextY ) { *next = slot; nextY = pos.y; }
			if( pos.y > prevY ) { *prev = slot; prevY = pos.y; }
		}
	}
	return *next >= 0 && *prev >= 0 && *next != *prev;
}

//-------------------------------------------------------------------------------------------------
/** The grid's cells by where they stand on screen, column by column from the left, each column top
	* down, into 'slots'; 'rows' is the first column's height.  Returns how many. */
//-------------------------------------------------------------------------------------------------
Int ControlBar::commandTabCells( Int *slots, Int *rows ) const
{
	ICoord2D pos[ MAX_COMMANDS_PER_SET ];
	Int cells = 0;
	for( Int slot = 0; slot < MAX_COMMANDS_PER_SET; slot++ )
	{
		if( m_commandWindows[ slot ] == NULL )
			continue;
		ICoord2D at;
		m_commandWindows[ slot ]->winGetScreenPosition( &at.x, &at.y );
		// insertion by (x, y): fourteen cells at most
		Int i = cells++;
		for( ; i > 0 && ( pos[ i - 1 ].x > at.x || ( pos[ i - 1 ].x == at.x && pos[ i - 1 ].y > at.y ) ); i-- )
		{
			pos[ i ] = pos[ i - 1 ];
			slots[ i ] = slots[ i - 1 ];
		}
		pos[ i ] = at;
		slots[ i ] = slot;
	}
	*rows = 0;
	while( *rows < cells && pos[ *rows ].x == pos[ 0 ].x )
		( *rows )++;
	return cells;
}

//-------------------------------------------------------------------------------------------------
/** Give the cells that were arrows back to the command bar as it found them: the hilite, pushed,
	* disabled and selected pictures the arrow took, no data, no text, no tooltip text.  Every
	* evaluateContextUI starts here, so a tab closing or the list shrinking leaves no arrow behind. */
//-------------------------------------------------------------------------------------------------
void ControlBar::restoreCommandTabArrows( void )
{
	for( Int a = 0; a < 2; a++ )
	{
		const Int slot = m_commandTabArrowSlot[ a ];
		m_commandTabArrowSlot[ a ] = -1;
		if( slot < 0 || m_commandWindows[ slot ] == NULL )
			continue;
		GameWindow *win = m_commandWindows[ slot ];
		for( Int s = 0; s < TAB_ARROW_DRAW_STATES; s++ )
		{
			win->winSetEnabledImage( s, m_commandTabArrowSaved[ a ][ 0 ][ s ] );
			win->winSetHiliteImage( s, m_commandTabArrowSaved[ a ][ 1 ][ s ] );
			win->winSetDisabledImage( s, m_commandTabArrowSaved[ a ][ 2 ][ s ] );
		}
		win->winSetSize( m_commandTabArrowSize[ a ].x, m_commandTabArrowSize[ a ].y );
		win->winEnable( TRUE );	// an end's arrow was greyed out; the cell comes back as the bar left it
		win->winClearStatus( WIN_STATUS_ALWAYS_COLOR );
		GadgetButtonSetData( win, NULL );
		GadgetButtonSetText( win, UnicodeString( u"" ) );
		win->winSetTooltip( UnicodeString::TheEmptyString );
		win->winHide( TRUE );
	}
}

//-------------------------------------------------------------------------------------------------
/** Turn cell 'slot' into page arrow 'a' (0 next, 1 previous): the scheme's arrow pictures, or a
	* plain glyph where it names none, a tooltip, the bar's click, and nothing a unit cell left on it. */
//-------------------------------------------------------------------------------------------------
void ControlBar::setCommandTabArrow( Int a, Int slot )
{
	GameWindow *win = m_commandWindows[ slot ];
	if( m_commandTabArrowSlot[ a ] != slot )
	{
		for( Int s = 0; s < TAB_ARROW_DRAW_STATES; s++ )
		{
			m_commandTabArrowSaved[ a ][ 0 ][ s ] = win->winGetEnabledImage( s );
			m_commandTabArrowSaved[ a ][ 1 ][ s ] = win->winGetHiliteImage( s );
			m_commandTabArrowSaved[ a ][ 2 ][ s ] = win->winGetDisabledImage( s );
		}
		m_commandTabArrowSlot[ a ] = slot;
		// a square as tall as the row, from the cell's own top left corner (the art is square too)
		win->winGetSize( &m_commandTabArrowSize[ a ].x, &m_commandTabArrowSize[ a ].y );
		win->winSetSize( m_commandTabArrowSize[ a ].y, m_commandTabArrowSize[ a ].y );
	}

	// what a unit cell left: data, clock, count, repeat, veterancy, border, letter, tints
	GadgetButtonSetData( win, NULL );
	GadgetButtonClearClock( win );
	GadgetButtonSetCount( win, 0 );
	GadgetButtonSetRepeat( win, FALSE );
	GadgetButtonDrawOverlayImage( win, NULL );
	GadgetButtonSetBorder( win, GAME_COLOR_UNDEFINED, FALSE );
	GadgetButtonEnableCheckLike( win, FALSE, FALSE );
	win->winClearStatus( WIN_STATUS_SHORTCUT_BUTTON | WIN_STATUS_NOT_READY
		| WIN_STATUS_CANCEL_WHEN_DISABLED | WIN_STATUS_FLASHING | WIN_STATUS_DRAW_DISABLED );
	// greyed out at an end as EA's always-colour cells are, the picture at 144/255: the grayscale
	// draw a disabled command cell gets otherwise blackens the key's clear corners and leaves the
	// white glyph white
	win->winSetStatus( WIN_STATUS_ALWAYS_COLOR );
	win->winSetTooltipFunc( NULL );

	const Image *const *art = m_controlBarSchemeManager ? m_controlBarSchemeManager->getCommandTabPageImages( a ) : NULL;
	if( art )
	{
		GadgetButtonSetEnabledImage( win, art[ 0 ] );
		GadgetButtonSetHiliteImage( win, art[ 1 ] ? art[ 1 ] : art[ 0 ] );
		GadgetButtonSetHiliteSelectedImage( win, art[ 2 ] ? art[ 2 ] : art[ 0 ] );
		GadgetButtonSetEnabledSelectedImage( win, art[ 2 ] ? art[ 2 ] : art[ 0 ] );
		GadgetButtonSetDisabledImage( win, art[ 3 ] ? art[ 3 ] : art[ 0 ] );
		GadgetButtonSetText( win, UnicodeString( u"" ) );
	}
	else
	{
		// ponytail: no shipped picture of a sideways arrow fits a command cell; a glyph on the bare
		// cell until a scheme names one (CommandTabPageNextImage / PrevImage)
		GadgetButtonSetEnabledImage( win, NULL );
		GadgetButtonSetText( win, UnicodeString( a == 0 ? u">" : u"<" ) );
	}
	win->winSetTooltip( TheGameText->fetch( a == 0 ? "GUI:CommandTabPageNext" : "GUI:CommandTabPagePrev" ) );
	GadgetButtonSetAltSound( win, "GUICommandBarClick" );
	win->winEnable( TRUE );
	win->winHide( FALSE );
}

//-------------------------------------------------------------------------------------------------
/** A unit tab of 'count' units on this bar: units in view, the last first column, the arrows' cells
	* and whether they are up.  A bar whose two rightmost cells are not two different ones gets no
	* arrows and scrolls by the wheel alone, every cell a unit. */
//-------------------------------------------------------------------------------------------------
void ControlBar::commandTabLayout( Int count, Int *perView, Int *lastColumn, Int *next, Int *prev, Bool *arrows ) const
{
	Int slots[ MAX_COMMANDS_PER_SET ], rows;
	const Int cells = commandTabCells( slots, &rows );
	ControlBar_commandTabScroll( count, cells, rows, findCommandTabArrowSlots( next, prev ), perView, lastColumn );
	*arrows = *perView < cells;
}

//-------------------------------------------------------------------------------------------------
/** A press on a page arrow: TRUE when 'win' is one (the page turns), FALSE for any other window */
//-------------------------------------------------------------------------------------------------
Bool ControlBar::pressCommandTabArrow( GameWindow *win )
{
	for( Int a = 0; a < 2; a++ )
		if( win != NULL && m_commandTabArrowSlot[ a ] >= 0 && m_commandWindows[ m_commandTabArrowSlot[ a ] ] == win )
		{
			turnCommandTabColumn( a == 0 ? 1 : -1 );
			return TRUE;
		}
	return FALSE;
}

Bool ControlBar::isCommandTabArrow( const GameWindow *win ) const
{
	for( Int a = 0; a < 2; a++ )
		if( win != NULL && m_commandTabArrowSlot[ a ] >= 0 && m_commandWindows[ m_commandTabArrowSlot[ a ] ] == win )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** One column on (+1) or back (-1), stopping at the ends; FALSE when the list fits and never scrolls
	* (a scroll at an end is still the list's, so the wheel there does not fall through to the camera) */
//-------------------------------------------------------------------------------------------------
Bool ControlBar::turnCommandTabColumn( Int step )
{
	if( m_commandTab == COMMAND_TAB_NONE )
		return FALSE;
	std::vector< GroupPanelBuildable > list;
	std::vector< ObjectID > builders;
	gatherCommandTabList( m_commandTab, list, builders );
	Int perView, lastColumn, next, prev;
	Bool arrows;
	commandTabLayout( (Int)list.size(), &perView, &lastColumn, &next, &prev, &arrows );
	if( lastColumn <= 0 )
		return FALSE;
	Bool back, on;
	const Int column = ControlBar_commandTabStep( m_commandTabColumn, step, lastColumn, &back, &on );
	if( column != m_commandTabColumn )
	{
		m_commandTabColumn = column;
		markUIDirty();
	}
	return TRUE;
}

void ControlBar::populateCommandTab( Bool full )
{
	std::vector< GroupPanelBuildable > list;
	std::vector< ObjectID > builders;
	gatherCommandTabList( m_commandTab, list, builders );

	// the cells column by column; when the list does not fit, the two rightmost are the arrows
	Int slots[ MAX_COMMANDS_PER_SET ], rows;
	const Int cells = commandTabCells( slots, &rows );
	if( cells == 0 )
		return;
	Int perView, lastColumn, nextSlot, prevSlot;
	Bool arrows;
	commandTabLayout( (Int)list.size(), &perView, &lastColumn, &nextSlot, &prevSlot, &arrows );

	// a list that shrank scrolls back to its last column; arrows that appear or go change the cells
	if( m_commandTabColumn > lastColumn || ( !full && arrows != ( m_commandTabArrowSlot[ 0 ] >= 0 ) ) )
	{
		m_commandTabColumn = min( m_commandTabColumn, lastColumn );
		if( !full )
		{
			markUIDirty();
			return;
		}
	}

	if( full && arrows )
	{
		setCommandTabArrow( 0, nextSlot );
		setCommandTabArrow( 1, prevSlot );
	}

	// an arrow with nowhere to go is greyed out and takes no click; every pass, so a list that grows
	// or shrinks under a still view (a factory built or lost) lights or greys them too
	if( arrows && m_commandTabArrowSlot[ 0 ] >= 0 && m_commandTabArrowSlot[ 1 ] >= 0 )
	{
		Bool back, on;
		ControlBar_commandTabStep( m_commandTabColumn, 0, lastColumn, &back, &on );
		m_commandWindows[ m_commandTabArrowSlot[ 0 ] ]->winEnable( on );
		m_commandWindows[ m_commandTabArrowSlot[ 1 ] ]->winEnable( back );
	}

	Int k = 0;
	for( Int c = 0; c < cells; c++ )
	{
		const Int slot = slots[ c ];
		if( arrows && ( slot == nextSlot || slot == prevSlot ) )
			continue;
		GameWindow *win = m_commandWindows[ slot ];
		const Int at = m_commandTabColumn * rows + k++;
		const GroupPanelBuildable *entry = at < (Int)list.size() ? &list[ at ] : NULL;

		if( !full )
		{
			const Bool changed = entry ? ( win->winIsHidden() || GadgetButtonGetData( win ) != (void *)entry->button ) : !win->winIsHidden();
			if( changed )
			{
				markUIDirty();
				return;
			}
		}

		if( entry == NULL )
		{
			win->winHide( TRUE );
			continue;
		}

		if( full )
		{
			m_commandUpgradeRank[ slot ] = -1;
			win->winHide( FALSE );
			setControlCommand( win, entry->button );
			ICoord2D pos, size;
			win->winGetScreenPosition( &pos.x, &pos.y );
			win->winGetSize( &size.x, &size.y );
			DEBUG_LOG(( "COMMAND TAB %d cell %d,%d %s\n", m_commandTab, pos.x + size.x / 2, pos.y + size.y / 2,
				entry->thing ? entry->thing->getName().str() : entry->button->getName().str() ));
			// a structure another side's builder puts up is that builder's to place
			if( at < (Int)builders.size() && builders[ at ] != INVALID_ID )
			{
				s_foreignBuild[ slot ].win = win;
				s_foreignBuild[ slot ].button = entry->button;
				s_foreignBuild[ slot ].builder = builders[ at ];
			}
		}
		// the buildings tab's states are updateContextCommand's, read on each cell's builder
		if( m_commandTab == COMMAND_TAB_BUILDINGS )
			continue;
		GadgetButtonClearClock( win );
		win->winClearStatus( WIN_STATUS_CANCEL_WHEN_DISABLED | WIN_STATUS_DRAW_DISABLED );
		GadgetButtonSetRepeat( win, FALSE );
		GroupPanel_showAvailability( win, entry->best );
		GadgetButtonDrawOverlayImage( win, calculateVeterancyOverlayForThing( entry->thing ) );
	}

	if( full )
	{
		DEBUG_LOG(( "COMMAND TAB %d list: %d entries, column %d\n", m_commandTab, (Int)list.size(), m_commandTabColumn ));
		for( size_t i = 0; i < list.size(); i++ )
		{
			const Object *builder = i < builders.size() && builders[ i ] != INVALID_ID ? TheGameLogic->findObjectByID( builders[ i ] ) : NULL;
			DEBUG_LOG(( "COMMAND TAB %d  %s%s%s\n", m_commandTab, list[ i ].thing ? list[ i ].thing->getName().str() : list[ i ].button->getName().str(),
				builder ? " by " : "", builder ? builder->getTemplate()->getName().str() : "" ));
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::scrollCommandTab( const ICoord2D *mouse, Bool up )
{
	if( m_commandTab == COMMAND_TAB_NONE )
		return FALSE;

	// only a bar that is on screen and taking input: a script or a cinematic hides the bar's frame in
	// place, and the wheel over the empty ground where the grid was belongs to the camera.  The tabs'
	// parent is shown under updateCommandTabButtons' own test (bar shown, no quit menu, a live seat)
	if( !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible()
			|| m_contextParent[ CP_MASTER ] == NULL || m_contextParent[ CP_MASTER ]->winIsHidden()
			|| m_commandTabParent == NULL || TheWindowManager->winGetWindowFromId( NULL, commandTabParentId() ) != m_commandTabParent
			|| m_commandTabParent->winIsHidden() )
		return FALSE;

	IRegion2D grid;
	if( mouse == NULL || m_contextParent[ CP_COMMAND ]->winIsHidden() || !getCommandGridRect( &grid )
			|| mouse->x < grid.lo.x || mouse->x >= grid.hi.x || mouse->y < grid.lo.y || mouse->y >= grid.hi.y )
		return FALSE;

	// up is back a column, down the next, as the arrows step
	return turnCommandTabColumn( up ? -1 : 1 );
}

//-------------------------------------------------------------------------------------------------
// The smoke signal keys: three push buttons in a code-made plate window over the radar's top edge,
// in the seats the scheme's painting has for them.  A press only arms the signal
// (InGameUI::armSignal); the cross cursor, the click on the ground or the radar that drops it and the
// right click that disarms are the signal keys' own path already.  Client only: the logic hears of a
// signal as MSG_PLACE_SIGNAL, as from the keys.
//-------------------------------------------------------------------------------------------------
static Int signalParentId( void )
{
	static const Int id = (Int)TheNameKeyGenerator->nameToKey( "ControlBar:SignalKeys" );
	return id;
}

static WindowMsgHandledType signalKeysSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GBM_SELECTED )
		return GameWinDefaultSystem( window, msg, mData1, mData2 );
	const Int kind = (Int)(intptr_t)GadgetButtonGetData( (GameWindow *)mData1 ) - 1;
	if( kind >= 0 && kind < SIGNAL_KIND_COUNT )
		TheControlBar->pressSignalKey( kind );
	return MSG_HANDLED;
}

/// the plate's own picture, filling the keys' window (which is the plate's rect); a top-level ABOVE
/// window draws after the bar, so it stands on a grown radar's frame (drawGrownRadarFrame)
static void drawSignalPlate( GameWindow *window, WinInstanceData *instData )
{
	ControlBarSchemeManager *schemes = TheControlBar ? TheControlBar->getControlBarSchemeManager() : NULL;
	const Image *plate = schemes ? schemes->getSignalPlateImage() : NULL;
	// Key Grid's shelf paints the keys' wells itself
	if( plate == NULL || TheControlBar->isKeyGridLayout() )
		return;
	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );
	TheDisplay->drawImage( plate, pos.x, pos.y, pos.x + size.x, pos.y + size.y );
}

/// where the signal keys work: the keys' own gate (CommandXlat's MSG_META_SIGNAL_*)
static Bool signalsUsable( void )
{
	Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	return ( TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame() ) && !TheGameLogic->isInReplayGame()
		&& player != NULL && player->isPlayerActive();
}

//-------------------------------------------------------------------------------------------------
void ControlBar::pressSignalKey( Int kind )
{
	if( kind < 0 || kind >= SIGNAL_KIND_COUNT || !signalsUsable() )
		return;
	if( TheInGameUI->getArmedSignal() == (SignalKind)kind )
	{
		TheInGameUI->disarmSignal();
		return;
	}
	// the next left click is the signal's: a structure on the cursor and an armed command give it up.
	// An open command tab stays open; its grid is not on the cursor
	TheInGameUI->placeBuildAvailable( NULL, NULL );
	TheInGameUI->setGUICommand( NULL );
	TheInGameUI->armSignal( (SignalKind)kind );
}

//-------------------------------------------------------------------------------------------------
void ControlBar::updateSignalKeys( void )
{
	IRegion2D seat[ SIGNAL_KEYS ], plate;
	const Bool seated = m_controlBarSchemeManager != NULL && m_controlBarSchemeManager->getSignalSeats( seat, &plate );
	// the seats are painted on the Classic bar's radar plate, which the sidebar does not have; the
	// Classic layout (HUD_LAYOUT_RETAIL) leaves them off, plate and all.  The keys' own hotkeys still
	// signal
	const Bool shown = seated && !m_sidebarLayout && TheGlobalData->m_hudLayout != HUD_LAYOUT_RETAIL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
		&& m_contextParent[ CP_MASTER ] != NULL && !m_contextParent[ CP_MASTER ]->winIsHidden()
		&& !TheInGameUI->isQuitMenuVisible();

	GameWindow *parent = m_signalParent;
	if( parent != NULL && TheWindowManager->winGetWindowFromId( NULL, signalParentId() ) != parent )
		parent = m_signalParent = NULL;
	m_signalPlateShown = FALSE;
	if( !shown )
	{
		if( parent != NULL )
			parent->winHide( TRUE );
		return;
	}

	if( parent == NULL )
	{
		// ABOVE for the same reason as the command tabs' (updateCommandTabButtons); the plate swallows
		// clicks and the wheel on its steel, so neither reaches the world under it
		parent = TheWindowManager->winCreate( NULL, WIN_STATUS_ENABLED | WIN_STATUS_HIDDEN | WIN_STATUS_ABOVE, 0, 0, 1, 1, signalKeysSystem );
		if( parent == NULL )
			return;
		parent->winSetWindowId( signalParentId() );
		parent->winSetDrawFunc( drawSignalPlate );
		parent->winSetInputFunc( GameWinBlockInput );
		for( Int kind = 0; kind < SIGNAL_KEYS; kind++ )
		{
			WinInstanceData inst;
			inst.init();
			BitSet( inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
			GameWindow *button = TheWindowManager->gogoGadgetPushButton( parent,
				WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, 0, 0, 1, 1, &inst, NULL, TRUE );
			m_signalKeys[ kind ] = button;
			if( button == NULL )
				continue;
			GadgetButtonSetData( button, (void *)(intptr_t)( kind + 1 ) );
			GadgetButtonSetAltSound( button, "GUICommandBarClick" );
		}
		m_signalParent = parent;
	}

	//
	// A seat to the screen: the painting's own arithmetic for the piece it falls in (the left one for
	// the radar's edge: its design-to-screen, the frame's travel since layoutPanels and drawPainting's
	// radar column shift).  Then the artist's rule for a grown radar: Minimap Size over 100 grows the
	// picture up out of its painted box with a flat steel frame round it (fitSquareRadar,
	// drawGrownRadarFrame), and when that frame's top stands higher than the plate's foot, the plate and
	// the keys go up together to stand on it.  Up only, never stretched or cut.
	//
	ICoord2D frameNow;
	m_contextParent[ CP_MASTER ]->winGetScreenPosition( &frameNow.x, &frameNow.y );
	struct Seat
	{
		static void toScreen( const IRegion2D &design, Int dx, Int dy, Int columnShift, IRegion2D *out )
		{
			const Int piece = ControlBarHudPieceForDesignX( 0.5f * ( design.lo.x + design.hi.x ) );
			ControlBarPanelDesignToScreen( piece, &design, TheDisplay->getWidth(), TheDisplay->getHeight(), out );
			const Int x = dx + ( piece == ControlBar::CB_PANEL_LEFT ? columnShift : 0 );
			out->lo.x += x;
			out->hi.x += x;
			out->lo.y += dy;
			out->hi.y += dy;
		}
	};
	const Int dx = frameNow.x - m_panelOrigin.x;
	const Int dy = frameNow.y - m_panelOrigin.y;
	IRegion2D row, key[ SIGNAL_KEYS ];
	Seat::toScreen( plate, dx, dy, m_radarColumnShift, &row );
	for( Int kind = 0; kind < SIGNAL_KEYS; kind++ )
	{
		Seat::toScreen( seat[ kind ], dx, dy, m_radarColumnShift, &key[ kind ] );
		row.lo.x = min( row.lo.x, key[ kind ].lo.x );
		row.lo.y = min( row.lo.y, key[ kind ].lo.y );
		row.hi.x = max( row.hi.x, key[ kind ].hi.x );
		row.hi.y = max( row.hi.y, key[ kind ].hi.y );
	}
	m_signalPlateFoot = row.hi.y;

	// the grown radar's lift.  The side's own frame (GrownRadarImage): the plate goes up as far as the
	// glass well's top stands over the painted glass's (grown_glass; 0 or less).  The flat bands: as far
	// as their top stands over the plate's foot
	IRegion2D outer, inner;
	Bool lit;
	Int lift = 0;
	if( getGrownRadarFrame( &outer, &inner, &lit ) )
	{
		if( m_controlBarSchemeManager->getGrownRadarPieces() != NULL )
			lift = MIN( 0, inner.lo.y - ( m_radarFitBox[ RADAR_FIT_RADAR ].lo.y + frameNow.y ) );
		else if( outer.lo.y < row.hi.y )
			lift = outer.lo.y - row.hi.y;
	}
	if( lift != 0 )
	{
		row.lo.y += lift;
		row.hi.y += lift;
		for( Int kind = 0; kind < SIGNAL_KEYS; kind++ )
		{
			key[ kind ].lo.y += lift;
			key[ kind ].hi.y += lift;
		}
	}
	// Key Grid's shelf carries them at its left, each in its painted well (KeyGridRects::signalKeys)
	if( m_keyGridLayout )
	{
		KeyGridRects kg;
		getKeyGridRects( &kg );
		row = kg.signals;
		row.lo.x += dx;
		row.hi.x += dx;
		row.lo.y += dy;
		row.hi.y += dy;
		for( Int kind = 0; kind < SIGNAL_KEYS && kind < KEY_GRID_SIGNAL_KEYS; kind++ )
		{
			key[ kind ] = kg.signalKeys[ kind ];
			key[ kind ].lo.x += dx;
			key[ kind ].hi.x += dx;
			key[ kind ].lo.y += dy;
			key[ kind ].hi.y += dy;
		}
	}
	m_signalPlateRect = row;
	m_signalPlateShown = TRUE;
	parent->winSetPosition( row.lo.x, row.lo.y );
	parent->winSetSize( row.hi.x - row.lo.x, row.hi.y - row.lo.y );

	// usable where the keys are, shown disabled elsewhere (the seats are painted); the armed one down
	static const char *const labels[ SIGNAL_KEYS ] = { "GUI:SignalKeyAttack", "GUI:SignalKeyDefend", "GUI:SignalKeyAttention" };
	static const Int metas[ SIGNAL_KEYS ] =
	{
		GameMessage::MSG_META_SIGNAL_ATTACK, GameMessage::MSG_META_SIGNAL_DEFEND, GameMessage::MSG_META_SIGNAL_ATTENTION
	};
	const Bool usable = signalsUsable();
	const Int armed = usable ? (Int)TheInGameUI->getArmedSignal() : -1;
	for( Int kind = 0; kind < SIGNAL_KEYS; kind++ )
	{
		GameWindow *button = m_signalKeys[ kind ];
		if( button == NULL )
			continue;
		button->winSetPosition( key[ kind ].lo.x - row.lo.x, key[ kind ].lo.y - row.lo.y );
		button->winSetSize( key[ kind ].hi.x - key[ kind ].lo.x, key[ kind ].hi.y - key[ kind ].lo.y );

		const Image *const *art = m_controlBarSchemeManager->getSignalImages( kind );
		if( art != NULL )
		{
			const Image *hilite = art[ 1 ] ? art[ 1 ] : art[ 0 ];
			const Image *pushed = art[ 2 ] ? art[ 2 ] : hilite;
			const Bool down = armed == kind;
			GadgetButtonSetEnabledImage( button, down ? pushed : art[ 0 ] );
			GadgetButtonSetHiliteImage( button, down ? pushed : hilite );
			GadgetButtonSetHiliteSelectedImage( button, pushed );
			GadgetButtonSetDisabledImage( button, art[ 3 ] ? art[ 3 ] : art[ 0 ] );
		}
		const Bool enabledNow = BitTest( button->winGetStatus(), WIN_STATUS_ENABLED ) ? TRUE : FALSE;
		if( enabledNow != usable )
			button->winEnable( usable );

		// the name and the key the command map gives it now, rewritten only when it changed
		UnicodeString tip = TheGameText->fetch( labels[ kind ] );
		tip.concat( ControlBar_metaKeySuffix( metas[ kind ] ) );
		if( tip.compare( button->winGetInstanceData()->getTooltipText() ) != 0 )
			button->winSetTooltip( tip );
	}
	parent->winHide( FALSE );
}

