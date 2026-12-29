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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: HordeUpdate.cpp ////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Feb 2002
// Desc:   HordeUpdate module
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#define DEFINE_HORDEACTION_NAMES
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "Common/BitFlagsIO.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------


#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


static HordeUpdateInterface* getHUI(Object* obj)
{
	for( BehaviorModule** u = obj->getBehaviorModules(); *u; ++u )
	{
		HordeUpdateInterface* hui = (*u)->getHordeUpdateInterface();
		if( hui )
			return hui;
	}
	return NULL;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

class PartitionFilterHordeMember : public PartitionFilter
{
private:
	Object* m_obj;
	const HordeUpdateModuleData* m_data;

public:

	PartitionFilterHordeMember(Object* obj, const HordeUpdateModuleData* data) : m_obj(obj), m_data(data) { }
	
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterHordeMember"; }
#endif

	virtual Bool allow(Object *objOther)
	{
		// a corpse still sitting in the partition is not a hordesman.
		if (objOther->isEffectivelyDead())
			return false;

		// must be exact same type as us (well, maybe)
		if (m_data->m_exactMatch && m_obj->getTemplate() != objOther->getTemplate())
			return false;

		// can only horde with other horde-able things
		HordeUpdateInterface *hui = getHUI(objOther);
		if( !hui )
			return false;

		// must match the kindof flags (if any)
		if (!objOther->isKindOfMulti(m_data->m_kindof, KINDOFMASK_NONE))
			return false;

		// must be our ally (well, maybe)
		if (m_data->m_alliesOnly && m_obj->getRelationship(objOther) != ALLIES)
			return false;

		// doh
		if (m_obj->isOffMap() != objOther->isOffMap())
			return false;

		// guess it's horde-worthy!
		return true;
	}
};

//-------------------------------------------------------------------------------------------------
/** Counts the hordesmen within the horde's Radius and allows the one that completes the count, so
	* PartitionManager::getAnyObject stops there. In a crowd of thousands that is a handful of the few
	* hundred units in reach. */
class PartitionFilterCompletesHorde : public PartitionFilter
{
private:
	Object* m_obj;
	PartitionFilterHordeMember m_member;
	Real m_closeDistSqr;
	Int m_missing;

public:

	PartitionFilterCompletesHorde(Object* obj, const HordeUpdateModuleData* data) :
		m_obj(obj), m_member(obj, data), m_closeDistSqr(sqr(data->m_minDist)), m_missing(data->m_minCount - 1) { }

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterCompletesHorde"; }
#endif

	virtual Bool allow(Object *objOther)
	{
		if (ThePartitionManager->getDistanceSquared(m_obj, objOther, FROM_BOUNDINGSPHERE_3D) > m_closeDistSqr || !m_member.allow(objOther))
			return FALSE;
		--m_missing;
		return m_missing <= 0;
	}
};

//-------------------------------------------------------------------------------------------------
/** A true member of the horde near enough to rub its bonus off. */
class PartitionFilterRubsOff : public PartitionFilter
{
private:
	Object* m_obj;
	PartitionFilterHordeMember m_member;
	Real m_rubOffDistSqr;

public:

	PartitionFilterRubsOff(Object* obj, const HordeUpdateModuleData* data) :
		m_obj(obj), m_member(obj, data), m_rubOffDistSqr(sqr(data->m_rubOffRadius)) { }

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual const char* debugGetName() { return "PartitionFilterRubsOff"; }
#endif

	virtual Bool allow(Object *objOther)
	{
		if (ThePartitionManager->getDistanceSquared(m_obj, objOther, FROM_CENTER_2D) > m_rubOffDistSqr || !m_member.allow(objOther))
			return FALSE;
		return getHUI(objOther)->isTrueHordeMember();
	}
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

#define DEFAULT_UPDATE_RATE_MSEC 1000

//-------------------------------------------------------------------------------------------------
HordeUpdateModuleData::HordeUpdateModuleData() :
	m_updateRate(DurationFrames::fromRaw(DEFAULT_UPDATE_RATE_MSEC)),
  m_minCount(0),
  m_minDist(0.0f),
	m_rubOffRadius(20.0f),
	m_alliesOnly(true),
	m_exactMatch(false),
	m_allowedNationalism(TRUE),
	m_action(HORDEACTION_DEFAULT)
{
}

//-------------------------------------------------------------------------------------------------
/*static*/ void HordeUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] = 
	{
		{ "UpdateRate", SPEED_FIELD( HordeUpdateModuleData, m_updateRate ) },
		{ "KindOf", KindOfMaskType::parseFromINI, NULL, offsetof(HordeUpdateModuleData, m_kindof) },
		{ "Count", INI::parseInt, NULL, offsetof(HordeUpdateModuleData, m_minCount) },
		{ "Radius", INI::parseReal, NULL, offsetof(HordeUpdateModuleData, m_minDist) },
		{ "RubOffRadius", INI::parseReal, NULL, offsetof(HordeUpdateModuleData, m_rubOffRadius) },
		{ "AlliesOnly", INI::parseBool, NULL, offsetof(HordeUpdateModuleData, m_alliesOnly) },
		{ "ExactMatch", INI::parseBool, NULL, offsetof(HordeUpdateModuleData, m_exactMatch) },
		{ "Action", INI::parseIndexList, TheHordeActionTypeNames, offsetof(HordeUpdateModuleData, m_action) },
		{ "FlagSubObjectNames", INI::parseAsciiStringVector, NULL, offsetof(HordeUpdateModuleData, m_flagSubObjNames) },
		{ "AllowedNationalism", INI::parseBool, NULL, offsetof(HordeUpdateModuleData, m_allowedNationalism) },
		{ 0, 0, 0, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
HordeUpdate::HordeUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	m_inHorde = FALSE;
	m_hasFlag = FALSE;
	m_lastHordeRefreshFrame = TheGameLogic->getFrame();
	// Added By Sadullah Nader
	// Initializations missing and needed
	m_trueHordeMember = FALSE;
	//
	m_decalSizeSent = 0.0f;

	UnsignedInt delay = getHordeUpdateModuleData()->m_updateRate;
	setWakeFrame(getObject(), UPDATE_SLEEP(GameLogicRandomValue(1, delay)));
}

//-------------------------------------------------------------------------------------------------
HordeUpdate::~HordeUpdate()
{

}

//-------------------------------------------------------------------------------------------------
Bool HordeUpdate::isAllowedNationalism() const
{
	const HordeUpdateModuleData *data = getHordeUpdateModuleData();
	return data->m_allowedNationalism;
}

//-------------------------------------------------------------------------------------------------
/** @todo I think we should model the horde list ... so we can do all this without doing
  * all this scanning, plus we can give exactly 1 flag to the right person in the
	* center of the horde which I think would look better (CBD) 
	*
	* Redesign occurred 10/15, where the flags have been removed replaced by a teraindecal for each horde member
	* Thank You for reading, MLorenzen
*/
// ------------------------------------------------------------------------------------------------
void HordeUpdate::joinOrLeaveHorde(SimpleObjectIterator *iter, Bool join)
{
	// give/remove bonus effects
	if( m_inHorde != join )
	{
		m_inHorde = join;

		AIUpdateInterface *ai = getObject()->getAIUpdateInterface();
		if( ai )
		{
			const HordeUpdateModuleData* md = getHordeUpdateModuleData();
			ai->evaluateMoraleBonus( m_inHorde, md->m_allowedNationalism, md->m_action );
		}
		else
			DEBUG_CRASH(( "HordeUpdate::joinOrLeaveHorde - We (%s) must have an AI to benefit from horde\n",
										getObject()->getTemplate()->getName().str() ));
	}
}

//-------------------------------------------------------------------------------------------------
void HordeUpdate::showHideFlag(Bool show)
{
	const HordeUpdateModuleData* d = getHordeUpdateModuleData();
	if (!d->m_flagSubObjNames.empty())
	{
		Drawable* draw = getObject()->getDrawable();
		Object *obj = getObject();
		if (draw && obj)
		{
			for (std::vector<AsciiString>::const_iterator it = d->m_flagSubObjNames.begin(); it != d->m_flagSubObjNames.end(); ++it)
				draw->showSubObject(*it, show);
			draw->updateSubObjects();
		}
	}
}

//-------------------------------------------------------------------------------------------------
/**
	this is called whenever a drawable is bound to the object. 
	drawable is NOT guaranteed to be non-null.
*/
void HordeUpdate::onDrawableBoundToObject()
{
	/////////////showHideFlag(m_hasFlag);
	showHideFlag(FALSE);//hide the flag
	// a new Drawable has its draw modules' default decal size: hand ours over again on the next update
	m_decalSizeSent = 0.0f;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime HordeUpdate::update( void )
{


	//This code handles decals and ONLY decals!
	Object *obj = getObject();

	if ( ! obj )
		return UPDATE_SLEEP_FOREVER;

	const HordeUpdateModuleData *md = getHordeUpdateModuleData();

	Bool wasInHorde = m_inHorde;

	// This is a sticky situation, where refreshing the model state (like from default to damaged, for example)
	// will rebuild the terraindecal and set its size to the default size.... since Vehicles have a special size,
	// we want to keep it fresh, here, but not do the horde-ing test every frame...
	Bool isInfantry = ( obj->isKindOf(KINDOF_INFANTRY) );
	if ( isInfantry || (TheGameLogic->getFrame() > m_lastHordeRefreshFrame + md->m_updateRate) )
	{
		m_lastHordeRefreshFrame = TheGameLogic->getFrame();
		
		// RubOffRadius reaches further than Radius (150 against 75 on the Battlemaster), but the
		// honorary-member test below only ever saw the units inside Radius, so a tank that close to a
		// true member never got the horde. Walk the larger of the two, count only inside Radius.
		const Real scanRadius = max( md->m_minDist, md->m_rubOffRadius );
		PartitionFilterCompletesHorde completesHorde(getObject(), md);
		PartitionFilter *completesHordeFilters[] = { &completesHorde, NULL };
		m_trueHordeMember = md->m_minCount <= 1 ||
			ThePartitionManager->getAnyObject(getObject(), scanRadius, FROM_BOUNDINGSPHERE_3D, completesHordeFilters, PLAYERMASK_ALL, TRUE) != NULL;

		PartitionFilterRubsOff rubsOff(getObject(), md);
		PartitionFilter *rubsOffFilters[] = { &rubsOff, NULL };
		m_inHorde = m_trueHordeMember ||
			ThePartitionManager->getAnyObject(getObject(), scanRadius, FROM_BOUNDINGSPHERE_3D, rubsOffFilters, PLAYERMASK_ALL, TRUE) != NULL;
		// a horde nobody near is a member of yet has just come together
		if (!wasInHorde && m_trueHordeMember &&
				ThePartitionManager->getAnyObject(obj, scanRadius, FROM_BOUNDINGSPHERE_3D, rubsOffFilters, PLAYERMASK_ALL, TRUE) == NULL)
			FXList::doMoment(SkinMoment::GATHERED, obj);

		AIUpdateInterface *ai = getObject()->getAIUpdateInterface();
		if( ai )
			ai->evaluateMoraleBonus( m_inHorde, md->m_allowedNationalism, md->m_action );

	}



	


	// This is a sticky situation, where refreshing the model state (like from default to damaged, for example)
	// will rebuild the terraindecal and set its size to the default size.... since Vehicles have a special size,
	// we want to keep it fresh, here, but not do the horde-ing test every frame...
	// This is a weak solution, in that It causes this update to fight the defualt behavior of the modelstate methods,
	// But in the interest of not breaking the modelstate changing logic for five hundred other units a week before golden, 
	// this is my solution... If anyone gets this note on the next project... please please please, fix the resetting of the
	// shadows/terraindecals in W3DModelDraw. THanks, ML

	Drawable* draw = getObject()->getDrawable();
	if ( draw && ! obj->isEffectivelyDead() )
	{
		if( TheGameLogic->getDrawIconUI() )
		{
			if(m_inHorde && !obj->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )// this not is a ride-on for overlord
			{
				
				TerrainDecalType nuType;// uninitialized

				if ( isInfantry )
				{
					if( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM ) == TRUE )
          {
            if ( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM ) == TRUE )
  						nuType = ( TERRAIN_DECAL_HORDE_WITH_FANATICISM_UPGRADE );
            else
  						nuType = ( TERRAIN_DECAL_HORDE_WITH_NATIONALISM_UPGRADE );
          }
					else
						nuType =(TERRAIN_DECAL_HORDE);

					if (nuType != draw->getTerrainDecalType())
						draw->setTerrainDecal(nuType);
				}
				else
				{
					// once is enough: W3DModelDraw keeps the size and puts it back on every decal it rebuilds
					Real size = 3.5f * obj->getGeometryInfo().getMajorRadius();
					if( size != m_decalSizeSent )
					{
						draw->setTerrainDecalSize( size, size );
						m_decalSizeSent = size;
					}

					if( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_NATIONALISM ) == TRUE )
          {
            if ( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_FANATICISM ) == TRUE )
  						nuType = ( TERRAIN_DECAL_HORDE_WITH_FANATICISM_UPGRADE );
            else
  						nuType = ( TERRAIN_DECAL_HORDE_WITH_NATIONALISM_UPGRADE );
          }
					else
						nuType = (TERRAIN_DECAL_HORDE_VEHICLE);

					if (nuType != draw->getTerrainDecalType())
						draw->setTerrainDecal(nuType);
				}
			}


		}
		else
		{
			//Scripts have disabled icons so don't draw these!
			draw->setTerrainDecal( TERRAIN_DECAL_NONE );
		}

		if ( ! wasInHorde && m_inHorde  )
				draw->setTerrainDecalFadeTarget(1.0f, ConvertRetailPerFrameRate(0.03f));
		else if ( wasInHorde && ! m_inHorde )
				draw->setTerrainDecalFadeTarget(0.0f, ConvertRetailPerFrameRate(-0.03f));
	}


	if( isInfantry )
		return UPDATE_SLEEP(md->m_updateRate);

	/* A vehicle used to run every frame only to hand its decal size to the Drawable again, which the
		 model state's rebuild of the decal had reset; W3DModelDraw now keeps it.  Everything else here
		 changes only on a horde refresh or when a script turns the icon UI over (wakeVehiclesForIconUI),
		 so it sleeps to the first frame the refresh test above passes, the frame it ran on before.  The
		 sleepy key holds the order of the frame's modules, so the refresh runs where it did: 2000
		 BattleMasters were 2.2 ms of every tick for nothing. */
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt nextRefresh = m_lastHordeRefreshFrame + md->m_updateRate + 1;
	return UPDATE_SLEEP( nextRefresh > now ? nextRefresh - now : 1 );

}

//-------------------------------------------------------------------------------------------------
void HordeUpdate::wakeVehiclesForIconUI()
{
	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		if( obj->isKindOf( KINDOF_INFANTRY ) )
			continue;
		for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		{
			HordeUpdateInterface *hui = (*m)->getHordeUpdateInterface();
			if( hui != NULL )
				static_cast<HordeUpdate *>( hui )->wakeExactly();
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void HordeUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: m_trueHordeMember and m_lastHordeRefreshFrame, which neighbours read for the rub-off test */
// ------------------------------------------------------------------------------------------------
void HordeUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// in horder
	xfer->xferBool( &m_inHorde );

	// has flag
	xfer->xferBool( &m_hasFlag );

	if( version >= 2 )
	{
		xfer->xferBool( &m_trueHordeMember );
		xfer->xferUnsignedInt( &m_lastHordeRefreshFrame );
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void HordeUpdate::loadPostProcess( void )
{

	// extend base class
	UpdateModule::loadPostProcess();

}  // end loadPostProcess
