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

// FILE: ControlBarPopupDescription.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
//	created:	Sep 2002
//
//	Filename: 	ControlBarPopupDescription.cpp
//
//	author:		Chris Huybregts
//	
//	purpose:	
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/ArabicText.h"
#include "Lib/Clock.h"

#include "Common/GlobalData.h"
#include "Common/BuildAssistant.h"
#include "Common/OptionsCatalog.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/BuildCard.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/HotKey.h"
#include "GameClient/Image.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/GroupPanel.h"
#include "GameClient/MatchMessages.h"
#include "GameClient/UIStyle.h"
#include "GameLogic/AI.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/MaxHealthUpgrade.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/ScriptEngine.h"

#include "GameNetwork/NetworkInterface.h"
#include "GameLogic/Weapon.h"		// WeaponTemplate/WeaponBonus for the build tooltip's figures
#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

static WindowLayout *theLayout = NULL;
static GameWindow *theWindow = NULL;
static AnimateWindowManager *theAnimateWindowManager = NULL;
static GameWindow *prevWindow = NULL;
static Bool useAnimation = FALSE;

//-------------------------------------------------------------------------------------------------
UnicodeString ControlBar_withoutHotkey( const UnicodeString &label )
{
	UnicodeString name;
	for( const WideChar *c = label.str(); *c != 0; ++c )
		if( *c != u'&' )
			name.concat( *c );
	return name;
}

//-------------------------------------------------------------------------------------------------
/** "Ctrl+Shift+I" for the key the player's command map gives a meta event in a match, empty for
	* one with no key.  The Idle Worker button has no letter of its own: its key is a chord in the
	* command map, so the tooltip is the only place the button can say what it is. */
//-------------------------------------------------------------------------------------------------
static UnicodeString metaKey( GameMessage::Type meta )
{
	UnicodeString key;
	for( const MetaMapRec *rec = TheMetaMap->getFirstMetaMapRec(); rec; rec = rec->m_next )
	{
		if( rec->m_meta != meta || rec->m_transition != DOWN || !( rec->m_usableIn & COMMANDUSABLE_GAME ) )
			continue;

		const char *keyName = NULL;
		for( const LookupListRec *k = KeyNames; k->name; ++k )
			if( k->value == rec->m_key )
				keyName = k->name + 4;	// past "KEY_"
		if( keyName == NULL || rec->m_key == MK_NONE )
			continue;

		AsciiString text;
		if( rec->m_modState & CTRL )
			text.concat( "Ctrl+" );
		if( rec->m_modState & ALT )
			text.concat( "Alt+" );
		if( rec->m_modState & SHIFT )
			text.concat( "Shift+" );
		text.concat( keyName );
		key.translate( text );
		break;
	}
	return key;
}

//-------------------------------------------------------------------------------------------------
/** "B" for the key that presses the button `win`, empty for one with no key.  The label's '&'
	* letter is only the game's default: the key the player gave it, a fixed order letter, the grid's
	* letter or none at all is what setControlCommand paints on the cameo, so the card reads it there.
	* The painted text counts only while the hotkey map binds that letter to this very window, since
	* a power button's text is its ready count.  A command cell's card is asked for with no window
	* (showBuildTooltipLayout, repopulateBuildTooltipLayout): the window under the pointer is
	* prevWindow then, hence the check that it carries `command`. */
//-------------------------------------------------------------------------------------------------
static UnicodeString paintedKey( GameWindow *win, const CommandButton *command )
{
	if( win == NULL || TheHotKeyManager == NULL || !BitTest( win->winGetStyle(), GWS_PUSH_BUTTON )
			|| (const CommandButton *)GadgetButtonGetData( win ) != command )
		return UnicodeString::TheEmptyString;
	const UnicodeString painted = win->winGetText();
	Bool pressable = FALSE;
	// Key Grid paints the key of the place, which presses it with no hotkey map entry
	const Bool byPlace = TheControlBar && painted.compare( TheControlBar->keyGridLabel( win ) ) == 0;
	if( painted.isEmpty() || ( !byPlace && ( painted.getLength() != 1
			|| TheHotKeyManager->findHotKey( HotKeyManager::nameOf( painted.getCharAt( 0 ) ), &pressable ) != win ) ) )
		return UnicodeString::TheEmptyString;
	return painted;
}

/// " (Ctrl+W)" for a line of a tooltip, nothing while the command has no key
UnicodeString ControlBar_metaKeySuffix( Int meta )
{
	const UnicodeString key = metaKey( (GameMessage::Type)meta );
	UnicodeString suffix;
	if( !key.isEmpty() )
		suffix.format( u" (%ls)", key.str() );
	return suffix;
}

/// A label whose %s takes ControlBar_metaKeySuffix: "Ground units%s: ..." reads "Ground units (Ctrl+W): ...",
/// and "Ground units: ..." while the command has no key
UnicodeString ControlBar_withMetaKey( const UnicodeString& label, Int meta )
{
	const UnicodeString suffix = ControlBar_metaKeySuffix( meta );
	UnicodeString text;
	text.format( label, suffix.str() );
	return text;
}

//-------------------------------------------------------------------------------------------------
/** One thing an upgrade does to a unit: the figure under `label` goes from `from` to `to`, or, with
	* the two alike, what the label says by itself ("Stronger armor"). */
//-------------------------------------------------------------------------------------------------
struct FigureChange
{
	UnicodeString label;
	Int from, to;
	Bool isCounted( void ) const { return from != to; }
};

/** One weapon slot's figures; `weapon` NULL for a slot with nothing in it that hurts. */
struct WeaponFigures
{
	const WeaponTemplate *weapon;
	Real damage;
	Real range;
	Real attacksPerSecond;
};

/** A unit's health and its weapons, slot by slot. */
struct UnitFigures
{
	Real health;
	WeaponFigures slots[ WEAPONSLOT_COUNT ];

	/** The slot with the most damage a second, WEAPONSLOT_COUNT for an unarmed unit. */
	Int mainSlot( void ) const
	{
		Int best = WEAPONSLOT_COUNT;
		for( Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot )
			if( slots[ slot ].weapon && ( best == WEAPONSLOT_COUNT || slots[ slot ].damage * slots[ slot ].attacksPerSecond
																																> slots[ best ].damage * slots[ best ].attacksPerSecond ) )
				best = slot;
		return best;
	}
};

//-------------------------------------------------------------------------------------------------
/** What an upgrade does to a unit, as far as the build tooltip counts it: the modules it triggers
	* on that unit, added together. */
//-------------------------------------------------------------------------------------------------
struct UpgradeEffect
{
	Bool weaponSet;				///< WeaponSetUpgrade: the PLAYER_UPGRADE weapon set
	Bool weaponBonus;			///< WeaponBonusUpgrade: the PLAYER_UPGRADE weapon bonus
	Bool projectileBonus;	///< the same module on a weapon's projectile (the Raptor's missile): the bonus to its damage alone
	Bool armor;						///< ArmorUpgrade, which the tooltip names without a figure
	Real addHealth;				///< MaxHealthUpgrade
};

static void addEffect( UpgradeEffect &into, const UpgradeEffect &effect )
{
	into.weaponSet = into.weaponSet || effect.weaponSet;
	into.weaponBonus = into.weaponBonus || effect.weaponBonus;
	into.projectileBonus = into.projectileBonus || effect.projectileBonus;
	into.armor = into.armor || effect.armor;
	into.addHealth += effect.addHealth;
}

typedef std::map< std::string, UpgradeEffect > UpgradeEffects;

//-------------------------------------------------------------------------------------------------
/** Every upgrade that triggers one of `thing`'s weapon, armour or health upgrade modules, by the
	* upgrade's name, and what it does; of a weapon's projectile only the weapon bonus counts.  A module
	* that wants all its triggers at once is counted under each of them alone. */
