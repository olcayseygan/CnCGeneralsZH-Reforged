// Alt and a click on a piece of the HUD tells the allies what it shows (HudCall.h).
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/HudCall.h"

#include "Common/Energy.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "Lib/Clock.h"

static const WideChar CALL_MARK = 0xE000;		///< a private use character, which no keyboard types, in front of a call
static const Int SECONDS_A_MINUTE = 60;

// The line --------------------------------------------------------------------------------------
UnicodeString HudCall_write( const HudCall &call )
{
	AsciiString fields;
	fields.format( "%d|%s|%d|%d|%d", call.kind, call.name.str(), call.state, call.number, call.other );
	UnicodeString written, line;
	written.translate( fields );
	line.concat( CALL_MARK );
	line.concat( written );
	return line;
}

Bool HudCall_read( const UnicodeString &line, HudCall *call )
{
	const Int NAME_ROOM = 65, FIELDS = 5;
	if( line.isEmpty() || line.getCharAt( 0 ) != CALL_MARK )
		return FALSE;
	AsciiString fields;
	fields.translate( UnicodeString( line.str() + 1 ) );
	Int kind, state, number, other;
	char name[ NAME_ROOM ];
	if( sscanf( fields.str(), "%1d|%64[-A-Za-z0-9_]|%1d|%7d|%7d", &kind, name, &state, &number, &other ) != FIELDS )
		return FALSE;
	if( kind < 0 || kind >= HudCall::CALL_KIND_COUNT || state < 0 || state >= HudCall::CALL_STATE_COUNT || number < 0 || other < 0 )
		return FALSE;
	call->kind = (HudCall::Kind)kind;
	call->name = name;
	call->state = (HudCall::State)state;
	call->number = number;
	call->other = other;
	return TRUE;
}

// What it says ----------------------------------------------------------------------------------
/// the name a player reads for what the button makes or fires
static UnicodeString buttonName( const CommandButton *command )
{
	if( command->getThingTemplate() != NULL )
		return command->getThingTemplate()->getDisplayName();
	if( command->getUpgradeTemplate() != NULL )
		return TheGameText->fetch( command->getUpgradeTemplate()->getDisplayNameLabel() );
	return ControlBar_withoutHotkey( TheGameText->fetch( command->getTextLabel() ) );
}

static UnicodeString superweaponName( const HudCall &call, const Player *sender )
{
	AsciiString label;
	label.format( "GUI:%s", call.name.str() );
	Bool isKnown = FALSE;
	UnicodeString name = TheGameText->fetch( label, &isKnown );
	if( !isKnown || call.other >= ThePlayerList->getPlayerCount() )
		return UnicodeString::TheEmptyString;
	Player *owner = ThePlayerList->getNthPlayer( call.other );
	if( owner == sender )
		return name;
	UnicodeString owned;
	owned.format( u"%ls (%ls)", name.str(), owner->getPlayerDisplayName().str() );
	return owned;
}

UnicodeString HudCall_words( const HudCall &call, const Player *sender )
{
	UnicodeString words;
	if( call.kind == HudCall::CALL_CASH )
	{
		words.format( TheGameText->fetch( "GUI:CallCash" ), UIStyle::grouped( call.number ).str() );
		return words;
	}
	if( call.kind == HudCall::CALL_ENERGY )
	{
		if( call.other > call.number )
			words.format( TheGameText->fetch( "GUI:CallEnergyShort" ), call.other - call.number );
		else
			words.format( TheGameText->fetch( "GUI:CallEnergy" ), call.number - call.other );
		return words;
	}

	const CommandButton *command = call.kind == HudCall::CALL_BUTTON ? TheControlBar->findCommandButton( call.name ) : NULL;
	const UnicodeString name = command != NULL ? buttonName( command ) : superweaponName( call, sender );
	if( name.isEmpty() )
		return UnicodeString::TheEmptyString;
	switch( call.state )
	{
		case HudCall::CALL_READY:					words.format( TheGameText->fetch( "GUI:CallReady" ), name.str() ); break;
		case HudCall::CALL_WAITING:				words.format( u"%ls: %d:%02d", name.str(), call.number / SECONDS_A_MINUTE, call.number % SECONDS_A_MINUTE ); break;
		case HudCall::CALL_SHORT_OF_CASH:	words.format( TheGameText->fetch( "GUI:CallShortOfCash" ), name.str(), call.number ); break;
		case HudCall::CALL_BUYABLE:				words.format( TheGameText->fetch( "GUI:CallBuyable" ), name.str() ); break;
		default:													words.format( TheGameText->fetch( "GUI:CallNotYet" ), name.str() ); break;
	}
	return words;
}

const Image *HudCall_picture( const HudCall &call )
{
	if( call.kind == HudCall::CALL_SUPERWEAPON )
		return superweaponCameo( TheSpecialPowerStore->findSpecialPowerTemplate( call.name ) );
	const CommandButton *command = call.kind == HudCall::CALL_BUTTON ? TheControlBar->findCommandButton( call.name ) : NULL;
	return command != NULL ? command->getButtonImage() : NULL;
}

