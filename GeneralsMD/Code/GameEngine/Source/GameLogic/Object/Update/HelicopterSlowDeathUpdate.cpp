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

// FILE: HelicopterSlowDeathBehavior.cpp ////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   Helicoptor slow deaths
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/EjectPilotDie.h"
#include "GameLogic/Module/HelicopterSlowDeathUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// Helicopter slow death update module data ///////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////


#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
HelicopterSlowDeathBehaviorModuleData::HelicopterSlowDeathBehaviorModuleData( void )
{
	//Added By Sadullah Nader
	//Initializations missing and needed
	m_attachParticleBone.clear();
	m_bladeBone.clear();
	m_bladeObjectName.clear();
	m_finalRubbleObject.clear();
	//

	m_spiralOrbitTurnRate.setRaw( 0.0f );
	m_spiralOrbitForwardSpeed.setRaw( 0.0f );
	m_spiralOrbitForwardSpeedDamping.setRaw( 1.0f );  // no damping
	m_minSelfSpin.setRaw( 0.0f );
	m_maxSelfSpin.setRaw( 0.0f );
	m_selfSpinUpdateDelay.setRaw( 0.0f );
	m_selfSpinUpdateAmount = 0.0f;
	m_fallHowFast = 0.0f;
	m_minBladeFlyOffDelay.setRaw( 0.0f );
	m_maxBladeFlyOffDelay.setRaw( 0.0f );

	m_attachParticleSystem = NULL;
	m_attachParticleLoc.x = 0.0f;
	m_attachParticleLoc.y = 0.0f;
	m_attachParticleLoc.z = 0.0f;
	m_oclEjectPilot = NULL;
	m_fxBlade = NULL;
	m_oclBlade = NULL;
	m_fxHitGround = NULL;
	m_oclHitGround = NULL;
	m_fxFinalBlowUp = NULL;
	m_oclFinalBlowUp = NULL;
	m_delayFromGroundToFinalDeath.setRaw( 0 );
	m_maxBraking.setRaw( 39999596.0f );	// dist/sec^2: 99999.0f a frame^2 at the native speed
	m_momentumDriftShare = 0.6f;

}  // end HelicopterSlowDeathBehaviorModuleData

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/*static*/ void HelicopterSlowDeathBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p ) 
{
  SlowDeathBehaviorModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] = 
	{
		{ "SpiralOrbitTurnRate",	SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitTurnRate ) },
		{ "SpiralOrbitForwardSpeed", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitForwardSpeed ) },
		{ "SpiralOrbitForwardSpeedDamping", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_spiralOrbitForwardSpeedDamping ) },
		{ "MinSelfSpin", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_minSelfSpin ) },
		{ "MaxSelfSpin", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_maxSelfSpin ) },
		{ "SelfSpinUpdateDelay", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_selfSpinUpdateDelay ) },
		{ "SelfSpinUpdateAmount", INI::parseAngleReal, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_selfSpinUpdateAmount ) },
		{ "FallHowFast", INI::parsePercentToReal, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_fallHowFast ) },
		{ "MinBladeFlyOffDelay", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_minBladeFlyOffDelay ) },
		{ "MaxBladeFlyOffDelay", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_maxBladeFlyOffDelay ) },
		{ "AttachParticle", INI::parseParticleSystemTemplate, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_attachParticleSystem ) },
		{ "AttachParticleBone", INI::parseAsciiString, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_attachParticleBone ) },
		{ "AttachParticleLoc", INI::parseCoord3D, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_attachParticleLoc ) },
		{ "BladeObjectName", INI::parseAsciiString, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_bladeObjectName ) },
		{ "BladeBoneName", INI::parseAsciiString, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_bladeBone ) },
		{ "OCLEjectPilot", INI::parseObjectCreationList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_oclEjectPilot ) },
		{ "FXBlade", INI::parseFXList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_fxBlade ) },
		{ "OCLBlade", INI::parseObjectCreationList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_oclBlade ) },
		{ "FXHitGround", INI::parseFXList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_fxHitGround ) },
		{ "OCLHitGround", INI::parseObjectCreationList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_oclHitGround ) },
		{ "FXFinalBlowUp", INI::parseFXList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_fxFinalBlowUp ) },
		{ "OCLFinalBlowUp", INI::parseObjectCreationList, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_oclFinalBlowUp ) },
		{ "DelayFromGroundToFinalDeath", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_delayFromGroundToFinalDeath ) },
		{ "FinalRubbleObject", INI::parseAsciiString, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_finalRubbleObject ) },
		{ "SoundDeathLoop", INI::parseAudioEventRTS, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_deathSound) },
		{ "MaxBraking", SPEED_FIELD( HelicopterSlowDeathBehaviorModuleData, m_maxBraking ) },
		{ "DeathMomentumDriftShare", INI::parsePercentToReal, NULL, offsetof( HelicopterSlowDeathBehaviorModuleData, m_momentumDriftShare) },

		{ 0, 0, 0, 0 }

	};

  p.add(dataFieldParse);

}  // end buildFieldParse

