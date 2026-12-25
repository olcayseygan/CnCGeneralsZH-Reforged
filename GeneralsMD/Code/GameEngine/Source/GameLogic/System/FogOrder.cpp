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

// FILE: FogOrder.cpp /////////////////////////////////////////////////////////////////////////////
// Orders at a building the player only remembers (FogOrder.h).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/ModuleFactory.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/FogOrder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/OrderQueue.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"

// one shell or one bomb on the bare ground tells the player what the picture did not
static const Int SHOTS_AT_AN_EMPTY_SPOT = 1;

//-------------------------------------------------------------------------------------------------
Bool FogOrder_recall( const Object *structure, Int playerIndex, RememberedStructure *remembered )
{
	const ObjectSeenState *seen = structure->getSeenStateFor( playerIndex );
	if( seen == NULL )
		return FALSE;

	remembered->id = structure->getID();
	remembered->spot.thing = structure->getTemplate();
	remembered->spot.position = *structure->getPosition();
	remembered->seen = *seen;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
FogOrderKind FogOrder_kindOf( GameMessage::Type type )
{
	switch( type )
	{
		case GameMessage::MSG_DOCK:												return FOG_ORDER_GATHER;
		case GameMessage::MSG_DO_ATTACK_OBJECT:						return FOG_ORDER_ATTACK;
		case GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT:	return FOG_ORDER_CAPTURE;
		default:																					return FOG_ORDER_NONE;
	}
}

//-------------------------------------------------------------------------------------------------
Bool FogOrder_isCapturePower( const SpecialPowerTemplate *power )
{
	return power != NULL && ( power->getSpecialPowerType() == SPECIAL_INFANTRY_CAPTURE_BUILDING
		|| power->getSpecialPowerType() == SPECIAL_BLACKLOTUS_CAPTURE_BUILDING );
}

//-------------------------------------------------------------------------------------------------
void FogOrder_writeSpot( GameMessage *msg, const RememberedSpot &spot )
{
	msg->appendIntegerArgument( spot.thing->getTemplateID() );
	msg->appendLocationArgument( spot.position );
}

//-------------------------------------------------------------------------------------------------
Bool FogOrder_readSpot( const GameMessage *msg, RememberedSpot *spot )
{
	const Int first = msg->getArgumentCount() - SPOT_ARGUMENT_COUNT;
	if( FogOrder_kindOf( msg->getType() ) == FOG_ORDER_NONE || first < 0
			|| msg->getArgumentDataType( first ) != ARGUMENTDATATYPE_INTEGER
			|| msg->getArgumentDataType( first + 1 ) != ARGUMENTDATATYPE_LOCATION )
		return FALSE;

	spot->thing = TheThingFactory->findByTemplateID( (UnsignedShort)msg->getArgument( first )->integer );
	spot->position = msg->getArgument( first + 1 )->location;
	return spot->thing != NULL;
}

//-------------------------------------------------------------------------------------------------
/** WeaponTemplate::estimateWeaponTemplateDamage against the template: what it reads off the living building
	* (its armour upgrades, who is inside) is what the fog hides. */
//-------------------------------------------------------------------------------------------------
static Bool canWeaponHurt( const Weapon *weapon, const ThingTemplate *thing )
{
	if( ( weapon->getAntiMask() & WEAPON_ANTI_GROUND ) == 0 )
		return FALSE;

	const DamageType type = weapon->getDamageType();
	switch( type )
	{
		case DAMAGE_DEPLOY:
			return TRUE;

		case DAMAGE_DISARM:
		case DAMAGE_KILL_GARRISONED:
		case DAMAGE_SNIPER:
		case DAMAGE_SURRENDER:
			return FALSE;

		default:
			break;
	}

	const ArmorTemplateSet *armorSet = thing->findArmorTemplateSet( ArmorSetFlags() );
	const Armor armor = TheArmorStore->makeArmor( armorSet ? armorSet->getArmorTemplate() : NULL );
	return armor.adjustDamageBetweenMods( type, weapon->getTemplate()->getPrimaryDamage( WeaponBonus() ),
		Armor::getModOfName( weapon->getName() ), Armor::getModOfName( thing->getName() ) ) > 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** Itself, the riders that shoot out of it, or the men that are its guns (an Angry Mob's). */
//-------------------------------------------------------------------------------------------------
static Bool canHurt( const Object *unit, const ThingTemplate *thing )
{
	for( Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot )
	{
		const Weapon *weapon = unit->getWeaponInWeaponSlot( (WeaponSlotType)slot );
		if( weapon != NULL && canWeaponHurt( weapon, thing ) )
			return TRUE;
	}

	const ContainModuleInterface *contain = unit->getContain();
	const ContainedItemsList *riders = contain && contain->isPassengerAllowedToFire() ? contain->getContainedItemsList() : NULL;
	if( riders != NULL )
	{
		for( ContainedItemsList::const_iterator rider = riders->begin(); rider != riders->end(); ++rider )
		{
			if( canHurt( *rider, thing ) )
				return TRUE;
		}
	}

	SpawnBehaviorInterface *spawner = unit->getSpawnBehaviorInterface();
	const Object *slave = spawner && !spawner->doSlavesHaveFreedom() ? spawner->getClosestSlave( unit->getPosition() ) : NULL;
	return slave != NULL && canHurt( slave, thing );
}

//-------------------------------------------------------------------------------------------------
static const SupplyTruckAIInterface *supplyTruckOf( const Object *unit )
{
	const AIUpdateInterface *ai = unit->getAIUpdateInterface();
	return ai ? ai->getSupplyTruckAIInterface() : NULL;
}

//-------------------------------------------------------------------------------------------------
/** The unit is made for this kind of work, whatever it is doing now. */
//-------------------------------------------------------------------------------------------------
static Bool isMadeFor( FogOrderKind kind, const Object *unit, const ThingTemplate *thing )
{
	switch( kind )
	{
		case FOG_ORDER_GATHER:
			return supplyTruckOf( unit ) != NULL;

		case FOG_ORDER_ATTACK:
			return !unit->isKindOf( KINDOF_IMMOBILE ) && canHurt( unit, thing );

		case FOG_ORDER_CAPTURE:
			return unit->hasSpecialPower( SPECIAL_INFANTRY_CAPTURE_BUILDING ) || unit->hasSpecialPower( SPECIAL_BLACKLOTUS_CAPTURE_BUILDING );

		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool holdsSupplies( const ThingTemplate *thing )
{
	const ModuleInfo &modules = thing->getBehaviorModuleInfo();
	for( Int m = 0; m < modules.getCount(); ++m )
	{
		if( modules.getNthName( m ).compareNoCase( "SupplyWarehouseDockUpdate" ) == 0 )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static Bool isCaptureCharged( const Object *unit )
{
	const SpecialPowerModuleInterface *power = unit->findSpecialPowerModuleInterface( SPECIAL_INFANTRY_CAPTURE_BUILDING );
	if( power == NULL )
		power = unit->findSpecialPowerModuleInterface( SPECIAL_BLACKLOTUS_CAPTURE_BUILDING );
	return power != NULL && power->getPercentReady() >= 1.0f;
}

//-------------------------------------------------------------------------------------------------
/** ActionManager's canTransferSuppliesAt and canCaptureBuilding and WeaponSet's getAbleToAttackSpecificObject,
	* asked of the picture instead of the building. */
//-------------------------------------------------------------------------------------------------
Bool FogOrder_canCarryOut( FogOrderKind kind, const Object *unit, const RememberedStructure &structure )
{
	const ThingTemplate *thing = structure.spot.thing;
	const ObjectSeenState &seen = structure.seen;
	const Team *seenTeam = TheTeamFactory->findTeamByID( seen.teamID );
	if( seenTeam == NULL || unit->isEffectivelyDead() || !isMadeFor( kind, unit, thing ) )
		return FALSE;

	// a garrison that hides who is in it shows its old owner, and the player is to believe that
	const Relationship relationship = unit->getTeam()->getRelationship( seenTeam );
	const Bool showsAnotherOwner = seen.apparentPlayerIndex != ObjectSeenState::NO_APPARENT_PLAYER
		&& unit->getTeam()->getRelationship( ThePlayerList->getNthPlayer( seen.apparentPlayerIndex )->getDefaultTeam() ) != ENEMIES;

	switch( kind )
	{
		case FOG_ORDER_GATHER:
			return relationship != ENEMIES && !seen.underConstruction && !seen.suppliesExhausted && holdsSupplies( thing )
				&& supplyTruckOf( unit )->isAvailableForSupplying();

		case FOG_ORDER_ATTACK:
			return relationship == ENEMIES && !showsAnotherOwner && !thing->isKindOf( KINDOF_UNATTACKABLE );

		case FOG_ORDER_CAPTURE:
			return ( relationship == ENEMIES || ( relationship != ALLIES && thing->isKindOf( KINDOF_CAPTURABLE ) ) )
				&& !showsAnotherOwner && !seen.underConstruction && !seen.garrisoned
				&& !thing->isKindOf( KINDOF_IMMUNE_TO_CAPTURE ) && isCaptureCharged( unit );

		default:
			return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
static void sendToSpot( FogOrderKind kind, const VecObjectID &units, const RememberedSpot &spot )
{
	if( units.empty() )
		return;

	DEBUG_LOG(( "FOGORDER: frame %d, %d units sent to where %s was, order %d\n", TheGameLogic->getFrame(), (Int)units.size(),
		spot.thing->getName().str(), (Int)kind ));
	if( kind == FOG_ORDER_ATTACK )
	{
		AIGroup *attackers = TheAI->createGroup();
		for( VecObjectID::const_iterator id = units.begin(); id != units.end(); ++id )
			attackers->add( TheGameLogic->findObjectByID( *id ) );

		attackers->releaseWeaponLockForGroup( LOCKED_TEMPORARILY );
		attackers->groupAttackPosition( &spot.position, SHOTS_AT_AN_EMPTY_SPOT, CMD_FROM_PLAYER );
		TheAI->destroyGroup( attackers );
		return;
	}

	for( VecObjectID::const_iterator id = units.begin(); id != units.end(); ++id )
		TheGameLogic->findObjectByID( *id )->getAIUpdateInterface()->aiMoveToPosition( &spot.position, CMD_FROM_PLAYER );
}

//-------------------------------------------------------------------------------------------------
Bool FogOrder_isStillThere( FogOrderKind kind, const Object *target, const Player *player )
{
	return target != NULL && !target->isDestroyed() && !target->isEffectivelyDead() && !target->testStatus( OBJECT_STATUS_SOLD )
		&& ( kind != FOG_ORDER_ATTACK || player->getRelationship( target->getTeam() ) == ENEMIES );
}

//-------------------------------------------------------------------------------------------------
Bool FogOrder_goToEmptySpot( const GameMessage *msg, const Object *target, AIGroup *group )
{
	RememberedSpot spot;
	const FogOrderKind kind = FogOrder_kindOf( msg->getType() );
	if( !FogOrder_readSpot( msg, &spot ) || FogOrder_isStillThere( kind, target, ThePlayerList->getNthPlayer( msg->getPlayerIndex() ) ) )
		return FALSE;

	VecObjectID units;
	if( group != NULL )
	{
		const VecObjectID &members = group->getAllIDs();
		for( VecObjectID::const_iterator id = members.begin(); id != members.end(); ++id )
		{
			const Object *unit = TheGameLogic->findObjectByID( *id );
			if( unit != NULL && unit->getAIUpdateInterface() != NULL && !unit->isEffectivelyDead() && isMadeFor( kind, unit, spot.thing ) )
				units.push_back( *id );
		}
	}

	sendToSpot( kind, units, spot );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The order the player has this unit on at the building.  A unit already shooting at it has done its job when
	* it falls, and one the computer in it sent there was never the player's order. */
//-------------------------------------------------------------------------------------------------
static FogOrderKind orderAgainst( const Object *structure, Object *unit )
{
	ObjectID captured = INVALID_ID;
	if( unit->getCaptureTarget( &captured ) && captured == structure->getID() )
		return FOG_ORDER_CAPTURE;

	AIUpdateInterface *ai = unit->getAIUpdateInterface();
	const JetAIUpdate *jet = ai->getJetAIUpdate();
	if( jet != NULL )
	{
		ObjectID heldTarget = INVALID_ID;
		Coord3D heldPosition;
		const AICommandType held = jet->friend_getHeldOrder( heldTarget, heldPosition );
		if( held != AICMD_NO_COMMAND )
			return ( held == AICMD_ATTACK_OBJECT || held == AICMD_FORCE_ATTACK_OBJECT ) && heldTarget == structure->getID() ? FOG_ORDER_ATTACK : FOG_ORDER_NONE;
	}

	if( ai->getLastCommandSource() != CMD_FROM_PLAYER || ai->getGoalObject() != structure )
		return FOG_ORDER_NONE;

	switch( ai->getCurrentStateID() )
	{
		case AI_DOCK:
			return FOG_ORDER_GATHER;

		case AI_ATTACK_OBJECT:
		case AI_FORCE_ATTACK_OBJECT:
		{
			const Weapon *weapon = unit->getCurrentWeapon();
			return weapon != NULL && weapon->isWithinAttackRange( unit, structure ) ? FOG_ORDER_NONE : FOG_ORDER_ATTACK;
		}

		default:
			return FOG_ORDER_NONE;
	}
}

//-------------------------------------------------------------------------------------------------
struct UnitsUnderOrders
{
	const Object *structure;
	VecObjectID units[ FOG_ORDER_KIND_COUNT ];
};

static void sortByOrder( Object *unit, void *userData )
{
	if( unit->getAIUpdateInterface() == NULL || unit->isEffectivelyDead() )
		return;

	UnitsUnderOrders *underOrders = (UnitsUnderOrders *)userData;
	underOrders->units[ orderAgainst( underOrders->structure, unit ) ].push_back( unit->getID() );
}

//-------------------------------------------------------------------------------------------------
void FogOrder_structureGone( const Object *structure )
{
	if( !structure->isKindOf( KINDOF_STRUCTURE ) || TheGameLogic->isClearingGameData() )
		return;

	for( Int playerIndex = 0; playerIndex < ThePlayerList->getPlayerCount(); ++playerIndex )
	{
		Player *player = ThePlayerList->getNthPlayer( playerIndex );
		if( player->getPlayerType() != PLAYER_HUMAN )
			continue;

		RememberedStructure remembered;
		const Bool isRemembered = FogOrder_recall( structure, playerIndex, &remembered );
		player->getOrderQueue()->setTargetSpot( structure->getID(), isRemembered ? &remembered.spot : NULL );
		if( !isRemembered )
			continue;

		UnitsUnderOrders underOrders;
		underOrders.structure = structure;
		player->iterateObjects( sortByOrder, &underOrders );
		for( Int kind = FOG_ORDER_NONE + 1; kind < FOG_ORDER_KIND_COUNT; ++kind )
			sendToSpot( (FogOrderKind)kind, underOrders.units[ kind ], remembered.spot );
	}
}

//-------------------------------------------------------------------------------------------------
/** A map opens fogged, not black, so every neutral building on it is there to see without ever having been in
	* sight.  Unremembered, a derrick somebody took or a pile somebody emptied unseen answered an order as what it
	* had become.  Computer players go by the real thing (ActionManager) and need no memory of it. */
//-------------------------------------------------------------------------------------------------
void FogOrder_rememberOpening( void )
{
	for( Object *object = TheGameLogic->getFirstObject(); object != NULL; object = object->getNextObject() )
	{
		PartitionData *partition = object->friend_getPartitionData();
		if( partition == NULL || !object->isKindOf( KINDOF_STRUCTURE ) || object->isKindOf( KINDOF_ALWAYS_VISIBLE ) )
			continue;

		for( Int playerIndex = 0; playerIndex < ThePlayerList->getPlayerCount(); ++playerIndex )
		{
			if( ThePlayerList->getNthPlayer( playerIndex )->getPlayerType() == PLAYER_HUMAN
					&& !object->isUnknownTo( playerIndex ) && !partition->isInSightOf( playerIndex ) )
				object->rememberAsSeenBy( playerIndex );
		}
	}
}