// What stands under the pointer -----------------------------------------------------------------
static Bool isOverWindow( const char *name, const ICoord2D &mouse )
{
	GameWindow *window = TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( name ) );
	for( GameWindow *each = window; each != NULL; each = each->winGetParent() )
		if( each->winIsHidden() )
			return FALSE;
	return window != NULL && window->winPointInWindow( mouse.x, mouse.y );
}

static Int secondsToReady( const SpecialPowerTemplate *power, const Object *user )
{
	const SpecialPowerModuleInterface *module = user != NULL ? user->getSpecialPowerModule( power ) : NULL;
	const UnsignedInt now = TheGameLogic->getFrame();
	return module != NULL && module->getReadyFrame() > now ? ControlBar_secondsFromFrames( (Real)( module->getReadyFrame() - now ) ) : 0;
}

/// a button of the command bar or of the powers' row that buys something or fires a power
static Bool buttonCall( GameWindow *window, Player *local, HudCall *call )
{
	if( window == NULL || !BitTest( window->winGetStyle(), GWS_PUSH_BUTTON )
			|| strstr( KEYNAME( (NameKeyType)window->winGetWindowId() ).str(), ":ButtonCommand" ) == NULL )
		return FALSE;
	const CommandButton *command = (const CommandButton *)GadgetButtonGetData( window );
	if( command == NULL )
		return FALSE;
	const ThingTemplate *thing = command->getThingTemplate();
	const UpgradeTemplate *upgrade = command->getUpgradeTemplate();
	const SpecialPowerTemplate *power = command->getSpecialPowerTemplate();
	if( thing == NULL && upgrade == NULL && power == NULL )
		return FALSE;

	const Bool isShortcut = command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT
		|| command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT;
	// what the bar is drawn from: the selection, or the builder that stands in for an empty one
	Drawable *shown = TheControlBar->getContextDrawable();
	Object *const foreign = ControlBar_foreignBuilder( window );
	Object *user = isShortcut && power != NULL ? local->findMostReadyShortcutSpecialPowerOfType( power->getSpecialPowerType() )
		: foreign != NULL ? foreign : shown != NULL ? shown->getObject() : NULL;

	call->kind = HudCall::CALL_BUTTON;
	call->name = command->getName();
	call->number = call->other = 0;
	switch( TheControlBar->getButtonAvailability( command, user ) )
	{
		case COMMAND_HIDDEN:
			return FALSE;
		case COMMAND_CANT_AFFORD:
		{
			const Int cost = thing != NULL ? thing->calcCostToBuild( local ) : upgrade != NULL ? upgrade->calcCostToBuild( local ) : 0;
			call->state = HudCall::CALL_SHORT_OF_CASH;
			call->number = max( cost - (Int)local->getMoney()->countMoney(), 0 );
			break;
		}
		case COMMAND_NOT_READY:
			call->number = power != NULL ? secondsToReady( power, user ) : 0;
			call->state = call->number > 0 ? HudCall::CALL_WAITING : HudCall::CALL_NOT_YET;
			break;
		case COMMAND_RESTRICTED:
			call->state = HudCall::CALL_NOT_YET;
			break;
		default:
			call->state = power != NULL ? HudCall::CALL_READY : HudCall::CALL_BUYABLE;
			break;
	}
	return TRUE;
}

static Bool callUnder( const ICoord2D &mouse, Player *local, HudCall *call )
{
	if( TheInGameUI->superweaponCallAt( mouse, call ) )
		return TRUE;
	const Bool isCash = isOverWindow( "ControlBar.wnd:MoneyDisplay", mouse );
	if( isCash || isOverWindow( "ControlBar.wnd:PowerWindow", mouse ) )
	{
		call->kind = isCash ? HudCall::CALL_CASH : HudCall::CALL_ENERGY;
		call->name = "-";
		call->state = HudCall::CALL_READY;
		call->number = isCash ? (Int)local->getMoney()->countMoney() : local->getEnergy()->getProduction();
		call->other = isCash ? 0 : local->getEnergy()->getConsumption();
		return TRUE;
	}
	// a greyed button is never the window under the cursor, whatever is asked of the manager, but its holder is
	GameWindow *under = TheWindowManager->getWindowUnderCursor( mouse.x, mouse.y );
	return buttonCall( under != NULL ? under->winPointInChild( mouse.x, mouse.y, TRUE ) : NULL, local, call );
}

Bool HudCall_press( const ICoord2D &mouse )
{
	const UnsignedInt CALL_GAP_MS = 1000;
	static UnsignedInt lastCallMs = 0;
	// the open chat box lies over the money tab and takes its own presses; a computer ally reads no calls
	if( TheGameLogic->isInSkirmishGame() || !IsInGameChatAvailable() || IsInGameChatActive() || !ThePlayerList->getLocalPlayer()->isPlayerActive() )
		return FALSE;
	HudCall call;
	if( !callUnder( mouse, ThePlayerList->getLocalPlayer(), &call ) )
		return FALSE;
	const UnsignedInt now = Clock_Milliseconds();
	const UnicodeString line = HudCall_write( call );
	if( now - lastCallMs >= CALL_GAP_MS && HudCall_read( line, &call ) )		// a mod's name may hold what the line cannot
	{
		lastCallMs = now;
		InGameChat_sendLine( line, INGAME_CHAT_ALLIES, -1 );
	}
	return TRUE;
}