///////////////////////////////////////////////////////////////////////////////////////////////////
// Helicopter slow death update ///////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//
// we use these to guide the direction of the circular orbit, as well as the direction the
// object self spins
//
#define ORBIT_DIRECTION_LEFT  ( 1.0f)
#define ORBIT_DIRECTION_RIGHT (-1.0f)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
HelicopterSlowDeathBehavior::HelicopterSlowDeathBehavior( Thing *thing, const ModuleData *moduleData )
													: SlowDeathBehavior( thing, moduleData )
{

	m_orbitDirection = ORBIT_DIRECTION_LEFT;
	m_forwardAngle = 0.0f;
	m_forwardSpeed = 0.0f;
	m_selfSpin = 0.0f;
	m_selfSpinTowardsMax = FALSE;
	m_lastSelfSpinUpdateFrame = 0;
	m_bladeFlyOffFrame = 0;
	m_hitGroundFrame = 0;
	m_driftX = 0.0f;
	m_driftY = 0.0f;

}  // end HelicopterSlowDeathBehavior

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
HelicopterSlowDeathBehavior::~HelicopterSlowDeathBehavior( void )
{

}  // end ~HelicopterSlowDeathBehavior

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void HelicopterSlowDeathBehavior::beginSlowDeath( const DamageInfo *damageInfo )
{

	// extending functionality
	SlowDeathBehavior::beginSlowDeath( damageInfo );

	// stop the current movement sound
	if (getObject()->getDrawable()) 
	{
		getObject()->getDrawable()->stopAmbientSound();
	}

	// get the module data
	const HelicopterSlowDeathBehaviorModuleData *modData = getHelicopterSlowDeathBehaviorModuleData();

	m_deathSound = modData->m_deathSound;
	
	if (m_deathSound.getEventName().isEmpty() == false)
	{
		m_deathSound.setObjectID(getObject()->getID());
		m_deathSound.setPlayingHandle(TheAudio->addAudioEvent(&m_deathSound));
	}


	// pick a frame we will fly the blade off at
	m_bladeFlyOffFrame = GameLogicRandomValueReal( modData->m_minBladeFlyOffDelay,
																								 modData->m_maxBladeFlyOffDelay );

	// for now, make it always fall to the left
	m_orbitDirection = ORBIT_DIRECTION_LEFT;

	//
	// record the current forward angle of the object to be the start angle of our downward
	// spin circle angle
	//
	m_forwardAngle = getObject()->getOrientation();

	// set or forward speed in the spiral orbit speed to that specified.  It is a force pushed every
	// frame, so per frame squared: the velocity parse covers one of the two frames.
	m_forwardSpeed = ConvertRetailPerFrameRate( modData->m_spiralOrbitForwardSpeed );

	// start our self spinning at the min self spin rate
	m_selfSpin = modData->m_minSelfSpin;
	
	// we will start off changing the self spin towards the MaxSelfSpin
	m_selfSpinTowardsMax = TRUE;

	/* A helicopter shot at speed used to brake to a hover at MaxBraking within half a second and
		 spiral down nearly where it was hit, as if it had been hovering. Its speed is taken off the
		 physics here, so the spiral starts from rest exactly as it always did, and carried instead as
		 a drift that moves the whole spiral along - its own speed plus a push away from the shot,
		 steady all the way down, since nothing in the fall takes it off. The rotor that held it up
		 has failed, so only DeathMomentumDriftShare of that (60%) carries on: kept whole, a Comanche
		 shot at full speed came down 630 on from the hit. A hovering one only gets the push.
		 DeathMomentum = No keeps EA's. */
	PhysicsBehavior *deathPhysics = getObject()->getPhysics();

	// physics deletes a vehicle that falls onto a building, which took the wreck with no blast and no
	// hull; it comes down on the roof instead and crashes there (update)
	if( deathPhysics )
		deathPhysics->setNoStructureCrash( TRUE );

	if( modData->m_deathMomentum && deathPhysics )
	{
		const Coord3D *vel = deathPhysics->getVelocity();
		m_driftX = vel->x;
		m_driftY = vel->y;
		Real hitX, hitY;
		if( calcHitDirection( getObject(), damageInfo, hitX, hitY ) )
		{
			m_driftX += hitX * modData->m_momentumPushSpeed;
			m_driftY += hitY * modData->m_momentumPushSpeed;
		}
		m_driftX *= modData->m_momentumDriftShare;
		m_driftY *= modData->m_momentumDriftShare;
		Coord3D stop;
		stop.x = -vel->x;
		stop.y = -vel->y;
		stop.z = 0.0f;
		deathPhysics->addVelocityTo( &stop );
	}

	// the fall of the helicopter
	if( !getObject()->getAIUpdateInterface() )
	{
		return;
	}
	// a mod helicopter can die with no locomotor chosen (its set names none for the current
	// condition); nothing holds it up then, so it drops on plain gravity and the spiral still runs
	Locomotor *locomotor = getObject()->getAIUpdateInterface()->getCurLocomotor();
	if( locomotor )
	{
		locomotor->setMaxLift( -TheGlobalData->m_gravity * (1.0f - modData->m_fallHowFast) );
		locomotor->setMaxBraking( modData->m_maxBraking );
	}

	// attach particle system to bone if present
	if( modData->m_attachParticleSystem )
	{
		ParticleSystem *pSys = TheParticleSystemManager->createParticleSystemOf( modData->m_attachParticleSystem, getObject() );
		if( pSys )
		{
			
			// where do the offset attachment to
			if( modData->m_attachParticleBone.isEmpty() == FALSE )
			{
				Drawable *draw = getObject()->getDrawable();

				if( draw )
				{
					Coord3D pos;

					if( draw->getPristineBonePositions( modData->m_attachParticleBone.str(), 0, &pos, NULL, 1 ) )
						pSys->setPosition( &pos );

				}  // end if

			}  // end if
			else
			{

				// use location coord specified ... it will be zero if not given which is center of obj anyway
				pSys->setPosition( &modData->m_attachParticleLoc );

			}  // end else

			// attach the particle system to the object
			pSys->attachToObject( getObject() );

		}  // end if

	}  // end if



}  // end beginSlowDeath