// ponytail: RequiresAllTriggers is read as any trigger; no stock unit hangs a figure on two upgrades at once
//-------------------------------------------------------------------------------------------------
static void findModuleEffects( const ThingTemplate *thing, Bool isProjectile, UpgradeEffects &effects )
{
	const ModuleInfo &modules = thing->getBehaviorModuleInfo();
	for( Int m = 0; m < modules.getCount(); ++m )
	{
		const AsciiString &module = modules.getNthName( m );
		UpgradeEffect effect = {};
		if( module.compareNoCase( "WeaponBonusUpgrade" ) == 0 )
			( isProjectile ? effect.projectileBonus : effect.weaponBonus ) = TRUE;
		else if( isProjectile )
			continue;
		else if( module.compareNoCase( "WeaponSetUpgrade" ) == 0 )
			effect.weaponSet = TRUE;
		else if( module.compareNoCase( "ArmorUpgrade" ) == 0 )
			effect.armor = TRUE;
		else if( module.compareNoCase( "MaxHealthUpgrade" ) == 0 )
			effect.addHealth = static_cast< const MaxHealthUpgradeModuleData * >( modules.getNthData( m ) )->m_addMaxHealth;
		else
			continue;

		const UpgradeMuxData &mux = static_cast< const UpgradeModuleData * >( modules.getNthData( m ) )->m_upgradeMuxData;
		for( size_t trigger = 0; trigger < mux.m_activationUpgradeNames.size(); ++trigger )
			addEffect( effects[ mux.m_activationUpgradeNames[ trigger ].str() ], effect );
	}
}

const ThingTemplate *BuildCard_builtAs( const ThingTemplate *thing )
{
	const std::vector< AsciiString > &variations = thing->getBuildVariations();
	const ThingTemplate *built = variations.empty() ? NULL : TheThingFactory->findTemplate( variations.front(), FALSE );
	return built ? built : thing;
}

static UpgradeEffects findUpgradeEffects( const ThingTemplate *thing )
{
	UpgradeEffects effects;
	findModuleEffects( thing, FALSE, effects );
	const WeaponTemplateSetVector &sets = thing->getWeaponTemplateSets();
	for( size_t set = 0; set < sets.size(); ++set )
	{
		for( Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot )
		{
			const WeaponTemplate *weapon = sets[ set ].getNth( (WeaponSlotType)slot );
			if( weapon && weapon->getProjectileTemplate() )
				findModuleEffects( weapon->getProjectileTemplate(), TRUE, effects );
		}
	}
	return effects;
}

/// does an upgrade raise what this weapon's own projectile does, where the unit may fire others beside it
static Bool hasRaisedProjectile( const WeaponTemplate *weapon )
{
	UpgradeEffects effects;
	if( weapon->getProjectileTemplate() )
		findModuleEffects( weapon->getProjectileTemplate(), TRUE, effects );
	return !effects.empty();
}

//-------------------------------------------------------------------------------------------------
/** The bomb `thing` sets off when it kills itself: the largest death weapon of a FireWeaponWhenDead
	* module that is on from the start and fires on a SUICIDED death.  The Terrorist, and a bike with one
	* riding it, shoot TerroristSuicideWeapon, 999999 damage that reaches nobody but the shooter, so that
	* his death fires the real bomb. */
// ponytail: a bomb an upgrade swaps in (Demo's fire pack, Anthrax Beta and Gamma) is not read; the object's live modules would have it
//-------------------------------------------------------------------------------------------------
static const WeaponTemplate *suicideBomb( const ThingTemplate *thing )
{
	const WeaponTemplate *best = NULL;
	const ModuleInfo &modules = thing->getBehaviorModuleInfo();
	for( Int m = 0; m < modules.getCount(); ++m )
	{
		if( modules.getNthName( m ).compareNoCase( "FireWeaponWhenDeadBehavior" ) != 0 )
			continue;
		const FireWeaponWhenDeadBehaviorModuleData *data = static_cast< const FireWeaponWhenDeadBehaviorModuleData * >( modules.getNthData( m ) );
		if( !data->m_initiallyActive || !data->m_upgradeMuxData.m_activationUpgradeNames.empty() || data->m_deathWeapon == NULL
				|| !getDeathTypeFlag( data->m_dieMuxData.m_deathTypes, DEATH_SUICIDED ) )
			continue;
		const WeaponBonus none;
		if( best == NULL || data->m_deathWeapon->getPrimaryDamage( none ) > best->getPrimaryDamage( none ) )
			best = data->m_deathWeapon;
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
/** A clip fires its shots a delay apart and then reloads in place of the last delay.  A weapon that
	* does no damage, the dummies that hold a slot until an upgrade fills it, is none, and so is one
	* that heals, clears or unloads: a dozer's mine disarming "weapon" does 1 damage at a range of 5
	* so that it can be aimed, and an Ambulance's cleanup is the same.  A weapon that reaches nobody but
	* its user stands for the bomb his death fires, and one whose blast kills its user goes off once,
	* so it has no rate and no damage a second.  `blast` is the bonus the damage is done with, the
	* projectile's own beside the shooter's `bonus`. */
//-------------------------------------------------------------------------------------------------
static WeaponFigures weaponFigures( const ThingTemplate *thing, const WeaponTemplate *weapon, const WeaponBonus &bonus, const WeaponBonus &blast )
{
	WeaponFigures figure = {};
	if( ( weapon->getAffectsMask() & ( WEAPON_AFFECTS_ALLIES | WEAPON_AFFECTS_ENEMIES | WEAPON_AFFECTS_NEUTRALS ) ) == 0 )
	{
		weapon = suicideBomb( thing );
		if( weapon == NULL )
			return figure;
	}
	const DamageType type = weapon->getDamageType();
	if( type == DAMAGE_HEALING || type == DAMAGE_DISARM || type == DAMAGE_HAZARD_CLEANUP || type == DAMAGE_DEPLOY
			|| !IsHealthDamagingDamage( type ) )
		return figure;

	const Real damage = weapon->getPrimaryDamage( blast );
	if( damage <= 0.0f )
		return figure;
	const Real delay = max( 1.0f, INT_TO_REAL( weapon->getMinDelayBetweenShots() + weapon->getMaxDelayBetweenShots() ) * 0.5f
																	/ bonus.getField( WeaponBonus::RATE_OF_FIRE ) );
	const Int clip = weapon->getClipSize();
	const Real cycle = clip > 0 ? ( clip - 1 ) * delay + max( 1, weapon->getClipReloadTime( bonus ) ) : delay;

	figure.weapon = weapon;
	figure.damage = damage;
	figure.range = weapon->getAttackRange( bonus );
	figure.attacksPerSecond = weapon->getAffectsMask() & WEAPON_KILLS_SELF ? 0.0f : ( clip > 0 ? clip : 1 ) * LOGICFRAMES_PER_SECOND / cycle;
	return figure;
}

//-------------------------------------------------------------------------------------------------
/** `thing`'s figures with `effect` applied, read off the template the way Weapon::computeBonus
	* reads an object: the game's own weapon bonuses and the weapon's extra ones. */
//-------------------------------------------------------------------------------------------------
static UnitFigures figuresOf( const ThingTemplate *thing, const UpgradeEffect &effect )
{
	UnitFigures figures = {};
	figures.health = thing->calcMaxHealth( TRUE ) + effect.addHealth;

	WeaponSetFlags setFlags;
	if( effect.weaponSet )
		setFlags.set( WEAPONSET_PLAYER_UPGRADE );
	const WeaponBonusConditionFlags raised = 1 << WEAPONBONUSCONDITION_PLAYER_UPGRADE;
	const WeaponBonusConditionFlags bonusFlags = effect.weaponBonus ? raised : 0;
	const WeaponTemplateSet *set = thing->findWeaponTemplateSet( setFlags );
	for( Int slot = PRIMARY_WEAPON; set && slot < WEAPONSLOT_COUNT; ++slot )
	{
		const WeaponTemplate *weapon = set->getNth( (WeaponSlotType)slot );
		if( weapon == NULL )
			continue;

		auto bonusOf = [ thing, weapon ]( WeaponBonusConditionFlags flags )
		{
			WeaponBonus bonus;
			TheWeaponStore->getWeaponBonusSet( thing )->appendBonuses( flags, bonus );
			if( weapon->getExtraBonus() )
				weapon->getExtraBonus()->appendBonuses( flags, bonus );
			return bonus;
		};
		const Bool isBlastRaised = effect.projectileBonus && hasRaisedProjectile( weapon );
		figures.slots[ slot ] = weaponFigures( thing, weapon, bonusOf( bonusFlags ), bonusOf( isBlastRaised ? raised : bonusFlags ) );
	}
	return figures;
}

/// "Damage/s"
static UnicodeString damagePerSecondLabel( void )
{
	UnicodeString label = TheGameText->fetch( "TOOLTIP:StatDamage" );
	label.concat( TheGameText->fetch( "TOOLTIP:StatPerSecond" ) );
	return label;
}

//-------------------------------------------------------------------------------------------------
/** What tells `from` and `to` apart, the figure a player asks about first in front.  The main weapon
	* is compared figure by figure when the upgrade leaves it in its slot, its rate only where its damage
	* stays; any other weapon the upgrade puts in, a Ranger's grenade or a Humvee's missile, is named.
	* Then the armour, when `effect` changes it. */
//-------------------------------------------------------------------------------------------------
static std::vector< FigureChange > changesBetween( const UnitFigures &from, const UnitFigures &to, const UpgradeEffect &effect )
{
	std::vector< FigureChange > changes;
	auto compare = [ &changes ]( const UnicodeString &label, Real before, Real after )
	{
		const FigureChange change = { label, REAL_TO_INT( before ), REAL_TO_INT( after ) };
		if( change.isCounted() )
			changes.push_back( change );
		return change.isCounted();
	};
	auto say = [ &changes ]( const char *label )
	{
		const FigureChange change = { TheGameText->fetch( label ), 0, 0 };
		changes.push_back( change );
	};

	const Int main = from.mainSlot();
	if( main != WEAPONSLOT_COUNT && to.slots[ main ].weapon )
	{
		const WeaponFigures &before = from.slots[ main ];
		const WeaponFigures &after = to.slots[ main ];
		if( !compare( TheGameText->fetch( "TOOLTIP:StatDamage" ), before.damage, after.damage ) )
			compare( damagePerSecondLabel(), before.damage * before.attacksPerSecond, after.damage * after.attacksPerSecond );
		compare( TheGameText->fetch( "TOOLTIP:StatRange" ), before.range, after.range );
	}
	compare( TheGameText->fetch( "TOOLTIP:StatHealth" ), from.health, to.health );

	for( Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot )
	{
		const WeaponFigures &after = to.slots[ slot ];
		if( ( slot == main && main != WEAPONSLOT_COUNT && after.weapon ) || after.weapon == NULL || after.weapon == from.slots[ slot ].weapon )
			continue;

		// named by what it aims at, since TOW puts in one missile for the ground and one for the air
		const Int aims = after.weapon->getAntiMask();
		const Bool atGround = ( aims & WEAPON_ANTI_GROUND ) != 0;
		const Bool atAir = ( aims & WEAPON_ANTI_AIRBORNE_VEHICLE ) != 0;
		say( atGround == atAir ? "TOOLTIP:StatNewWeapon" : ( atAir ? "TOOLTIP:StatNewWeaponAir" : "TOOLTIP:StatNewWeaponGround" ) );
	}

	if( effect.armor )
		say( "TOOLTIP:StatArmorStronger" );
	return changes;
}

//-------------------------------------------------------------------------------------------------
/** The effect of every upgrade in `effects` the player has, leaving out `leftOut`; none of them for no player. */
//-------------------------------------------------------------------------------------------------
static UpgradeEffect ownedEffect( const UpgradeEffects &effects, const Player *player, const std::string &leftOut )
{
	UpgradeEffect owned = {};
	for( UpgradeEffects::const_iterator upgrade = effects.begin(); upgrade != effects.end(); ++upgrade )
	{
		const UpgradeTemplate *known = TheUpgradeCenter->findUpgrade( upgrade->first.c_str() );
		if( upgrade->first != leftOut && known && player && player->hasUpgradeComplete( known ) )
			addEffect( owned, upgrade->second );
	}
	return owned;
}

//-------------------------------------------------------------------------------------------------
/** The button that sells `upgrade`, for its picture and its words, so a unit's card and the upgrade's
	* own card say the same name: the upgrade's own label reads "Ranger Flash-Bang Grenades" where its
	* button reads "Flash-Bang Grenades".  The selection's own buttons first, since several buttons sell
	* one upgrade under labels that differ ("Flash-Bang Grenade" on one, "Grenades" on the Barracks');
	* then any button; NULL when none sells it. */
//-------------------------------------------------------------------------------------------------
static const CommandButton *upgradeButton( const UpgradeTemplate *upgrade )
{
	const Drawable *selected = TheInGameUI->getFirstSelectedDrawable();
	const Object *seller = selected ? selected->getObject() : NULL;
	const CommandSet *set = seller ? TheControlBar->findCommandSet( seller->getCommandSetString() ) : NULL;
	for( Int slot = 0; set && slot < MAX_COMMANDS_PER_SET; ++slot )
	{
		const CommandButton *button = set->getCommandButton( slot );
		if( button && button->getUpgradeTemplate() == upgrade && button->getTextLabel().isNotEmpty() )
			return button;
	}

	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
		if( button->getUpgradeTemplate() == upgrade && button->getTextLabel().isNotEmpty() )
			return button;
	return NULL;
}

/// a figure of the card, `better` in green when the upgrades still to be bought would change it
static BuildCard::Figure figure( Int icon, const UnicodeString &label, Real now, Real better )
{
	const Int value = REAL_TO_INT( now ), later = REAL_TO_INT( better );
	const BuildCard::Figure put = { icon, label, UIStyle::grouped( value ), later == value ? UnicodeString::TheEmptyString : UIStyle::grouped( later ) };
	return put;
}

/// "+25 Damage, +50 Range", and what has no figure by its own words
static UnicodeString gainsText( const std::vector< FigureChange > &changes )
{
	UnicodeString text;
	for( size_t each = 0; each < changes.size(); ++each )
	{
		UnicodeString gain = changes[ each ].label;
		if( changes[ each ].isCounted() )
			gain.format( u"%+d %ls", changes[ each ].to - changes[ each ].from, changes[ each ].label.str() );
		if( each > 0 )
			text.concat( u", " );
		text.concat( gain );
	}
	return text;
}

//-------------------------------------------------------------------------------------------------
/** A unit's health and weapon with the upgrades the player owns, in green what they would be with the
	* rest, and a row for each upgrade that changes one of them: what it adds, or that he has it. */
//-------------------------------------------------------------------------------------------------
static void putWeaponAndUpgrades( BuildCard &card, const ThingTemplate *thing, const Player *player )
{
	const UpgradeEffects effects = findUpgradeEffects( thing );
	UpgradeEffect all = {};
	for( UpgradeEffects::const_iterator effect = effects.begin(); effect != effects.end(); ++effect )
	{
		const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade( effect->first.c_str() );
		if( upgrade == NULL )
			continue;
		addEffect( all, effect->second );
		const UpgradeEffect without = ownedEffect( effects, player, effect->first );
		UpgradeEffect with = without;
		addEffect( with, effect->second );
		const std::vector< FigureChange > changes = changesBetween( figuresOf( thing, without ), figuresOf( thing, with ), effect->second );
		if( changes.empty() )
			continue;

		const CommandButton *button = upgradeButton( upgrade );
		BuildCard::Row row;
		row.button = button;
		// no button sells a general's talent, and its upgrade has no picture: the promotion's star stands for it
		row.picture = button ? button->getButtonImage() : TheMappedImageCollection->findImageByName( "ReforgedChatStar" );
		row.name = ControlBar_withoutHotkey( TheGameText->fetch( button ? button->getTextLabel() : upgrade->getDisplayNameLabel() ) );
		if( player && player->hasUpgradeComplete( upgrade ) )
			row.label = TheGameText->fetch( "TOOLTIP:UpgradeOwned" );
		else
			row.better = gainsText( changes );
		card.rows.push_back( row );
	}

	const UnitFigures now = figuresOf( thing, ownedEffect( effects, player, "" ) ), later = figuresOf( thing, all );
	if( REAL_TO_INT( now.health ) > 0 )
		card.body.push_back( figure( ControlBarTooltipImages::ICON_HEALTH, TheGameText->fetch( "TOOLTIP:StatHealth" ), now.health, later.health ) );
	const Int main = now.mainSlot();
	if( main == WEAPONSLOT_COUNT )
		return;
	const WeaponFigures &weapon = now.slots[ main ], &better = later.slots[ main ].weapon ? later.slots[ main ] : weapon;
	card.weapon.push_back( figure( ControlBarTooltipImages::ICON_DAMAGE, TheGameText->fetch( "TOOLTIP:StatDamage" ), weapon.damage, better.damage ) );
	// a bomb that kills its carrier goes off once, so it does nothing a second
	if( weapon.attacksPerSecond > 0.0f )
		card.weapon.push_back( figure( ControlBarTooltipImages::ICON_RATE, damagePerSecondLabel(), weapon.damage * weapon.attacksPerSecond, better.damage * better.attacksPerSecond ) );
	card.weapon.push_back( figure( ControlBarTooltipImages::ICON_RANGE, TheGameText->fetch( "TOOLTIP:StatRange" ), weapon.range, better.range ) );
}

enum
{
	UPGRADE_TARGETS_SHOWN = 6,		///< the most units an upgrade's card lists
};

//-------------------------------------------------------------------------------------------------
/** An upgrade's card: the units of the player's side it changes a figure of, each with the change
	* from the plain unit.  The units are what the side's build buttons make, each name once: walking
	* every template found the campaign's copies of a Ranger or a Crusader as well, one of them with a
	* range of 999996.  Done only when the card is filled in, on hovering and when the bar changes. */
//-------------------------------------------------------------------------------------------------
static void putUpgradeTargets( BuildCard &card, const UpgradeTemplate *upgrade, const Player *player )
{
	const UpgradeEffect plain = {};
	std::set< WideCharString > named;
	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
	{
		if( card.rows.size() >= UPGRADE_TARGETS_SHOWN )
			break;
		const ThingTemplate *thing = button->getThingTemplate();
		if( thing == NULL || thing->getDefaultOwningSide() != player->getSide() || named.count( thing->getDisplayName().str() ) )
			continue;

		const ThingTemplate *built = BuildCard_builtAs( thing );
		const UpgradeEffects effects = findUpgradeEffects( built );
		UpgradeEffects::const_iterator effect = effects.find( upgrade->getUpgradeName().str() );
		if( effect == effects.end() )
			continue;

		const std::vector< FigureChange > changes = changesBetween( figuresOf( built, plain ), figuresOf( built, effect->second ), effect->second );
		if( changes.empty() )
			continue;
		named.insert( thing->getDisplayName().str() );
		BuildCard::Row row;
		row.picture = MatchMessages_picture( thing );
		row.name = thing->getDisplayName();
		const FigureChange &change = changes.front();
		if( change.isCounted() )
		{
			row.label = change.label;
			row.value = UIStyle::grouped( change.from );
			row.better = UIStyle::grouped( change.to );
		}
		else
			row.better = change.label;
		card.rows.push_back( row );
	}
}

//-------------------------------------------------------------------------------------------------
/** The class of `thing`'s unconditioned armour: TOOLTIP:Armor and the Armor block's name with its first
	* "Armor" taken out (TankArmor reads TOOLTIP:ArmorTank, StructureArmorTough TOOLTIP:ArmorStructureTough).
	* An armour the string table does not know shows that name itself.  Empty when the set wears none. */
//-------------------------------------------------------------------------------------------------
static UnicodeString armorClass( const ThingTemplate *thing )
{
	const ArmorTemplateSet *set = thing->findArmorTemplateSet( ArmorSetFlags() );
	if( set == NULL || set->getArmorTemplate() == NULL )
		return UnicodeString::TheEmptyString;
	std::string name = INI::withoutModPrefix( set->getArmorTemplate()->getName().str() );
	const size_t armor = name.find( "Armor" );
	if( armor != std::string::npos )
		name.erase( armor, 5 );
	Bool exists = FALSE;
	UnicodeString text = TheGameText->fetch( ( "TOOLTIP:Armor" + name ).c_str(), &exists );
	if( !exists )
		text.translate( AsciiString( name.c_str() ) );
	return text;
}

//-------------------------------------------------------------------------------------------------
/** `thing`'s top speed a second on its normal locomotors, the fastest of them; 0 for
	* one that does not move. */
//-------------------------------------------------------------------------------------------------
static Int topSpeed( const ThingTemplate *thing )
{
	Real fastest = 0.0f;
	const ModuleInfo &modules = thing->getBehaviorModuleInfo();
	for( Int m = 0; m < modules.getCount(); ++m )
	{
		const ModuleData *data = modules.getNthData( m );
		if( data == NULL || !data->isAiModuleData() )
			continue;
		const LocomotorTemplateVector *set = static_cast< const AIUpdateModuleData * >( data )->findLocomotorTemplateVector( LOCOMOTORSET_NORMAL );
		for( size_t each = 0; set && each < set->size(); ++each )
			fastest = max( fastest, ( *set )[ each ]->getMaxSpeed() );
	}
	return REAL_TO_INT( fastest * LOGICFRAMES_PER_SECOND );
}

static void putBody( BuildCard &card, const ThingTemplate *built, const Player *player )
{
	// a mob is an unarmed point nothing can hurt; the people around it have the health and the weapons
	const Bool isMob = built->isKindOf( KINDOF_MOB_NEXUS );
	if( !isMob )
		putWeaponAndUpgrades( card, built, player );
	const UnicodeString armor = armorClass( built );
	if( !isMob && !armor.isEmpty() )
	{
		const BuildCard::Figure put = { ControlBarTooltipImages::ICON_ARMOR, TheGameText->fetch( "TOOLTIP:StatArmor" ), armor, UnicodeString::TheEmptyString };
		card.body.push_back( put );
	}
	const Int speed = built->isKindOf( KINDOF_STRUCTURE ) ? 0 : topSpeed( built );
	if( speed > 0 )
		card.body.push_back( figure( ControlBarTooltipImages::ICON_SPEED, TheGameText->fetch( "TOOLTIP:StatSpeed" ), (Real)speed, (Real)speed ) );
}

//-------------------------------------------------------------------------------------------------
/** Does the line end in ": 5", the building's power in words?  EA wrote "Power Required: 1" or "Power
	* Provided: 5" into every building's description, in every language, and the card has a figure for it. */
// ponytail: matched by the figure, not the words, so it holds in every language; a building whose
// description ends another line in the same ": N" loses that line too, none of the stock ones does
//-------------------------------------------------------------------------------------------------
static Bool endsInFigure( const WideCharString &line, Int figure )
{
	UnicodeString tail;
	tail.format( u": %d", figure );
	const WideCharString end = tail.str();
	return line.size() >= end.size() && line.compare( line.size() - end.size(), end.size(), end ) == 0;
}

/// ... or in a clock, EA's "Countdown Timer: 6:00" of a general's power, which holds at one game speed alone
static Bool endsInClock( const WideCharString &line )
{
	const WideCharString last = line.substr( line.rfind( u' ' ) + 1 );
	const size_t colon = last.find( u':' );
	return colon != WideCharString::npos && colon > 0 && colon + 1 < last.size() && last.find_first_not_of( u"0123456789:" ) == WideCharString::npos;
}

/// which of `forms` a line opens with, empty for none; a language that declines "Strong vs." lists its forms as "a|b"
static UnicodeString openingOf( const WideCharString &line, const UnicodeString &forms )
{
	const WideCharString all = forms.str();
	for( size_t from = 0, to; from < all.size(); from = to + 1 )
	{
		to = min( all.find( u'|', from ), all.size() );
		if( line.compare( 0, to - from, all, from, to - from ) == 0 )
			return UnicodeString( all.substr( from, to - from ).c_str() );
	}
	return UnicodeString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/** A description line by line, without the blank ones and what the card has a figure for: `power`, 0 for
	* none, and a power's reload.  "Strong vs." and "Weak vs." stand before their lines in green and red;
	* a language whose words for them the string table does not know keeps the line as it is.  Read from the
	* right they stand at a line's far end, so there the line stays whole and is all in their colour. */
//-------------------------------------------------------------------------------------------------
void BuildCard_describe( BuildCard &card, const UnicodeString &text, Int power, Bool hasReload )
{
	static const struct
	{
		const char *label;
		BuildCard::Ink ink;
	}
	VERSUS[] = { { "TOOLTIP:StrongVersus", BuildCard::INK_GOOD }, { "TOOLTIP:WeakVersus", BuildCard::INK_BAD } };

	const WideCharString whole = text.str();
	for( size_t from = 0; from < whole.size(); )
	{
		const size_t to = min( whole.find( u'\n', from ), whole.size() );
		WideCharString line = whole.substr( from, to - from );
		from = to + 1;
		line.erase( line.find_last_not_of( u' ' ) + 1 );
		line.erase( 0, line.find_first_not_of( u' ' ) );
		if( line.empty() || ( power != 0 && endsInFigure( line, abs( power ) ) ) || ( hasReload && endsInClock( line ) ) )
			continue;

		BuildCard::Words words = { UnicodeString::TheEmptyString, UnicodeString( line.c_str() ), BuildCard::INK_PLAIN };
		for( size_t each = 0; each < ARRAY_SIZE( VERSUS ); ++each )
		{
			const UnicodeString label = openingOf( line, TheGameText->fetch( VERSUS[ each ].label ) );
			if( label.isEmpty() )
				continue;
			words.ink = VERSUS[ each ].ink;
			if( !ArabicText::interfaceReadsRightToLeft() )
			{
				line.erase( 0, label.getLength() );
				line.erase( 0, line.find_first_not_of( u" :" ) );
				words.label = label;
				words.text = line.c_str();
			}
			break;
		}
		card.words.push_back( words );
	}
}

/// "40s", and from a minute on "6:00", on the wall's clock
static UnicodeString clockText( Int frames )
{
	const Int MINUTE = 60, seconds = ControlBar_secondsFromFrames( (Real)frames );
	UnicodeString text;
	if( seconds < MINUTE )
		text.format( TheGameText->fetch( "TOOLTIP:StatSeconds" ), seconds );
	else
		text.format( u"%d:%02d", seconds / MINUTE, seconds % MINUTE );
	return text;
}

void BuildCard_putUnit( BuildCard &card, const CommandButton *button )
{
	const ThingTemplate *thing = button->getThingTemplate();
	card.kind = BuildCard::KIND_UNIT;
	card.name = ControlBar_withoutHotkey( TheGameText->fetch( button->getTextLabel() ) );
	card.cost = UIStyle::grouped( thing->friend_getBuildCost() );
	card.costIsMoney = TRUE;
	card.time = clockText( REAL_TO_INT( thing->friend_getBuildTime() * LOGICFRAMES_PER_GAME_SECOND ) );
	putBody( card, BuildCard_builtAs( thing ), NULL );
	if( button->getDescriptionLabel().isNotEmpty() )
		BuildCard_describe( card, TheGameText->fetch( button->getDescriptionLabel() ), 0, FALSE );
}

/// the special power a button fires, or the one the science it sells lets a button fire; NULL for neither
static const SpecialPowerTemplate *powerBehind( const CommandButton *command, ScienceType science )
{
	if( command->getSpecialPowerTemplate() || science == SCIENCE_INVALID )
		return command->getSpecialPowerTemplate();
	for( const CommandButton *button = TheControlBar->getCommandButtons(); button; button = button->getNext() )
	{
		const ScienceVec &sciences = button->getScienceVec();
		if( button->getSpecialPowerTemplate() && std::find( sciences.begin(), sciences.end(), science ) != sciences.end() )
			return button->getSpecialPowerTemplate();
	}
	return NULL;
}

// ponytail: the damage a power does is not read; it takes a walk from its OCL over the plane and the bomb to a weapon
static void putPower( BuildCard &card, const SpecialPowerTemplate *power, const Player *player )
{
	card.kind = BuildCard::KIND_POWER;
	if( power->getReloadTime() > 0 )
	{
		card.time = clockText( power->getReloadTime() );
		card.timeIsReload = TRUE;
	}
	const Real radius = power->getRadiusCursorRadius( player );
	if( radius > 0.0f )
		card.body.push_back( figure( ControlBarTooltipImages::ICON_RANGE, TheGameText->fetch( "TOOLTIP:StatRadius" ), radius, radius ) );
}

/// the key that does what the button does: a chord of the command map for the few whose cameo has no letter
static UnicodeString keyOf( const CommandButton *command, GameWindow *anchor )
{
	static const struct
	{
		const char *button;
		GameMessage::Type meta;
	}
	CHORDS[] =
	{
		{ "NonCommand_IdleWorker", GameMessage::MSG_META_SELECT_NEXT_IDLE_WORKER },
		{ "NonCommand_IdleInfantry", GameMessage::MSG_META_SELECT_NEXT_IDLE_INFANTRY },
		{ "NonCommand_IdleVehicle", GameMessage::MSG_META_SELECT_NEXT_IDLE_VEHICLE },
		{ "NonCommand_IdleAircraft", GameMessage::MSG_META_SELECT_NEXT_IDLE_AIRCRAFT },
		{ "NonCommand_SelectArmy", GameMessage::MSG_META_SELECT_ALL },
		{ "NonCommand_Beacon", GameMessage::MSG_META_VIEW_LAST_RADAR_EVENT },
	};
	for( size_t each = 0; each < ARRAY_SIZE( CHORDS ); ++each )
		if( command->getName() == CHORDS[ each ].button )
			return metaKey( CHORDS[ each ].meta );
	return paintedKey( anchor, command );
}

void ControlBarPopupDescriptionUpdateFunc( WindowLayout *layout, void *param )
{
	if(TheScriptEngine->isGameEnding())
		TheControlBar->hideBuildTooltipLayout();
	
	if(theAnimateWindowManager && !TheControlBar->getShowBuildTooltipLayout() && !theAnimateWindowManager->isReversed())
		theAnimateWindowManager->reverseAnimateWindow();
	else if(!TheControlBar->getShowBuildTooltipLayout() && (!TheGlobalData->m_animateWindows || !useAnimation))
		TheControlBar->deleteBuildTooltipLayout();
		

	if ( useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
	{
		Bool wasFinished = theAnimateWindowManager->isFinished();
		theAnimateWindowManager->update();
		if (theAnimateWindowManager && theAnimateWindowManager->isFinished() && !wasFinished && theAnimateWindowManager->isReversed())
		{
			delete theAnimateWindowManager;
			theAnimateWindowManager = NULL;
			TheControlBar->deleteBuildTooltipLayout();
		}
	}

}


// ---------------------------------------------------------------------------------------
void ControlBar::showBuildTooltipLayout( GameWindow *cmdButton )
{
	// the chat box stands where the card would, and its writer's pointer often rests on the bar
	if (TheInGameUI->areTooltipsDisabled() 	|| TheScriptEngine->isGameEnding() || IsInGameChatActive())
	{
		return;
	}

	Bool passedWaitTime = FALSE;
	static Bool isInitialized = FALSE;
	static UnsignedInt beginWaitTime;
	if(prevWindow == cmdButton)	
	{
		m_showBuildToolTipLayout = TRUE;
		if(!isInitialized &&  beginWaitTime + cmdButton->getTooltipDelay() < Clock_Milliseconds())
		{
			//DEBUG_LOG(("%d beginwaittime, %d tooltipdelay, %dtimegettime\n", beginWaitTime, cmdButton->getTooltipDelay(), timeGetTime()));
			passedWaitTime = TRUE;
		}
		
		if(!passedWaitTime)
			return;
	}
	else if( !m_buildToolTipLayout->isHidden() )
	{
		if(useAnimation && TheGlobalData->m_animateWindows && !theAnimateWindowManager->isReversed())
			theAnimateWindowManager->reverseAnimateWindow();
		else if( useAnimation && TheGlobalData->m_animateWindows && theAnimateWindowManager->isReversed())
		{
			return;
		}
		else
		{
//			m_buildToolTipLayout->destroyWindows();
//			m_buildToolTipLayout->deleteInstance();
//			m_buildToolTipLayout = NULL;
			m_buildToolTipLayout->hide(TRUE);
			prevWindow = NULL;
		}	
		return;
	}
	
	
	// will only get here the firsttime through the function through this window
	if(!passedWaitTime)
	{
		prevWindow = cmdButton;
		beginWaitTime = Clock_Milliseconds();
		isInitialized = FALSE;
		return;
	}
	isInitialized = TRUE;

	if(!cmdButton)
		return;
	UnicodeString portraitName, portraitDescription;
	if( describePortraitBarWindow( cmdButton, portraitName, portraitDescription ) )
	{
		// an upgrade cameo or a type tile on the portrait bar: no command button behind it
		if( TheInGameUI->isQuitMenuVisible() )
			return;
		m_showBuildToolTipLayout = TRUE;
		populateBuildTooltipLayout( NULL, cmdButton );
	}
	else if(BitTest(cmdButton->winGetStyle(), GWS_PUSH_BUTTON))
	{
		const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(cmdButton);
		
		if(!commandButton)
			return;

		// note that, in this branch, ENABLE_SOLO_PLAY is ***NEVER*** defined...
		// this is so that we have a multiplayer build that cannot possibly be hacked
		// to work as a solo game!
		if (TheGameLogic->isInReplayGame())
			return;

		if (TheInGameUI->isQuitMenuVisible())
			return;

		if (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible())
			return;

		//	if (m_buildToolTipLayout)
		//	{
		//		m_buildToolTipLayout->destroyWindows();
		//		m_buildToolTipLayout->deleteInstance();
		//
		//	}

		m_showBuildToolTipLayout = TRUE;
		//	m_buildToolTipLayout = TheWindowManager->winCreateLayout( "ControlBarPopupDescription.wnd" );
		//	m_buildToolTipLayout->setUpdate(ControlBarPopupDescriptionUpdateFunc);
		
		populateBuildTooltipLayout(commandButton);
	}
	else
	{
		// we're a generic window
		if(!BitTest(cmdButton->winGetStyle(), GWS_USER_WINDOW) && !BitTest(cmdButton->winGetStyle(), GWS_STATIC_TEXT))
			return;
		populateBuildTooltipLayout(NULL, cmdButton);
	}

	if (useAnimation && TheGlobalData->m_animateWindows)
	{
		theAnimateWindowManager = NEW AnimateWindowManager;	
		theAnimateWindowManager->reset();
		theAnimateWindowManager->registerGameWindow( m_buildToolTipLayout->getFirstWindow(), WIN_ANIMATION_SLIDE_RIGHT_FAST, TRUE, 200 );
	}
	
	
}


void ControlBar::repopulateBuildTooltipLayout( void )
{
	if(!prevWindow || !m_buildToolTipLayout)
		return;
	if(!BitTest(prevWindow->winGetStyle(), GWS_PUSH_BUTTON))
		return;
	const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(prevWindow);
	// the cell under the pointer lost its command (a unit tab's cell turned into a page arrow, or the
	// bar emptied it): an empty card would hang there until the pointer left, so it goes now
	if( commandButton == NULL )
	{
		hideBuildTooltipLayout();
		return;
	}
	populateBuildTooltipLayout(commandButton);
}

void ControlBar::populateBuildTooltipLayout( const CommandButton *commandButton, GameWindow *tooltipWin)
{
	populateBuildTooltipLayout( commandButton, tooltipWin, ThePlayerList->getLocalPlayer() );
}

void ControlBar::populateBuildTooltipLayout( const CommandButton *commandButton, GameWindow *tooltipWin, Player *player )
{
	if(!m_buildToolTipLayout)
		return;

	UnicodeString name, descrip;
	UnicodeString requires = UnicodeString::TheEmptyString, requiresList;
	Bool firstRequirement = true;
	const ProductionPrerequisite *prereq;
	Bool fireScienceButton = false;
	UnsignedInt costToBuild = 0;
	UnicodeString cardWarning;		// why it cannot be bought right now, empty when it can
	Bool isBought = FALSE;				// the warning says no more than that he has it
	UnicodeString cardRequires;		// "Requires: ..." naming what is still missing
	Int powerSaid = 0;						// what the building adds or draws, which its description says in words as well
	BuildCard card;

	if(commandButton)
	{
		const ThingTemplate *thingTemplate = commandButton->getThingTemplate();
		const UpgradeTemplate *upgradeTemplate = commandButton->getUpgradeTemplate();
		card.picture = commandButton->getButtonImage();

		ScienceType	st = SCIENCE_INVALID; 
		if( commandButton->getCommandType() != GUI_COMMAND_PLAYER_UPGRADE &&
				commandButton->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE ) 
		{
			if( commandButton->getScienceVec().size() > 1 ) 						
			{
				for(Int j = 0; j < commandButton->getScienceVec().size(); ++j)
				{
					st = commandButton->getScienceVec()[ j ];
					
					if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
					{
						if( !player->hasScience( st ) && j > 0 )
						{
							//If we're not looking at a command button that purchases a science, then
							//it means we are looking at a command button that can USE the science. This
							//means we want to get the description for the previous science -- the one
							//we can use, not purchase!
							st = commandButton->getScienceVec()[ j - 1 ];
						}

						//Now that we got the science for the button that executes the science, we need
						//to generate a simpler help text!
						fireScienceButton = TRUE;

						break;
					}
					else if( !player->hasScience( st ) )
					{
						//Purchase science case. The first science we run into that we don't have, that's the
						//one we'll want to show!
						break;
					}
				}
			}
			else if(commandButton->getScienceVec().size() == 1 )
			{
				st = commandButton->getScienceVec()[ 0 ];
				if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
				{
					//Now that we got the science for the button that executes the science, we need
					//to generate a simpler help text!
					fireScienceButton = TRUE;
				}
			}
		}

		if( commandButton->getDescriptionLabel().isNotEmpty() )
		{
			descrip = TheGameText->fetch(commandButton->getDescriptionLabel());

			Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
			Object *selectedObject = draw ? draw->getObject() : NULL;
			if( selectedObject )
			{
				// a vehicle transport's Evacuate asks where or empties it on the spot, and Alt does the
				// other (ControlBar::evacuateSelection); buildings keep EA's text
				if( commandButton->getCommandType() == GUI_COMMAND_EVACUATE && AIGroup::unloadsWhereSent( selectedObject ) )
					descrip = TheGameText->fetch( TheGlobalData->m_evacuateOrder == EVACUATE_ON_THE_SPOT
						? "CONTROLBAR:ToolTipEvacuateHere" : "CONTROLBAR:ToolTipEvacuateAt" );

				//Special case: Append status of overcharge on China power plant.
				if( commandButton->getCommandType() == GUI_COMMAND_TOGGLE_OVERCHARGE )
				{
					{
						OverchargeBehaviorInterface *obi;
						for( BehaviorModule **bmi = selectedObject->getBehaviorModules(); *bmi; ++bmi )
						{
							obi = (*bmi)->getOverchargeBehaviorInterface();
							if( obi )
							{
								descrip.concat( u"\n" );
								if( obi->isOverchargeActive() )
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOn" ) );
								else
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOff" ) );
							}
						}  
					}
				} //End overcharge special case
				
				//Special case: When building units & buildings, the CanMakeType determines reasons for not being able to buy stuff.
				else if( thingTemplate )
				{
					CanMakeType makeType = TheBuildAssistant->canMakeUnit( selectedObject, commandButton->getThingTemplate() );
					switch( makeType )
					{
						case CANMAKE_NO_MONEY:
							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" );
							break;
						case CANMAKE_QUEUE_FULL:
							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" );
							break;
						case CANMAKE_PARKING_PLACES_FULL:
							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseParkingFull" );
							break;
						case CANMAKE_MAXED_OUT_FOR_PLAYER:
              if ( thingTemplate->isKindOf( KINDOF_STRUCTURE ) )
              {
                cardWarning = TheGameText->fetch( "TOOLTIP:TooltipCannotBuildBuildingBecauseMaximumNumber" );
              }
              else
              {
  							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseMaximumNumber" );
              }
							break;
						//case CANMAKE_NO_PREREQ:
						//	descrip.concat( L"\n\n" );
						//	descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildDueToPrerequisites" ) );
						//	break;
					}
				}

				//Special case: When building upgrades
				else if( upgradeTemplate && !player->hasUpgradeInProduction( upgradeTemplate ) )
				{
					// canAffordUpgrade also refuses a Pro Rules ban, and the card read that as money: Neutron
					// Shells sat greyed on the silo saying "Not enough money" with ten thousand in the bank.
					// The Nuke Cannon's own Neutron Shells button (NEED_UPGRADE) stays grey for the same
					// reason and its card said nothing at all, so it says the ban too.
					if( TheGameLogic->isProRules() && ProRulesBanUpgrade( upgradeTemplate->getUpgradeName() ) )
					{
						cardWarning = TheGameText->fetch( "TOOLTIP:TooltipProRulesBanUpgrade" );
					}
					else if( commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE ||
						  commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE )
					{
						ProductionUpdateInterface *pui = selectedObject->getProductionUpdateInterface();
						if( pui && pui->getProductionCount() >= getQueueCap( pui ) )
						{
							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" );
						}
						else if( !TheUpgradeCenter->canAffordUpgrade( ThePlayerList->getLocalPlayer(), upgradeTemplate, FALSE ) )
						{
							cardWarning = TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" );
						}
					}
				}
				
			}

		}

		name = TheGameText->fetch(commandButton->getTextLabel().str());

		if( thingTemplate && commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
		{
			//We are either looking at building a unit or a structure that may or may not have any 
			//prerequisites.

			//Format the cost only when we have to pay for it.
			costToBuild = thingTemplate->calcCostToBuild( player );
			if( costToBuild > 0 )
			{
				card.cost = UIStyle::grouped( costToBuild );
				card.costIsMoney = TRUE;
			}

			// retail tells you the price and nothing about what you get: the card adds the build time,
			// the body, the main weapon's figures, the speed and the power, all read off the template,
			// there is no Object yet
			const Bool isStructure = thingTemplate->isKindOf( KINDOF_STRUCTURE );
			card.kind = isStructure ? BuildCard::KIND_BUILDING : BuildCard::KIND_UNIT;
			card.time = clockText( thingTemplate->calcTimeToBuild( player ) );
			putBody( card, BuildCard_builtAs( thingTemplate ), player );
			powerSaid = thingTemplate->getEnergyProduction();
			if( powerSaid != 0 )
			{
				BuildCard::Figure power = { ControlBarTooltipImages::ICON_POWER, TheGameText->fetch( "CONTROLBAR:Power" ), UnicodeString::TheEmptyString, UnicodeString::TheEmptyString };
				power.value.format( u"%+d", powerSaid );
				card.body.push_back( power );
			}

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			for( Int i=0; i<thingTemplate->getPrereqCount(); i++ )
			{
				prereq = thingTemplate->getNthPrereq(i);
				requiresList = prereq->getRequiresList(player);

				if( requiresList != UnicodeString::TheEmptyString ) 
				{
					// make sure to put in 'returns' to space things correctly
					if (firstRequirement)
						firstRequirement = false;
					else
						requires.concat(u", ");
				}
				requires.concat(requiresList);
			}
			if( !requires.isEmpty() )
				cardRequires.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), requires.str() );
		}
		else if( upgradeTemplate )
		{
			card.kind = BuildCard::KIND_UPGRADE;
			putUpgradeTargets( card, upgradeTemplate, player );

			//We are looking at an upgrade purchase icon. Maybe we already purchased it?

			Bool hasUpgradeAlready = player->hasUpgradeComplete( upgradeTemplate );
			Bool hasConflictingUpgrade = FALSE;
			Bool missingScience = FALSE;
			Bool playerUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE;
			Bool objectUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE;

			if( !hasUpgradeAlready )
			{
				//Check if the first selected object has the specified upgrade. 
				Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
				if( draw )
				{
					Object *object = draw->getObject();
					if( object )
					{
						hasUpgradeAlready = object->hasUpgrade( upgradeTemplate );
						if( objectUpgradeButton )
						{
							hasConflictingUpgrade = !object->affectedByUpgrade( upgradeTemplate );
						}
					}
				}
			}
			if( hasConflictingUpgrade && !hasUpgradeAlready )
			{
				if( commandButton->getConflictingLabel().isNotEmpty() )
				{
					cardWarning = TheGameText->fetch( commandButton->getConflictingLabel() );
				}
				else
				{
					cardWarning = TheGameText->fetch( "TOOLTIP:HasConflictingUpgradeDefault" );
				}
			}
			else if( hasUpgradeAlready && ( playerUpgradeButton || objectUpgradeButton ) )
			{
				//See if we can fetch the "already upgraded" text for this upgrade. If not.... use the default "fill me in".
				//It goes under the description as the warning rather than over it: retail replaced the
				//description, so a bought upgrade no longer said what it does.
				isBought = TRUE;
				if( commandButton->getPurchasedLabel().isNotEmpty() )
				{
					cardWarning = TheGameText->fetch( commandButton->getPurchasedLabel() );
				}
				else
				{
					cardWarning = TheGameText->fetch( "TOOLTIP:AlreadyUpgradedDefault" );
				}
			}
			else if( !hasUpgradeAlready )
			{

				//Do we have a prerequisite science?
				for( Int i = 0; i < commandButton->getScienceVec().size(); i++ )
				{
					ScienceType st = commandButton->getScienceVec()[ i ];
					if( !player->hasScience( st ) )
					{
						missingScience = TRUE;
						break;
					}
				}

				//Determine the cost of the upgrade.
				costToBuild = upgradeTemplate->calcCostToBuild( player );
				if( costToBuild > 0 )
				{
					card.cost = UIStyle::grouped( costToBuild );
					card.costIsMoney = TRUE;
				}
				card.time = clockText( upgradeTemplate->calcTimeToBuild( player ) );

				if( missingScience )
					cardRequires.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), TheGameText->fetch( "CONTROLBAR:GeneralsPromotion" ).str() );
			}
		}	
		else if( st != SCIENCE_INVALID && !fireScienceButton )
		{
			TheScienceStore->getNameAndDescription(st, name, descrip);
			
			costToBuild = TheScienceStore->getSciencePurchaseCost( st );
			if( costToBuild > 0 )
			{
				card.cost.format( TheGameText->fetch("TOOLTIP:ScienceCost"), costToBuild );
			}
			card.kind = BuildCard::KIND_POWER;

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			if( thingTemplate )
			{
				for( Int i=0; i<thingTemplate->getPrereqCount(); i++ ) 
				{
					prereq = thingTemplate->getNthPrereq(i);
					requiresList = prereq->getRequiresList(player);

					if( requiresList != UnicodeString::TheEmptyString ) 
					{
						// make sure to put in 'returns' to space things correctly
						if (firstRequirement)
							firstRequirement = false;
						else
							requires.concat(u", ");
					}
					requires.concat(requiresList);
				}
				if( !requires.isEmpty() )
					cardRequires.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), requires.str() );
			}

		}
		const SpecialPowerTemplate *power = thingTemplate || upgradeTemplate ? NULL : powerBehind( commandButton, fireScienceButton ? SCIENCE_INVALID : st );
		if( power )
			putPower( card, power, player );
	}
	else if(tooltipWin)
	{

		if( describePortraitBarWindow( tooltipWin, name, descrip ) )
		{
			// an upgrade cameo or a type tile: the call has written the name and the description
		}
		else if( tooltipWin ==TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:MoneyDisplay")))
		{
			name = TheGameText->fetch("CONTROLBAR:Money");
			descrip = TheGameText->fetch("CONTROLBAR:MoneyDescription");
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:PowerWindow")) )
		{
			name = TheGameText->fetch("CONTROLBAR:Power");
			descrip = TheGameText->fetch("CONTROLBAR:PowerDescription");

			Player *playerToDisplay = NULL;
			if(TheControlBar->isObserverControlBarOn())
				playerToDisplay = TheControlBar->getObserverLookAtPlayer();
			else
				playerToDisplay = ThePlayerList->getLocalPlayer();

			if( playerToDisplay && playerToDisplay->getEnergy() )
			{
				Energy *energy = playerToDisplay->getEnergy();
				descrip.format(descrip, energy->getProduction(), energy->getConsumption());
			}
			else
			{
				descrip.format(descrip, 0, 0);
			}
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:GeneralsExp")) )
		{
			name = TheGameText->fetch("CONTROLBAR:GeneralsExp");
			descrip = TheGameText->fetch("CONTROLBAR:GeneralsExpDescription");
		}
		else
		{
			DEBUG_ASSERTCRASH(FALSE, ("ControlBar::populateBuildTooltipLayout We attempted to call the popup tooltip on a game window that has yet to be hand coded in as this fuction was/is designed for only buttons but has been hacked to work with GameWindows."));
			return;
		}

	}

	GameWindow *anchor = tooltipWin ? tooltipWin : prevWindow;
	card.name = ControlBar_withoutHotkey( name );
	if( commandButton )
		card.key = keyOf( commandButton, anchor );
	BuildCard_describe( card, descrip, powerSaid, card.timeIsReload );
	auto addLine = [ &card ]( const UnicodeString &line, BuildCard::Ink ink )
	{
		const BuildCard::Words words = { UnicodeString::TheEmptyString, line, ink };
		if( !line.isEmpty() )
			card.words.push_back( words );
	};
	addLine( cardWarning, isBought ? BuildCard::INK_GOOD : BuildCard::INK_BAD );
	addLine( cardRequires, BuildCard::INK_BAD );
	placeBuildTooltip( anchor, BuildCard_fill( card ) );

	// showing the layout shows every window of it, and the card draws its own words: the text windows of
	// EA's layout, and of a mod's, stay hidden
	m_buildToolTipLayout->hide(FALSE);
	for( GameWindow *child = m_buildToolTipLayout->getFirstWindow()->winGetChild(); child; child = child->winGetNext() )
		child->winHide( TRUE );
	m_buildToolTipLayout->bringForward();
}

//-------------------------------------------------------------------------------------------------
/** Over a button of the bar the card stands on the painting's top row with its point at the button;
	* beside a button of the build tray or the power shortcuts it stands to their left.  For anything else,
	* the general's powers window and Classic's bar among them, it stands on the radar's frame, wherever the
	* bar's own scale and its slide or minimising put the radar. */
//-------------------------------------------------------------------------------------------------
void ControlBar::placeBuildTooltip( GameWindow *anchor, const ICoord2D &size )
{
	const Int gap = BuildCard_pointHeight() / 2;
	HudLayoutRects hud;
	getHudLayoutRects( &hud );
	ICoord2D at = { hud.area.lo.x, 0 }, button = { 0, 0 }, buttonSize = { 0, 0 };
	if( anchor )
	{
		anchor->winGetScreenPosition( &button.x, &button.y );
		anchor->winGetSize( &buttonSize.x, &buttonSize.y );
	}
	GameWindow *powersWindow = m_contextParent[ CP_PURCHASE_SCIENCE ];
	const Bool isInPowersWindow = anchor && powersWindow && powersWindow->winIsChild( anchor );

	if( GroupPanel_buildTooltipPosition( anchor, &size, &at ) )
	{
		// the tray's own place, here and on every refill of a dirty bar
	}
	else if( anchor && m_specialPowerShortcutParent && m_specialPowerShortcutParent->winIsChild( anchor ) )
	{
		// left of every power on show, whose window is wider than they are, and up from the button's foot, clear of the panel under them
		Int powersLeft = button.x;
		for( Int each = countVisibleSpecialPowerShortcuts() - 1; each >= 0; --each )
		{
			ICoord2D power;
			m_specialPowerShortcutButtons[ each ]->winGetScreenPosition( &power.x, &power.y );
			powersLeft = min( powersLeft, power.x );
		}
		at.x = powersLeft - BuildCard_pointHeight() - size.x;
		at.y = button.y + buttonSize.y - size.y;
	}
	else if( anchor && !isInPowersWindow && button.y >= BuildCard_footOverBar() + BuildCard_pointHeight() )
	{
		const Int middle = button.x + buttonSize.x / 2;
		Int leftmost = hud.screen.lo.x + gap;
		if( m_keyGridLayout )
		{
			// clear of the map, whose box stands higher than the card's foot
			KeyGridRects grid;
			getKeyGridRects( &grid );
			leftmost = grid.box.hi.x;
		}
		at.x = max( leftmost, min( middle - size.x / 2, hud.screen.hi.x - gap - size.x ) );
		at.y = BuildCard_footOverBar() - size.y;
		BuildCard_pointAt( middle - at.x );
	}
	else
	{
		static const NameKeyType radarID = TheNameKeyGenerator->nameToKey( AsciiString( "ControlBar.wnd:LeftHUD" ) );
		GameWindow *radar = TheWindowManager->winGetWindowFromId( NULL, radarID );
		IRegion2D radarRect, radarOuter;
		radar->winGetScreenPosition( &radarRect.lo.x, &radarRect.lo.y );
		radar->winGetSize( &radarRect.hi.x, &radarRect.hi.y );
		radarRect.hi.x += radarRect.lo.x;
		radarRect.hi.y += radarRect.lo.y;
		radarOuter = radarRect;
		const Image *const *frame = getControlBarSchemeManager()->getRadarFrame();
		if( frame )
			ControlBarSchemeManager::radarFrameRect( frame, radarRect, &radarOuter );
		else	// a painting with a radar box of its own puts the card over the box's ledge
			radarOuter.lo.y = getControlBarSchemeManager()->radarArtTop( radarRect.lo.y );
		at.y = radarOuter.lo.y - gap - size.y;
	}
	at.y = max( 0, min( at.y, hud.screen.hi.y - size.y ) );
	GameWindow *window = m_buildToolTipLayout->getFirstWindow();
	window->winSetSize( size.x, size.y );
	window->winSetPosition( at.x, at.y );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ControlBar::hideBuildTooltipLayout()
{
	if(theAnimateWindowManager && theAnimateWindowManager->isReversed())
		return;
	if(useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
		theAnimateWindowManager->reverseAnimateWindow();
	else
		deleteBuildTooltipLayout();

}

void ControlBar::deleteBuildTooltipLayout( void )
{
	LOGIC_CENSUS( CENSUS_CONTROLBAR );
	m_showBuildToolTipLayout = FALSE;
	prevWindow= NULL;
	m_buildToolTipLayout->hide(TRUE);
//	if(!m_buildToolTipLayout)
//		return;
//	
//	m_buildToolTipLayout->destroyWindows();
//	m_buildToolTipLayout->deleteInstance();
//	m_buildToolTipLayout = NULL;
	if(theAnimateWindowManager)
		delete theAnimateWindowManager;
	theAnimateWindowManager = NULL;

}