//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime HelicopterSlowDeathBehavior::update( void )
{
/// @todo srj use SLEEPY_UPDATE here
	// call the base class cause we're extending functionality
	SlowDeathBehavior::update();

	// get out of here if we're not activated yet
	if( isSlowDeathActivated() == FALSE )
		return UPDATE_SLEEP_NONE;

	// get the module data
	const HelicopterSlowDeathBehaviorModuleData *modData = getHelicopterSlowDeathBehaviorModuleData();

	// get the helicopter for easy access in here
	Object *copter = getObject();

	// update self spin and orbit if we haven't hit the ground yet
	if( m_hitGroundFrame == 0 )
	{

		//
		// change the angle of the helicoptor based on the spiral rate for the turning on the
		// large downward spin circle
		//

		//copter->setOrientation( copter->getOrientation() + m_selfSpin * m_orbitDirection );

		Matrix3D xfrm = *copter->getTransformMatrix();
		xfrm.In_Place_Pre_Rotate_Z(m_selfSpin * m_orbitDirection);
		copter->setTransformMatrix( &xfrm );

		/* With the tail rotor gone the main one winds the body up, from MinSelfSpin to MaxSelfSpin,
			 and nothing slows it down again before the ground does.  EA's swung back and forth between
			 the two.  Once the blades are off there is nothing left to wind it up either, and it keeps
			 the spin it has. */
		const Bool keepsBlades = modData->m_maxBladeFlyOffDelay <= 0.0f;		// a mod's that names no delay
		const Bool hasBlades = keepsBlades || m_bladeFlyOffFrame > 0;
		if( hasBlades && modData->m_selfSpinUpdateDelay &&
				TheGameLogic->getFrame() - m_lastSelfSpinUpdateFrame > modData->m_selfSpinUpdateDelay )
		{
			m_selfSpin = min( m_selfSpin + modData->m_selfSpinUpdateAmount / LOGICFRAMES_PER_GAME_SECOND, (Real)modData->m_maxSelfSpin );
			m_lastSelfSpinUpdateFrame = TheGameLogic->getFrame();
		}

		/* And no blades hold it up or push it round its spiral: it goes on the way it was moving and
			 drops, the lift gone over the next half second.  FallHowFast alone, 8 to 12% of gravity, let
			 it down as gently without its rotor as with it. */
		if( !hasBlades )
		{
			const Real BARE_FALL_FRACTION = 0.5f;		// of gravity, what JetSlowDeathBehavior gives a dead plane at least
			const Real LIFT_KEPT = ConvertRetailPerFrameFactor( 0.85f );
			m_forwardSpeed = 0.0f;
			AIUpdateInterface *ai = copter->getAIUpdateInterface();
			Locomotor *locomotor = ai ? ai->getCurLocomotor() : NULL;
			if( locomotor )
			{
				const Real bareLift = -TheGlobalData->m_gravity * ( 1.0f - max( BARE_FALL_FRACTION, modData->m_fallHowFast ) );
				const Real lift = locomotor->getMaxLift( copter->getBodyModule()->getDamageState() );
				locomotor->setMaxLift( bareLift + ( lift - bareLift ) * LIFT_KEPT );
			}
		}

		// get the physics update module
		PhysicsBehavior *physics = copter->getPhysics();
		DEBUG_ASSERTCRASH( physics, ("HelicopterSlowDeathBehavior: object '%s' does not have a physics module\n", 
																 copter->getTemplate()->getName().str()) );

		//
		// apply a force to the helicopter pushing it in a forward motion	according to the
		// forward angle & speed we are keeping track of to make our downward circle (that forward angle
		// is *NOT* the angle the object is facing
		//
		Coord3D force;
		force.x = DOUBLE_TO_REAL( Cos( m_forwardAngle ) ) * m_forwardSpeed;
		force.y = DOUBLE_TO_REAL( Sin( m_forwardAngle ) ) * m_forwardSpeed;
		force.z = 0.0f;
		physics->applyMotiveForce( &force );

		// update our forward angle for travelling along the large spiral downward circle
		m_forwardAngle += (modData->m_spiralOrbitTurnRate * m_orbitDirection);

		// adjust our forward spiral orbit by the damping factor specified
		m_forwardSpeed *= modData->m_spiralOrbitForwardSpeedDamping;

		// the drift carries the whole spiral along the way it was flying, undiminished until it lands
		if( m_driftX != 0.0f || m_driftY != 0.0f )
		{
			Coord3D drifted = *copter->getPosition();
			drifted.x += m_driftX;
			drifted.y += m_driftY;

			// moved by hand, so physics does not keep it out of a building: a wall in its way, below the
			// roof, ends the drift, and the fall goes on beside it
			Real roofZ = 0.0f;
			if( findStructureUnder( copter, drifted, roofZ ) != NULL && !isOverRoof( copter, drifted, roofZ ) )
			{
				m_driftX = 0.0f;
				m_driftY = 0.0f;
				drifted = *copter->getPosition();
			}

			// nor on the map or out of a hillside: it stops at the map's edge, and rising ground in its
			// way is where it comes down
			Region3D extent;
			TheTerrainLogic->getExtent( &extent );
			if( drifted.x < extent.lo.x || drifted.x > extent.hi.x || drifted.y < extent.lo.y || drifted.y > extent.hi.y )
			{
				drifted.x = min( max( drifted.x, extent.lo.x ), extent.hi.x );
				drifted.y = min( max( drifted.y, extent.lo.y ), extent.hi.y );
				m_driftX = 0.0f;
				m_driftY = 0.0f;
			}
			const Real groundZ = TheTerrainLogic->getLayerHeight( drifted.x, drifted.y, copter->getLayer() );
			if( drifted.z < groundZ )
			{
				drifted.z = groundZ;
				m_driftX = 0.0f;
				m_driftY = 0.0f;
			}
			copter->setPosition( &drifted );
		}

		// is it time to have the blade fly off
		if( m_bladeFlyOffFrame > 0 )
		{
			// decrement count
			m_bladeFlyOffFrame--;
			if( m_bladeFlyOffFrame <= 0 )
			{
				Coord3D bladePos = *copter->getPosition();

				// get the blade position from the bone in the model
				Drawable *draw = copter->getDrawable();
				if( draw )
				{

					draw->getPristineBonePositions( modData->m_bladeBone.str(), 0, &bladePos, NULL, 1 );
					draw->convertBonePosToWorldPos( &bladePos, NULL, &bladePos, NULL );

				}  // end if
		
				// create the blades flying through the air
	//			const ObjectCreationList *ocl = TheObjectCreationListStore->findObjectCreationList( "OCL_ComancheBlades" );
	//			ObjectCreationList::create( ocl, &bladePos );
		
				// run the fx at the blade position
				FXList::doFXPos( modData->m_fxBlade, &bladePos );
				ObjectCreationList::create( modData->m_oclBlade, copter, &bladePos, NULL, INVALID_ANGLE );

				//				
				// if we have (potentially) a pilot ejection, do it here.
				// note that we call EjectPilotDie::ejectPilot() rather than ObjectCreationList::create(),
				// because the former makes the right sounds, and also constrains to veteran-or-better status.
				//
				if( modData->m_oclEjectPilot && copter->getVeterancyLevel() > LEVEL_REGULAR )
					EjectPilotDie::ejectPilot( modData->m_oclEjectPilot, copter, NULL );

			}  // end if

		}  // endif

	}  // end if, not on ground



	Bool hitATree = FALSE;
	// Here we want to make sure we crash if we collide with a tree on the way down
	PhysicsBehavior *phys = copter->getPhysics();
	if ( m_hitGroundFrame == 0 && phys )
	{
		ObjectID treeID = phys->getLastCollidee();
		Object *tree = TheGameLogic->findObjectByID( treeID );
		if ( tree )
		{
			if (tree->isKindOf( KINDOF_SHRUBBERY ) )
			hitATree = TRUE;
		}
	}



	// when we hit the ground
	const Coord3D *pos = copter->getPosition();
	if (m_hitGroundFrame == 0)
	{
		// srj sez: if we haven't yet hit the ground, adjust our layer properly so we crash on bridges
		Coord3D tmpPt = *pos;
		tmpPt.z = 99999.0f;
		PathfindLayerEnum newLayer = TheTerrainLogic->getHighestLayerForDestination(&tmpPt);
		copter->setLayer(newLayer);

		Real ground = TheTerrainLogic->getLayerHeight( tmpPt.x, tmpPt.y, newLayer );

		// a roof under it is ground too: the crash and the hull happen up there
		Real roofZ = 0.0f;
		Object *roof = findStructureUnder( copter, *pos, roofZ );
		if( roof != NULL && !( roofZ > ground && isOverRoof( copter, *pos, roofZ ) && pos->z <= roofZ + 1.0f ) )
			roof = NULL;

		if (pos->z <= ground + 1.0f || hitATree || roof != NULL )
		{

			// mark the frame we hit the ground on
			m_hitGroundFrame = TheGameLogic->getFrame();

			// down on a building, it takes the damage physics would have dealt it, and nothing ploughs
			// on from there: the plough below follows the terrain, under the roof
			if( roof != NULL )
			{
				crashIntoStructure( copter, roof );
				m_driftX = 0.0f;
				m_driftY = 0.0f;
			}

			// A copter down before its blades flew off never reached the ejection above, which only
			// runs in the air: a veteran Comanche shot down low lost its pilot (upstream #175).
			if( m_bladeFlyOffFrame > 0 )
			{
				m_bladeFlyOffFrame = 0;
				if( modData->m_oclEjectPilot && copter->getVeterancyLevel() > LEVEL_REGULAR )
					EjectPilotDie::ejectPilot( modData->m_oclEjectPilot, copter, NULL );
			}

			// make hit ground effect
			FXList::doFXObj( modData->m_fxHitGround, copter );
			ObjectCreationList::create( modData->m_oclHitGround, copter, NULL );

			// and the dust and shake of how hard it hit: its fall and spiral, and the drift it carried
			PhysicsBehavior *impactPhysics = copter->getPhysics();
			if( impactPhysics )
			{
				const Coord3D *impactVel = impactPhysics->getVelocity();
				const Real ix = impactVel->x + m_driftX;
				const Real iy = impactVel->y + m_driftY;
				doImpactFX( copter, sqrtf( ix * ix + iy * iy + impactVel->z * impactVel->z ) );
			}

			// hold the copter in place now; what is left of its drift ploughs it on along the ground below
			copter->setDisabled( DISABLED_HELD );

			// special damage state ... has the blades no on anymore
			Drawable *draw = copter->getDrawable();
			if( draw )
				draw->setModelConditionState( MODELCONDITION_SPECIAL_DAMAGED );

			// Stop the sound from playing.
			TheAudio->removeAudioEvent(m_deathSound.getPlayingHandle());

		}  // end if
	}

	/* Down, a wreck that came in fast ploughs on along the ground a little and stops, rather than
		 stopping dead where it touched: the drift, held to the ground, losing a fifth of itself every
		 retail frame - about 11 more for a Comanche shot down at full speed. It stops at the map's edge
		 and at ground that climbs more than a little in its way. */
	else if( m_driftX != 0.0f || m_driftY != 0.0f )
	{
		Coord3D ploughed = *copter->getPosition();
		ploughed.x += m_driftX;
		ploughed.y += m_driftY;
		Region3D extent;
		TheTerrainLogic->getExtent( &extent );
		const Real groundZ = TheTerrainLogic->getLayerHeight( ploughed.x, ploughed.y, copter->getLayer() );
		const Real MAX_CLIMB = 2.0f;
		Real roofZ = 0.0f;
		// held, so physics no longer keeps it out of a building: a wall stops it as rising ground does
		if( ploughed.x < extent.lo.x || ploughed.x > extent.hi.x || ploughed.y < extent.lo.y || ploughed.y > extent.hi.y ||
				groundZ > copter->getPosition()->z + MAX_CLIMB || findStructureUnder( copter, ploughed, roofZ ) != NULL )
		{
			m_driftX = 0.0f;
			m_driftY = 0.0f;
		}
		else
		{
			ploughed.z = groundZ;
			copter->setPosition( &ploughed );
			const Real PLOUGH_DECAY = ConvertRetailPerFrameFactor( 0.8f );
			const Real STOPPED = ConvertVelocityInSecsToFrames( 1.0f );
			m_driftX *= PLOUGH_DECAY;
			m_driftY *= PLOUGH_DECAY;
			if( fabs( m_driftX ) < STOPPED && fabs( m_driftY ) < STOPPED )
			{
				m_driftX = 0.0f;
				m_driftY = 0.0f;
			}
		}
	}

	// if we're on the ground, see if it's time for our final boom
	if( m_hitGroundFrame && 
			TheGameLogic->getFrame() - m_hitGroundFrame > modData->m_delayFromGroundToFinalDeath )
	{

		// make effect
		FXList::doFXObj( modData->m_fxFinalBlowUp, copter );
		ObjectCreationList::create( modData->m_oclFinalBlowUp, copter, NULL );

		// we are now all done, destroy us and make a rubble shell copter
		const ThingTemplate* ttn = TheThingFactory->findTemplate(modData->m_finalRubbleObject);
		Object *rubble = TheThingFactory->newObject( ttn, copter->getTeam() );
		if( rubble )
		{

			rubble->setTransformMatrix( copter->getTransformMatrix() );

			/* The hull is new, and new in the fog it would be hidden at once while the wreck it replaces
				 was still in sight under the client's grace for the dead: carried on by its momentum, a
				 helicopter came down out where only its air sight had kept it seen, and the hull never
				 appeared. A wreck still on the screen as it blows hands the hull that grace, counted from
				 the blast. After the tick, on the client: the wreck's drawable lasts until the tick's
				 effects have run. */
			Drawable *wreckDraw = copter->getDrawable();
			if( wreckDraw )
			{
				const ObjectID rubbleID = rubble->getID();
				LogicThread::callAfterTick( [wreckDraw, rubbleID]() {
					Object *hull = TheGameLogic->findObjectByID( rubbleID );
					if( hull == NULL || hull->getDrawable() == NULL )
						return;
					hull->getDrawable()->lieAs( wreckDraw );
					if( !wreckDraw->getFullyObscuredByShroud() )
						hull->getDrawable()->setShroudClearFrame( TheGameLogic->getFrame() );
				} );
			}

		}  // end if

		// destroy the copter finally
		TheGameLogic->destroyObject( copter );

	}  // end if

	return UPDATE_SLEEP_NONE;

}  // end update

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void HelicopterSlowDeathBehavior::crc( Xfer *xfer )
{

	// extend base class
	SlowDeathBehavior::crc( xfer );

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: the drift the wreck carries on with */
// ------------------------------------------------------------------------------------------------
void HelicopterSlowDeathBehavior::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	SlowDeathBehavior::xfer( xfer );

	// orbit direction
	xfer->xferInt( &m_orbitDirection );

	// forward angle
	xfer->xferReal( &m_forwardAngle );

	// forward speed
	xfer->xferReal( &m_forwardSpeed );

	// self spin
	xfer->xferReal( &m_selfSpin );

	// self sping towards max
	xfer->xferBool( &m_selfSpinTowardsMax );

	// last self spin update frame
	xfer->xferUnsignedInt( &m_lastSelfSpinUpdateFrame );

	// blade fly off frame
	xfer->xferUnsignedInt( &m_bladeFlyOffFrame );

	// hit ground frame
	xfer->xferUnsignedInt( &m_hitGroundFrame );

	// the drift; an older save has none, and its wreck falls as it did then
	if( version >= 2 )
	{
		xfer->xferReal( &m_driftX );
		xfer->xferReal( &m_driftY );
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void HelicopterSlowDeathBehavior::loadPostProcess( void )
{

	// extend base class
	SlowDeathBehavior::loadPostProcess();

	// the death loop plays from the start of the spiral until the ground; a save carries neither the
	// event nor its handle, so a copter loaded mid-spiral fell in silence
	if( isSlowDeathActivated() && m_hitGroundFrame == 0 )
	{
		m_deathSound = getHelicopterSlowDeathBehaviorModuleData()->m_deathSound;
		if( m_deathSound.getEventName().isEmpty() == false )
		{
			m_deathSound.setObjectID( getObject()->getID() );
			m_deathSound.setPlayingHandle( TheAudio->addAudioEvent( &m_deathSound ) );
		}
	}

}  // end loadPostProcess
