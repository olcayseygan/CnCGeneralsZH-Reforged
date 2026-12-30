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

// Drawable.cpp ///////////////////////////////////////////////////////////////////////////////////
// "Drawables" - graphical GameClient entities bound to GameLogic objects
// Author: Michael S. Booth, March 2001
///////////////////////////////////////////////////////////////////////////////////////////////////
  
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"

#include "Common/AudioEventInfo.h"
#include "Common/LogicThread.h"
#include "Common/LatchRestore.h"
#include "Common/DynamicAudioEventInfo.h"
#include "Common/AudioSettings.h"
#include "Common/BitFlagsIO.h"
#include "Common/BuildAssistant.h"
#include "Common/ClientUpdateModule.h"
#include "Common/DrawModule.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GameLOD.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "Common/ModuleFactory.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Prefetch.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"		// for logic frame count
#include "GameLogic/DirectStrikeDirector.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SpecialPowerModule.h"

#include <algorithm>
#include <chrono>
#include <map>
#include "Common/SpecialPower.h"
		// countdown text over a building
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/obbox.h"

#include "GameClient/CinemaDirector.h"
#include "GameClient/AircraftCrash.h"
#include "GameClient/AircraftEffects.h"
#include "GameClient/Anim2D.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/DrawGroupInfo.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Image.h"
#include "GameClient/KeptWreck.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shadow.h"
#include "GameClient/TankSkin.h"
#include "GameClient/GameText.h"
#include "GameLogic/DayNightCycle.h"

//#define KRIS_BRUTAL_HACK_FOR_AIRCRAFT_CARRIER_DEBUGGING 
#ifdef KRIS_BRUTAL_HACK_FOR_AIRCRAFT_CARRIER_DEBUGGING
	#include "GameLogic/Module/ParkingPlaceBehavior.h"
#endif

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

#define VERY_TRANSPARENT_MATERIAL_PASS_OPACITY (0.001f)
#define MATERIAL_PASS_OPACITY_FADE_SCALAR (0.8f)

// m_stealthFade runs straight at these, on the picture's clock, and the shader's front gives it its
// shape: into stealth (glass or heat coming) a little slow so the ripple reads, out of it quick,
// since a unit coming out is usually firing.  Not the detector pulse's scalar above.
#define STEALTH_FADE_IN_SECONDS (0.6f)
#define STEALTH_FADE_OUT_SECONDS (0.3f)
// How long a detected enemy's heat holds once the logic hides it again, bridging a detector's
// sweeps (Drawable::draw).
#define STEALTH_HEAT_GRACE_SECONDS (0.3f)
// An enemy going into its cloak fades out only when it was on the screen in plain sight at least this
// long up to a moment ago; one that spawns cloaked, drawn a frame or two first, still hides at once.
#define STEALTH_SHOWN_MS (250)

// The clock the stealth fades and the detector's pulse run on, read once a client frame in
// Drawable::draw: the wall clock, or the recorded picture's own under -video, so footage shows the
// fades at their real length.
static UnsignedInt theStealthClockMs = 0;
// Whether the main pass could draw the cloak's glass (Drawable::noteStealthCloakDrawn); a frame that
// could not ends a fade into the cloak at once.
static Bool theStealthCloakDrawn = TRUE;

void Drawable::noteStealthCloakDrawn( Bool drawn )
{
	theStealthCloakDrawn = drawn;
}

// The burn-away at the end of a death (Drawable::takeDissolve).  Wall seconds, short like the fork's
// other smoke and fire (about two and a half seconds), cut to what is left before the object goes.
static const Real DISSOLVE_SECONDS = 2.2f;
static const char *const DISSOLVE_SMOKE = "ReforgedDissolveSmoke";
static const Real DISSOLVE_NO_Z = -1.0e30f;	// m_dissolveZ before any walk has seen the object dead
// whether the main pass can draw it (noteDissolveDrawn); until it says so the dead sink as in 2003
static Bool theDissolveDrawn = FALSE;
// the logic frame the sync walk last saw and the clock then, so the draw moves the burn between ticks
static UnsignedInt theDissolveFrame = 0;
static UnsignedInt theDissolveFrameMs = 0;
static UnsignedInt stealthClockNow( Bool &onPicture );

void Drawable::noteDissolveDrawn( Bool drawn )
{
	theDissolveDrawn = drawn;
}

static void takeDissolveClock( void )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if( now == theDissolveFrame )
		return;
	Bool onPicture = FALSE;
	theDissolveFrame = now;
	theDissolveFrameMs = stealthClockNow( onPicture );
}

// How long a crashed plane burns, in game seconds, before it is a wreck like any other or, with the
// option off, burns away.
static const Real CRASH_FIRE_SECONDS = 12.0f;
static const Real CRASH_FIRE_SECONDS_NOT_KEPT = 5.0f;

/// Tells every model of a wreck.
static void tellModels( Drawable *wreck, void ( ObjectDrawInterface::*order )() )
{
	for( DrawModule **dm = wreck->getDrawModules(); *dm; ++dm )
	{
		ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		if( di )
			( di->*order )();
	}
}

/// For good: a model that was never in view yet would light its fires the first time it is drawn.
static void stopFires( Drawable *wreck )
{
	wreck->setDrawableStatus( DRAWABLE_STATUS_NO_STATE_PARTICLES );
	tellModels( wreck, &ObjectDrawInterface::stopClientParticleSystems );
}

/// Not in the water or on a bridge, where a body left behind would hang in the air once the bridge fell.
static Bool isOnDryGround( const Object *object )
{
	const Coord3D *position = object->getPosition();
	return object->getLayer() == LAYER_GROUND && !TheTerrainLogic->isUnderwater( position->x, position->y );
}

/** Whether the Wrecks Stay option leaves this body lying (KeptWreck.h): the hulk of a vehicle or an
	* aircraft, or a vehicle whose own model is its wreck. */
static Bool leavesWreck( const Object *object )
{
	return KeptWreck::areKept() && ( object->isKindOf( KINDOF_HULK ) || object->isKindOf( KINDOF_VEHICLE ) ) && isOnDryGround( object );
}

/** GameClient::update's sync walk, outside the tick's window, for a dead object.  Until its death
	* starts the retail sink the height it lies at is kept; the frame the sink starts, the burn begins
	* there, with a wisp of smoke, or the body becomes a wreck that stays (walkWreck).  The object goes
	* on sinking and is destroyed on its own frame: only the drawing changes, so the CRC and every
	* replay stay as they were. */
void Drawable::takeDissolve( const Object *object )
{
	takeDissolveClock();
	if( !theDissolveDrawn )
	{
		// Classic switched on mid-burn, or a device without it: back to the sink where the object is
		m_dissolveStartFrame = 0;
		m_dissolveZ = object->getPosition()->z;
		m_wreck.reset();
		return;
	}
	if( m_dissolveStartFrame != 0 || m_wreck )
		return;
	const UnsignedInt wanted = (UnsignedInt)( DISSOLVE_SECONDS * LOGICFRAMES_PER_SECOND );
	UnsignedInt framesLeft = 0;
	Bool sinking = FALSE;
	Bool reported = FALSE;
	for( BehaviorModule **module = object->getBehaviorModules(); *module && !reported; ++module )
	{
		const SlowDeathBehaviorInterface *death = (*module)->getSlowDeathBehaviorInterface();
		if( death == NULL )
			continue;
		if( death->isDownWithoutHulk() && startCrashSlide( object ) )
			return;
		reported = death->getSinkForDraw( framesLeft, sinking );
	}
	// from the sink's first frame, or the burn's length before the destruction when that comes first:
	// a hulk destroyed a second into its sink burned for that second only
	if( !reported || ( !sinking && framesLeft > wanted ) )
	{
		// not while held: a soldier snagged in a tree has been dropped already (SlowDeathBehavior::update)
		if( !object->isDisabledByType( DISABLED_HELD ) || m_dissolveZ == DISSOLVE_NO_Z )
			m_dissolveZ = object->getPosition()->z;
		return;
	}
	// a save loaded mid-sink, or a death that started sinking between two walks: where it is now, half
	// in the ground already, so it burns even where wrecks stay
	if( m_dissolveZ == DISSOLVE_NO_Z )
		m_dissolveZ = object->getPosition()->z;
	else if( leavesWreck( object ) )
	{
		m_wreck.reset( new KeptWreck );
		if( m_shroudClearFrame != 0 )
			m_wreck->noteSeen( TheObserverCamera.getShroudPlayerIndex() );
		return;
	}
	const UnsignedInt least = (UnsignedInt)( LOGICFRAMES_PER_SECOND / 4 );
	// never past the object's own end: a burn cut off by the destruction pops out half done
	startDissolve( framesLeft < least ? max( (UnsignedInt)1, framesLeft ) : min( wanted, framesLeft ) );
}

//-------------------------------------------------------------------------------------------------
void Drawable::startDissolve( UnsignedInt frames )
{
	m_dissolveStartFrame = theDissolveFrame;
	m_dissolveFrames = frames;
	m_dissolve = 0.0f;

	// a wisp off it while it burns, as wide as it is
	const ParticleSystemTemplate *smoke = TheParticleSystemManager ? TheParticleSystemManager->findTemplate( DISSOLVE_SMOKE ) : NULL;
	if( smoke && !getFullyObscuredByShroud() )
	{
		ParticleSystem *system = TheParticleSystemManager->createParticleSystem( smoke );
		if( system )
		{
			const GeometryInfo &geometry = getTemplate()->getTemplateGeometryInfo();
			Coord3D at = *getPosition();
			at.z = m_dissolveZ + geometry.getMaxHeightAbovePosition() * 0.3f;
			system->setPosition( &at );
			Coord3D half;
			half.x = max( 1.0f, geometry.getMajorRadius() * 0.7f );
			half.y = max( 1.0f, ( geometry.getGeomType() == GEOMETRY_BOX ? geometry.getMinorRadius() : geometry.getMajorRadius() ) * 0.7f );
			half.z = max( 1.0f, geometry.getMaxHeightAbovePosition() * 0.3f );
			system->setEmissionVolumeBox( half );
			// a soldier's wisp is a third of a tank's
			system->setSizeMultiplier( clamp( 0.35f, geometry.getMajorRadius() / 12.0f, 1.6f ) );
			system->setFiniteSystemLifetime( m_dissolveFrames );
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::startCrashSlide( const Object *object )
{
	const PhysicsBehavior *physics = object->getPhysics();
	return physics != NULL && startCrashSlide( object, *physics->getVelocity(), m_locoInfo ? m_locoInfo->m_airPitch : 0.0f,
		m_locoInfo ? m_locoInfo->m_airRoll : 0.0f );
}

//-------------------------------------------------------------------------------------------------
/** A fighter blows up as it hits and leaves a hulk, a new object that keeps a share of its speed and lay
	* flat on the spot.  Drawn, the hulk ploughs on as a cargo plane does. */
//-------------------------------------------------------------------------------------------------
void Drawable::slideAs( const Drawable *fallen, const Coord3D &velocity )
{
	const Real FURTHEST_ROLL = 1.3f;		// a fighter rolls over and over, and its hulk lies belly down
	const Object *object = getObject();
	if( object == NULL || !theDissolveDrawn )
		return;
	const Matrix3D *pose = fallen->getTransformMatrix();
	const DrawableLocoInfo *lay = fallen->m_locoInfo;
	const Real leftWingDown = WWMath::Atan2( -(*pose)[2][1], (*pose)[2][2] ) + ( lay ? lay->m_airRoll : 0.0f );
	if( !fallen->getFullyObscuredByShroud() )
		setShroudClearFrame( TheGameLogic->getFrame() );
	startCrashSlide( object, velocity, lay ? lay->m_airPitch : 0.0f, clamp( -FURTHEST_ROLL, leftWingDown, FURTHEST_ROLL ) );
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::startCrashSlide( const Object *object, const Coord3D &velocity, Real noseDown, Real leftWingDown )
{
	const Real ROOF = 5.0f;						// further over the ground it came down on a building
	const Real BELLY_SHOWN = 0.8f;		// of its height, the rest is in the ground
	if( !isOnDryGround( object ) || object->getHeightAboveTerrain() > ROOF )
		return FALSE;

	OBBoxClass box;
	Matrix3D pose( true );
	Coord3D middle;
	Real radius = 0.0f;
	Bool isMeasured = FALSE;
	for( DrawModule **dm = getDrawModules(); *dm && !isMeasured; ++dm )
	{
		const ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		isMeasured = di != NULL && di->clientOnly_getRenderObjBoundBox( &box ) && di->clientOnly_getRenderObjInfo( &middle, &radius, &pose );
	}
	if( !isMeasured )
		return FALSE;
	const Real middleOverOrigin = Vector3::Dot_Product( box.Center - pose.Get_Translation(), pose.Get_Z_Vector() );

	CrashSlide::Touchdown touchdown;
	touchdown.position = *object->getPosition();
	touchdown.velocity = velocity;
	touchdown.heading = object->getOrientation();
	touchdown.noseDown = noseDown;
	touchdown.leftWingDown = leftWingDown;
	touchdown.belly = BELLY_SHOWN * max( 0.0f, (Real)box.Extent.Z - middleOverOrigin );
	DEBUG_LOG( ( "CRASH SLIDE %s at (%.0f,%.0f) frame %d: speed %.1f a tick, nose %.2f down, left wing %.2f, belly %.1f\n",
		getTemplate()->getName().str(), touchdown.position.x, touchdown.position.y, (Int)TheGameLogic->getFrame(),
		touchdown.velocity.length(), touchdown.noseDown, touchdown.leftWingDown, touchdown.belly ) );

	m_wreck.reset( new KeptWreck );
	m_wreck->beginSlide( touchdown );
	if( m_shroudClearFrame != 0 )
		m_wreck->noteSeen( TheObserverCamera.getShroudPlayerIndex() );
	m_dissolveZ = touchdown.position.z;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The body of a plane whose object has gone, a pass of the sync walk: on along the ground until the
	* edge of the map, water, a building or a rise stops it, with the fire on it for as long as it lasts. */
//-------------------------------------------------------------------------------------------------
void Drawable::stepCrashSlide( CrashSlide &slide, Bool isSeen )
{
	const Real STEEPEST_RISE = 0.7f;
	const Real BODY_LENGTH_SHARE = 0.5f;	// of its radius, which the wings make
	const Real BODY_WIDTH_SHARE = 0.15f;
	const Real BODY_HEIGHT = 10.0f;
	const Real radius = getTemplate()->getTemplateGeometryInfo().getMajorRadius();
	const GeometryInfo body( GEOMETRY_BOX, FALSE, BODY_HEIGHT, radius * BODY_LENGTH_SHARE, radius * BODY_WIDTH_SHARE );
	Region3D extent;
	TheTerrainLogic->getExtent( &extent );
	const Int viewer = TheObserverCamera.getShroudPlayerIndex();
	const Int ticks = slide.takeTicks( theDissolveFrame );
	for( Int tick = 0; tick < ticks; ++tick )
	{
		const Coord3D &at = slide.getPosition();
		Coord3D ahead = slide.getAhead();
		ahead.z = TheTerrainLogic->getGroundHeight( ahead.x, ahead.y );
		const Bool isOffMap = ahead.x < extent.lo.x || ahead.x > extent.hi.x || ahead.y < extent.lo.y || ahead.y > extent.hi.y;
		const Real away = WWMath::Sqrt( sqr( ahead.x - at.x ) + sqr( ahead.y - at.y ) );
		const Bool isBlocked = isOffMap || ahead.z - at.z > away * STEEPEST_RISE
			|| TheTerrainLogic->isUnderwater( ahead.x, ahead.y ) || KeptWreck::isBuiltOn( viewer, ahead, slide.getHeading(), body );
		slide.step( ahead, isBlocked );
	}
	const Matrix3D transform = slide.getTransform();
	setTransformMatrix( &transform );
	m_dissolveZ = transform.Get_Z_Translation();
	if( ticks > 0 && slide.isMoving() && isSeen )		// by the tick: a paused game draws on
		AircraftEffects_plough( slide.getPosition(), radius );
}

//-------------------------------------------------------------------------------------------------
/** What is over a wreck, from the ground its model covers.  Narrowed: a vehicle brushing past its
	* corner has not driven through it. */
//-------------------------------------------------------------------------------------------------
void Drawable::probeWreck( void )
{
	const Real TOUCH_SHARE = 0.6f;
	const Real TOUCH_HEIGHT = 10.0f;
	OBBoxClass box;
	Bool measured = FALSE;
	for( DrawModule **dm = getDrawModules(); *dm && !measured; ++dm )
	{
		const ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		measured = di != NULL && di->clientOnly_getRenderObjBoundBox( &box );
	}
	if( !measured )
		return;
	const GeometryInfo footprint( GEOMETRY_BOX, FALSE, TOUCH_HEIGHT, max( 1.0f, (Real)box.Extent.X * TOUCH_SHARE ),
		max( 1.0f, (Real)box.Extent.Y * TOUCH_SHARE ) );
	const Coord3D middle = { box.Center.X, box.Center.Y, m_dissolveZ };
	m_wreck->probe( middle, getOrientation(), footprint );
}

//-------------------------------------------------------------------------------------------------
/** GameClient::update's sync walk, for a wreck that stays, with its object still sinking under it or
	* long gone.  It is shown where this player sees the ground, dimmed in the fog where he saw it.
	* FALSE once the client is to destroy it. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::walkWreck( void )
{
	takeDissolveClock();
	const Bool alone = getObject() == NULL;
	if( !theDissolveDrawn )
		return !alone;		// Classic switched on: retail left nothing here

	Coord3D ground = *getPosition();
	ground.z = m_dissolveZ;
	const Int viewer = TheObserverCamera.getShroudPlayerIndex();
	const ObjectShroudStatus sight = KeptWreck::getSight( viewer, ground );
	const Bool isInSight = KeptWreck::isInSight( sight );
	setShroudForDraw( sight, TRUE );

	CrashSlide *slide = m_wreck->getSlide();
	if( alone && isInSight )
		tellModels( this, &ObjectDrawInterface::returnToScene );
	if( alone && m_wreck->leaveObject() )
	{
		DEBUG_LOG( ( "WRECK LIES %s at (%.0f,%.0f) frame %d\n", getTemplate()->getName().str(), ground.x, ground.y, (Int)TheGameLogic->getFrame() ) );
		enableAmbientSound( FALSE );
		tellModels( this, &ObjectDrawInterface::leaveObject );
		if( slide == NULL )
		{
			setPosition( &ground );		// out of the ground its object took it into
			stopFires( this );
		}
	}
	if( slide != NULL )		// a fighter's hulk has its object for its first seconds, lying where it blew up
	{
		stepCrashSlide( *slide, isInSight );
		if( slide->isBurntOut( KeptWreck::areKept() ? CRASH_FIRE_SECONDS : CRASH_FIRE_SECONDS_NOT_KEPT ) )
		{
			stopFires( this );
			m_wreck->endSlide();
			slide = NULL;
		}
	}
	if( m_dissolveStartFrame != 0 )
		return !alone || theDissolveFrame - m_dissolveStartFrame < m_dissolveFrames;

	// a plane still on fire goes through whatever it meets, and with the option off it burns out first
	const Bool isOnFire = slide != NULL;
	if( !isOnFire && !KeptWreck::areKept() )
		m_wreck->clearAway();
	else if( !isOnFire && m_wreck->takeProbe( theDissolveFrame, (UnsignedInt)getID() ) )
		probeWreck();
	const KeptWreck::Fate fate = m_wreck->look( viewer, sight );
	setFullyObscuredByShroud( fate == KeptWreck::GONE || !m_wreck->isShown( sight ) );
	const Bool isEnding = fate == KeptWreck::BURNS || ( alone && fate == KeptWreck::GONE );
	if( isEnding )
		DEBUG_LOG( ( "WRECK %s %s at (%.0f,%.0f) frame %d\n", fate == KeptWreck::BURNS ? "BURNS" : "GONE", getTemplate()->getName().str(),
			ground.x, ground.y, (Int)TheGameLogic->getFrame() ) );
	if( fate == KeptWreck::BURNS )
		startDissolve( (UnsignedInt)( DISSOLVE_SECONDS * LOGICFRAMES_PER_SECOND ) );
	return !alone || fate != KeptWreck::GONE;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::isWreckLying( void ) const
{
	return m_wreck && !m_wreck->isTaken();
}

//-------------------------------------------------------------------------------------------------
void Drawable::takeWreck( void )
{
	m_wreck->clearAway();
}

//-------------------------------------------------------------------------------------------------
void Drawable::forgetWreck( void )
{
	m_wreck.reset();
}

// The stealth fade clock now: a recorded picture's own time inside a -video range, as the shader's
// time is (W3DDisplay::draw), but not under a frozen scripted pan, whose pictures hold one logic
// frame (W3DView's onPictureClock); the wall clock everywhere else.
static UnsignedInt stealthClockNow( Bool &onPicture )
{
	onPicture = GameEngine_isVideoFrame()
		&& !( TheTacticalView && TheTacticalView->isTimeFrozen() && !TheTacticalView->isCameraMovementFinished() );
	return onPicture ? GameEngine_pictureMilliseconds() : Clock_Milliseconds();
}

// stealthClockNow read once a pass (Drawable::takeStealthClock) for every drawable's takeLookForDraw
static UnsignedInt theStealthPassMs = 0;

void Drawable::takeStealthClock( void )
{
	Bool onPicture = FALSE;
	theStealthPassMs = stealthClockNow( onPicture );
}

// Direct3D 11 outside Classic draws a stealth change as a fade; Direct3D 9, Classic and the SDL3 builds
// (which draw no cloak body, only its shadow) have no cloak shader to fade with and hide and show at
// once, as in 2003.
static Bool stealthFadesByShader( void )
{
#ifdef _WIN32
	return TheGlobalData && TheGlobalData->m_direct3D11 && !TheGlobalData->m_classicGraphics;
#else
	return FALSE;
#endif
}

static const char *TheDrawableIconNames[] = 
{
	"DefaultHeal",
	"StructureHeal",
	"VehicleHeal",
#ifdef ALLOW_DEMORALIZE
	"Demoralized",
#else
	"Demoralized_OBSOLETE",
#endif
	"BombTimed",
	"BombRemote",
	"Disabled",
	"BattlePlanIcon_Bombard",
	"BattlePlanIcon_HoldTheLine",
	"BattlePlanIcon_SeekAndDestroy",
  "Emoticon",
	"Enthusiastic",//a red cross? // soon to replace?
	"Subliminal",  //with the gold border! replace?
	"CarBomb",
	NULL
};


/** 
 * Returns a special DynamicAudioEventInfo which can be used to mark a sound as "no sound".
 * E.g. if m_customSoundAmbientInfo equals the value returned from this function, we
 * know it really means don't allow an ambient sound to be attached. 
 *
 * OK, so it's a bit of a hack, but it saves memory in every Drawable
 */
static DynamicAudioEventInfo  * getNoSoundMarker()
{
  static DynamicAudioEventInfo  * marker = NULL;
   
  if ( marker == NULL )
  {
    // Initialize first time function is called
    marker = newInstance( DynamicAudioEventInfo  );
  }

  return marker;
}



// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableIconInfo::DrawableIconInfo()
{
	for (int i = 0; i < MAX_ICONS; ++i)
	{
		m_icon[i] = NULL;
		m_keepTillFrame[i] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableIconInfo::~DrawableIconInfo()
{
	clear();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void DrawableIconInfo::clear()
{
	for (int i = 0; i < MAX_ICONS; ++i)
	{
		if (m_icon[i])
			m_icon[i]->deleteInstance();
		m_icon[i] = NULL;
		m_keepTillFrame[i] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void DrawableIconInfo::killIcon(DrawableIconType t)
{
	if (m_icon[t])
	{
		m_icon[t]->deleteInstance();
		m_icon[t] = NULL;
		m_keepTillFrame[t] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableLocoInfo::DrawableLocoInfo()
{
	m_pitch = 0.0f;
	m_pitchRate = 0.0f;
	m_roll = 0.0f;
	m_rollRate = 0.0f;
	m_yaw = 0.0f;
	m_accelerationPitch = 0.0f;
	m_accelerationPitchRate = 0.0f;
	m_accelerationRoll = 0.0f;
	m_accelerationRollRate = 0.0f;
	m_overlapZVel = 0.0f;
	m_overlapZ = 0.0f;
	m_wobble = 1.0f;

	m_wheelInfo.m_frontLeftHeightOffset = 0;
	m_wheelInfo.m_frontRightHeightOffset = 0;
	m_wheelInfo.m_rearLeftHeightOffset = 0;
	m_wheelInfo.m_rearRightHeightOffset = 0;
	m_wheelInfo.m_framesAirborneCounter = 0;
	m_wheelInfo.m_framesAirborne = 0;
	m_wheelInfo.m_wheelAngle = 0;

  m_yawModulator = 0.0f;
  m_pitchModulator = 0.0f;
	m_leanPitch[0] = m_leanPitch[1] = 0.0f;
	m_leanRoll[0] = m_leanRoll[1] = 0.0f;
	m_airFrame = 0;
	m_airPitch = 0.0f;
	m_airRoll = 0.0f;
	m_airYaw = 0.0f;
	m_jetBank = 0.0f;
	m_jetPitch = 0.0f;
	for (Int i = 0; i < 3; ++i)
		m_groundLeanStages[0][i] = m_groundLeanStages[1][i] = 0.0f;
	m_groundFrame = 0;
	m_prevForwardSpeed = 0.0f;
	m_prevAngle = 0.0f;
	m_groundLeanPitch = 0.0f;
	m_groundLeanRoll = 0.0f;
	m_groundPitch = 0.0f;
	m_groundRoll = 0.0f;
	m_groundZ = 0.0f;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
DrawableLocoInfo::~DrawableLocoInfo()
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static const char *drawableIconIndexToName( DrawableIconType iconIndex )
{

	DEBUG_ASSERTCRASH( iconIndex >= ICON_FIRST && iconIndex < MAX_ICONS,
										 ("drawableIconIndexToName - Illegal index '%d'\n", iconIndex) );

	return TheDrawableIconNames[ iconIndex ];

}  // end drawableIconIndexToName

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static DrawableIconType drawableIconNameToIndex( const char *iconName )
{

	DEBUG_ASSERTCRASH( iconName != NULL, ("drawableIconNameToIndex - Illegal name\n") );

	for( Int i = ICON_FIRST; i < MAX_ICONS; ++i )
		if( strcasecmp( TheDrawableIconNames[ i ], iconName ) == 0 )
			return (DrawableIconType)i;

	return ICON_INVALID;

}  // end drawableIconNameToIndex

// ------------------------------------------------------------------------------------------------
// constants
const UnsignedInt HEALING_ICON_DISPLAY_TIME	= LOGICFRAMES_PER_SECOND * 3;
const UnsignedInt DEFAULT_HEAL_ICON_WIDTH		= 32;
const UnsignedInt DEFAULT_HEAL_ICON_HEIGHT	= 32;
const RGBColor SICKLY_GREEN_POISONED_COLOR	= {-1.0f,  1.0f, -1.0f};
const RGBColor DARK_GRAY_DISABLED_COLOR			= {-0.5f, -0.5f, -0.5f};
const RGBColor RED_IRRADIATED_COLOR					= { 1.0f, -1.0f, -1.0f};
const RGBColor SUBDUAL_DAMAGE_COLOR					= {-0.2f, -0.2f,  0.8f};
const RGBColor FRENZY_COLOR									= { 0.2f, -0.2f, -0.2f};
const RGBColor FRENZY_COLOR_INFANTRY				= { 0.0f, -0.7f, -0.7f};
const Int MAX_ENABLED_MODULES								= 16;

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------

/*static*/ Bool							Drawable::s_staticImagesInited = false;
/*static*/ const Image*			Drawable::s_veterancyImage[LEVEL_COUNT]	= { NULL };
/*static*/ Anim2DTemplate**	Drawable::s_animationTemplates = NULL;
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ Int							Drawable::s_modelLockCount = 0;
#endif

// ------------------------------------------------------------------------------------------------
/*static*/ void Drawable::initStaticImages()
{
	if (s_staticImagesInited)
		return;

	s_veterancyImage[0] = NULL;
 	s_veterancyImage[1] = TheMappedImageCollection->findImageByName("SCVeter1");
	s_veterancyImage[2] = TheMappedImageCollection->findImageByName("SCVeter2");
	s_veterancyImage[3] = TheMappedImageCollection->findImageByName("SCVeter3");

	s_animationTemplates = NEW Anim2DTemplate* [ MAX_ICONS ];

	s_animationTemplates[ICON_DEFAULT_HEAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DEFAULT_HEAL]);
	s_animationTemplates[ICON_STRUCTURE_HEAL]		= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_STRUCTURE_HEAL]);
	s_animationTemplates[ICON_VEHICLE_HEAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_VEHICLE_HEAL]);
#ifdef ALLOW_DEMORALIZE
	s_animationTemplates[ICON_DEMORALIZED]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DEMORALIZED]);
#endif
	s_animationTemplates[ICON_BOMB_TIMED]				= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BOMB_TIMED]);
	s_animationTemplates[ICON_BOMB_REMOTE]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BOMB_REMOTE]);
	s_animationTemplates[ICON_DISABLED]					= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_DISABLED]);
	s_animationTemplates[ICON_BATTLEPLAN_BOMBARD]						= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_BOMBARD]);
	s_animationTemplates[ICON_BATTLEPLAN_HOLDTHELINE]				= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_HOLDTHELINE]);
	s_animationTemplates[ICON_BATTLEPLAN_SEARCHANDDESTROY]	= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_BATTLEPLAN_SEARCHANDDESTROY]);
	s_animationTemplates[ICON_EMOTICON]					= NULL; //Emoticons can be anything, so we'll need to handle it dynamically.
	s_animationTemplates[ICON_ENTHUSIASTIC]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_ENTHUSIASTIC]);
	s_animationTemplates[ICON_ENTHUSIASTIC_SUBLIMINAL]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_ENTHUSIASTIC_SUBLIMINAL]);
	s_animationTemplates[ICON_CARBOMB]			= TheAnim2DCollection->findTemplate(TheDrawableIconNames[ICON_CARBOMB]);

	s_staticImagesInited = true;

}

//-------------------------------------------------------------------------------------------------
/*static*/ void Drawable::killStaticImages()
{
	if( s_animationTemplates )
	{
		delete s_animationTemplates;
		s_animationTemplates = NULL;
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::saturateRGB(RGBColor& color, Real factor)
{
	color.red *= factor;
	color.green *= factor;
	color.blue *= factor;

	Real halfFactor = factor * 0.5f;

	color.red -= halfFactor;
	color.green -= halfFactor;
	color.blue -= halfFactor;

}


//--- A MACRO TO APPLY TO TheTacticalView->getZoom() ------ To Clamp the return to a visually pleasing size
//--- so that icons, emoticons, health bars, pips, etc, look reasonably solid and don't shimmer or tweed
//#define CLAMP_ICON_ZOOM_FACTOR(n) (MAX(0.80f, MIN(1.00f, n)))
#define CLAMP_ICON_ZOOM_FACTOR(n) (n)//nothing


//-------------------------------------------------------------------------------------------------
/** Opacity a drawable is drawn at.  Stealth scales whatever the drawable asked for, and a structure
	* that has been placed but not started - its builder is still walking over - is drawn as the same
	* translucent silhouette the placement preview used, so a plan on the map never reads as a
	* building that is already standing there. */
//-------------------------------------------------------------------------------------------------
Real Drawable_effectiveOpacity( Real explicitOpacity, Real stealthOpacity, Bool awaitingBuilder )
{
	Real opacity = explicitOpacity * stealthOpacity;

	if( awaitingBuilder )
		opacity *= PLACEMENT_SILHOUETTE_OPACITY;

	return opacity;
}

//-------------------------------------------------------------------------------------------------
/** Whether a structure's health bar belongs on screen.
	*
	* A bridge is not a thing you can see: `GenericBridge` carries an empty `W3DDefaultDraw` and one
	* immortal hit point, the span itself being drawn by the terrain, so its bar hung in mid air over
	* the middle of the river with no object under it - and so did the landmark bridges' and the
	* bridge towers'.
	*
	* The rest of the map's masonry is nobody's: a row of houses, the concrete apron each of them
	* stands on - a separate 2000 hit point object of its own - and the scenery of a city map. None
	* of it is anybody's to lose, and always-on bars turned a built up map into a wall of them.
	*
	* Two exceptions, and both are things worth doing something about. A building troops can be put
	* in: clearing a garrison out of it is a real decision, so its health stays readable. And one
	* that can be taken - an oil derrick, a hospital, an artillery platform - because whether to walk
	* in or to level it is exactly the choice its health answers. Anything a player owns keeps its
	* bar either way. */
//-------------------------------------------------------------------------------------------------
Bool Drawable_structureShowsHealthBar( Bool isBridge, Bool isUnowned, Bool isGarrisonable,
																			Bool isCapturable )
{
	if( isBridge )
		return FALSE;

	if( isUnowned && !isGarrisonable && !isCapturable )
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Health bars are always on in this fork, so anything with a body would draw one. Effect objects
	* (projectiles in flight, toxin and radiation fields, parachutes, fire walls, wrecked hulks,
	* subobject turrets) are not things the player commands or targets, so their bars are pure
	* clutter.
	*
	* So is the scenery: street lamps, phone boxes, barrels, planters, fire hydrants, rocks, bushes
	* and the odd tree all carry a BodyModule. The rule is fixed-in-place-and-not-a-building, not a
	* list of scenery kinds: the shipped data does not tag that furniture as PROP or SHRUBBERY at all
	* (`KindOf = IMMOBILE CLEARED_BY_BUILD` is the whole of a street lamp), while every real target
	* is either mobile or a STRUCTURE.
	*
	* A booby trap has one hit point and cannot be shot, so its bar was a full green line forever.
	* Everything force-attackable on the ground is a civilian fence with one hit point.
	*
	* And a unit the cursor cannot reach at all - no SELECTABLE, which in EA's data means "the mouse
	* can interact with it" - never wore a bar in retail, where a bar needed a selection or a mouse
	* over. The ones that matter are the death puppets: a soldier killed by toxin or fire is removed
	* and a ToxicInfantry or FlamingInfantry takes his place, a live 50 hit point INFANTRY that melts
	* or runs burning for three seconds, and always-on bars put a full one over every one of them.
	* Buildings keep their own rule below.
	*
	* Aircraft are the exception to both rules. The planes a general's power or a support building
	* sends over - the A-10s, the B-52 and B-3, the MiG napalm strike, the carrier's Raptors, the
	* American, Chinese and GLA cargo planes with their paradrops and supply crates, the Chinese
	* carpet bomber - carry no SELECTABLE, and the cargo planes and the carpet bomber are
	* FORCEATTACKABLE besides, yet every one of them is a target with real hit points that anti-air
	* is meant to bring down. So an AIRCRAFT keeps its bar whether the cursor can reach it or not.
	* The only plane left bare by the list above is the Chinese artillery barrage's dummy, which is
	* UNATTACKABLE. The civilian airliner a map sends over gains one too, and it can be shot down.
	*
	* INERT is what the toxin and radiation fields carry, and the Spy Drone too: EA tags it INERT so
	* nothing targets it and NO_SELECT so it cannot be selected, and NO_SELECT is commented in
	* KindOf.h as "you can mouse over it to see its health (drones!)". So a NO_SELECT object keeps
	* its bar whatever else it is; without that the owner never saw his drone's health at all. */
//-------------------------------------------------------------------------------------------------
/** China's Artillery Barrage flies twelve invisible AIRCRAFT over the target, one per shell, and each
	* hung a line and a ring in the sky. What marks them is UNATTACKABLE and IGNORED_IN_GUI together:
	* either alone is a real plane, every general's power plane carrying the second. Shells, missiles, bombs and parachutes are out by kind as well, so a mod that
	* calls one of them an aircraft does not grow a line on every round. */
//-------------------------------------------------------------------------------------------------
Bool Drawable_kindWearsAltitudeLine( const KindOfMaskType& kinds )
{
	if( !TEST_KINDOFMASK( kinds, KINDOF_AIRCRAFT ) )
		return FALSE;

	return !( ( TEST_KINDOFMASK( kinds, KINDOF_UNATTACKABLE ) && TEST_KINDOFMASK( kinds, KINDOF_IGNORED_IN_GUI ) ) ||
						TEST_KINDOFMASK( kinds, KINDOF_PROJECTILE ) ||
						TEST_KINDOFMASK( kinds, KINDOF_SMALL_MISSILE ) ||
						TEST_KINDOFMASK( kinds, KINDOF_BALLISTIC_MISSILE ) ||
						TEST_KINDOFMASK( kinds, KINDOF_PARACHUTE ) );
}

//-------------------------------------------------------------------------------------------------
Bool Drawable_kindShowsHealthBar( const KindOfMaskType& kinds )
{
	if( TEST_KINDOFMASK( kinds, KINDOF_INERT ) && !TEST_KINDOFMASK( kinds, KINDOF_NO_SELECT ) )
		return FALSE;

	if( TEST_KINDOFMASK( kinds, KINDOF_PROJECTILE ) ||
			TEST_KINDOFMASK( kinds, KINDOF_BOOBY_TRAP ) ||
			TEST_KINDOFMASK( kinds, KINDOF_CLEANUP_HAZARD ) ||
			TEST_KINDOFMASK( kinds, KINDOF_UNATTACKABLE ) ||
			TEST_KINDOFMASK( kinds, KINDOF_PARACHUTE ) ||
			TEST_KINDOFMASK( kinds, KINDOF_HULK ) ||
			TEST_KINDOFMASK( kinds, KINDOF_CLICK_THROUGH ) ||
			TEST_KINDOFMASK( kinds, KINDOF_CRATE ) )
		return FALSE;

	if( TEST_KINDOFMASK( kinds, KINDOF_AIRCRAFT ) )
		return TRUE;

	if( TEST_KINDOFMASK( kinds, KINDOF_FORCEATTACKABLE ) )
		return FALSE;

	if( TEST_KINDOFMASK( kinds, KINDOF_STRUCTURE ) )
		return TRUE;

	return !TEST_KINDOFMASK( kinds, KINDOF_IMMOBILE ) && TEST_KINDOFMASK( kinds, KINDOF_SELECTABLE );
}

//-------------------------------------------------------------------------------------------------
/** The health bar setting, applied to one object.
	*
	* Smart is the mode worth explaining.  A bar over a unit at full health tells you nothing you did
	* not already know, and a base full of them is what makes always-on tiring to look at; a bar over
	* a unit that has been hit is the whole point of having them.  So smart keeps every damaged thing
	* marked and lets the healthy ones disappear, with the selection and the object under the cursor
	* always readable on top of that - those two are how you ask a specific question about a specific
	* unit, and the answer should not depend on whether it has been shot at yet.
	*
	* Selection is retail's rule, exactly. */
//-------------------------------------------------------------------------------------------------
Bool Drawable_healthBarModeShows( Int healthBarMode, Bool isSelected, Bool isMousedOver,
																	Bool isDamaged )
{
	if( healthBarMode == HEALTH_BAR_NEVER )
		return FALSE;

	if( healthBarMode == HEALTH_BAR_ALWAYS )
		return TRUE;

	if( isSelected || isMousedOver )
		return TRUE;

	return healthBarMode == HEALTH_BAR_SMART && isDamaged;
}

//-------------------------------------------------------------------------------------------------
/** A disabled object wears a blue bar instead of its owner's colour, because that is a state
	* nothing else on screen signals.  Being held - inside a transport, a bunker, a building - is not
	* a malfunction and does not count.
	*
	* The old test was `isDisabled() && !isDisabledByType(DISABLED_HELD)`, which is two different
	* questions stapled together: a unit that is both held and EMP'd answers yes to the second, so it
	* lost its blue bar and looked healthy.  Clear HELD out of the mask and ask whether anything is
	* left, which is what was meant. */
//-------------------------------------------------------------------------------------------------
Bool Drawable_disabledShowsBlueHealthBar( DisabledMaskType disabledFlags )
{
	disabledFlags.clear( MAKE_DISABLED_MASK( DISABLED_HELD ) );
	return DISABLEDMASK_ANY_SET( disabledFlags );
}

//-------------------------------------------------------------------------------------------------
/** The silhouette is the finished building, not a foundation: the construction model conditions are
	* left alone until the builder arrives, so what stands on the map is the shape that was under the
	* cursor.  A drawable with no object behind it is the placement preview itself, which carries the
	* same opacity explicitly.  The render asks this, so the object's half is the sync point's
	* (setObjectForDraw). */
//-------------------------------------------------------------------------------------------------
Real Drawable::getEffectiveOpacity() const
{
	if( LogicThread::isInsideWindow() )
		return m_lookForDraw.effectiveOpacity;
	return Drawable_effectiveOpacity( m_explicitOpacity, m_effectiveStealthOpacity, m_objectForDraw.awaitingBuilder );
}

//-------------------------------------------------------------------------------------------------
/** The stealth fades, moved once a rendered picture for every drawable, drawn or not, by the time
	* since this drawable's last move on the stealth fade clock (a recorded picture's own time under
	* -video).  They used to move in draw(), which runs only on a pass whose logic clock moved, so a
	* fade stepped once a logic frame (every second picture at 60) and stood still off the screen. */
//-------------------------------------------------------------------------------------------------
void Drawable::advanceStealthFades( void )
{
	const UnsignedInt nowMs = theStealthPassMs;
	Real seconds = 0.0f;
	if( m_stealthClockMs != 0 && nowMs > m_stealthClockMs )
		seconds = MIN( 4.0f / 30.0f, (Real)( nowMs - m_stealthClockMs ) * 0.001f );	// a level load must not fade everything out at once
	m_stealthClockMs = nowMs;
	if( seconds <= 0.0f )
		return;

	const Bool wantEffect = ( m_stealthLook == STEALTHLOOK_VISIBLE_FRIENDLY
		|| m_stealthLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED
		|| m_stealthLook == STEALTHLOOK_VISIBLE_DETECTED );
	// A detector's first sweep can mark a unit for a few frames and the next one again a moment
	// later: the heat came up, went out and came back.  Heat the logic hides again holds where it
	// is for STEALTH_HEAT_GRACE_SECONDS before it fades, so the next sweep finds it still drawn.
	// Deliberate, and Direct3D 11 only (the others hide at once): a unit the logic hid shows its
	// heat at most that grace plus the fade out longer.
	const Bool heatGrace = !wantEffect && m_stealthLook == STEALTHLOOK_INVISIBLE
		&& m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED && m_stealthFade > 0.0f
		&& m_stealthHeatHeld < STEALTH_HEAT_GRACE_SECONDS;
	// A heat that was still coming out of nothing when the unit went into plain sight builds to
	// whole, then turns to paint (setStealthLook).
	const Bool heatFinishing = m_stealthLook == STEALTHLOOK_NONE
		&& m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED && !m_stealthOverPaint;
	// Going into hiding (an enemy seen in plain sight, setStealthLook): the fade climbs from paint
	// to nothing and the unit is hidden there.
	const Bool cloakingOut = m_stealthLook == STEALTHLOOK_INVISIBLE && !m_hiddenByStealth
		&& ( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY
			|| m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED );
	if( wantEffect )
	{
		m_stealthDrawnLook = m_stealthLook;
		m_stealthHeatHeld = 0.0f;
		m_stealthFade += seconds / STEALTH_FADE_IN_SECONDS;
		if( m_stealthFade > 1.0f )
			m_stealthFade = 1.0f;
	}
	else if( heatFinishing )
	{
		m_stealthFade += seconds / STEALTH_FADE_IN_SECONDS;
		if( m_stealthFade >= 1.0f )
		{
			m_stealthFade = 1.0f;
			m_stealthOverPaint = TRUE;
		}
	}
	else if( cloakingOut )
	{
		// a frame that cannot draw the cloak ends it at once (takeLookForDraw ends one whose draw()
		// stopped)
		m_stealthFade += seconds / STEALTH_FADE_IN_SECONDS;
		if( m_stealthFade >= 1.0f || !theStealthCloakDrawn )
		{
			m_stealthFade = 0.0f;
			m_stealthDrawnLook = STEALTHLOOK_INVISIBLE;
			m_hiddenByStealth = true;
			updateHiddenStatus();
			// draw() turned them off at the fade's middle; hidden it casts nothing anyway, and coming
			// out of hiding off the screen it has to cast again before its next draw
			if( getObject() && !getObject()->isEffectivelyDead() )
				setShadowsEnabled( TRUE );
		}
	}
	else if( heatGrace )
	{
		m_stealthHeatHeld += seconds;
	}
	else
	{
		m_stealthFade -= seconds / STEALTH_FADE_OUT_SECONDS;
		if( m_stealthFade <= 0.0f )
		{
			m_stealthFade = 0.0f;
			m_stealthDrawnLook = m_stealthLook;
			if( m_stealthLook == STEALTHLOOK_INVISIBLE && !m_hiddenByStealth )
			{
				m_hiddenByStealth = true;
				updateHiddenStatus();
			}
		}
	}

	// an own cloaked unit's amber eases in as an enemy detector finds it and out as it loses it
	if( m_stealthLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED )
		m_stealthAmber = MIN( 1.0f, m_stealthAmber + seconds / STEALTH_FADE_IN_SECONDS );
	else if( m_stealthAmber > 0.0f )
		m_stealthAmber = MAX( 0.0f, m_stealthAmber - seconds / STEALTH_FADE_OUT_SECONDS );
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::isLookItsOwn( void ) const
{
	return !m_isModelDirty
		&& m_stealthProvisionChecked && m_stealthProvisionalFrame == 0
		&& m_stealthLook == STEALTHLOOK_NONE && m_stealthDrawnLook == STEALTHLOOK_NONE
		&& m_stealthFade == 0.0f && m_stealthAmber == 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** LOGIC-THREAD.md phase 3, step 3b: see LookForDraw.  Outside the window, so every getter reads the
	* drawable's own fields. */
//-------------------------------------------------------------------------------------------------
void Drawable::takeLookForDraw( void )
{
	// A unit spawned already cloaked is drawn before its StealthUpdate's first update tells this
	// drawable how it looks, and for that picture it stood in full paint with its health bar.  On a
	// drawable's first pass only, a unit that can stealth now (CAN_STEALTH: innate stealth sets it at
	// birth, an upgrade or a GPS Scrambler grant when it lands; the stealth every template inherits
	// from the default object never has it and never updates) and whose module will hide it from this
	// player is hidden until that first update has said.  If the next logic frame passes without a
	// look from the logic (a module asleep, a forbidden condition), it is shown again at once.  Read at
	// the sync point, outside the window; nothing is written back to the logic.
	if( !m_stealthProvisionChecked )
	{
		m_stealthProvisionChecked = TRUE;
		Object *obj = getObject();
		StealthUpdate *stealth = obj ? obj->getStealth() : NULL;
		if( !m_stealthLookKnown && m_stealthLook == STEALTHLOOK_NONE && stealthFadesByShader()
			&& stealth && stealth->isStealthEnabled() && !stealth->isDisguised() && !obj->isEffectivelyDead()
			&& !obj->isKindOf( KINDOF_MINE ) && obj->testStatus( OBJECT_STATUS_CAN_STEALTH )
			&& !obj->testStatus( OBJECT_STATUS_DETECTED )
			// not allowedToStealth: its black market check draws from the logic's random stream
			&& ( obj->testStatus( OBJECT_STATUS_STEALTHED )
				|| stealth->getStealthAllowedFrame() <= TheGameLogic->getFrame() ) )
		{
			const Player *viewer = ThePlayerList ? ThePlayerList->getNthPlayer( TheObserverCamera.getShroudPlayerIndex() ) : NULL;
			const Team *team = obj->getTeam();
			if( viewer && viewer->isPlayerActive() && team && team->getRelationship( viewer->getDefaultTeam() ) != ALLIES )
			{
				setStealthLook( STEALTHLOOK_INVISIBLE );
				m_stealthLookKnown = FALSE;	// still the logic's to say
				m_stealthProvisionalFrame = TheGameLogic->getFrame() + 1;
			}
		}
	}
	else if( m_stealthProvisionalFrame != 0 && TheGameLogic->getFrame() + 1 != m_stealthProvisionalFrame )
	{
		// a logic frame has passed: the logic set its own look (setStealthLook cleared the mark), or
		// it said nothing and the unit is not hidden after all
		m_stealthProvisionalFrame = 0;
		if( !m_stealthLookKnown && m_stealthLook == STEALTHLOOK_INVISIBLE )
		{
			m_stealthLook = STEALTHLOOK_NONE;
			m_stealthDrawnLook = STEALTHLOOK_NONE;
			m_stealthFade = 0.0f;
			m_stealthOverPaint = FALSE;
			m_stealthEnemy = FALSE;
			m_hiddenByStealth = false;
			updateHiddenStatus();
		}
	}

	advanceStealthFades();

	// An enemy fading into its cloak whose own draw() stopped (the view region missed it: an aircraft
	// high at the far edge, a unit on a hill at the near one) is gone now, not left in the frustum
	// part-way to glass and pickable.  Every drawable comes through here every pass.
	if( m_stealthLook == STEALTHLOOK_INVISIBLE && !m_hiddenByStealth
		&& ( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY || m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED ) )
	{
		if( m_stealthShownLastMs == 0 || theStealthPassMs - m_stealthShownLastMs > STEALTH_SHOWN_MS )
		{
			m_stealthFade = 0.0f;
			m_stealthDrawnLook = STEALTHLOOK_INVISIBLE;
			m_hiddenByStealth = true;
			updateHiddenStatus();
			if( getObject() && !getObject()->isEffectivelyDead() )
				setShadowsEnabled( TRUE );
		}
	}

	LookForDraw &look = m_lookForDraw;
	look.hidden = isDrawableEffectivelyHidden();
	look.fullyObscured = m_drawableFullyObscuredByShroud;
	look.drawsInMirror = getDrawsInMirror();
	look.noSave = testDrawableStatus( DRAWABLE_STATUS_NO_SAVE );
	look.receivesDynamicLights = m_receivesDynamicLights;
	look.stealthLook = m_stealthLook;
	look.stealthDrawnLook = m_stealthDrawnLook;
	look.stealthFade = m_stealthFade;
	look.stealthOverPaint = m_stealthOverPaint;
	look.stealthAmber = m_stealthAmber;
	look.stealthEnemy = m_stealthEnemy;
	look.secondMaterialPassOpacity = m_secondMaterialPassOpacity;
	look.effectiveOpacity = getEffectiveOpacity();
	look.tintStatus = m_tintStatus;
	const Vector3 *tint = getTintColor();
	look.hasTintColor = tint != NULL;
	if( tint )
		look.tintColor = *tint;
	const Vector3 *selection = getSelectionColor();
	look.hasSelectionColor = selection != NULL;
	if( selection )
		look.selectionColor = *selection;
	look.position = *getPosition();
}

//-------------------------------------------------------------------------------------------------
/** Drawables are lightweight, graphical entities which live on the GameClient,
 * and are usually bound to GameLogic objects.  In other words, they are the
 * graphical side of a logical object, whereas GameLogic objects encapsulate
 * behaviors and physics.  */
//-------------------------------------------------------------------------------------------------
Drawable::Drawable( const ThingTemplate *thingTemplate, DrawableStatus statusBits )
				: Thing( thingTemplate )
{

	// assign status bits before anything else can be done
	m_status = statusBits;
	m_clientWorkQueued = FALSE;
	m_transformPending = FALSE;
	m_renderPending = FALSE;
	m_doomed = FALSE;

	// Added By Sadullah Nader
	// Initialization missing and needed
	m_nextDrawable = NULL;
	m_smoothPrevPos.zero();
	m_smoothCurPos.zero();
	m_smoothFrame = 0xFFFFFFFFu;	// never captured
	m_smoothHavePrev = FALSE;
	m_motionDiscontinuity = FALSE;
	m_prevDrawable = NULL;
	//

  m_customSoundAmbientInfo = NULL;

	// register drawable with the GameClient ... do this first before we start doing anything
	// complex that uses any of the drawable data so that we have and ID!!  It's ok to initialize
	// members of the drawable before this registration happens
	//
	TheGameClient->registerDrawable( this );

	Int i;

	// Added By Sadullah Nader
	// Initialization missing and needed
	m_flashColor = 0;
	m_indicatorColorAsked = 0;
	m_selected = '\0';
	//

	m_expirationDate = 0;  // 0 == never expires

	m_lastConstructDisplayed = -1.0f;
	m_supplyCashDisplayString = NULL;
	m_lastSupplyCashDisplayed = -1;
	m_chargeTimeDisplayString = NULL;
	m_constructDisplayString = NULL;	// buildRenderObjects

	m_ambientSound = NULL;
  m_ambientSoundEnabled = true;
  m_ambientSoundEnabledFromScript = true;
 
	m_decalOpacityFadeTarget = 0;
	m_decalOpacityFadeRate = 0;
	m_decalOpacity = 0;

	m_explicitOpacity = 1.0f;
	m_stealthOpacity = 1.0f;
	m_effectiveStealthOpacity = 1.0f;
	m_terrainDecalType = TERRAIN_DECAL_NONE;

  m_fadeMode = FADING_NONE;
	m_timeElapsedFade = 0;
	m_timeToFade = 0;

	m_shroudClearFrame = 0;
	m_shroudForDraw = OBJECTSHROUD_CLEAR;
	m_objectDeadForDraw = FALSE;
	m_objectForDraw.hasObject = FALSE;
	m_objectForDraw.awaitingBuilder = FALSE;
	m_objectForDraw.empDisabled = FALSE;
	m_objectForDraw.outage = FALSE;
	m_objectForDraw.playerIndex = 0;
	m_objectForDraw.skinPlayerIndex = -1;
	m_objectForDraw.doing = TankSkinWhen::NOTHING;
	m_objectForDraw.heightAboveTerrain = 0.0f;
	m_objectForDraw.playerColor = 0;
	m_objectForDraw.safeOcclusionFrame = 0;
	m_objectForDraw.layer = LAYER_GROUND;
	m_objectForDraw.layerHeight = 0.0f;
	m_dissolveStartFrame = 0;
	m_dissolveFrames = 1;
	m_dissolveZ = DISSOLVE_NO_Z;
	m_dissolve = 0.0f;
	m_lookForDraw.hidden = FALSE;
	m_lookForDraw.fullyObscured = FALSE;
	m_lookForDraw.drawsInMirror = FALSE;
	m_lookForDraw.noSave = BitTest( m_status, DRAWABLE_STATUS_NO_SAVE );
	m_lookForDraw.receivesDynamicLights = TRUE;
	m_lookForDraw.hasTintColor = FALSE;
	m_lookForDraw.hasSelectionColor = FALSE;
	m_lookForDraw.stealthLook = STEALTHLOOK_NONE;
	m_lookForDraw.stealthDrawnLook = STEALTHLOOK_NONE;
	m_lookForDraw.stealthFade = 0.0f;
	m_lookForDraw.stealthOverPaint = FALSE;
	m_lookForDraw.stealthAmber = 0.0f;
	m_lookForDraw.stealthEnemy = FALSE;
	m_lookForDraw.secondMaterialPassOpacity = 0.0f;
	m_lookForDraw.effectiveOpacity = 1.0f;
	m_lookForDraw.tintStatus = 0;
	m_lookForDraw.tintColor.Set( 0.0f, 0.0f, 0.0f );
	m_lookForDraw.selectionColor.Set( 0.0f, 0.0f, 0.0f );

	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
		m_modules[i] = NULL;

	m_stealthLook = STEALTHLOOK_NONE;
	m_stealthDrawnLook = STEALTHLOOK_NONE;
	m_stealthFade = 0.0f;
	m_stealthOverPaint = FALSE;
	m_stealthHeatHeld = 0.0f;
	m_stealthAmber = 0.0f;
	m_stealthShownSinceMs = 0;
	m_stealthShownLastMs = 0;
	m_stealthClockMs = 0;
	m_stealthLookKnown = FALSE;
	m_stealthEnemy = FALSE;
	m_stealthProvisionChecked = FALSE;
	m_stealthProvisionalFrame = 0;

	m_flashCount = 0;

	m_locoInfo = NULL;

	// sanity
	if( TheGameClient == NULL || thingTemplate == NULL )
	{

		assert( 0 );
		return;

	}  // end if

	m_instance.Make_Identity();
	m_instanceIsIdentity = true;

	//Real scaleFuzziness = thingTemplate->getInstanceScaleFuzziness();
	//Real fuzzyScale = ( 1.0f + GameClientRandomValueReal( -scaleFuzziness, scaleFuzziness ));
	m_instanceScale = thingTemplate->getAssetScale();// * fuzzyScale;

	// initially not bound to an object
	m_object = NULL;

	// tintStatusTracking
	m_tintStatus = 0;
	m_prevTintStatus = 0;

#ifdef DIRTY_CONDITION_FLAGS
	m_isModelDirty = true;
#endif

	m_hidden = false;
	m_hiddenByStealth = false;
	m_secondMaterialPassOpacity = 0.0f;
	m_drawableFullyObscuredByShroud = false;

  m_receivesDynamicLights = TRUE; // a good default... overridden by one of my draw modules if at all
	m_takesImpacts = FALSE;	// before the modules: one that draws hits sets it
	m_struckObjectID = INVALID_ID;
	m_iconUIHidden = FALSE;

	// allocate any modules we need to, we should keep
	// this at or near the end of the drawable construction so that we have
	// all the valid data about the thing when we create the module
	//

	//Filter out drawable modules which have been disabled because of game LOD.
	Int modIdx;
	Module** m;

	const ModuleInfo& drawMI = thingTemplate->getDrawModuleInfo();
	m_modules[MODULETYPE_DRAW - FIRST_DRAWABLE_MODULE_TYPE] = MSGNEW("ModulePtrs") Module*[drawMI.getCount()+1];	// pool[]ify
	m = m_modules[MODULETYPE_DRAW - FIRST_DRAWABLE_MODULE_TYPE];
	for (modIdx = 0; modIdx < drawMI.getCount(); ++modIdx)
	{
		const ModuleData* newModData = drawMI.getNthData(modIdx);
		if (TheGlobalData->m_useDrawModuleLOD && 
				newModData->getMinimumRequiredGameLOD() > TheGameLODManager->getStaticLODLevel())
			continue;
		*m++ = TheModuleFactory->newModule(this, drawMI.getNthName(modIdx), newModData, MODULETYPE_DRAW);
	}
	*m = NULL;

	m_clipFeedbackSlots = 0;
	for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			m_clipFeedbackSlots |= di->getProjectileClipFeedbackSlots();
	}

	const ModuleInfo& cuMI = thingTemplate->getClientUpdateModuleInfo();
	if (cuMI.getCount())
	{
		// since most things don't have CU modules, we allow this to be null!
		m_modules[MODULETYPE_CLIENT_UPDATE - FIRST_DRAWABLE_MODULE_TYPE] = MSGNEW("ModulePtrs") Module*[cuMI.getCount()+1];	// pool[]ify
		m = m_modules[MODULETYPE_CLIENT_UPDATE - FIRST_DRAWABLE_MODULE_TYPE];
		for (modIdx = 0; modIdx < cuMI.getCount(); ++modIdx)
		{
			const ModuleData* newModData = cuMI.getNthData(modIdx);

	/// @todo srj -- this is evil, we shouldn't look at the module name directly!
			if (thingTemplate->isKindOf(KINDOF_SHRUBBERY) && 
					!TheGlobalData->m_useTreeSway &&
					cuMI.getNthName(modIdx).compareNoCase("SwayClientUpdate") == 0)
				continue;

			*m++ = TheModuleFactory->newModule(this, cuMI.getNthName(modIdx), newModData, MODULETYPE_CLIENT_UPDATE);
		}
		*m = NULL;
	}

	/// allow for inter-Module resolution
	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
	{
		for (Module** m = m_modules[i]; m && *m; ++m)
			(*m)->onObjectCreated();
	}
	
	m_groupNumber = NULL;
	m_captionDisplayString = NULL;
	m_drawableInfo.m_drawable = this;
	m_drawableInfo.m_ghostObject = NULL;

	m_iconInfo = NULL;								// lazily allocate!
	m_selectionFlashEnvelope = NULL;	// lazily allocate!
	m_orderFlash = FALSE;
	m_hitFlashFrame = 0xffffffff;			// ActiveBody's "never hit" stamp
	m_colorTintEnvelope = NULL;				// lazily allocate!

	initStaticImages();

	// a drawable logic makes in a tick is a shell until the flush after it: its modules exist, so
	// everything logic asks of them (bones, barrels, launch points, the laser's client update) is
	// answered, and only the render objects wait
	if (tickDefersLifetime())
	{
		m_renderPending = TRUE;
		queueClientWork();
	}
	else
		buildRenderObjects();

  // If we are inside GameLogic::startNewGame(), then starting the ambient sound
  // will be taken care of by Drawable::onLevelStart(). It's important that we 
  // wait until Drawable::onLevelStart(), because we may have a customized ambient
  // sound which we'll only learn about after the constructor is finished. The
  // map maker may also have disabled the ambient sound; again, we only learn that
  // after the constructor is done.
  // By the same token, when loading from save, we may learn that the ambient sound 
  // is enabled or disabled in xfer(), and we may learn we have a customized sound there,
  // so don't start the ambient sound yet. 
  // This is all really traceable to the fact that stopAmbientSound() won't stop a sound which 
  // is in the middle of playing; it will only stop it when the current wavefile is finished.
  // So we have to be very careful of called startAmbientSound() because we can't "take it back" later.
  if ( TheGameLogic != NULL && !TheGameLogic->isLoadingMap() && TheGameState != NULL && !TheGameState->isInLoadGame() )
  {
  	startAmbientSound();
  }

}  // end Drawable

//-------------------------------------------------------------------------------------------------
/** Damage Numbers, per drawable with a body: the health it had at the last look, the drop gathered
	* since the last figure and the frame that figure rose.  The drop, not the body's last damage info:
	* the body merges hits inside its own window and keeps one record, so ten tanks firing in one tick
	* showed one tank's damage and a catch-up pass of several ticks lost the rest.  A rise (healing) only
	* moves the mark.  Kept here and not on Drawable, an entry for each drawable seen while the option is
	* on, taken away by the destructor.  updateDrawable also runs from the tick (StealthUpdate's disguise
	* calls it), so a call on the logic thread or one of its workers returns at once: the map and the
	* floating text list are the main thread's alone, and its next walk counts the drop.  The frames are
	* logic frames read on the client side; nothing here is written back.
	*
	* Only units and structures a weapon can hurt take a figure.  Helpers carry bodies too, and lose
	* health no player would call damage: a Dragon Tank's fire wall is a row of UNATTACKABLE segments
	* with an ImmortalBody that burn each other down to 1 health (a field of figures over bare ground),
	* and a crate's parachute (UNATTACKABLE, 100000 health) is killed the moment it lands, on the
	* Supply Drop Zone's pad.  A change of max health is no hit either: a body rescaled with
	* PRESERVE_RATIO (a lobby handicap when a garrison hands a building to its new owner, Hold the Line
	* ending on a whole army) loses health in proportion, and that drop only moves the mark. */
//-------------------------------------------------------------------------------------------------
struct DamageNumberState
{
	Real lastHealth;
	Real lastMaxHealth;
	Real pending;
	UnsignedInt shownFrame;
};
static std::map<DrawableID, DamageNumberState> theDamageNumbers;

static void showDamageNumber( Drawable *draw, const Object *obj, UnsignedInt now )
{
	if( LogicThread::t_isLogicThread || LogicThread::t_isLogicWorker )
		return;
	const BodyModuleInterface *body = obj->getBodyModule();
	if( body == NULL || TheInGameUI == NULL || TheGlobalData->m_headless )
		return;
	if( obj->isKindOf( KINDOF_UNATTACKABLE ) || !( obj->isKindOf( KINDOF_INFANTRY ) || obj->isKindOf( KINDOF_VEHICLE )
			|| obj->isKindOf( KINDOF_AIRCRAFT ) || obj->isKindOf( KINDOF_STRUCTURE ) ) )
		return;
	const UnsignedInt gather = LOGICFRAMES_PER_SECOND * 2 / 5;		// at most a figure every 0.4 wall seconds
	const Real health = body->getHealth();
	const Real maxHealth = body->getMaxHealth();
	std::map<DrawableID, DamageNumberState>::iterator it = theDamageNumbers.find( draw->getID() );
	if( it == theDamageNumbers.end() )
	{
		// first sight sets the mark and shows nothing; shownFrame a whole gather back (unsigned, so it
		// wraps alike early on) lets the first hit rise at once
		DamageNumberState fresh = { health, maxHealth, 0.0f, now - gather };
		theDamageNumbers.insert( std::make_pair( draw->getID(), fresh ) );
		return;
	}
	DamageNumberState &state = it->second;
	// a hit landing on the very look the max health changed goes uncounted; the rescale is the likelier drop
	if( maxHealth == state.lastMaxHealth )
		state.pending += max( 0.0f, state.lastHealth - health );
	state.lastHealth = health;
	state.lastMaxHealth = maxHealth;
	if( state.pending > 0.0f && now - state.shownFrame >= gather )
	{
		// what the player cannot see takes no figure: a stealthed unit, or one under fog or shroud
		if( !draw->isDrawableEffectivelyHidden() && !draw->getFullyObscuredByShroud() )
		{
			UnicodeString text;
			text.format( u"-%d", max( 1, REAL_TO_INT( state.pending + 0.5f ) ) );
			Coord3D at = *draw->getPosition();
			at.z += obj->getGeometryInfo().getMaxHeightAbovePosition();
			TheInGameUI->addFloatingText( text, &at, GameMakeColor( 255, 48, 48, 255 ) );	// the money text's loss red
		}
		state.pending = 0.0f;
		state.shownFrame = now;
	}
}

//-------------------------------------------------------------------------------------------------
/** Whether this is the unit's frame to splash, on a map with the wadeDepth key: twice a wall second,
	* counted from its ID, so a crowd's splashes spread over the frames. */
//-------------------------------------------------------------------------------------------------
static Bool isWadingSplashDue( const Object *obj, UnsignedInt now )
{
	const UnsignedInt SPLASH_FRAMES = LOGICFRAMES_PER_SECOND / 2;
	return TheTerrainLogic->getWadeDepth() > 0.0f && ( now + obj->getID() ) % SPLASH_FRAMES == 0;
}

//-------------------------------------------------------------------------------------------------
/** A unit walking through the shallows throws a little water up, the Water Splashes option's own spray,
	* foam and ring.  Client only, as showDamageNumber is; it makes particle systems, so isUpdateItsOwn
	* keeps a drawable whose frame it is off the walk's jobs. */
//-------------------------------------------------------------------------------------------------
static void splashWhileWading( Drawable *draw, const Object *obj, UnsignedInt now )
{
	if( LogicThread::t_isLogicThread || LogicThread::t_isLogicWorker || TheGlobalData->m_headless )
		return;
	if( !isWadingSplashDue( obj, now ) )
		return;
	Thing::CachePeek clientReadsLeaveNoCache;		// isAboveTerrain fills logic's altitude cache, on this machine alone
	if( obj->getLayer() != LAYER_GROUND || obj->isAboveTerrain() || obj->isEffectivelyDead() )
		return;
	const PhysicsBehavior *physics = obj->getPhysics();
	const Real SLOWEST_SPLASH = 0.1f;		// a unit nudged aside by its neighbours makes none
	if( physics == NULL || physics->getVelocityMagnitude() < SLOWEST_SPLASH )
		return;
	// a splash would give away a stealthed unit
	if( draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud() )
		return;
	const Real SPLASH_SHARE_OF_RADIUS = 0.35f;
	const Real LEAST_SPLASH = 3.0f;			// W3DGameClient::splashInWater draws no ring under this
	TheGameClient->splashInWater( obj->getPosition(), max( LEAST_SPLASH, SPLASH_SHARE_OF_RADIUS * obj->getGeometryInfo().getBoundingCircleRadius() ) );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Drawable::~Drawable()
{
	Int i;

	theDamageNumbers.erase( getID() );

	if( m_constructDisplayString )
		TheDisplayStringManager->freeDisplayString( m_constructDisplayString );
	m_constructDisplayString = NULL;

	if( m_supplyCashDisplayString )
		TheDisplayStringManager->freeDisplayString( m_supplyCashDisplayString );
	m_supplyCashDisplayString = NULL;

	if( m_chargeTimeDisplayString )
		TheDisplayStringManager->freeDisplayString( m_chargeTimeDisplayString );
	m_chargeTimeDisplayString = NULL;

	if ( m_captionDisplayString )
		TheDisplayStringManager->freeDisplayString( m_captionDisplayString );
	m_captionDisplayString = NULL;

	m_groupNumber = NULL;

	// delete any modules callbacks
	for (i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i)
	{
		for (Module** m = m_modules[i]; m && *m; ++m)
		{
			(*m)->deleteInstance();
			*m = NULL;	// in case other modules call findModule from their dtor!
		}
		delete [] m_modules[i]; 
		m_modules[i] = NULL;
	}

	// now, even inside a tick: nothing is left to stop it after the flush
	if (m_ambientSound)
		TheAudio->removeAudioEvent(m_ambientSound->m_event.getPlayingHandle());
	if (m_ambientSound)
	{
		m_ambientSound->deleteInstance();
		m_ambientSound = NULL;
	}

  clearCustomSoundAmbient( false );

	/// @todo this is nasty, we need a real general effects system
	// remove any entries that might be present from the ray effect system
	TheGameClient->removeFromRayEffects( this );

	// reset object to NULL so we never mistaken grab "dead" objects
	m_object = NULL;

	// delete any icons present
	if (m_iconInfo)
		m_iconInfo->deleteInstance();

	if (m_selectionFlashEnvelope)
		m_selectionFlashEnvelope->deleteInstance();

	if (m_colorTintEnvelope)
		m_colorTintEnvelope->deleteInstance();

	if (m_locoInfo)
	{
		m_locoInfo->deleteInstance();
		m_locoInfo = NULL;
	}
}

//-------------------------------------------------------------------------------------------------
/** Run from GameClient::destroyDrawable */
//-------------------------------------------------------------------------------------------------
void Drawable::onDestroy( void )
{

	//
	// run the onDelete on all modules present so they each have an opportunity to cleanup
	// anything they need to ... including talking to any other modules
	//
	for( Int i = 0; i < NUM_DRAWABLE_MODULE_TYPES; i++ )
	{

		for( Module** m = m_modules[ i ]; m && *m; ++m )
			(*m)->onDelete();

	}  // end for i

}  // end onDestroy

//-------------------------------------------------------------------------------------------------
Bool Drawable::isVisible()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if ((*dm)->isVisible())
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::getShouldAnimate( Bool considerPower ) const
{
	const Object *obj = getObject();
	if( obj == NULL && m_wreck )
		return FALSE;		// nor does one an EMP had stopped start again

	if (obj)
	{
		if (considerPower && obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED))
			return FALSE;

		if (obj->isDisabled())
		{
			if( 
         ! obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD )  && 
        // mal sez: helicopters just look goofy if they stop animating, so keep animating them, anyway

        (  obj->isDisabledByType( DISABLED_HACKED ) 
				|| obj->isDisabledByType( DISABLED_PARALYZED ) 
				|| obj->isDisabledByType( DISABLED_EMP ) 
				|| obj->isDisabledByType( DISABLED_SUBDUED ) 
				// srj sez: unmanned things also should not animate. (eg, gattling tanks,
				// which have a slight barrel animation even when at rest). if this causes
				// a problem, we will need to fix gattling tanks in another way.
				|| obj->isDisabledByType( DISABLED_UNMANNED ) )
        
				)
				return FALSE;

			if (considerPower && obj->isDisabledByType(DISABLED_UNDERPOWERED))
			{
				// We only pause animations if this draw module says so
				// By checking for the others first, we prevent underpower from allowing a True on an addition disable type
				return FALSE;
			}
		}
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool Drawable::clientOnly_getFirstRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform)
{
	DrawModule** dm = getDrawModules();
	const ObjectDrawInterface* di = (dm && *dm) ? (*dm)->getObjectDrawInterface() : NULL;
	if (di)
	{
		return di->clientOnly_getRenderObjInfo(pos, boundingSphereRadius, transform);
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** The bones, launch offsets and barrel counts logic reads skip a draw module the player's "extra
	* animations" option (m_useDrawModuleLOD) can leave out, on every machine, so one player's option
	* cannot change where another machine's shot leaves from.  Only logic's reads skip it, the tick's
	* and the map load's: an FX at a bone or a supply box count on the client reads every module drawn. */
static Bool skipsForLogic( const DrawModule *dm )
{
	return dm->isLODOptional() && ( TheGameLogic->isInGameLogicUpdate() || TheGameLogic->isLoadingMap() );
}

Bool Drawable::getProjectileLaunchOffset(WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if (skipsForLogic(*dm))
			continue;
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->getProjectileLaunchOffset(m_conditionState, wslot, specificBarrelToUse, launchPos, tur, turretRotPos, turretPitchPos))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationLoopDuration(UnsignedInt numFrames)
{
	// on the state the tick's condition flush builds, which the step list puts in front of it
	doClientWork( [this, numFrames]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->setAnimationLoopDuration(numFrames);
		}
	}, WORK_AFTER_FLUSH, TRUE );
}

//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationCompletionTime(UnsignedInt numFrames)
{
	doClientWork( [this, numFrames]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->setAnimationCompletionTime(numFrames);
		}
	}, WORK_AFTER_FLUSH, TRUE );
}

//Kris: Manually set a drawable's current animation to specific frame.
//-------------------------------------------------------------------------------------------------
void Drawable::setAnimationFrame( int frame )
{
	doClientWork( [this, frame]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->setAnimationFrame( frame );
		}
	}, WORK_AFTER_FLUSH, TRUE );
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateSubObjects()
{
	doClientWork( [this]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->updateSubObjects();
		}
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
void Drawable::showSubObject( const AsciiString& name, Bool show )
{
	doClientWork( [this, name, show]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->showSubObject( name, show );
		}
	}, WORK_AFTER_FLUSH );
}

#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
//-------------------------------------------------------------------------------------------------
/**
	This call asks, "In the current animation (if any) how far along are you, from 0.0f to 1.0f". 
*/
Real Drawable::getAnimationScrubScalar( void ) const // lorenzen
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			return di->getAnimationScrubScalar();
		}
	}
	
	return 0.0f;

}
#endif

//-------------------------------------------------------------------------------------------------
Int Drawable::getPristineBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	Int count = 0;
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if (maxBones <= 0)
			break;

		if (skipsForLogic(*dm))
			continue;

		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			Int subcount =
				di->getPristineBonePositionsForConditionState(m_conditionState, boneNamePrefix, startIndex, positions, transforms, maxBones);

			if (subcount > 0)
			{
				count += subcount;
				if (positions)
					positions += subcount;
				if (transforms)
					transforms += subcount;
				maxBones -= subcount;
			}
		}
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
Int Drawable::getCurrentClientBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const
{
	Int count = 0;
	// the bones as drawn; asked after the tick (the uplink cannon's raised antenna, FX at bones), where
	// what the tick deferred on this drawable is applied first
	LogicThread::TickReachesLiveModels liveModels;	// a tick beside the render waits out the shadow pass's poses
	for (DrawModule** dm = const_cast<Drawable*>(this)->getDrawModulesFlushed(); *dm; ++dm)
	{
		if (maxBones <= 0)
			break;
		if (skipsForLogic(*dm))
			continue;

		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
		{
			Int subcount = 
				di->getCurrentBonePositions(boneNamePrefix, startIndex, positions, transforms, maxBones);

			if (subcount > 0)
			{
				count += subcount;
				if (positions)
					positions += subcount;
				if (transforms)
					transforms += subcount;
				maxBones -= subcount;
			}
		}
	}
	return count;
}

//-------------------------------------------------------------------------------------------------
Bool Drawable::getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const
{
	// a laser's client update and the attached models ask; the bones have to be where the tick left the drawable
	LogicThread::TickReachesLiveModels liveModels;
	for (DrawModule** dm = const_cast<Drawable*>(this)->getDrawModulesFlushed(); *dm; ++dm)
	{
		if (skipsForLogic(*dm))
			continue;
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di && di->getCurrentWorldspaceClientBonePositions(boneName, transform))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecal(TerrainDecalType type)
{
	if (m_terrainDecalType == type)
		return;

	m_terrainDecalType=type;

	doClientWork( [this, type]() {
		DrawModule** dm = getDrawModulesNonDirty();

		//Only the first draw module gets a decal to prevent stacking.
		//Should be okay as long as we keep the primary object in the
		//first module.
		if (*dm)
			(*dm)->setTerrainDecal(type);
	}, WORK_AFTER_FLUSH );

}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecalSize(Real x, Real y)
{
	doClientWork( [this, x, y]() {
		DrawModule** dm = getDrawModulesNonDirty();

		if (*dm)
			(*dm)->setTerrainDecalSize(x,y);
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
void Drawable::setTerrainDecalFadeTarget(Real target, Real rate)
{
	if (m_decalOpacityFadeTarget != target)
	{
		m_decalOpacityFadeTarget = target;
		m_decalOpacityFadeRate = rate;
	}
	//else
	//	m_decalOpacityFadeRate = 0;

}

//-------------------------------------------------------------------------------------------------
void Drawable::setShadowsEnabled(Bool enable)
{
	// set status bit
	if( enable )
		setDrawableStatus( DRAWABLE_STATUS_SHADOWS );
	else
		clearDrawableStatus( DRAWABLE_STATUS_SHADOWS );

	doClientWork( [this, enable]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			(*dm)->setShadowsEnabled(enable);
		}
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
/**frees all shadow resources used by this module - used by Options screen.*/
void Drawable::releaseShadows(void)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->releaseShadows();
	}
}

//-------------------------------------------------------------------------------------------------
/**create shadow resources if not already present. Used by Options screen.*/
void Drawable::allocateShadows(void)
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->allocateShadows();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::setFullyObscuredByShroud(Bool fullyObscured)
{
	// passed on every frame while obscured, not only on the change: whether a building's shadow stays
	// in the fog can change under a flag that does not, when its ground goes from fogged to shrouded
	// or its snapshot is taken or freed
	if (m_drawableFullyObscuredByShroud != fullyObscured || fullyObscured)
	{
		doClientWork( [this, fullyObscured]() {
			for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
			{
				(*dm)->setFullyObscuredByShroud(fullyObscured);
			}
		}, WORK_AFTER_FLUSH );
		m_drawableFullyObscuredByShroud = fullyObscured;
	}
}

//-------------------------------------------------------------------------------------------------
/** Set drawable's "selected" status, if not already set.  Also update running
 * total count of selected drawables. */
//-------------------------------------------------------------------------------------------------
void Drawable::friend_setSelected( void ) 
{ 
	if(isSelected() == false)
	{
		m_selected = TRUE;
		onSelected();
	}

}			

//-------------------------------------------------------------------------------------------------
/** Clear drawable's "selected" status, if not already clear.  Also update running
 * total count of selected drawables. */
//-------------------------------------------------------------------------------------------------
void Drawable::friend_clearSelected( void ) 
{
	if(isSelected()) 
	{
		m_selected = FALSE;
		onUnselected();
	}
}

// ------------------------------------------------------------------------------------------------
/** Flash the drawable with the color */
// ------------------------------------------------------------------------------------------------
void Drawable::colorFlash( const RGBColor* color, UnsignedInt decayFrames, UnsignedInt attackFrames, UnsignedInt sustainAtPeak )
{
	if (m_colorTintEnvelope == NULL)
		m_colorTintEnvelope = newInstance(TintEnvelope);

	if( color )
	{
		m_colorTintEnvelope->play( color, attackFrames, decayFrames, sustainAtPeak);
	}
	else
	{
		RGBColor white;
		white.setFromInt(0xffffffff);
		m_colorTintEnvelope->play( &white );
	}

	// make sure the tint color is unlocked so we "fade back down" to normal
	clearDrawableStatus( DRAWABLE_STATUS_TINT_COLOR_LOCKED );
} 

// ------------------------------------------------------------------------------------------------
/** Tint a drawable a specified color */
// ------------------------------------------------------------------------------------------------
void Drawable::colorTint( const RGBColor* color )
{
	if( color )
	{
		// set the color via color flash
		colorFlash( color, 0, 0, TRUE );

		// lock the tint color so the flash never "fades back down"
		setDrawableStatus( DRAWABLE_STATUS_TINT_COLOR_LOCKED );

	}
	else
	{
		if (m_colorTintEnvelope == NULL)
			m_colorTintEnvelope = newInstance(TintEnvelope);

		// remove the tint applied to the object
		m_colorTintEnvelope->rest();

		// set the tint as unlocked so we can flash and stuff again
		clearDrawableStatus( DRAWABLE_STATUS_TINT_COLOR_LOCKED );

	}

}

//-------------------------------------------------------------------------------------------------
/** Gathering point for all things besides actual selection that must happen on selection */
//-------------------------------------------------------------------------------------------------
void Drawable::onSelected()
{

	flashAsSelected();//much simpler
	
	Object* obj = getObject();
	if ( obj )
	{
		ContainModuleInterface* contain = obj->getContain();
		if ( contain )
		{
			contain->clientVisibleContainedFlashAsSelected();
		}
	}

}  // end onSelected

//-------------------------------------------------------------------------------------------------
/** Gathering point for all things besides actual selection that must happen on deselection */
//-------------------------------------------------------------------------------------------------
void Drawable::onUnselected()
{
	// nothing
}

//-------------------------------------------------------------------------------------------------
/** get FX color value to add to ALL LIGHTS when drawing */
//-------------------------------------------------------------------------------------------------
const Vector3 * Drawable::getTintColor( void ) const
{
	if( LogicThread::isInsideWindow() )
		return m_lookForDraw.hasTintColor ? &m_lookForDraw.tintColor : NULL;
	if ( m_colorTintEnvelope )
	{
		if (m_colorTintEnvelope->isEffective())
		{
			return m_colorTintEnvelope->getColor();
		}
	}

	return NULL;

}
//-------------------------------------------------------------------------------------------------
/** The tint an order's target blips in: the local player's house colour, made once a sync point by
	* Drawable_flashOrderTargets. One for every drawable, since every flash is the same player's order. */
static Vector3 s_orderFlashTint( 0.55f, -0.2f, -0.2f );

//-------------------------------------------------------------------------------------------------
/** get SELECTION color value to add to ALL LIGHTS when drawing */
//-------------------------------------------------------------------------------------------------
const Vector3 * Drawable::getSelectionColor( void )	const
{
	if( LogicThread::isInsideWindow() )
		return m_lookForDraw.hasSelectionColor ? &m_lookForDraw.selectionColor : NULL;
	// the target of the local player's order, lit for a blip in his own colour (Drawable_flashOrderTargets)
	if( m_orderFlash )
		return &s_orderFlashTint;
	if (m_selectionFlashEnvelope)
	{
		if (m_selectionFlashEnvelope->isEffective())
		{
			return m_selectionFlashEnvelope->getColor();
		}
	}

	return NULL;

}

		
//-------------------------------------------------------------------------------------------------
/** fades the object out gradually...how gradually is determined by number of frames */
//-------------------------------------------------------------------------------------------------
void Drawable::fadeOut( UnsignedInt frames )		///< cloak object
{
	setDrawableOpacity(1.0);
	m_fadeMode = FADING_OUT;
	m_timeToFade = frames;
	m_timeElapsedFade = 0;
}

//-------------------------------------------------------------------------------------------------
/** fades the object in gradually...how gradually is determined by number of frames */
//-------------------------------------------------------------------------------------------------
void Drawable::fadeIn( UnsignedInt frames )		///< decloak object
{
	setDrawableOpacity(0.0);
	m_fadeMode = FADING_IN;
	m_timeToFade = frames;
	m_timeElapsedFade = 0;
}


//-------------------------------------------------------------------------------------------------
const Real Drawable::getScale (void) const 
{ 
	return m_instanceScale; 
//	return getTemplate()->getAssetScale(); 
}

//-------------------------------------------------------------------------------------------------
/** The Buildings Break option, for a building that is about to vanish or swap to rubble in one frame: it
	hands over its model as it stands, which is why this comes before the rubble state.  What stages its
	own end keeps it: EA's high rises, towers that topple, a slow death and a landmark bridge's animation.
	A wall goes as EA has it go. */
//-------------------------------------------------------------------------------------------------
void Drawable::startCollapse()
{
	const Object *obj = getObject();
	if (obj == NULL || !isKindOf(KINDOF_STRUCTURE) || isKindOf(KINDOF_BRIDGE) || isKindOf(KINDOF_BRIDGE_TOWER)
		|| isKindOf(KINDOF_DEFENSIVE_WALL) || isKindOf(KINDOF_WALK_ON_TOP_OF_WALL)
		|| obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return;
	static const NameKeyType collapseKey = NAMEKEY("StructureCollapseUpdate");
	static const NameKeyType toppleKey = NAMEKEY("StructureToppleUpdate");
	static const NameKeyType slowDeathKey = NAMEKEY("SlowDeathBehavior");
	if (obj->findUpdateModule(collapseKey) || obj->findUpdateModule(toppleKey) || obj->findUpdateModule(slowDeathKey))
		return;
	// the template's: by now the body has put the object's own geometry at rubble height
	const Real height = obj->getTemplate()->getTemplateGeometryInfo().getMaxHeightAbovePosition();
	doClientWork( [this, height]() { TheGameClient->structureCollapsing( this, height ); }, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
void Drawable::reactToImpact( const Coord3D &pos, Real radius, const Coord3D *source, DamageType damageType )
{
	if( !m_takesImpacts )
		return;
	const Bool hasSource = source != NULL;
	const Coord3D from = hasSource ? *source : pos;
	doClientWork( [this, pos, radius, hasSource, from, damageType]() {
		for( DrawModule **dm = getDrawModulesNonDirty(); *dm; ++dm )
			(*dm)->reactToImpact( pos, radius, hasSource ? &from : NULL, damageType );
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::reactToBodyDamageStateChange(BodyDamageType newState)
{
	if (newState == BODY_RUBBLE && TheGlobalData->m_structureCollapse && !TheGameLogic->isLoadingMap())
		startCollapse();

	static const ModelConditionFlagType TheDamageMap[BODYDAMAGETYPE_COUNT] =
	{
		MODELCONDITION_INVALID,
		MODELCONDITION_DAMAGED,
		MODELCONDITION_REALLY_DAMAGED,
		MODELCONDITION_RUBBLE,
	};

	ModelConditionFlags newDamage;
	if (TheDamageMap[newState] != MODELCONDITION_INVALID)
		newDamage.set(TheDamageMap[newState]);

	clearAndSetModelConditionFlags(
		MAKE_MODELCONDITION_MASK3(MODELCONDITION_DAMAGED, MODELCONDITION_REALLY_DAMAGED, MODELCONDITION_RUBBLE), 
		newDamage);

  // When loading map, ambient sound starting is handled by onLevelStart(), so that we can
  // correctly react to customizations
  if ( !TheGameLogic->isLoadingMap() )
 	  startAmbientSound(newState, TheGlobalData->m_timeOfDay);

	if (newState == BODY_RUBBLE && !TheGameLogic->isLoadingMap() && getObject() && isKindOf(KINDOF_STRUCTURE) && !isKindOf(KINDOF_BRIDGE))
		TheGameClient->structureFell(getPosition(), getObject()->getGeometryInfo().getBoundingCircleRadius());
}

//-------------------------------------------------------------------------------------------------
void Drawable::setEffectiveOpacity( Real pulseFactor, Real explicitOpacity /* = -1.0f */)
{
	if( explicitOpacity != -1.0f )
	{
		m_stealthOpacity = MIN( 1.0f, MAX( 0.0f, explicitOpacity ) );
	}

	Real pf = MIN(1.0f, MAX(0.0f, pulseFactor));

	Real pulseMargin = (1.0f - m_stealthOpacity);
	Real pulseAmount = pulseMargin * pf;

	m_effectiveStealthOpacity = m_stealthOpacity + pulseAmount; 
}		///< get alpha/opacity value used to override defaults when drawing.



//-------------------------------------------------------------------------------------------------
void Drawable::imitateStealthLook( Drawable& otherDraw )
{
  m_stealthOpacity = otherDraw.friend_getStealthOpacity();
  m_explicitOpacity = otherDraw.friend_getExplicitOpacity();
  m_effectiveStealthOpacity = otherDraw.friend_getEffectiveStealthOpacity();
  m_hidden = otherDraw.isDrawableEffectivelyHidden();
  m_hiddenByStealth = otherDraw.isDrawableEffectivelyHidden();
  m_stealthLook = otherDraw.getStealthLook();
  m_stealthDrawnLook = otherDraw.getStealthDrawnLook();
  m_stealthFade = otherDraw.getStealthFade();
  m_stealthOverPaint = otherDraw.getStealthOverPaint();
  m_stealthAmber = otherDraw.getStealthAmber();
  m_stealthEnemy = otherDraw.getStealthEnemy();
  m_secondMaterialPassOpacity = otherDraw.getSecondMaterialPassOpacity();

}









//-------------------------------------------------------------------------------------------------
Bool Drawable::isUpdateItsOwn( void ) const
{
	ClientUpdateModule const **clientUpdates = getClientUpdateModules();
	return ( clientUpdates == NULL || *clientUpdates == NULL )
		&& m_ambientSound == NULL
		&& m_fadeMode == FADING_NONE
		&& m_terrainDecalType == TERRAIN_DECAL_NONE
		&& m_expirationDate == 0
		&& m_flashCount <= 0
		&& m_prevTintStatus == m_tintStatus		// a change may make the envelope
		// ponytail: both options are off by default; with either on, every drawable goes the slow way
		&& !TheGlobalData->m_hitFlash && !TheGlobalData->m_damageNumbers
		&& ( getObject() == NULL || !isWadingSplashDue( getObject(), TheGameLogic->getFrame() ) );
}

//-------------------------------------------------------------------------------------------------
/** update is called once per frame */
//-------------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(updateDrawable)
void Drawable::updateDrawable( void )
{
	USE_PERF_TIMER(updateDrawable)

	UnsignedInt now = TheGameLogic->getFrame();
	Object *obj = getObject();

	{
		for (ClientUpdateModule** cu = getClientUpdateModules(); cu && *cu; ++cu)
		{
			(*cu)->clientUpdate();
		}
	}

	{

		// handle fading in or out
		if (m_fadeMode != FADING_NONE)
		{
			Real numer = (m_fadeMode == FADING_IN) ? (m_timeElapsedFade) : (m_timeToFade-m_timeElapsedFade);

			setDrawableOpacity(numer/(Real)m_timeToFade);
			++m_timeElapsedFade;
			
			if (m_timeElapsedFade > m_timeToFade)
				m_fadeMode = FADING_NONE;
		}
	}


	if ( getTerrainDecalType() != TERRAIN_DECAL_NONE )
	{
		DrawModule** dm = getDrawModules();

		if (*dm)
		{
			if (m_decalOpacityFadeRate != 0)
			{
				//LERP
				(*dm)->setTerrainDecalOpacity(m_decalOpacity);
				m_decalOpacity += m_decalOpacityFadeRate;
			}
			//---------------

			if (m_decalOpacityFadeRate < 0 && m_decalOpacity <= 0 )
			{
				m_decalOpacityFadeRate = 0.0f;
				m_decalOpacity = 0.0f;
				this->setTerrainDecal(TERRAIN_DECAL_NONE);
			}
			else if (m_decalOpacityFadeRate > 0 && m_decalOpacity >= 1.0f)
			{
				m_decalOpacity = 1.0f;
				m_decalOpacityFadeRate = 0.0f;
				(*dm)->setTerrainDecalOpacity(m_decalOpacity);
			}

		}//end if (*dm)
	}
	else
		m_decalOpacity = 0;


	{

		if (m_expirationDate != 0 && now >= m_expirationDate)
		{
			DEBUG_ASSERTCRASH(obj == NULL, ("Drawables with Objects should not have expiration dates!"));
			TheGameClient->destroyDrawable(this);
			return;
		}
	}

	{

		if (m_flashCount > 0  && (TheGameClient->getFrame() % DRAWABLE_FRAMES_PER_FLASH) == 0)
		{
			RGBColor tmp;
			tmp.setFromInt(clientColor(m_flashColor));
			colorFlash(&tmp);
			m_flashCount--;
		}
	}

	//Lets figure out whether we should be changing colors right about now
	// we'll use an ifelseif ladder since we are scanning bits
	if( m_prevTintStatus != m_tintStatus )// edge test 
	{
		if ( testTintStatus( TINT_STATUS_DISABLED ) )
		{
			if (m_colorTintEnvelope == NULL)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->play( &DARK_GRAY_DISABLED_COLOR, ConvertRetailFrames(30), ConvertRetailFrames(30), SUSTAIN_INDEFINITELY);
		}
		else if( testTintStatus(TINT_STATUS_GAINING_SUBDUAL_DAMAGE) )
		{
			// Disabled has precendence, so it goes first
			if (m_colorTintEnvelope == NULL)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->play( &SUBDUAL_DAMAGE_COLOR, ConvertRetailFrames(150), ConvertRetailFrames(150), SUSTAIN_INDEFINITELY);
		}
		else if( testTintStatus(TINT_STATUS_FRENZY) )
		{
			// Disabled has precendence, so it goes first
			if (m_colorTintEnvelope == NULL)
				m_colorTintEnvelope = newInstance(TintEnvelope);

      m_colorTintEnvelope->play( isKindOf( KINDOF_INFANTRY) ? &FRENZY_COLOR_INFANTRY:&FRENZY_COLOR, ConvertRetailFrames(30), ConvertRetailFrames(30), SUSTAIN_INDEFINITELY);
		
    }
//		else if ( testTintStatus( TINT_STATUS_POISONED) )
//		{
//			if (m_colorTintEnvelope == NULL)
//				m_colorTintEnvelope = newInstance(TintEnvelope);
//			m_colorTintEnvelope->play( &SICKLY_GREEN_POISONED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
//		}
//		else if ( testTintStatus( TINT_STATUS_IRRADIATED) )
//		{
//			if (m_colorTintEnvelope == NULL)
//				m_colorTintEnvelope = newInstance(TintEnvelope);
//			m_colorTintEnvelope->play( &RED_IRRADIATED_COLOR, 30, 30, SUSTAIN_INDEFINITELY);
//		}
		else 
		{ 
			// NO TINTING SHOULD BE PRESENT
			if (m_colorTintEnvelope == NULL)
				m_colorTintEnvelope = newInstance(TintEnvelope);
			m_colorTintEnvelope->release(); // head on back to normal, now
		}

	}

	m_prevTintStatus = m_tintStatus;//for next frame

	if ( obj )
	{
		if ( ! obj->isEffectivelyDead() )
			clearTintStatus( TINT_STATUS_IRRADIATED); // so the res glow stops when not exposed
	}

	if (m_colorTintEnvelope)
	  m_colorTintEnvelope->update(); // defector fx, disable fx, etc...

	// Hit Flash: the body stamps the frame it last took damage (healing does not stamp it), and a new
	// stamp lights the drawable through the selection flash's envelope.  Read here, outside the render
	// window, like the dead check above; the logic never sees the option.  Skipped when the tick runs
	// this (StealthUpdate's disguise), as Damage Numbers is: the next client walk takes the stamp.
	if( TheGlobalData->m_hitFlash && obj && !LogicThread::t_isLogicThread && !LogicThread::t_isLogicWorker )
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		const UnsignedInt hitFrame = body ? body->getLastDamageTimestamp() : 0xffffffff;
		const UnsignedInt flashFrames = LOGICFRAMES_PER_SECOND / 5;	// a fifth of a wall second: the client walk runs once a tick
		const UnsignedInt cooldownFrames = LOGICFRAMES_PER_SECOND * 3 / 5;	// at most one flash every 0.6 wall seconds
		if( Drawable_hitFlashDue( hitFrame, m_hitFlashFrame, now, flashFrames, cooldownFrames ) && !obj->isEffectivelyDead() )
		{
			// W3DScene adds this to every scene light's diffuse and to the ambient, so it lands three or
			// four times over: a positive green and blue brightened every channel and a struck tan tank
			// clamped to white.  Red reads by taking green and blue away, as Frenzy's infantry tint does,
			// and only a little of it: summed about twice over on a face (ambient plus the lights it
			// faces), 0.15/-0.2 painted a whole Battlemaster red.  This is a hint on the shaded paint;
			// an overbright sunlit face mostly clamps it away.
			static const RGBColor HIT_FLASH_COLOR = { 0.04f, -0.05f, -0.05f };
			if( m_selectionFlashEnvelope == NULL )
				m_selectionFlashEnvelope = newInstance(TintEnvelope);
			m_selectionFlashEnvelope->play( &HIT_FLASH_COLOR, 0, flashFrames );
			m_hitFlashFrame = hitFrame;
		}
	}

	// Damage Numbers: the body's health drop, read in the same place, and the figure on the floating text line
	if( TheGlobalData->m_damageNumbers && obj )
		showDamageNumber( this, obj, now );

	if( obj )
		splashWhileWading( this, obj, now );

	if (m_selectionFlashEnvelope)
		m_selectionFlashEnvelope->update(); // selection flashing

	//If we have an ambient sound, and we aren't currently playing it, attempt to play it now.
  // However, if the attached sound is a one-shot (non-looping) sound, don't restart it -- only
  // start it ONCE. The problem is, looping sounds need to keep being restarted. Why? Because 
  // MilesAudioManager will kill the sound (in MilesAudioManager::processPlayingList) if gets 
  // out of range. Looping ambient sounds need to restart if the user moves back into range.
  // The MilesAudioManager doesn't handle this, so we need to keep checking looping sounds 
  // to see if they are in range. But this messes up non-looping sounds -- they keep looping!
  // End result: a hack of testing the looping bit and only restarting the sound if the looping
  // bit is on and the loop count is 0 (loop forever).
  if( m_ambientSound && m_ambientSoundEnabled && m_ambientSoundEnabledFromScript && 
      !m_ambientSound->m_event.getEventName().isEmpty() && !m_ambientSound->m_event.isCurrentlyPlaying() ) 
  {
    const AudioEventInfo * eventInfo = m_ambientSound->m_event.getAudioEventInfo();

    if ( eventInfo == NULL && TheAudio != NULL )
    {
      // We'll need this in a second anyway so cache it
      TheAudio->getInfoForAudioEvent( &m_ambientSound->m_event );
      eventInfo = m_ambientSound->m_event.getAudioEventInfo();
    }

    if ( eventInfo == NULL || ( eventInfo->isPermanentSound() ) )
    {
  		startAmbientSound();
    }
 	}
}	
 
//-------------------------------------------------------------------------------------------------
// Called just after the level loads. Only called for NEW games, not save games.
void Drawable::onLevelStart()
{
  // Make sure the current ambient sound is playing if it should be playing. Needed because
  // the call to startAmbientSound in the constructor is too early to
  // actually start the sound if the constructor is called during level load. 
  if( m_ambientSoundEnabled && m_ambientSoundEnabledFromScript && 
      ( m_ambientSound == NULL || 
        ( !m_ambientSound->m_event.getEventName().isEmpty() && !m_ambientSound->m_event.isCurrentlyPlaying() ) ) )
  {
    // Unlike the check in the update() function, we want to do this for looping & one-shot sounds equally
    startAmbientSound();
  }
}

//-------------------------------------------------------------------------------------------------
void Drawable::flashAsSelected( const RGBColor *color ) ///< drawable takes care of the details if you spec no color
{
	if (m_selectionFlashEnvelope == NULL)
		m_selectionFlashEnvelope = newInstance(TintEnvelope);

	if ( color )
	{
		m_selectionFlashEnvelope->play( color, 0, DEF_DECAY_FRAMES );
	}
	else
	{
		Object *obj = getObject();
		if (obj)
		{
			RGBColor tempColor; 
			if (TheGlobalData->m_selectionFlashHouseColor)
				tempColor.setFromInt(clientColor(obj->getIndicatorColor()));
			else
				tempColor.setFromInt(0xffffffff);//white

			Real saturation = TheGlobalData->m_selectionFlashSaturationFactor;
			saturateRGB( tempColor, saturation );
			m_selectionFlashEnvelope->play( &tempColor, 0, DEF_DECAY_FRAMES );

		}
	}
}

//-------------------------------------------------------------------------------------------------
/// An aircraft on its way down or lying where it came down, outside Classic graphics.
static Bool isShotDown( const Object *object )
{
	return object->isEffectivelyDead() && object->isKindOf( KINDOF_AIRCRAFT ) && !TheGlobalData->m_classicGraphics;
}

//-------------------------------------------------------------------------------------------------
void Drawable::applyPhysicsXform(Matrix3D* mtx)
{
	const Object *obj = getObject();

 	Bool frozen = TheTacticalView->isTimeFrozen() && !TheTacticalView->isCameraMovementFinished();
 	frozen = frozen || TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript();
	if( !obj || !TheGlobalData->m_showClientPhysics || frozen )
		return;
	// a helicopter shot down is held where it lies until it blows up, and lies there on its side
	if( obj->isDisabledByType( DISABLED_HELD ) && !isShotDown( obj ) )
		return;
	PhysicsXformInfo info;
	if (calcPhysicsXform(info))
	{
		if( info.m_isFalling )
		{
			// a fighter corkscrews on the logic's roll, which is undone for the pitch: its nose stays on the path
			const Matrix3D *facing = getTransformMatrix();
			const Real rolled = WWMath::Atan2( (*facing)[2][1], (*facing)[2][2] );
			mtx->Translate( 0.0f, 0.0f, info.m_totalZ );
			mtx->Rotate_X( -rolled );
			mtx->Rotate_Y( info.m_totalPitch );
			mtx->Rotate_X( rolled - info.m_totalRoll );
			return;
		}
		mtx->Translate(0.0f, 0.0f, info.m_totalZ);
		mtx->Rotate_Y( info.m_totalPitch );
		mtx->Rotate_X( -info.m_totalRoll - m_rocking.rolledAt( TheGameLogic->getFrame() ) );
		mtx->Rotate_Z( info.m_totalYaw );

	}
}

//-------------------------------------------------------------------------------------------------
Real Drawable::Rocking::rolledAt( UnsignedInt frame ) const
{
	if( frame < startFrame || frame >= startFrame + frames )
		return 0.0f;
	const Real done = (Real)( frame - startFrame ) / frames;
	return angle * (Real)( sin( PI * done ) * sin( 2.0f * PI * times * done ) );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool Drawable::calcPhysicsXform(PhysicsXformInfo& info)
{
	const Object* obj = getObject();
	const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : NULL;
	Bool hasPhysicsXform = false;
	if (ai)
	{
		const Locomotor *locomotor = ai->getCurLocomotor();
		if (locomotor) 
		{
			switch (locomotor->getAppearance())
			{
				case LOCO_WHEELS_FOUR:
				case LOCO_MOTORCYCLE:
				case LOCO_TREADS:
					calcPhysicsXformGround(locomotor, info);
					hasPhysicsXform = true;
					break;
				case LOCO_HOVER:
				case LOCO_WINGS:
					if( isShotDown( obj ) )
						calcPhysicsXformFalling( locomotor, obj, info );
					else
						calcPhysicsXformHoverOrWings(locomotor, info);
					hasPhysicsXform = true;
					break;
				case LOCO_THRUST:	
					calcPhysicsXformThrust(locomotor, info);
					hasPhysicsXform = true;
					break;
			}
		}
	}

  if (hasPhysicsXform)
  {
    // HOTFIX: Ensure that we are not passing denormalized values back to caller
    // @todo remove hotfix
    if (info.m_totalPitch>-1e-20f&&info.m_totalPitch<1e-20f)
      info.m_totalPitch=0.f;
    if (info.m_totalRoll>-1e-20f&&info.m_totalRoll<1e-20f)
      info.m_totalRoll=0.f;
    if (info.m_totalYaw>-1e-20f&&info.m_totalYaw<1e-20f)
      info.m_totalYaw=0.f;
    if (info.m_totalZ>-1e-20f&&info.m_totalZ<1e-20f)
      info.m_totalZ=0.f;
  }

	return hasPhysicsXform;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformThrust( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	Real THRUST_ROLL = locomotor->getThrustRoll();
	Real WOBBLE_RATE = locomotor->getWobbleRate();
	Real MAX_WOBBLE  = locomotor->getMaxWobble();
	Real MIN_WOBBLE  = locomotor->getMinWobble();

	//
	// this is a kind of quick thrust implementation cause we need scud missiles to wobble *now*,
	// we deal with just adjusting pitch, yaw, and roll just a little bit
	//

	// stepped on the retail clock, every second logic frame, which the rates above were written for
	UnsignedInt now = TheGameLogic->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
	Bool step = now != m_locoInfo->m_airFrame;
	m_locoInfo->m_airFrame = now;

	if( WOBBLE_RATE && step )
	{

		if( m_locoInfo->m_wobble >= 1.0f )
		{

			if( m_locoInfo->m_pitch < MAX_WOBBLE - WOBBLE_RATE * 2 )
			{

				m_locoInfo->m_pitch += WOBBLE_RATE;
				m_locoInfo->m_yaw += WOBBLE_RATE;

			}  // end if
			else
			{

				m_locoInfo->m_pitch += (WOBBLE_RATE / 2.0f);
				m_locoInfo->m_yaw += (WOBBLE_RATE / 2.0f);

			}  // end else

			if( m_locoInfo->m_pitch >= MAX_WOBBLE )
				m_locoInfo->m_wobble = -1.0f;

		}  // end if
		else
		{

			if( m_locoInfo->m_pitch >= MIN_WOBBLE + WOBBLE_RATE * 2.0f )
			{

				m_locoInfo->m_pitch -= WOBBLE_RATE;
				m_locoInfo->m_yaw -= WOBBLE_RATE;

			}  // end if
			else
			{

				m_locoInfo->m_pitch -= (WOBBLE_RATE / 2.0f);
				m_locoInfo->m_yaw -= (WOBBLE_RATE / 2.0f);

			}  // end else
			if( m_locoInfo->m_pitch <= MIN_WOBBLE )
				m_locoInfo->m_wobble = 1.0f;

		}  // end else

	}  // end if, wobble exists

	if( WOBBLE_RATE )
	{

		info.m_totalPitch = m_locoInfo->m_pitch;
		info.m_totalYaw = m_locoInfo->m_yaw;

	}  // end if

	if( THRUST_ROLL )
	{

		if( step )
			m_locoInfo->m_roll += THRUST_ROLL;
		info.m_totalRoll = m_locoInfo->m_roll;

	}  // end if

}

//-------------------------------------------------------------------------------------------------
/// How far a helicopter tipped about its middle has to come up not to have half its side in the ground.
static Real liftOnItsSide( const ThingTemplate *helicopter, Real leftWingDown )
{
	const Real BODY_SHARE = 0.25f;		// of the length: the Helix's cylinder is as wide as its rotors
	const GeometryInfo &geometry = helicopter->getTemplateGeometryInfo();
	const Real halfWidth = min( geometry.getMinorRadius(), geometry.getMajorRadius() * BODY_SHARE );
	return WWMath::Sin( (Real)fabs( leftWingDown ) ) * halfWidth;
}

//-------------------------------------------------------------------------------------------------
/** An aircraft shot down (AircraftCrash.h), from the lean it was last drawn at, on the retail clock as
	* the living ones are. */
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformFalling( const Locomotor *locomotor, const Object *object, PhysicsXformInfo& info )
{
	const UnsignedInt MOST_STEPS = 4;			// after a longer gap (hidden, out of view) it catches up no further
	const Real FULL_FALL_SPEED = 120.0f;	// units a game second
	const Real ROLLED = 0.001f;						// radians: the logic turns this one's roll itself
	if( m_locoInfo == NULL )
		m_locoInfo = newInstance( DrawableLocoInfo );
	const PhysicsBehavior *physics = object->getPhysics();
	if( physics == NULL )
		return;

	const UnsignedInt now = TheGameLogic->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
	const UnsignedInt steps = min( now - m_locoInfo->m_airFrame, MOST_STEPS );
	m_locoInfo->m_airFrame = now;
	const Coord3D *velocity = physics->getVelocity();
	const Real side = ( getID() & 1 ) ? 1.0f : -1.0f;
	const Bool isDown = object->isDisabledByType( DISABLED_HELD );
	const Real pathDown = WWMath::Atan2( -velocity->z, WWMath::Sqrt( sqr( velocity->x ) + sqr( velocity->y ) ) );
	const Real fallShare = clamp( 0.0f, -velocity->z * LOGICFRAMES_PER_GAME_SECOND / FULL_FALL_SPEED, 1.0f );
	const Bool isRolledByLogic = fabs( (*getTransformMatrix())[2][1] ) > ROLLED;
	FallLean lean = { m_locoInfo->m_airPitch, m_locoInfo->m_airRoll, m_locoInfo->m_rollRate };
	for( UnsignedInt step = 0; step < steps; ++step )
	{
		if( locomotor->getAppearance() == LOCO_WINGS )
			lean.stepPlane( pathDown, side, isRolledByLogic );
		else if( isDown )
			lean.stepDown( side );
		else
			lean.stepHelicopter( fallShare, side, now + step );
	}
	m_locoInfo->m_airPitch = lean.noseDown;
	m_locoInfo->m_airRoll = lean.leftWingDown;
	m_locoInfo->m_rollRate = lean.rollRate;

	info.m_isFalling = TRUE;
	info.m_totalPitch = lean.noseDown;
	info.m_totalRoll = lean.leftWingDown;
	if( isDown )
		info.m_totalZ = liftOnItsSide( getTemplate(), lean.leftWingDown );
}

//-------------------------------------------------------------------------------------------------
/** The hull a helicopter leaves is a new object with a new drawable, and lies on the side the
	* helicopter was coming down on.  At rest, not as it was last drawn: a Chinook blows up the moment it
	* hits, with its nose still down.  Asked once that one's object has gone. */
//-------------------------------------------------------------------------------------------------
void Drawable::lieAs( const Drawable *fallen )
{
	const DrawableLocoInfo *lay = fallen->m_locoInfo;
	if( lay == NULL || TheGlobalData->m_classicGraphics )
		return;		// never drawn, or drawn level
	const Real leftWingDown = FallLean::getRestingLean( lay->m_airRoll < 0.0f ? -1.0f : 1.0f );
	Matrix3D lying( true );
	lying.Translate( 0.0f, 0.0f, liftOnItsSide( fallen->getTemplate(), leftWingDown ) );
	lying.Rotate_X( -leftWingDown );
	setInstanceMatrix( &lying );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformHoverOrWings( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real Z_VEL_PITCH_COEFF = locomotor->getPitchByZVelCoef();	
	const Real FORWARD_VEL_COEFF = locomotor->getForwardVelCoef();	
	const Real LATERAL_VEL_COEFF = locomotor->getLateralVelCoef();	
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();	
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();	
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();	


	// get object from logic
	Object *obj = getObject();
	if (obj == NULL)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL)
		return;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == NULL)
		return;

	// get our position and direction vector
//const Coord3D *pos = getPosition();
	const Coord3D* dir = getUnitDirectionVector2D();
	const Coord3D* accel = physics->getAcceleration();
	const Coord3D* vel = physics->getVelocity();

	/* Stepped on the retail clock, every second logic frame, so the springs, the locomotor's stiffness,
		 damping and correction rates and the lean's ease frames keep the timing they were tuned at; the
		 logic frame in between draws the last result, as calcPhysicsXformGround does. */
	UnsignedInt now = TheGameLogic->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
	if (now == m_locoInfo->m_airFrame)
	{
		info.m_totalPitch = m_locoInfo->m_airPitch;
		info.m_totalRoll = m_locoInfo->m_airRoll;
		info.m_totalYaw = m_locoInfo->m_airYaw;
		info.m_totalZ = 0.0f;
		return;
	}
	UnsignedInt elapsed = now - m_locoInfo->m_airFrame;
	m_locoInfo->m_airFrame = now;

	/* A jet banks into its turn and pitches with its climb. The bank is the lateral acceleration of
		 the turn, speed times turn rate, against the full pull of its wings (Locomotor::getJetPull):
		 JET_MAX_BANK at the full pull and level flying straight. The logic eases the turn in and out,
		 so the bank rolls with it, and through level when a turn reverses. The turn rate is the
		 locomotor's own, not the heading's change since the last drawn frame: that one was unknown
		 for a jet coming into view, which rolled it level and back into its turn as it appeared. The
		 pitch is the climb angle, clamped, plus a few degrees of nose-up while it flies slow, the
		 attitude it comes in to land with, fading out over the last few feet so the nose comes down
		 after the wheels touch.

		 Both are eased here over JET_EASE_FRAMES. The logic flies the quickest turn there is, so a
		 2 degree correction on a chase or a path corner rolls the wings 15 degrees in and straight out
		 again inside a third of a second, and a jet doing that every few seconds rocked its wings
		 the whole time it flew. Over 6 retail frames nearly all of those flicks stay under 8 degrees
		 while a real turn still reaches the full bank, a fifth of a second behind it (2026-10-26, a
		 four-player Hard match: 1.8 flicks of 8 degrees or more that turned the nose less than 5, a
		 flight-minute a jet, at 3 frames, 0.2 at 6). The pitch ease also
		 takes out the lift's frame-to-frame ripple. After a gap in the drawing both start from where
		 the jet is, not from where it was last seen. The springs below are left holding the same
		 attitude, so a jet that dies falls from where it was. */
	if (locomotor->isJet(obj))
	{
		const Real JET_MAX_BANK = 1.1f;				// radians, about 63 degrees, at the full pull of the wings
		const Real JET_MAX_CLIMB = 0.35f;			// radians, about 20 degrees, nose up or down
		const Real JET_SLOW_NOSE_UP = 0.12f;	// radians, about 7 degrees, at MinSpeed and below, none from twice that
		const Real JET_NOSE_UP_HEIGHT = 5.0f;	// the nose-up fades out below this height
		const Real JET_EASE_FRAMES = 6.0f;		// retail frames
		const UnsignedInt MAX_GAP = 4;				// retail frames; after a longer gap (hidden, out of view) the eased attitude is stale

		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real speed = sqrt(sqr(vel->x) + sqr(vel->y));	// per logic frame
		Real bank = 0.0f;
		Real pull = locomotor->getJetPull(bdt);
		if (pull > 0.0f)
		{
			bank = JET_MAX_BANK * speed * locomotor->getYawRate() / pull;
			if (bank > JET_MAX_BANK)
				bank = JET_MAX_BANK;
			else if (bank < -JET_MAX_BANK)
				bank = -JET_MAX_BANK;
		}

		Real pitch = 0.0f;	// nose up
		if (speed > 0.01f || fabs(vel->z) > 0.01f)
			pitch = atan2(vel->z, speed);
		if (pitch > JET_MAX_CLIMB)
			pitch = JET_MAX_CLIMB;
		else if (pitch < -JET_MAX_CLIMB)
			pitch = -JET_MAX_CLIMB;
		Real height = obj->getHeightAboveTerrain();
		if (obj->getStatusBits().test( OBJECT_STATUS_DECK_HEIGHT_OFFSET ))
			height -= obj->getCarrierDeckHeight();
		Real minSpeed = locomotor->getMinSpeed();
		if (height > 0.0f && minSpeed > 0.0f)
		{
			Real slow = (2.0f * minSpeed - speed) / minSpeed;
			if (slow > 1.0f)
				slow = 1.0f;
			if (slow > 0.0f)
			{
				Real fade = height / JET_NOSE_UP_HEIGHT;
				if (fade > 1.0f)
					fade = 1.0f;
				pitch += JET_SLOW_NOSE_UP * slow * fade;
			}
		}

		if (elapsed > MAX_GAP)
		{
			m_locoInfo->m_jetBank = bank;
			m_locoInfo->m_jetPitch = pitch;
		}
		else
		{
			m_locoInfo->m_jetBank += (bank - m_locoInfo->m_jetBank) / JET_EASE_FRAMES;
			m_locoInfo->m_jetPitch += (pitch - m_locoInfo->m_jetPitch) / JET_EASE_FRAMES;
		}

		info.m_totalRoll = m_locoInfo->m_jetBank;		// positive rolls the left wing down, into a turn to the left
		info.m_totalPitch = -m_locoInfo->m_jetPitch;	// negative lifts the nose
		info.m_totalYaw = 0.0f;
		info.m_totalZ = 0.0f;

		m_locoInfo->m_pitch = info.m_totalPitch;
		m_locoInfo->m_roll = info.m_totalRoll;
		m_locoInfo->m_pitchRate = 0.0f;
		m_locoInfo->m_rollRate = 0.0f;
		m_locoInfo->m_accelerationPitch = 0.0f;
		m_locoInfo->m_accelerationPitchRate = 0.0f;
		m_locoInfo->m_accelerationRoll = 0.0f;
		m_locoInfo->m_accelerationRollRate = 0.0f;
		m_locoInfo->m_airPitch = info.m_totalPitch;
		m_locoInfo->m_airRoll = info.m_totalRoll;
		m_locoInfo->m_airYaw = info.m_totalYaw;
		return;
	}

	m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * m_locoInfo->m_pitch) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
	m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_roll) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	/* A helicopter tilts its rotor the way it wants to go: nose down to speed up, nose up to brake,
		 a roll into a push sideways, and a little lean held into the airflow while it cruises. The
		 lean is the point the acceleration spring below settles on, at the locomotor's PitchStiffness
		 and RollStiffness, so it comes level again in a hover. The velocity-roll factor its INI
		 carries was tuned for the small skid of a turn and would roll one flying sideways onto its
		 back, so a helicopter does not use it. */
	const Bool helicopter = locomotor->isHelicopter(obj);
	Real accelPitchLimit = ACCEL_PITCH_LIMIT;
	Real decelPitchLimit = DECEL_PITCH_LIMIT;
	Real pitchTarget = 0.0f;
	Real rollTarget = 0.0f;
	if (helicopter)
	{
		const Real LEAN_AT_FULL_ACCEL = 0.2f;	// radians, at the locomotor's own Acceleration
		const Real LEAN_AT_FULL_SPEED = 0.12f;	// radians, held at the locomotor's own Speed
		const Real SOFT_LEAN = 0.27f;					// the lean flattens out towards this, about 15 degrees
		const Real LEAN_EASE_FRAMES = 5.0f;		// each of the two smoothing stages, in retail frames
		const Real MAX_LEAN = 0.4f;
		if (accelPitchLimit == 0.0f)
			accelPitchLimit = MAX_LEAN;
		if (decelPitchLimit == 0.0f)
			decelPitchLimit = MAX_LEAN;

		if (physics->isMotive())
		{
			BodyDamageType bdt = obj->getBodyModule()->getDamageState();
			Real maxAccel = locomotor->getMaxAcceleration(bdt);
			Real maxSpeed = locomotor->getMaxSpeedForCondition(bdt);
			Real accelScale = maxAccel > 0.0f ? LEAN_AT_FULL_ACCEL / maxAccel : 0.0f;
			Real speedScale = maxSpeed > 0.0f ? LEAN_AT_FULL_SPEED / maxSpeed : 0.0f;

			Real forwardVel = dir->x * vel->x + dir->y * vel->y;
			Real lateralVel = -dir->y * vel->x + dir->x * vel->y;
			Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
			Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;

			pitchTarget = SOFT_LEAN * tanh((forwardAccel * accelScale + forwardVel * speedScale) / SOFT_LEAN);
			rollTarget = SOFT_LEAN * tanh((lateralAccel * accelScale + lateralVel * speedScale) / SOFT_LEAN);
		}

		/* The acceleration jumps from one logic frame to the next, and the spring below would copy
			 every jump. Two smoothing stages ease the lean in and out over about half a second. */
		m_locoInfo->m_leanPitch[0] += (pitchTarget - m_locoInfo->m_leanPitch[0]) / LEAN_EASE_FRAMES;
		m_locoInfo->m_leanPitch[1] += (m_locoInfo->m_leanPitch[0] - m_locoInfo->m_leanPitch[1]) / LEAN_EASE_FRAMES;
		m_locoInfo->m_leanRoll[0] += (rollTarget - m_locoInfo->m_leanRoll[0]) / LEAN_EASE_FRAMES;
		m_locoInfo->m_leanRoll[1] += (m_locoInfo->m_leanRoll[0] - m_locoInfo->m_leanRoll[1]) / LEAN_EASE_FRAMES;
		pitchTarget = m_locoInfo->m_leanPitch[1];
		rollTarget = m_locoInfo->m_leanRoll[1];
	}

	// process chassis acceleration dynamics - damp back towards zero, or a helicopter's lean

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch - pitchTarget)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_accelerationRoll - rollTarget)) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;

	if (!helicopter && physics->isMotive())
  {
		if (Z_VEL_PITCH_COEFF != 0.0f)
		{
			const Real TINY_DZ = 0.001f;
			if (fabs(vel->z) > TINY_DZ)
			{
				Real pitch = atan2(vel->z, sqrt(sqr(vel->x)+sqr(vel->y)));
				m_locoInfo->m_pitch -= Z_VEL_PITCH_COEFF * pitch;
			}
		}

		// cause the chassis to pitch & roll in reaction to current speed; the coefficients were tuned
		// against speeds per retail frame and accelerations per retail frame squared, and physics
		// keeps them per logic frame
		const Real RETAIL_VEL = (Real)LOGICFRAMES_PER_RETAIL_FRAME;
		const Real RETAIL_ACCEL = RETAIL_VEL * RETAIL_VEL;
		Real forwardVel = (dir->x * vel->x + dir->y * vel->y) * RETAIL_VEL;
		m_locoInfo->m_pitch += -(FORWARD_VEL_COEFF * forwardVel);

		Real lateralVel = (-dir->y * vel->x + dir->x * vel->y) * RETAIL_VEL;
		m_locoInfo->m_roll += -(LATERAL_VEL_COEFF * lateralVel);

		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = (dir->x * accel->x + dir->y * accel->y) * RETAIL_ACCEL;
		m_locoInfo->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = (-dir->y * accel->x + dir->x * accel->y) * RETAIL_ACCEL;
		m_locoInfo->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}

	// limit acceleration pitch and roll

	if (m_locoInfo->m_accelerationPitch > decelPitchLimit)
		m_locoInfo->m_accelerationPitch = decelPitchLimit;
	else if (m_locoInfo->m_accelerationPitch < -accelPitchLimit)
		m_locoInfo->m_accelerationPitch = -accelPitchLimit;

	if (m_locoInfo->m_accelerationRoll > decelPitchLimit)
		m_locoInfo->m_accelerationRoll = decelPitchLimit;
	else if (m_locoInfo->m_accelerationRoll < -accelPitchLimit)
		m_locoInfo->m_accelerationRoll = -accelPitchLimit;



	const Real RUDDER_CORRECTION_DEGREE   = locomotor->getRudderCorrectionDegree();	
	const Real RUDDER_CORRECTION_RATE     = locomotor->getRudderCorrectionRate();	
	const Real ELEVATOR_CORRECTION_DEGREE = locomotor->getElevatorCorrectionDegree();	
	const Real ELEVATOR_CORRECTION_RATE   = locomotor->getElevatorCorrectionRate();	

  info.m_totalYaw = RUDDER_CORRECTION_DEGREE * sin( m_locoInfo->m_yawModulator += RUDDER_CORRECTION_RATE );
  info.m_totalPitch += ELEVATOR_CORRECTION_DEGREE * cos( m_locoInfo->m_pitchModulator += ELEVATOR_CORRECTION_RATE );

	m_locoInfo->m_airPitch = info.m_totalPitch;
	m_locoInfo->m_airRoll = info.m_totalRoll;
	m_locoInfo->m_airYaw = info.m_totalYaw;
	info.m_totalZ = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** Treads, wheels and motorcycles. EA stepped their springs once a drawn frame, which was once a
	* logic frame at the 30 pictures a second the game was tuned at; at 120 the chassis bounced and
	* settled four times as fast. They are stepped once a retail frame here, catching up when a slow
	* picture let more than one go by, and the pictures in between show the last result: the unit's
	* position does not move between logic frames either.
	*
	* The lean from speeding up, braking and turning is worked out here as well. EA kicked the recoil
	* spring with the physics acceleration, and with Acceleration = 1000 in most locomotors that is one
	* frame long, so every start and stop pinned the chassis to its limit in a single picture. The
	* spring is left to the weapon recoil, which is what it is tuned for. The lean
	* follows the change of forward speed over a logic frame as a share of top speed, and in a turn
	* speed times turn rate as a share of the most the locomotor can do, eased through three stages:
	* a standing start to top speed inside one frame peaks four frames later at most of the limit and
	* has gone by about half a second, and a slower pull away leans less for longer. That one frame
	* start is how a tank or car pulls away again (Locomotor::isGroundVehicle), so the share of top
	* speed and of the turn is held to one: a diagonal start, at up to 1.41 times Speed, or a shove
	* leans no further than a straight start. */
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformGround( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const UnsignedInt MAX_CATCH_UP_FRAMES = 4;	// more than this unseen and there is nothing to measure against
	const Real LEAN_EASE_FRAMES = 3.0f;					// each of the three smoothing stages, in retail frames
	const Real START_GAIN = 11.0f;							// a one frame start from rest to top speed peaks at tanh(1.2) of the limit
	const Real DEFAULT_LEAN_LIMIT = 0.07f;			// 4 degrees, for a locomotor that reacts but names no limit, like the Humvee's

	/* Stepped on the retail clock, every second logic frame, so the springs, the locomotor's
		 stiffness and damping and the ease frames below keep the timing they were tuned at.  Speeds are
		 per logic frame and only ever divided by the locomotor's own top speed, which cancels; the turn
		 rate does not, so it is taken per retail frame. */
	UnsignedInt now = TheGameLogic->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
	UnsignedInt steps = now - m_locoInfo->m_groundFrame;
	if (steps != 0)
	{
		const Object *obj = getObject();
		// EA's per-appearance versions of this each returned on an object without physics
		const PhysicsBehavior *physics = obj->getPhysics();
		if (physics == NULL)
			return;
		BodyDamageType bdt = obj->getBodyModule()->getDamageState();
		Real speed = physics->getForwardSpeed2D();
		Real angle = getOrientation();
		if (steps > MAX_CATCH_UP_FRAMES)
		{
			// long unseen, or just loaded: let the springs settle without a lurch from the gap
			m_locoInfo->m_prevForwardSpeed = speed;
			m_locoInfo->m_prevAngle = angle;
			steps = MAX_CATCH_UP_FRAMES;
		}
		Real forwardAccel = (speed - m_locoInfo->m_prevForwardSpeed) / steps;
		Real lateralAccel = speed * stdAngleDiff(angle, m_locoInfo->m_prevAngle) / steps;
		m_locoInfo->m_prevForwardSpeed = speed;
		m_locoInfo->m_prevAngle = angle;
		m_locoInfo->m_groundFrame = now;

		/* A locomotor with neither factor set never leaned under EA either (the train, a taxiing jet).
			 One with a factor but no limit, the Humvee's, was clamped flat; it gets a small one. The
			 change of speed is not asked whether the locomotor caused it, as EA's kick was: the last
			 frame of a stop is not a motive one, and a shove from a blast is a lurch as well. */
		Real pitchIn = 0.0f;
		Real rollIn = 0.0f;
		if (locomotor->getForwardAccelCoef() != 0.0f || locomotor->getLateralAccelCoef() != 0.0f)
		{
			Real maxSpeed = locomotor->getMaxSpeedForCondition(bdt);
			Real maxLateral = maxSpeed * locomotor->getMaxTurnRate(bdt, obj) * LOGICFRAMES_PER_RETAIL_FRAME;
			pitchIn = maxSpeed > 0.0f ? -START_GAIN * clamp(-1.0f, forwardAccel / maxSpeed, 1.0f) : 0.0f;
			rollIn = maxLateral > 0.0f ? -clamp(-1.0f, lateralAccel / maxLateral, 1.0f) : 0.0f;
		}
		Real accelLimit = locomotor->getAccelPitchLimit();
		Real decelLimit = locomotor->getDecelPitchLimit();
		if (accelLimit == 0.0f)
			accelLimit = DEFAULT_LEAN_LIMIT;
		if (decelLimit == 0.0f)
			decelLimit = DEFAULT_LEAN_LIMIT;

		PhysicsXformInfo step;
		for (UnsignedInt i = 0; i < steps; ++i)
		{
			Real *p = m_locoInfo->m_groundLeanStages[0];
			Real *r = m_locoInfo->m_groundLeanStages[1];
			p[0] += (pitchIn - p[0]) / LEAN_EASE_FRAMES;
			p[1] += (p[0] - p[1]) / LEAN_EASE_FRAMES;
			p[2] += (p[1] - p[2]) / LEAN_EASE_FRAMES;
			r[0] += (rollIn - r[0]) / LEAN_EASE_FRAMES;
			r[1] += (r[0] - r[1]) / LEAN_EASE_FRAMES;
			r[2] += (r[1] - r[2]) / LEAN_EASE_FRAMES;
			// negative is the squat of a start and the lean out of a left turn, as EA had it
			m_locoInfo->m_groundLeanPitch = (p[2] < 0.0f ? accelLimit : decelLimit) * tanh(p[2]);
			m_locoInfo->m_groundLeanRoll = (r[2] < 0.0f ? accelLimit : decelLimit) * tanh(r[2]);

			step = PhysicsXformInfo();
			switch (locomotor->getAppearance())
			{
				case LOCO_WHEELS_FOUR:	calcPhysicsXformWheels(locomotor, step);			break;
				case LOCO_MOTORCYCLE:		calcPhysicsXformMotorcycle(locomotor, step);	break;
				case LOCO_TREADS:				calcPhysicsXformTreads(locomotor, step);			break;
			}
		}
		m_locoInfo->m_groundPitch = step.m_totalPitch;
		m_locoInfo->m_groundRoll = step.m_totalRoll;
		m_locoInfo->m_groundZ = step.m_totalZ;
	}
	info.m_totalPitch = m_locoInfo->m_groundPitch;
	info.m_totalRoll = m_locoInfo->m_groundRoll;
	info.m_totalZ = m_locoInfo->m_groundZ;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformTreads( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real OVERLAP_SHRINK_FACTOR = 0.8f;
	const Real FLATTENED_OBJECT_HEIGHT = 0.5f;
	const Real LEAVE_OVERLAP_PITCH_KICK = PI/128;
	const Real OVERLAP_ROUGH_VIBRATION_FACTOR = 5.0f;
	const Real MAX_ROUGH_VIBRATION = 0.5f;
	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = getObject();
	if (obj == NULL)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == NULL)
		return;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();
	const Coord3D *vel = physics->getVelocity();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
/*	Real hheight = */ TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	// override surface normal if we are overlapping another object - crushing it
	Real overlapZ = 0.0f;

	// get object we are currently overlapping, if any
	Object* overlapped = TheGameLogic->findObjectByID(physics->getCurrentOverlap());
	if (overlapped && overlapped->isKindOf(KINDOF_SHRUBBERY)) {
		overlapped = NULL; // We just smash through shrubbery.  jba.
	}

	if (overlapped)
	{
		const Coord3D *overPos = overlapped->getPosition();
		Real dx = overPos->x - pos->x;
		Real dy = overPos->y - pos->y;
		Real centerDistSqr = sqr(dx) + sqr(dy);

		// compute maximum distance between objects, if their edges just touched
		Real ourSize = getDrawableGeometryInfo().getBoundingCircleRadius();
		Real otherSize = overlapped->getGeometryInfo().getBoundingCircleRadius();
		Real maxCenterDist = otherSize + ourSize;

		// shrink the overlap distance a bit to avoid floating
		maxCenterDist *= OVERLAP_SHRINK_FACTOR;
		if (centerDistSqr < sqr(maxCenterDist))
		{
			Real centerDist = sqrtf(centerDistSqr);
			Real amount = 1.0f - centerDist/maxCenterDist;
			if (amount < 0.0f)
				amount = 0.0f;
			else if (amount > 1.0f)
				amount = 1.0f;

			// rough vibrations proportional to speed when we drive over something
			// the speed per retail frame, which the factor was tuned for
			Real rough = (vel->x*vel->x + vel->y*vel->y) * sqr((Real)LOGICFRAMES_PER_RETAIL_FRAME) * OVERLAP_ROUGH_VIBRATION_FACTOR;
			if (rough > MAX_ROUGH_VIBRATION)
				rough = MAX_ROUGH_VIBRATION;
			
			Real height = overlapped->getGeometryInfo().getMaxHeightAbovePosition();

			// do not "go up" flattened crushed things
			Bool flat = false;
			if (overlapped->isKindOf(KINDOF_LOW_OVERLAPPABLE) ||
					overlapped->isKindOf(KINDOF_INFANTRY) ||
					(overlapped->getBodyModule()->getFrontCrushed() && overlapped->getBodyModule()->getBackCrushed()))
			{
				flat = true;
				height = FLATTENED_OBJECT_HEIGHT;
			}

			if (amount < FLATTENED_OBJECT_HEIGHT && flat == false)
			{
				overlapZ = height * 2.0f * amount;

				// compute vector along "surface"
				// not proportional to actual geometry to avoid overlay steep inclines, etc
				Coord3D v;
				v.x = dx/centerDist;
				v.y = dy/centerDist;
				v.z = 0.2f;		// 0.25

				Coord3D up;
				up.x = GameClientRandomValueReal( -rough, rough );
				up.y = GameClientRandomValueReal( -rough, rough );
				up.z = 1.0f;
				up.normalize();

				Coord3D prp;
				prp.crossProduct( &v, &up, &prp );
				normal.crossProduct( &prp, &v, &normal );

				// compute unit normal
				normal.normalize();
			}
			else
			{
				// sitting on top of object
				overlapZ = height;

				normal.x = GameClientRandomValueReal( -rough, rough );
				normal.y = GameClientRandomValueReal( -rough, rough );
				normal.z = 1.0f;
				normal.normalize();
			}
		}
	}
	else	// no overlap this frame
	{
		// if we had an overlap last frame, and we're now in the air, give a
		// kick to the pitch for effect
		if (physics->getPreviousOverlap() != INVALID_ID && m_locoInfo->m_overlapZ > 0.0f)
			m_locoInfo->m_pitchRate += LEAVE_OVERLAP_PITCH_KICK;
	}



	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (overlapped || m_locoInfo->m_overlapZ <= 0.0f)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		if (m_locoInfo->m_pitchRate > 0.0f)
			m_locoInfo->m_pitchRate *= 0.5f;

		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis recoil dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll of tank: terrain, weapon recoil, and the lean calcPhysicsXformGround worked out
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch + m_locoInfo->m_groundLeanPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll + m_locoInfo->m_groundLeanRoll;

#ifdef RECOIL_FROM_BEING_DAMAGED
	// recoil from being hit
	/// @todo Recoil needs to be based on sane damage amounts (MSB)
	const DamageInfo *damageInfo = obj->getBodyModule()->getLastDamageInfo();
	if (damageInfo)
	{
		if (obj->getBodyModule()->getLastDamageTimestamp() > m_lastDamageTimestamp && damageInfo->in.m_amount > RECOIL_DAMAGE)
		{
			Object *attacker = TheGameLogic->getObject( damageInfo->in.m_sourceID );
			if (attacker)
			{
				Coord3D to;
				ThePartitionManager->getVectorTo( obj, attacker, FROM_CENTER_2D, &to );

				to.normalize();

				Real forward = dir->x * to.x + dir->y * to.y;
				Real lateral = perp.x * to.x + perp.y * to.y;

				Real recoil = PI/16.0f * GameClientRandomValueReal( 0.5f, 1.0f );
			
				m_locoInfo->m_accelerationPitchRate -= recoil * forward;
				m_locoInfo->m_accelerationRollRate -= recoil * lateral;
			}

			m_lastDamageTimestamp = obj->getBodyModule()->getLastDamageTimestamp();
		}
	}
#endif

	// limit recoil pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	// adjust z
	if (overlapZ > m_locoInfo->m_overlapZ)
	{
		m_locoInfo->m_overlapZ = overlapZ;
		/// @todo Z needs to accelerate/decelerate, not be directly set (MSB)
		// m_locoInfo->m_overlapZ += 0.4f;
		m_locoInfo->m_overlapZVel = 0.0f;
	}
	
	Real ztmp = m_locoInfo->m_overlapZ/2.0f;

	// do fake Z physics
	if (m_locoInfo->m_overlapZ > 0.0f)
	{
		m_locoInfo->m_overlapZVel -= 0.2f;
		m_locoInfo->m_overlapZ += m_locoInfo->m_overlapZVel;
	}

	if (m_locoInfo->m_overlapZ <= 0.0f)
	{
		m_locoInfo->m_overlapZ = 0.0f;
		m_locoInfo->m_overlapZVel = 0.0f; 
	}
	info.m_totalZ = ztmp;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformWheels( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick() * LOGICFRAMES_PER_RETAIL_FRAME;	// parsed per logic frame, stepped per retail frame
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = getObject();
	if (obj == NULL)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == NULL)
		return ;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			m_locoInfo->m_wheelInfo.m_framesAirborne = 0;
			m_locoInfo->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
			else 
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch - groundPitch);	
		Real rollHeight = width*Sin(m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4 + fabs(rollHeight)/4;
		return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	Real curSpeed = physics->getVelocityMagnitude();
#if 1 
	Real maxSpeed = ai->getCurLocomotorSpeed();
	if (!airborne && curSpeed > maxSpeed/10) 
	{
		Real factor = curSpeed/maxSpeed;
		if (fabs(m_locoInfo->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(m_locoInfo->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8) 
		{
			// do the bouncy. 
			switch (GameClientRandomValue(0,3)) 
			{
			case 0:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		if (m_locoInfo->m_pitchRate > 0.0f)
			m_locoInfo->m_pitchRate *= 0.5f;

		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis recoil dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll: terrain, weapon recoil, and the lean calcPhysicsXformGround worked out
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch + m_locoInfo->m_groundLeanPitch;
	info.m_totalRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll + m_locoInfo->m_groundLeanRoll;

	// limit recoil pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		m_locoInfo->m_wheelInfo.m_framesAirborne = m_locoInfo->m_wheelInfo.m_framesAirborneCounter;
		m_locoInfo->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = m_locoInfo->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		m_locoInfo->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - m_locoInfo->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0) {	// Front raising up
			newInfo.m_frontLeftHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = -pitchHeight/2 + pitchHeight/4;
			newInfo.m_rearRightHeightOffset = -pitchHeight/2 + pitchHeight/4;
		}	else {	// Back rasing up.
			newInfo.m_frontLeftHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_rearRightHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
		}
		if (rollHeight>0) {	// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
			newInfo.m_frontLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {	// Left rasing up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_frontLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		if (newInfo.m_frontLeftHeightOffset < m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_frontRightHeightOffset < m_locoInfo->m_wheelInfo.m_frontRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset += (newInfo.m_frontRightHeightOffset - m_locoInfo->m_wheelInfo.m_frontRightHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontRightHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		if (newInfo.m_rearRightHeightOffset < m_locoInfo->m_wheelInfo.m_rearRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset += (newInfo.m_rearRightHeightOffset - m_locoInfo->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
		}	else {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearRightHeightOffset;
		}
		//m_locoInfo->m_wheelInfo = newInfo;
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_frontRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
/*
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_frontRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}	
		*/
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}
	info.m_totalZ += fabs(pitchHeight)/divisor;
	info.m_totalZ += fabs(rollHeight)/divisor;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::calcPhysicsXformMotorcycle( const Locomotor *locomotor, PhysicsXformInfo& info )
{
	if (m_locoInfo == NULL)
		m_locoInfo = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick() * LOGICFRAMES_PER_RETAIL_FRAME;	// parsed per logic frame, stepped per retail frame
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = getObject();
	if (obj == NULL)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == NULL)
		return ;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == NULL)
		return ;

	// get our position and direction vector
	const Coord3D *pos = getPosition();
	const Coord3D *dir = getUnitDirectionVector2D();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne) 
	{
		if (DO_WHEELS) 
		{	
			// Wheels extend when airborne.
			m_locoInfo->m_wheelInfo.m_framesAirborne = 0;
			m_locoInfo->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION) 
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
			} 
			else 
			{
				m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (0 - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		//Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch + m_locoInfo->m_groundLeanPitch - groundPitch);
		//Real rollHeight = width*Sin(m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4;// + fabs(rollHeight)/4;
		//return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	Real curSpeed = physics->getVelocityMagnitude();
#if 1 
	Real maxSpeed = ai->getCurLocomotorSpeed();
	if (!airborne && curSpeed > maxSpeed/10) 
	{
		Real factor = curSpeed/maxSpeed;
		if (fabs(m_locoInfo->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(m_locoInfo->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8) 
		{
			// do the bouncy. 
			switch (GameClientRandomValue(0,3)) 
			{
			case 0:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				m_locoInfo->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				m_locoInfo->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				m_locoInfo->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		m_locoInfo->m_pitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_pitch - groundPitch)) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate));		// spring/damper
		m_locoInfo->m_rollRate += ((-ROLL_STIFFNESS * (m_locoInfo->m_roll - groundRoll)) + (-ROLL_DAMPING * m_locoInfo->m_rollRate));		// spring/damper
	}
	else
	{
		//Autolevel
		m_locoInfo->m_pitchRate += ( (-PITCH_STIFFNESS * m_locoInfo->m_pitch) + (-PITCH_DAMPING * m_locoInfo->m_pitchRate) );		// spring/damper
		m_locoInfo->m_rollRate += ( (-ROLL_STIFFNESS * m_locoInfo->m_roll) + (-ROLL_DAMPING * m_locoInfo->m_rollRate) );		// spring/damper
	}

	m_locoInfo->m_pitch += m_locoInfo->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	m_locoInfo->m_roll += m_locoInfo->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	m_locoInfo->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (m_locoInfo->m_accelerationPitch)) + (-PITCH_DAMPING * m_locoInfo->m_accelerationPitchRate));		// spring/damper
	m_locoInfo->m_accelerationPitch += m_locoInfo->m_accelerationPitchRate;

	m_locoInfo->m_accelerationRollRate += ((-ROLL_STIFFNESS * m_locoInfo->m_accelerationRoll) + (-ROLL_DAMPING * m_locoInfo->m_accelerationRollRate));		// spring/damper
	m_locoInfo->m_accelerationRoll += m_locoInfo->m_accelerationRollRate;

	// compute total pitch and roll: terrain, weapon recoil, and the lean calcPhysicsXformGround worked out
	info.m_totalPitch = m_locoInfo->m_pitch + m_locoInfo->m_accelerationPitch + m_locoInfo->m_groundLeanPitch;


  // THis logic had recently been added to Drawable::applyPhysicsXform(), which was naughty, since it clamped the roll in every drawable in the game
  // Now only motorcycles enjoy this constraint
  Real unclampedRoll = m_locoInfo->m_roll + m_locoInfo->m_accelerationRoll;
  info.m_totalRoll = (unclampedRoll > 0.5f && unclampedRoll < -0.5f ? unclampedRoll : 0.0f);

	// limit acceleration pitch and roll

	if (m_locoInfo->m_accelerationPitch > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (m_locoInfo->m_accelerationRoll > DECEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (m_locoInfo->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		m_locoInfo->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS) 
	{	
		// calculate each wheel position
		m_locoInfo->m_wheelInfo.m_framesAirborne = m_locoInfo->m_wheelInfo.m_framesAirborneCounter;
		m_locoInfo->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = m_locoInfo->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to 
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting 
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		m_locoInfo->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - m_locoInfo->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0) 
		{	
			// Front raising up
			newInfo.m_frontLeftHeightOffset		= SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= -pitchHeight/2 + pitchHeight/4;
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}	
		else 
		{	
			// Back raising up.
			newInfo.m_frontLeftHeightOffset		= (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset		= SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_frontRightHeightOffset	= newInfo.m_frontLeftHeightOffset;
			newInfo.m_rearRightHeightOffset		= newInfo.m_rearLeftHeightOffset;
		}
		/*
		if (rollHeight>0) {	// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {	// Left raising up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		*/
		if (newInfo.m_frontLeftHeightOffset < m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset) 
		{
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset;
		}	
		else 
		{
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset) 
		{
			// If it's going down, dampen the movement a bit
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset;
		}	
		else 
		{
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		//m_locoInfo->m_wheelInfo = newInfo;
		if (m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION) 
		{
			m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			m_locoInfo->m_wheelInfo.m_frontRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
		if (m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION) 
		{
			m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset = MAX_SUSPENSION_EXTENSION;
			m_locoInfo->m_wheelInfo.m_rearRightHeightOffset = MAX_SUSPENSION_EXTENSION;
		}
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	} 
	
	if( !airborne )
	{
		info.m_totalZ += fabs(pitchHeight)/divisor;
		info.m_totalZ += fabs(rollHeight)/divisor;
	}
}


//-------------------------------------------------------------------------------------------------
/** decodes the current previous damage type and sets the ambient sound set from that. */
//-------------------------------------------------------------------------------------------------
const AudioEventRTS& Drawable::getAmbientSoundByDamage(BodyDamageType dt)
{
	switch (dt)
	{
		case BODY_DAMAGED:
			return *getTemplate()->getSoundAmbientDamaged();
		case BODY_REALLYDAMAGED:
			return *getTemplate()->getSoundAmbientReallyDamaged();
		case BODY_RUBBLE:
			return *getTemplate()->getSoundAmbientRubble();
		case BODY_PRISTINE:
		default:
			return *getTemplate()->getSoundAmbient();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#ifdef _DEBUG
void Drawable::validatePos() const
{
	const Coord3D* ourPos = getPosition();
	if (_isnan(ourPos->x) || _isnan(ourPos->y) || _isnan(ourPos->z))
	{
		DEBUG_CRASH(("Drawable/Object position NAN! '%s'\n", getTemplate()->getName().str()));
	}
	if (getObject())
	{
		const Coord3D* objPos = getObject()->getPosition();
		if (ourPos->x != objPos->x || ourPos->y != objPos->y || ourPos->z != objPos->z)
		{
			DEBUG_CRASH(("Drawable/Object position mismatch! '%s'\n", getTemplate()->getName().str()));
		}
	}
}
#endif


//=============================================================================
void Drawable::setStealthLook(StealthLookType look)
{
	// a look takeLookForDraw set itself for a unit spawned cloaked, now answered by the logic
	const Bool wasProvisional = !m_stealthLookKnown && m_stealthProvisionalFrame != 0;
	m_stealthProvisionalFrame = 0;
	m_stealthLookKnown = TRUE;
	// who the look is for: an ally's cloak is glass, an enemy's goes to and from nothing
	if( look == STEALTHLOOK_VISIBLE_FRIENDLY || look == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED )
		m_stealthEnemy = FALSE;
	else if( look != STEALTHLOOK_NONE )
		m_stealthEnemy = TRUE;
	if (look != m_stealthLook)
	{
		const StealthLookType previous = m_stealthLook;
		const Bool wasHidden = m_hiddenByStealth;
		// an enemy part-way into its cloak's glass (draw()'s cloakingOut)
		const Bool midCloakOut = previous == STEALTHLOOK_INVISIBLE && !wasHidden
			&& ( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY
				|| m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED );

		m_stealthOpacity = 1.0f;	//assume not transparent
		switch (look)
		{
			case STEALTHLOOK_NONE:
				m_hiddenByStealth = false;
				m_secondMaterialPassOpacity = 0.0f;
				// An enemy dropping its cloak out of hiding (it fired) comes in as one's own unit leaves
				// its cloak: glass at once, the front then crossing it to paint, instead of popping in.
				// Not out of a provisional hiding the logic never asked for: that unit snaps in.
				if( wasHidden && previous == STEALTHLOOK_INVISIBLE && stealthFadesByShader() && !isKindOf( KINDOF_MINE )
					&& !wasProvisional )
				{
					m_stealthDrawnLook = STEALTHLOOK_VISIBLE_FRIENDLY;
					m_stealthFade = 1.0f;
				}
				break;

			case STEALTHLOOK_VISIBLE_FRIENDLY:
			case STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED:
			{
				Real opacity = TheGlobalData->m_stealthFriendlyOpacity;

				Object *obj = getObject();
				if( obj )
				{
					//Try to get the stealthupdate module and see if the opacity value is overriden.
          StealthUpdate *stealth = obj->getStealth();
					if( stealth )
					{
						if( stealth->isDisguised() )
						{
							//Disguised objects drive the opacity level directly, hence the break.
							m_hiddenByStealth = false;
							break;
						}
						else
						{
							Real friendlyOpacity = stealth->getFriendlyOpacity();
							if( friendlyOpacity != INVALID_OPACITY )
							{
								opacity = friendlyOpacity;
							}
						}
					}
				}

				m_stealthOpacity = opacity;	// make as partially transparent as this while pulsing
				m_hiddenByStealth = false;

			/** @todo srj -- evil hack here... this whole heat-vision thing is fucked.
				don't want it on mines but no good way to do that. hack for now. */
				if (look == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED && !isKindOf(KINDOF_MINE))
					m_secondMaterialPassOpacity = 1.0f;
				else
					m_secondMaterialPassOpacity = 0.0f;

				break;
			}
			
			case STEALTHLOOK_DISGUISED_ENEMY:
				m_hiddenByStealth = false;
				m_secondMaterialPassOpacity = 0.0f;
				// a disguise taken half-way into the glass shows at once, as it always did
				if( midCloakOut )
				{
					m_stealthDrawnLook = STEALTHLOOK_DISGUISED_ENEMY;
					m_stealthFade = 0.0f;
				}
				break;

			// this is for the non-controllingplayer that can see me anyway
			case STEALTHLOOK_VISIBLE_DETECTED:
				m_hiddenByStealth = false;// let the scene omit the first drawing pass
				/** @todo srj -- evil hack here... this whole heat-vision thing is fucked.
					don't want it on mines but no good way to do that. hack for now. */
				if (isKindOf(KINDOF_MINE))
					m_secondMaterialPassOpacity = 0.0f;
				else
					m_secondMaterialPassOpacity = 1.0f;// Draw() will fade until it is set to 1 again
				break;

			case STEALTHLOOK_INVISIBLE:
				m_secondMaterialPassOpacity = 0.0f;
				// snap hide when the unit has not been on the screen in plain sight: an enemy spawning
				// cloaked must not flash a frame of its body.  One that was seen goes into its cloak
				// the way one's own does, paint to glass, and is gone once the glass is whole (draw()).
				// Classic and Direct3D 9 have no cloak shader to fade with, so they hide at once as
				// they did in 2003.  The D3D11 path keeps drawing while draw() eases the fade.
				{
					const Bool fromPlainSight = previous == STEALTHLOOK_NONE && m_stealthFade <= 0.0f;
					// a frame that could not draw the glass (a screen filter holds the target) hides at once
					// rather than hold the painted body for the fade
					const Bool wasShown = m_stealthShownLastMs != 0 && !isKindOf( KINDOF_MINE ) && theStealthCloakDrawn
						&& theStealthClockMs - m_stealthShownLastMs <= STEALTH_SHOWN_MS
						&& m_stealthShownLastMs - m_stealthShownSinceMs >= STEALTH_SHOWN_MS;
					if( ( fromPlainSight && !wasShown ) || !stealthFadesByShader() )
					{
						m_hiddenByStealth = true;
						m_stealthDrawnLook = STEALTHLOOK_INVISIBLE;
						m_stealthFade = 0.0f;
					}
					else
					{
						m_hiddenByStealth = false;
						if( fromPlainSight )
							m_stealthDrawnLook = STEALTHLOOK_VISIBLE_FRIENDLY;
					}
				}
				break;
		}

		m_stealthLook = look;

		// the heat's far end: the paint while plain sight is either end of the fade, else nothing
		// A heat still building out of nothing (a detector found the unit a moment before it broke
		// its own stealth) keeps building to whole first and only then turns to paint (draw()):
		// flipped to paint here, every pixel the heat had not reached yet came in opaque at once.
		// Direct3D 11 only: the others draw no heat fade to finish.
		if( look == STEALTHLOOK_NONE )
			m_stealthOverPaint = !( stealthFadesByShader() && m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED
				&& !m_stealthOverPaint && m_stealthFade < 1.0f );
		// A unit found part-way into its glass still shows its paint, so the heat comes up over the
		// paint from the start instead of out of nothing.
		else if( look == STEALTHLOOK_VISIBLE_DETECTED )
			m_stealthOverPaint = ( previous == STEALTHLOOK_NONE || midCloakOut );
		else if( look == STEALTHLOOK_INVISIBLE )
			m_stealthOverPaint = FALSE;

		if( look != STEALTHLOOK_INVISIBLE && look != STEALTHLOOK_NONE && look != STEALTHLOOK_DISGUISED_ENEMY )
		{
			m_stealthDrawnLook = look;
			if( wasHidden || ( midCloakOut && look == STEALTHLOOK_VISIBLE_DETECTED ) )
				m_stealthFade = 0.0f;
		}

		updateHiddenStatus();
	}
}


// how much of a second material pass is left after this client frame (stepDrawClock)
static Real theMaterialPassFade = MATERIAL_PASS_OPACITY_FADE_SCALAR;

//-------------------------------------------------------------------------------------------------
/** What the draws of one client frame share, worked out before the first of them. */
//-------------------------------------------------------------------------------------------------
void Drawable::stepDrawClock()
{
	//
	// The fade in draw is a fixed fraction per rendered frame, and the renderer is not capped any
	// more: at a few hundred fps the stealth shimmer is gone the instant it appears. The fade is
	// exponential, so the frame-rate-independent form is the scalar raised to the number of 30fps
	// steps that actually elapsed. Worked out once per client frame - draw() runs once per
	// drawable, and every drawable in a frame must fade by the same amount.
	//
	static UnsignedInt fadeFrame = ~0;
	static UnsignedInt fadeLastMs = 0;
	static Bool fadeOnPicture = FALSE;

	if ( fadeFrame != TheGameClient->getFrame() )
	{
		fadeFrame = TheGameClient->getFrame();

		// a recorded picture is its share of a logic frame however long it took to draw and save, so
		// the fades run on the picture's clock there (stealthClockNow)
		Bool onPicture = FALSE;
		const UnsignedInt nowMs = stealthClockNow( onPicture );
		if ( fadeLastMs == 0 || onPicture != fadeOnPicture || nowMs < fadeLastMs )
			fadeLastMs = nowMs;
		fadeOnPicture = onPicture;
		theStealthClockMs = nowMs;

		Real steps = (Real)( nowMs - fadeLastMs ) * 0.001f * 30.0f;
		fadeLastMs = nowMs;
		if ( steps > 4.0f )
			steps = 4.0f;		// a level load must not fade everything out at once

		theMaterialPassFade = powf( MATERIAL_PASS_OPACITY_FADE_SCALAR, steps );
	}
}

//-------------------------------------------------------------------------------------------------
/** TRUE for a drawable whose draw writes nothing but itself, its modules and their own render objects.
	* What draws random numbers (a wheel's bounce, a tank riding over something), makes a new object or
	* waits for the main thread's work answers FALSE. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::canDrawInJob() const
{
	if( m_renderPending || m_isModelDirty || m_transformPending || !m_pendingSteps.empty() )
		return FALSE;

	const Object *object = getObject();
	const AIUpdateInterface *ai = object ? object->getAIUpdateInterface() : NULL;
	const Locomotor *locomotor = ai ? ai->getCurLocomotor() : NULL;
	if( locomotor )
	{
		const PhysicsBehavior *physics = object->getPhysics();
		switch( locomotor->getAppearance() )
		{
			case LOCO_TREADS:
				if( m_locoInfo == NULL || ( physics && physics->getCurrentOverlap() != INVALID_ID ) )
					return FALSE;
				break;
			case LOCO_WHEELS_FOUR:
			case LOCO_MOTORCYCLE:
			case LOCO_HOVER:
			case LOCO_WINGS:
			case LOCO_THRUST:
				return FALSE;
			default:
				break;		// feet, which no physics tilts
		}
	}

	for( DrawModule *const *module = (DrawModule *const *)getModuleList( MODULETYPE_DRAW ); *module; ++module )
		if( !(*module)->canDrawInJob() )
			return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** default draw is to just call the database defined draw */
//-------------------------------------------------------------------------------------------------
void Drawable::draw( View *view )
{
  if ( testTintStatus( TINT_STATUS_FRENZY ) == FALSE )
  {
    if ( getObject() && getObject()->isEffectivelyDead() )
		  m_secondMaterialPassOpacity = 0.0f;//dead folks don't stealth anyway
	  else if ( m_secondMaterialPassOpacity > VERY_TRANSPARENT_MATERIAL_PASS_OPACITY )// keep fading any add'l material unless something has set it to zero
		  m_secondMaterialPassOpacity *= theMaterialPassFade;
	  else
		  m_secondMaterialPassOpacity = 0.0f;
  }

	// the stealth fades move in advanceStealthFades, once a rendered picture

	if (m_hidden || m_hiddenByStealth || getFullyObscuredByShroud())
		return;	// my, that was easy

	// on the screen in plain sight, or fading into its glass (setStealthLook's fade into the cloak
	// asks, and the fade itself, to tell a skipped frame)
	if( m_stealthLook == STEALTHLOOK_NONE || ( m_stealthLook == STEALTHLOOK_INVISIBLE
		&& ( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY || m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED ) ) )
	{
		if( m_stealthShownLastMs == 0 || theStealthClockMs - m_stealthShownLastMs > STEALTH_SHOWN_MS )
			m_stealthShownSinceMs = theStealthClockMs;
		m_stealthShownLastMs = theStealthClockMs;
	}

	// A detected enemy's heat casts nothing, as the heat vision never did.  On Direct3D 11 the shadow
	// changes at the fade's middle, with the body: a heat over paint keeps the paint's shadow for its
	// first half (going) or last half (coming back), and an enemy going into its cloak keeps it until
	// half its body is gone.  The others switch at the look, as they always did.
	if ( getObject() && !getObject()->isEffectivelyDead() )
	{
		Bool shadows;
		if( stealthFadesByShader() )
		{
			const Bool heat = m_stealthLook == STEALTHLOOK_VISIBLE_DETECTED || m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED;
			const Bool cloakingOut = m_stealthLook == STEALTHLOOK_INVISIBLE
				&& ( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY || m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED );
			if( heat )
				shadows = m_stealthOverPaint && m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED && m_stealthFade < 0.5f;
			else if( m_stealthLook == STEALTHLOOK_INVISIBLE )
				shadows = cloakingOut && m_stealthFade < 0.5f;
			else
				// an enemy coming in out of nothing (it fired) casts from its middle on
				shadows = !( m_stealthEnemy && m_stealthLook == STEALTHLOOK_NONE && m_stealthFade >= 0.5f
					&& m_stealthDrawnLook == STEALTHLOOK_VISIBLE_FRIENDLY );
		}
		else
			shadows = m_stealthLook != STEALTHLOOK_VISIBLE_DETECTED
				&& !( m_stealthDrawnLook == STEALTHLOOK_VISIBLE_DETECTED && m_stealthFade > 0.0f );
		setShadowsEnabled( shadows );
	}



#ifdef _DEBUG
	validatePos();
#endif

	// call the database defined draw action method
	Matrix3D transformMtx = *getTransformMatrix();
	if (!isInstanceIdentity())
	{
#ifdef ALLOW_TEMPORARIES
		transformMtx = transformMtx * (*getInstanceMatrix());
#else
		transformMtx.postMul(*getInstanceMatrix());
#endif
	}

	// Burning away where it stood (takeDissolve): held at that height while the object sinks, and how
	// far the burn has gone, moved on between ticks by the clock and held still with the game paused.
	if( m_dissolveStartFrame != 0 )
	{
		Real between = 0.0f;
		if( theStealthClockMs > theDissolveFrameMs )
			between = min( 1.0f, (Real)( theStealthClockMs - theDissolveFrameMs ) * (Real)LOGICFRAMES_PER_SECOND * 0.001f );
		const Real burned = ( (Real)( theDissolveFrame - m_dissolveStartFrame ) + between ) / (Real)m_dissolveFrames;
		m_dissolve = burned < 1.0f ? burned : 1.0f;
	}
	// a wreck that stays is held there too, before it burns
	if( m_dissolveStartFrame != 0 || m_wreck )
	{
		// by the difference, so an instance matrix's own lift is kept
		transformMtx.Adjust_Z_Translation( m_dissolveZ - getTransformMatrix()->Get_Z_Translation() );
	}

	applyPhysicsXform(&transformMtx);

	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->doDrawModule(&transformMtx);
	}
}

// ------------------------------------------------------------------------------------------------
/** Compute the health bar region based on the health of the object and the
	* zoom level of the camera */
// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** How far above `getHealthBoxPosition` a bar has to sit to clear the object's own art.
	*
	* A building's geometry box is its walls: the pitched roof of a civilian house, the mast on a
	* radar dome and the tower on a barracks are not in the logical height at all, so the bar landed
	* on the roof of its own building - and, side on, inside the one in front of it. Lift a structure
	* by a share of its own height rather than by a fixed amount, so it scales from a low bunker to a
	* four storey apartment block and a flat faction building barely moves. Everything that can move
	* keeps its bar where it was: a unit's geometry is its model. */
//-------------------------------------------------------------------------------------------------
static Real healthBarArtLift( const Object *obj )
{
	if( obj == NULL || !obj->isKindOf( KINDOF_STRUCTURE ) )
		return 0.0f;

	return obj->getGeometryInfo().getMaxHeightAbovePosition() * 0.35f;
}

//-------------------------------------------------------------------------------------------------
/** An Angry Mob's bar belongs over its members and not over the invisible nexus they follow.
	* SpawnBehavior's offset is where the members' centre stood up to a fifth of a second ago, and the
	* bar was only as wide as the nexus' own small geometry, so ten men spread over a street wore a stub
	* of a bar over one of them. The members are what the nexus made
	* (getProducerID). The bar goes over their centre, above the top of the group as the screen shows
	* it: every head, and the far side of every selection ring (W3DWaypointBuffer's ring radius,
	* approximated here). Its span is theirs on the screen, which the caller caps. FALSE when no member
	* is in sight, and the nexus' own place is used.
	*
	* The bar is drawn beside the tick, so nothing here reads the logic: the members come from a copy
	* the sync point takes (Drawable_takeMobsForRender), at the positions their models are shown,
	* which is also what the selection rings are drawn round. */
//-------------------------------------------------------------------------------------------------
static const Real MOB_BAR_CLEARANCE = 6.0f;		///< pixels between the top of the group and the bar, before the UI scale
static const Real MOB_BAR_RING_MARGIN = 1.0f;	///< RING_MARGIN and RING_MIN_RADIUS in W3dWaypointBuffer.cpp
static const Real MOB_BAR_RING_MIN = 5.0f;
static const Real MOB_BAR_MAX_WIDTH = 2.0f;		///< the bar is at most this many times a lone unit's

static std::vector<MobMemberForDraw> s_mobMembers;		///< sorted by nexus

static Bool mobMemberBefore( const MobMemberForDraw& a, const MobMemberForDraw& b ) { return a.nexus < b.nexus; }

/// GameClient::walkDrawablesInJobs' work: FALSE for a member of a mob, alive and on the ground
static Bool belongsToNoMob( Drawable *draw, void * )
{
	const Object *obj = draw->getObject();
	if( obj == NULL || obj->getProducerID() == INVALID_ID || obj->isEffectivelyDead() || obj->isContained()
		|| draw->isDrawableEffectivelyHidden() )
		return TRUE;
	const Object *producer = TheGameLogic->findObjectByID( obj->getProducerID() );
	return producer == NULL || !producer->isKindOf( KINDOF_MOB_NEXUS );
}

void Drawable_takeMobsForRender( Bool smooth, Real alpha )
{
	s_mobMembers.clear();
	if( TheGameLogic == NULL || TheGameClient == NULL )
		return;
	// only members the drawn fog lets you see: an enemy mob's bar must not lean toward the ones in fog
	const Int shroudPlayer = TheObserverCamera.getShroudPlayerIndex();
	for( const DrawableID id : TheGameClient->walkDrawablesInJobs( GameClient::WALK_OBJECTS, belongsToNoMob, NULL ) )
	{
		Drawable *draw = TheGameClient->findDrawableByID( id );
		const Object *obj = draw->getObject();
		if( obj->getShroudedStatus( shroudPlayer ) > OBJECTSHROUD_PARTIAL_CLEAR )
			continue;

		MobMemberForDraw member;
		member.nexus = obj->getProducerID();
		member.drawable = id;
		member.pos = *draw->getPosition();
		if( smooth )
			draw->getSmoothMotionPosition( alpha, &member.pos );
		member.radius = obj->getGeometryInfo().getBoundingCircleRadius();
		member.height = obj->getGeometryInfo().getMaxHeightAbovePosition();
		member.layer = obj->getLayer();
		s_mobMembers.push_back( member );
	}
	std::stable_sort( s_mobMembers.begin(), s_mobMembers.end(), mobMemberBefore );
}

Int Drawable_mobMembersForDraw( ObjectID nexus, const MobMemberForDraw **members )
{
	MobMemberForDraw key;
	key.nexus = nexus;
	std::pair<std::vector<MobMemberForDraw>::const_iterator, std::vector<MobMemberForDraw>::const_iterator> range =
		std::equal_range( s_mobMembers.begin(), s_mobMembers.end(), key, mobMemberBefore );
	*members = ( range.first == range.second ) ? NULL : &*range.first;
	return (Int)( range.second - range.first );
}

//-------------------------------------------------------------------------------------------------
/** When each drawable was last ordered to attack, on the wall clock, for the selection ring's pulse
	* (W3DWaypointBuffer). Client only: the order is the local player's, stamped as it leaves the
	* client, and nothing in the logic ever sees it. */
//-------------------------------------------------------------------------------------------------
struct AttackOrderStamp
{
	DrawableID id;
	std::chrono::steady_clock::time_point when;
};
static std::vector<AttackOrderStamp> s_attackOrders;
static const Real ATTACK_ORDER_KEPT_SECONDS = 2.0f;		///< longer than any pulse lasts

static Real secondsSince( const std::chrono::steady_clock::time_point& when )
{
	return std::chrono::duration< Real >( std::chrono::steady_clock::now() - when ).count();
}

void Drawable_noteAttackOrder( void )
{
	for( size_t i = 0; i < s_attackOrders.size(); )
	{
		if( secondsSince( s_attackOrders[ i ].when ) > ATTACK_ORDER_KEPT_SECONDS )
		{
			s_attackOrders[ i ] = s_attackOrders.back();
			s_attackOrders.pop_back();
		}
		else
			++i;
	}

	const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for( DrawableListCIt it = selected->begin(); it != selected->end(); ++it )
	{
		const DrawableID id = (*it)->getID();
		Bool found = FALSE;
		for( size_t i = 0; i < s_attackOrders.size() && !found; ++i )
		{
			if( s_attackOrders[ i ].id == id )
			{
				s_attackOrders[ i ].when = now;
				found = TRUE;
			}
		}
		if( !found )
		{
			AttackOrderStamp stamp;
			stamp.id = id;
			stamp.when = now;
			s_attackOrders.push_back( stamp );
		}
	}
}

Real Drawable_attackOrderSeconds( DrawableID id )
{
	for( size_t i = 0; i < s_attackOrders.size(); ++i )
		if( s_attackOrders[ i ].id == id )
			return secondsSince( s_attackOrders[ i ].when );
	return -1.0f;
}

/** The objects the local player's orders were aimed at. Each one's model blips in his house colour
	* ORDER_FLASH_BLIPS times, the instant the click lands, as quick click feedback: lit, dark, lit, off.
	* The tint goes on and off outright through the selection colour (setOrderFlash, getSelectionColor),
	* not the selection flash's envelope, which steps on logic frames and fades. A phase lasts its
	* seconds and at least one picture, so a click landing between two sync points still shows its
	* first blip. An ID only: the drawable is found and lit at the sync point (Drawable_flashOrderTargets),
	* and only while the player can see it. The clock is the attack pulse's. */
static const Int ORDER_FLASH_BLIPS = 2;
static const Real ORDER_FLASH_ON_SECONDS = 0.07f;
static const Real ORDER_FLASH_OFF_SECONDS = 0.07f;
static const Int ORDER_FLASH_DONE = 2 * ORDER_FLASH_BLIPS - 1;		///< phases: even lit, odd dark
struct OrderTargetStamp
{
	ObjectID target;
	std::chrono::steady_clock::time_point when;			///< the click
	std::chrono::steady_clock::time_point phaseStart;
	Int phase;
	Bool shown;																			///< this phase has been in a picture
};
static std::vector<OrderTargetStamp> s_orderTargets;

void Drawable_noteOrderTarget( ObjectID target )
{
	if( target == INVALID_ID )
		return;
	for( size_t i = 0; i < s_orderTargets.size(); )
	{
		if( s_orderTargets[ i ].target == target || secondsSince( s_orderTargets[ i ].when ) > ATTACK_ORDER_KEPT_SECONDS )
			s_orderTargets.erase( s_orderTargets.begin() + i );		// erase, not swap: oldest stays first
		else
			++i;
	}
	OrderTargetStamp stamp;
	stamp.target = target;
	stamp.when = std::chrono::steady_clock::now();
	stamp.phaseStart = stamp.when;
	stamp.phase = 0;
	stamp.shown = FALSE;
	s_orderTargets.push_back( stamp );
}

/** The order flash's tint from the local player's house colour. W3DScene sums it into every scene
	* light and the ambient, two to four times over on a face, so a plain positive colour only pushes a
	* bright target toward white. The hue is the colour's offset from its own grey, stretched to the same
	* reach for every house colour (a pale one would otherwise barely show), so the colour's own channels
	* rise and the others fall, with a small lift on top. A grey house colour just brightens. Full red
	* came out at (0.5, -0.6, -0.6) before and read too strong; it is (0.55, -0.2, -0.2) here. */
static void updateOrderFlashTint( void )
{
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	if( local == NULL )
		return;
	RGBColor house;
	house.setFromInt( clientPlayerColor( local ) );
	const Real grey = ( house.red + house.green + house.blue ) / 3.0f;
	const Real dr = house.red - grey, dg = house.green - grey, db = house.blue - grey;
	const Real reach = MAX( fabs( dr ), MAX( fabs( dg ), fabs( db ) ) );
	const Real HUE = 0.5f;		// the largest channel's push off grey
	const Real LIFT = 0.05f;
	if( reach < 0.05f )
	{
		s_orderFlashTint.Set( 0.3f, 0.3f, 0.3f );
		return;
	}
	const Real k = HUE / reach;
	s_orderFlashTint.Set( dr * k + LIFT, dg * k + LIFT, db * k + LIFT );
}

void Drawable_flashOrderTargets( void )
{
	if( !s_orderTargets.empty() )
		updateOrderFlashTint();
	for( size_t i = 0; i < s_orderTargets.size(); ++i )
	{
		OrderTargetStamp& stamp = s_orderTargets[ i ];
		if( stamp.phase > ORDER_FLASH_DONE )
			continue;
		// on to the next phase once this one has had its time and been in a picture
		const Real length = ( stamp.phase % 2 == 0 ) ? ORDER_FLASH_ON_SECONDS : ORDER_FLASH_OFF_SECONDS;
		if( stamp.phase < ORDER_FLASH_DONE && stamp.shown && secondsSince( stamp.phaseStart ) >= length )
		{
			++stamp.phase;
			stamp.phaseStart = std::chrono::steady_clock::now();
			stamp.shown = FALSE;
		}
		const Bool lit = stamp.phase < ORDER_FLASH_DONE && stamp.phase % 2 == 0;
		Object *obj = TheGameLogic ? TheGameLogic->findObjectByID( stamp.target ) : NULL;
		Drawable *draw = obj ? obj->getDrawable() : NULL;
		if( draw )
			draw->setOrderFlash( lit && !obj->isEffectivelyDead() && !draw->isDrawableEffectivelyHidden() && !draw->getFullyObscuredByShroud() );
		stamp.shown = TRUE;
		if( stamp.phase == ORDER_FLASH_DONE )
			++stamp.phase;		// off, and left alone until it ages out
	}
}

static Bool mobBarPlace( ObjectID nexus, ICoord2D& screenCentre, Real& span )
{
	const MobMemberForDraw *members;
	const Int count = Drawable_mobMembersForDraw( nexus, &members );
	if( count == 0 )
		return FALSE;

	Coord3D centre;
	centre.zero();
	for( Int i = 0; i < count; ++i )
		centre.add( &members[ i ].pos );
	centre.scale( 1.0f / count );

	ICoord2D mid;
	if( !TheTacticalView->worldToScreen( &centre, &mid ) )
		return FALSE;

	// the top of the group on the screen: each head, and each ring's side away from the camera
	const Coord3D& eye = TheTacticalView->get3DCameraPosition();
	Int topY = mid.y;
	for( Int i = 0; i < count; ++i )
	{
		const Coord3D *pos = &members[ i ].pos;
		ICoord2D s;
		Coord3D head = *pos;
		head.z += members[ i ].height;
		if( TheTacticalView->worldToScreen( &head, &s ) )
			topY = MIN( topY, s.y );
		const Real ex = pos->x - eye.x;
		const Real ey = pos->y - eye.y;
		const Real away = (Real)sqrt( ex * ex + ey * ey );
		if( away > 1.0f )
		{
			const Real r = MAX( MOB_BAR_RING_MIN, members[ i ].radius + MOB_BAR_RING_MARGIN );
			Coord3D rim = *pos;
			rim.x += ex / away * r;
			rim.y += ey / away * r;
			if( TheTacticalView->worldToScreen( &rim, &s ) )
				topY = MIN( topY, s.y );
		}
	}
	screenCentre.x = mid.x;
	screenCentre.y = topY - (Int)( MOB_BAR_CLEARANCE * TheUIScale() );

	Real spread = 0.0f;
	for( Int i = 0; i < count; ++i )
	{
		const Real dx = members[ i ].pos.x - centre.x;
		const Real dy = members[ i ].pos.y - centre.y;
		spread = MAX( spread, (Real)sqrt( dx * dx + dy * dy ) + members[ i ].radius );
	}

	// the group's width as the camera sees it, from the wider of the two ground axes
	span = 0.0f;
	ICoord2D alongX, alongY;
	Coord3D edge = centre;
	edge.x += spread;
	if( !TheTacticalView->worldToScreen( &edge, &alongX ) )
		return TRUE;
	edge.x = centre.x;
	edge.y += spread;
	if( !TheTacticalView->worldToScreen( &edge, &alongY ) )
		return TRUE;
	const Real spanX = (Real)sqrt( (Real)( ( alongX.x - mid.x ) * ( alongX.x - mid.x ) + ( alongX.y - mid.y ) * ( alongX.y - mid.y ) ) );
	const Real spanY = (Real)sqrt( (Real)( ( alongY.x - mid.x ) * ( alongY.x - mid.x ) + ( alongY.y - mid.y ) * ( alongY.y - mid.y ) ) );
	span = 2.0f * MAX( spanX, spanY );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool computeHealthRegion( const Drawable *draw, IRegion2D& region )
{

	// sanity
	if( draw == NULL )
		return FALSE;

	const Object *obj = draw->getObject();
	if( obj == NULL )
		return FALSE;

	ICoord2D screenCenter;
	Real mobSpan = 0.0f;
	if( !( obj->isKindOf( KINDOF_MOB_NEXUS ) && mobBarPlace( obj->getID(), screenCenter, mobSpan ) ) )
	{
		Coord3D p;
		obj->getHealthBoxPosition(p);
		p.z += healthBarArtLift( obj );
		if( !TheTacticalView->worldToScreen( &p, &screenCenter ) )
			return FALSE;
	}

	Real healthBoxWidth, healthBoxHeight;
	if (!obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
	{
		// IGNORED_IN_GUI has no box, and the planes a general's power sends over are all IGNORED_IN_GUI;
		// they wear a bar anyway (Drawable_kindShowsHealthBar), sized as any other unit's would be
		if( !obj->isKindOf( KINDOF_AIRCRAFT ) )
			return FALSE;
		const GeometryInfo& geom = obj->getGeometryInfo();
		healthBoxHeight = 3.0f;
		healthBoxWidth = 2.0f * MAX( 20.0f, MIN( 150.0f, geom.getMajorRadius() + geom.getMinorRadius() ) );
	}

	// scale the health bars according to the zoom
	Real zoom = TheTacticalView->getZoom();
	//Real widthScale = 1.3f / zoom;
	Real widthScale = 1.0f / zoom;
	//Real heightScale = 0.8f / zoom; 
	Real heightScale = 1.0f; 

	healthBoxWidth *= widthScale;
	healthBoxHeight *= heightScale;

	//
	// the width above is world units treated as pixels, and the height below is a flat three of
	// them, so both stayed the size they were in 2003 while the unit they sit over grew with the
	// screen: on a 2560 wide screen a tank was three times its 800x600 size wearing the same
	// hairline bar.  Both follow the screen now.
	//
	const Real uiScale = TheUIScale();
	healthBoxWidth *= uiScale;
	healthBoxWidth = MAX( healthBoxWidth, MIN( mobSpan, MOB_BAR_MAX_WIDTH * healthBoxWidth ) );

	// do this so health bar doesn't get too skinny or fat after scaling
	// three base pixels scaled with the screen gives a solid multi-pixel interior fill inside the
	// dark frame (3 px fill at 1080p), so remaining vs lost health reads at a glance
	healthBoxHeight = 3.0f * uiScale;

	// figure out the final region for the health box
	region.lo.x = screenCenter.x - healthBoxWidth * 0.45f;
	region.lo.y = screenCenter.y - healthBoxHeight * 0.5f;
	region.hi.x = region.lo.x + healthBoxWidth;
	region.hi.y = region.lo.y + healthBoxHeight;

	return TRUE;

}  // end computeHealthRegion

//-------------------------------------------------------------------------------------------------
/** Whether this object's private business - what it is building, what is charging up on it - is
	* ours to see. Yours always is. An observer's is everybody's: watching a match is exactly the
	* case where "who is building what" is the whole point, and a spectator commands nothing, so
	* there is nothing to give away. Same test the control bar uses to switch to its observer
	* scheme, so a defeated player watching the rest of the game out gets it too. */
//-------------------------------------------------------------------------------------------------
static Bool showsOwnerDetail( const Object *obj )
{
	if( obj->isLocallyControlled() )
		return TRUE;

	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	return local != NULL && !local->isPlayerActive();

}  // end showsOwnerDetail

//-------------------------------------------------------------------------------------------------
static NameKeyType stickyBombUpdateKey( void )
{
	static const NameKeyType key = NAMEKEY( "StickyBombUpdate" );
	return key;
}

//-------------------------------------------------------------------------------------------------
/** Whether the object carries a module the icon pass asks for.  Each ask walked every module of
	* every drawable in view on every pass, and the supply cash, the sticky bomb, the production bar
	* and the charge bar asked for one each: most of what the post draw cost late in a match.  The
	* object's modules are made with it, so one walk answers for its whole life. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::hasIconModule( IconModule module )
{
	if( m_iconModules == 0 )
	{
		m_iconModules = ICON_MODULES_KNOWN;
		for( BehaviorModule **m = getObject()->getBehaviorModules(); *m; ++m )
		{
			if( (*m)->getDockUpdateInterface() )
				m_iconModules |= ICON_MODULE_DOCK;
			if( (*m)->getModuleNameKey() == stickyBombUpdateKey() )
				m_iconModules |= ICON_MODULE_STICKY_BOMB;
			if( (*m)->getProductionUpdateInterface() )
				m_iconModules |= ICON_MODULE_PRODUCTION;
			if( (*m)->getSpecialPower() )
				m_iconModules |= ICON_MODULE_SPECIAL_POWER;
		}
	}
	return ( m_iconModules & module ) != 0;
}


// ------------------------------------------------------------------------------------------------

Bool Drawable::drawsAnyUIText( void )
{
	// group numbers are always on (was: only when selected)
	const Object *obj = getObject();
	if ( !obj || !obj->isLocallyControlled() )  
		return FALSE;

	Player *owner = obj->getControllingPlayer();
	Int groupNum = owner->getSquadNumberForObject(obj, ThePlayerList->getLocalSeat());

	if (groupNum > NO_HOTKEY_SQUAD && groupNum < NUM_HOTKEY_SQUADS ) 
		return TRUE;
	else
		m_groupNumber = NULL;
		
	if ( obj->getFormationID() != NO_FORMATION_ID )
		return TRUE;

	return FALSE;
}


// ------------------------------------------------------------------------------------------------
/** A thin line from an aircraft in the air straight down to the ground under it, because a plane
	* over a ridge and a plane over your base can sit on the same pixel.  drawablePostDraw has already
	* turned away what the local player may not see. */
// ------------------------------------------------------------------------------------------------
void Drawable::drawAltitudeLine( void )
{
	if( !TheGlobalData->m_aircraftAltitudeLine )
		return;

	const Object *obj = getObject();
	if( obj == NULL || obj->isEffectivelyDead() )
		return;

	// A mission's cutscene has no interface up.  Asked of the script and not of getInputEnabled, which
	// setGamePaused also turns off: a paused match keeps its lines.
	if( TheScriptEngine->isInputHeldByScript() )
		return;

	// The height over terrain says nothing on a carrier's deck, which stands far above the sea bed.  The
	// airborne flag does: a taxi locomotor has no AirborneTargetingHeight, so nothing parked ever sets
	// it.  KINDOF_AIRCRAFT stays, because boats over deep water, drones, flares and missiles set it too.
	if( !Drawable_kindWearsAltitudeLine( obj->getTemplate()->getKindOfMask() ) || !obj->isAirborneTarget() )
		return;

	// An enemy stealth plane cloaking again fades out over a moment on Direct3D 11 and is not hidden
	// until it is gone. The line and its ring in the owner's colour would hang on at full strength
	// and give away where it went, so they go the moment it starts to vanish.
	if( m_stealthLook == STEALTHLOOK_INVISIBLE )
		return;

	Coord3D top = *obj->getPosition();
	Coord3D bottom = top;
	bottom.z = TheTerrainLogic->getLayerHeight( top.x, top.y, obj->getLayer() );
	Real waterZ;
	if( TheTerrainLogic->isUnderwater( top.x, top.y, &waterZ ) )
		bottom.z = MAX( bottom.z, waterZ );		// the surface and not the sea bed; a bridge deck over it stays

	ICoord2D topScreen, bottomScreen;
	const Bool topOn = TheTacticalView->worldToScreen( &top, &topScreen );
	const Bool bottomOn = TheTacticalView->worldToScreen( &bottom, &bottomScreen );
	// ponytail: both ends off draws nothing, so a line taller than the screen goes at full zoom; sample along it if that shows
	if( !topOn && !bottomOn )
		return;

	// An end off the screen has no position worth clipping: past the clip planes it projects to (0,0),
	// and just in front of the near plane far enough to overflow ClipLine2D's Int products.  The frustum
	// is convex and the line crosses its edge once, so halve the way there.
	if( topOn != bottomOn )
	{
		Real insideZ = topOn ? top.z : bottom.z;
		Real outsideZ = topOn ? bottom.z : top.z;
		ICoord2D &edge = topOn ? bottomScreen : topScreen;
		edge = topOn ? topScreen : bottomScreen;
		for( Int i = 0; i < 10; ++i )
		{
			Coord3D middle = top;
			middle.z = ( insideZ + outsideZ ) * 0.5f;
			ICoord2D middleScreen;
			if( TheTacticalView->worldToScreen( &middle, &middleScreen ) )
			{
				insideZ = middle.z;
				edge = middleScreen;
			}
			else
				outsideZ = middle.z;
		}
	}

	//
	// The line is overlay and the plane is scene, so a line drawn from the plane's pivot ran across its
	// own fuselage. The pivot sits at the belly, and what lies over the line on the screen is the part
	// of the hull nearer the camera. So the footprint, a circle the plane's length across at the
	// pivot's height, is put on the screen and the line starts where it leaves that circle: under the
	// nose of a plane flying at the camera, right at the belly of one flying across. The rotor is up
	// in the air and never comes into it, which the bounding sphere used before did, leaving a
	// Comanche's line hanging a rotor's length under the hull.
	//
	Real startX = topScreen.x, startY = topScreen.y;
	const Real dx = bottomScreen.x - topScreen.x, dy = bottomScreen.y - topScreen.y;
	const Real length = sqrtf( dx * dx + dy * dy );
	Real lineLength = length;
	if( topOn && length > 0.0f )
	{
		const GeometryInfo &geom = obj->getGeometryInfo();
		const Real footprint = MAX( geom.getMajorRadius(), geom.getMinorRadius() ) * 0.85f;
		Real trim = 0.0f;
		const Int FOOTPRINT_POINTS = 12;
		for( Int i = 0; i < FOOTPRINT_POINTS; ++i )
		{
			const Real angle = 2.0f * PI * i / FOOTPRINT_POINTS;
			Coord3D p = top;
			p.x += footprint * Cos( angle );
			p.y += footprint * Sin( angle );
			ICoord2D s;
			if( !TheTacticalView->worldToScreen( &p, &s ) )
				continue;		// at the screen's edge the points still on it stand in for the rest
			const Real along = ( ( s.x - topScreen.x ) * dx + ( s.y - topScreen.y ) * dy ) / length;
			trim = MAX( trim, along );
		}
		lineLength = length - trim;
		startX = topScreen.x + dx * ( trim / length );
		startY = topScreen.y + dy * ( trim / length );
	}

	// The owner's colour on the line and the diamond at its foot, so whose plane is over this spot
	// reads from the ground as well as from the sky. Civilians and anything without a colour borrow
	// the old white.
	UnsignedByte ownerR = 255, ownerG = 255, ownerB = 255;
	const Player *owner = obj->getControllingPlayer();
	if( owner != NULL && owner->getPlayerColor() != 0 )
	{
		UnsignedByte a;
		GameGetColorComponents( clientPlayerColor( owner ), &ownerR, &ownerG, &ownerB, &a );
	}

	// One even pixel of the owner's colour inside three of faint black, so it holds on snow and sand
	// alike without weighing on the picture.
	if( lineLength > 2.0f )
	{
		TheDisplay->drawLine( REAL_TO_INT( startX ), REAL_TO_INT( startY ), bottomScreen.x, bottomScreen.y, 3.0f, GameMakeColor( 0, 0, 0, 80 ) );
		TheDisplay->drawLine( REAL_TO_INT( startX ), REAL_TO_INT( startY ), bottomScreen.x, bottomScreen.y, 1.0f, GameMakeColor( ownerR, ownerG, ownerB, 150 ) );
	}

	// A small diamond at the foot, a pixel of dark round it, flat on the screen whatever the camera.
	if( !bottomOn )
		return;
	for( Int pass = 0; pass < 2; ++pass )
	{
		const Int h = pass == 0 ? 4 : 3;
		const Color color = pass == 0 ? GameMakeColor( 0, 0, 0, 200 ) : GameMakeColor( ownerR, ownerG, ownerB, 255 );
		for( Int dy = -h; dy <= h; ++dy )
		{
			const Int w = h - ( dy < 0 ? -dy : dy );
			TheDisplay->drawFillRect( bottomScreen.x - w, bottomScreen.y + dy, 2 * w + 1, 1, color );
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** This is called as part of the "post draw" phase when drawable a drawable.  It is there
	* that we should overlay on the screen any 2D elements for purposes of user interface
	* information (such as a heatlh bar, veterency levels, etc.) */
// ------------------------------------------------------------------------------------------------
static void drawBusyBadges( Drawable *draw, Object *obj, const IRegion2D *healthBarRegion, Bool hasPowerModule, DisplayString *&chargeCountdown );
static void freeOwnCountdown( DisplayString *&countdown );

void Drawable::drawIconUI( void )
{
	/* -cinema takes the interface off, and these are interface: the health bar, the rank chevrons a
		 promotion puts up, the healing cross, the ammo pips, the capture clock and the captions.  The
		 gate is here rather than on TheGameLogic's own m_drawIconUI because that one is logic state,
		 saved with the game and carried in the network snapshot; footage must not touch it.
		 -directorrecord keeps the health bar alone: a cup film has to show who is losing a fight. */
	const Bool barOnly = CinemaDirector_hidesHud();
	if( barOnly && !TheGlobalData->m_directorRecord )
		return;

	// the battle behind the menu is a picture: no bars, pips or group numbers over it
	if( TheGameLogic->isInShellGame() )
		return;

	// a Direct Strike plot unit is a piece on a board: the board shows nothing over it
	if( m_iconUIHidden )
		return;

	// A unit the logic hides from this player shows nothing over it, though its body may still be
	// fading out on Direct3D 11: the bar would outlive the body and say where it went.
	if( m_stealthLook == STEALTHLOOK_INVISIBLE )
		return;

	if( TheGameLogic->getDrawIconUI() && (TheScriptEngine->getFade()==ScriptEngine::FADE_NONE) )
	{
		IRegion2D healthBarRegionStorage;
		const IRegion2D* healthBarRegion = NULL;
		if (computeHealthRegion(this, healthBarRegionStorage))
			healthBarRegion = &healthBarRegionStorage; //both data and a PointerAsFlag for logic in the methods below

		Object *obj = getObject();
		
		// we only draw icons drawables with objects, so one bail here -------------------------
		if ( ! obj )
			return;

		//Icons that can be drawn on dead things
		drawHealthBar( healthBarRegion );
		if( barOnly )
			return;
		drawEmoticon( healthBarRegion );                                       

		drawCaption( healthBarRegion );
		drawConstructPercent( healthBarRegion );
		drawSupplyCash( healthBarRegion );

		drawAltitudeLine();		// ahead of the bail: the planes a general's power sends over are IGNORED_IN_GUI

		//All Icons Below only draw on ALIVE things, so  bail here -------------------------
		if( obj->isEffectivelyDead() || obj->isKindOf( KINDOF_IGNORED_IN_GUI )) // object explicitly wants nothing to do with these icons, so...
			return;
		drawHealing( healthBarRegion );//call so dead things can kill their healing icons
		drawBombed( healthBarRegion );
		drawCaptureProgress();
		drawBusyBadges( this, obj, healthBarRegion, hasIconModule( ICON_MODULE_SPECIAL_POWER ), m_chargeTimeDisplayString );
	
	
		//Disabled for multiplay!
		//drawBattlePlans( healthBarRegion );
	
		if ( drawsAnyUIText() )
			TheGameClient->addTextBearingDrawable( this );

		drawEnthusiastic( healthBarRegion );                                       
#ifdef ALLOW_DEMORALIZE
		drawDemoralized( healthBarRegion );
#endif
		drawDisabled( healthBarRegion );

		drawLoadPips( healthBarRegion );

		//Moved this to last so that it shows up over contained and ammo icons.
		drawVeterancy( healthBarRegion ); 

#ifdef KRIS_BRUTAL_HACK_FOR_AIRCRAFT_CARRIER_DEBUGGING
		drawUIText();
#endif
	}
}

//------------------------------------------------------------------------------------------------
DrawableIconInfo* Drawable::getIconInfo()
{
	if (m_iconInfo == NULL)
		m_iconInfo = newInstance(DrawableIconInfo);
	return m_iconInfo;
}

//------------------------------------------------------------------------------------------------
void Drawable::clearEmoticon()
{
	// in order with setEmoticon's work
	doClientWork( [this]() {
		if (!hasIconInfo())
			return;

		killIcon(ICON_EMOTICON);
	}, WORK_AFTER_APPLIED );
}

//------------------------------------------------------------------------------------------------
void Drawable::setEmoticon( const AsciiString &name, Int duration )
{
	//A duration of -1 means FOREVER
	// an Anim2D in the client's collection, made after the tick; the frame it keeps till is the call's
	const UnsignedInt keepTill = duration >= 0 ? TheGameLogic->getFrame() + duration : FOREVER;
	doClientWork( [this, name, keepTill]() {
		clearEmoticon();
		Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate( name );
		if( animTemplate )
		{
			DEBUG_ASSERTCRASH( getIconInfo()->m_icon[ ICON_EMOTICON ] == NULL, ("Drawable::setEmoticon - Emoticon isn't empty, need to refuse to set or destroy the old one in favor of the new one\n") );
			if( getIconInfo()->m_icon[ ICON_EMOTICON ] == NULL )
			{
				getIconInfo()->m_icon[ ICON_EMOTICON ] = newInstance(Anim2D)( animTemplate, TheAnim2DCollection );
				getIconInfo()->m_keepTillFrame[ ICON_EMOTICON ] = keepTill;
			}
		}
	}, WORK_AFTER_APPLIED );
}

//------------------------------------------------------------------------------------------------
void Drawable::drawEmoticon( const IRegion2D *healthBarRegion )
{
	if( hasIconInfo() && getIconInfo()->m_icon[ ICON_EMOTICON ] )
	{
		UnsignedInt now = TheGameLogic->getFrame();
		if( healthBarRegion && getIconInfo()->m_keepTillFrame[ ICON_EMOTICON ] >= now )
		{
			//Draw the emoticon.
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			//Int barHeight = healthBarRegion.hi.y - healthBarRegion.lo.y;
			Int frameWidth = getIconInfo()->m_icon[ ICON_EMOTICON ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_EMOTICON ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif			
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = (Int)(healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f));
			screen.y = healthBarRegion->hi.y - frameHeight;
			getIconInfo()->m_icon[ ICON_EMOTICON ]->draw( screen.x, screen.y, frameWidth, frameHeight );
		}
		else
		{
			//Get rid of the emoticon.
			clearEmoticon();
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool Drawable_emptySeatsShow( Bool isStructure, Bool isGarrisonable, Bool isHealContain, Bool showEmptyBuildingPips )
{
	// a vehicle keeps its free seats: how much room a transport has left is what you load it by
	if( !isStructure )
		return TRUE;

	// an empty garrisonable building draws nothing at all: a city with empty seats over every house is
	// clutter. Once someone is in, the row counts them against every window it has.
	if( isGarrisonable )
		return FALSE;

	// a Barracks' slots are beds for the wounded, not seats anyone loads: ten hollow chips over every
	// empty Barracks for the whole match said nothing, so it shows them only while someone heals
	if( isHealContain )
		return FALSE;

	// the rest, a Tunnel Network or an Internet Center, as the player set Empty Building Slots
	return showEmptyBuildingPips;
}

// ------------------------------------------------------------------------------------------------
Bool Drawable_hitFlashDue( UnsignedInt hitFrame, UnsignedInt flashedHitFrame, UnsignedInt now, UnsignedInt window,
													 UnsignedInt cooldown )
{
	// ActiveBody's "never hit" stamp is 0xffffffff, in the future of every frame
	if( hitFrame == flashedHitFrame || hitFrame > now )
		return FALSE;
	// a hit older than the flash itself is one this drawable never saw happen: the first look after a
	// load, or after the box was ticked mid-match, finds every old stamp and lights nothing
	if( now - hitFrame >= window )
		return FALSE;
	// under steady fire the body restamps every shot, and answering each one kept a tank red nine
	// frames in ten: a hit inside the cooldown of the last flash stays dark (a never or future stamp
	// there is no last flash)
	return flashedHitFrame > now || now - flashedHitFrame >= cooldown;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Int Drawable_pipPixel( Real uiScale )
{
	// the chips are drawn in 1920x1080's pixels (UI scale 1.8) and grow only by whole steps, so an
	// edge is always a whole number of screen pixels and never smears: 1 up to 1440p, 2 at 4K
	return max( 1, (Int)( uiScale / 1.8f + 0.5f ) );
}

// ------------------------------------------------------------------------------------------------
Real Drawable_pipScale( Real uiScale, Real zoom )
{
	// at the default camera and closer the chips keep their whole step; pulled back past it they
	// shrink as the health bar's width does, so a far view of a town is not a field of seat rows
	// wider than the buildings under them
	const Real k = (Real)Drawable_pipPixel( uiScale );
	return zoom > 1.0f ? k / zoom : k;
}

namespace
{
	// n chip pixels at s screen pixels each, never under `least`
	Int pipLen( Int n, Real s, Int least )
	{
		return max( least, (Int)( n * s + 0.5f ) );
	}

	// the first free row under a bar nothing hangs from: the selection frame's row and one clear
	Int pipsClearTop( const IRegion2D *bar )
	{
		return bar->lo.y + max( 3, (Int)(bar->hi.y - bar->lo.y) ) + 2;
	}

	// the first row's top: past the selection frame's row, whether or not it is drawn, then three
	// clear pixels, so the row never touches the bar and does not jump when the unit is selected
	Int pipsTop( const IRegion2D *bar, Real s )
	{
		return bar->lo.y + max( 3, (Int)(bar->hi.y - bar->lo.y) ) + 1 + pipLen( 3, s, 1 );
	}

	//
	// The shapes are masks in 1080p pixels, each pixel s screen pixels square: a seat is a 6x6 chip
	// with its corners cut, a round a 4x8 slug with a 2 pixel tip. The outer mask is the edge `e`
	// thick, what lies inside every neighbour is the fill.
	//
	void fillChip( Int x, Int y, Int c, Int e, Color edge, Color fill )
	{
		TheDisplay->drawFillRect( x + e, y, c - 2 * e, c, edge );
		TheDisplay->drawFillRect( x, y + e, c, c - 2 * e, edge );
		TheDisplay->drawFillRect( x + e, y + e, c - 2 * e, c - 2 * e, fill );
	}

	void fillSlug( Int x, Int y, Int w, Int h, Int e, Color edge, Color fill )
	{
		TheDisplay->drawFillRect( x + e, y, w - 2 * e, e, edge );
		TheDisplay->drawFillRect( x, y + e, w, h - e, edge );
		TheDisplay->drawFillRect( x + e, y + e, w - 2 * e, h - 2 * e, fill );
	}
}

// ------------------------------------------------------------------------------------------------
/** The rounds and the seats as rows of small flat chips starting at the health bar's left end, a
	* little under it, and the first free row under the bar and the chips. Draws only when `draw`; the
	* same walk tells the capture clock and the enthusiasm icon where to go. */
// ------------------------------------------------------------------------------------------------
Int Drawable::loadPips( const IRegion2D *healthBarRegion, Bool draw ) const
{
	//
	// a building's row is half as big again: under a house's wide bar the 6 pixel chips of a Troop
	// Crawler read as a speck and players missed that it was garrisoned. The same masks and the same
	// zoom curve, only a larger pixel, so pulled back to twice the default camera a seat is still a
	// 5 pixel chip with a fill where a vehicle's has already turned to dots.
	//
	const Object *obj = getObject();
	const Real STRUCTURE_PIP_SCALE = 1.5f;
	const Real s = Drawable_pipScale( TheUIScale(), TheTacticalView->getZoom() )
		* ( obj && obj->isKindOf( KINDOF_STRUCTURE ) ? STRUCTURE_PIP_SCALE : 1.0f );
	const Int e = pipLen( 1, s, 1 );		// the edge
	const Int gap = pipLen( 2, s, 1 );
	const Int c = pipLen( 6, s, 2 );		// a seat's side
	//
	// Zoomed far enough out that a chip's corners would leave under two pixels of fill (a three pixel
	// chip drew a plus with one pixel of colour), both rows turn to plain dots of the seat's or the
	// round's colour, the light edge's when free. A dark rim inside a dot that small left one pixel
	// of colour and read dark, lit and free alike, and a dot never reaches four pixels: the switch
	// comes at three.
	//
	const Bool dots = c - 2 * e < 2;
	const Int left = healthBarRegion->lo.x;
	Int y = pipsTop( healthBarRegion, s );
	Int bottom = pipsClearTop( healthBarRegion );
	Int total, full, infantry;

	// a lit chip has a near black edge so it holds on snow and sand; a free one is hollow, a light
	// steel edge round dark glass
	const Color EDGE = GameMakeColor( 10, 14, 12, 255 );
	const Color EMPTY_EDGE = GameMakeColor( 150, 158, 160, 255 );
	const Color EMPTY_FILL = GameMakeColor( 20, 24, 26, 255 );

	// rounds: amber slugs, six pixels apart
	if( ammoPipCounts( total, full ) )
	{
		// as wide as a fill inside the edge needs while the chips still have one
		const Int w = dots ? pipLen( 4, s, 2 ) : max( pipLen( 4, s, 2 ), 2 * e + 1 );
		const Int h = pipLen( 8, s, 3 );
		if( draw )
		{
			const Color ROUND = GameMakeColor( 255, 190, 48, 255 );
			const Int pitch = max( w + 1, pipLen( 6, s, 1 ) );
			for( Int i = 0; i < total; ++i )
			{
				if( dots )
					TheDisplay->drawFillRect( left + i * pitch, y, w, h, i < full ? ROUND : EMPTY_EDGE );
				else
					fillSlug( left + i * pitch, y, w, h, e, i < full ? EDGE : EMPTY_EDGE, i < full ? ROUND : EMPTY_FILL );
			}
		}
		y += h;
		bottom = y + gap;
		y += gap;		// a unit carrying both keeps its seats under its rounds
	}

	// seats: soldiers first in green, anything else aboard in blue, then the free seats; eight apart
	if( seatPipCounts( total, infantry, full ) )
	{
		if( draw )
		{
			const Color SOLDIER = GameMakeColor( 150, 236, 120, 255 );
			const Color VEHICLE = GameMakeColor( 110, 190, 255, 255 );
			const Int soldiers = min( infantry, full );
			for( Int i = 0; i < total; ++i )
			{
				const Color fill = i < soldiers ? SOLDIER : i < full ? VEHICLE : EMPTY_FILL;
				if( dots )
					TheDisplay->drawFillRect( left + i * ( c + gap ), y, c, c, i < full ? fill : EMPTY_EDGE );
				else
					fillChip( left + i * ( c + gap ), y, c, e, i < full ? EDGE : EMPTY_EDGE, fill );
			}
		}
		y += c;
		bottom = y + gap;
	}
	return bottom;
}

// ------------------------------------------------------------------------------------------------
/** EA only drew the ammo pips for a selected or moused-over unit, which has a bar; an aircraft that
	* shows them always may have none, and then nothing is drawn. */
// ------------------------------------------------------------------------------------------------
void Drawable::drawLoadPips( const IRegion2D *healthBarRegion )
{
	if( healthBarRegion )
		loadPips( healthBarRegion, TRUE );
}

// ------------------------------------------------------------------------------------------------
/** The first free row under this drawable's bar and the pips drawLoadPips hangs from it, for
	* anything else that draws under the bar: the capture clock, the enthusiasm icon. */
// ------------------------------------------------------------------------------------------------
Int Drawable::loadPipsBottom( const IRegion2D *healthBarRegion ) const
{
	const Object *obj = getObject();
	if( obj == NULL || obj->isEffectivelyDead() || obj->isKindOf( KINDOF_IGNORED_IN_GUI ) )
		return pipsClearTop( healthBarRegion );		// drawIconUI bails before the pips for these
	return loadPips( healthBarRegion, FALSE );
}

// ------------------------------------------------------------------------------------------------
Bool Drawable::ammoPipCounts( Int &numTotal, Int &numFull ) const
{
	const Object *obj = getObject();

	//
	// Our own aircraft show their load all the time, not just while selected or under the cursor:
	// how many passes a flight has left decides whether you commit it or let it go home, and you
	// cannot be selecting it while you watch it fly.
	//
	const Bool alwaysShow = obj->isKindOf(KINDOF_AIRCRAFT);

	if (!(
				TheGlobalData->m_showObjectHealth && 
				(alwaysShow || isSelected() || (TheInGameUI && (TheInGameUI->getMousedOverDrawableID() == getID()))) &&
				obj->getControllingPlayer() == ThePlayerList->getLocalPlayer()
			))
		return FALSE;

	return obj->getAmmoPipShowingInfo(numTotal, numFull) && numTotal > 0;
}

// ------------------------------------------------------------------------------------------------
Bool Drawable::seatPipCounts( Int &numTotal, Int &numInfantry, Int &numFull ) const
{
	const Object *obj = getObject();

	ContainModuleInterface* container = obj->getContain();
	if (!container)
		return FALSE;

	// a building being put up cannot hold anyone yet, so its (empty) pips are just noise
	if (obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ))
		return FALSE;

	// container pips are always on for own objects (was: only when selected or moused over)
	if (!TheGlobalData->m_showObjectHealth)
		return FALSE;

	//
	// ...and a building you can garrison shows them whoever holds it. How many are occupied is the
	// question you ask before shooting at it, answerable before only by garrisoning it yourself.
	// A vehicle's load stays private: an enemy transport's contents are real intelligence, a
	// building's occupancy is what you can already see out of its windows.
	//
	if (obj->getControllingPlayer() != ThePlayerList->getLocalPlayer() &&
			!(obj->isKindOf( KINDOF_STRUCTURE ) && container->isGarrisonable()))
		return FALSE;

	//
	// a unit nobody can select carries a load nobody can unload: the plane a Supply Drop Zone or a
	// paradrop sends over is a 100 slot transport, and it drew a row of 100 empty boxes across the
	// screen whenever the data left it out of IGNORED_IN_GUI (drawIconUI's bail). Buildings are
	// exempt, since a civilian house holds a garrison without being selectable.
	//
	if (!obj->isKindOf( KINDOF_STRUCTURE ) && !obj->isKindOf( KINDOF_SELECTABLE ))
		return FALSE;

	if (!container->getContainerPipsToShow(numTotal, numFull) || numTotal <= 0)
		return FALSE;

	if (numFull == 0 && !Drawable_emptySeatsShow( obj->isKindOf( KINDOF_STRUCTURE ), container->isGarrisonable(),
																							 container->isHealContain(), TheGlobalData->m_showEmptyBuildingPips ))
		return FALSE;

	numInfantry = 0;
	const ContainedItemsList* contained = container->getContainedItemsList();
	if (contained)
	{
		for (ContainedItemsList::const_iterator it = contained->begin(); it != contained->end(); ++it)
		{
			if ((*it)->isKindOf(KINDOF_INFANTRY))
				++numInfantry;
		}
	}
	numInfantry = min( numInfantry, numFull );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void Drawable::drawBattlePlans( const IRegion2D *healthBarRegion )
{
	Object *obj = getObject();
	if( !obj || !healthBarRegion )
	{
		return;
	}


	Player *player = obj->getControllingPlayer();
	if( player && player->getNumBattlePlansActive() > 0 && player->doesObjectQualifyForBattlePlan( obj ) )
	{
		if( player->getBattlePlansActiveSpecific( PLANSTATUS_BOMBARDMENT ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_BOMBARD ], TheAnim2DCollection );
			}
			//Int barHeight = healthBarRegion.hi.y - healthBarRegion.lo.y;
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->getCurrentFrameHeight();
			
#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif			
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_BOMBARD ]->draw( screen.x, screen.y, frameWidth, frameHeight );
		}
		else
		{
			killIcon(ICON_BATTLEPLAN_BOMBARD);
		}

		if( player->getBattlePlansActiveSpecific( PLANSTATUS_HOLDTHELINE ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_HOLDTHELINE ], TheAnim2DCollection );
			}
			// draw the icon
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->getCurrentFrameHeight();
			
#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif			
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_HOLDTHELINE ]->draw( screen.x + frameWidth, screen.y, frameWidth, frameHeight );
		}
		else 
		{
			killIcon(ICON_BATTLEPLAN_HOLDTHELINE);
		}

		if( player->getBattlePlansActiveSpecific( PLANSTATUS_SEARCHANDDESTROY ) )
		{
			if( !getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ] )
			{
				getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BATTLEPLAN_SEARCHANDDESTROY ], TheAnim2DCollection );
			}
			// draw the icon
			Int frameWidth = getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif

			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->lo.y + frameHeight;
			getIconInfo()->m_icon[ ICON_BATTLEPLAN_SEARCHANDDESTROY ]->draw( screen.x + (frameWidth * 2), screen.y, frameWidth, frameHeight );
		}
		else 
		{
			killIcon(ICON_BATTLEPLAN_SEARCHANDDESTROY);
		}
		
	}
}

// ------------------------------------------------------------------------------------------------
/** Where drawUIText puts the control group digit's left edge across the screen. drawVeterancy asks
	* it too, to keep the chevrons off the digit. */
// ------------------------------------------------------------------------------------------------
static Int groupNumberX( const IRegion2D *healthBarRegion )
{
	Int xPos = healthBarRegion->lo.x;
	if (TheDrawGroupInfo->m_usingPixelOffsetX) {
		xPos += TheDrawGroupInfo->m_pixelOffsetX;
	} else {
		xPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetX);
	}
	return xPos;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawUIText()
{

	// This gets called by GameClient now
	// GameClient caches a list of us drawables during Drawablepostdraw()
	// then our group numbers get spit out last, so they draw in front
	
	const IRegion2D* healthBarRegion = NULL;
	IRegion2D healthBarRegionStorage;
	if (computeHealthRegion(this, healthBarRegionStorage))
		healthBarRegion = &healthBarRegionStorage; //both data and a PointerAsFlag for logic in the methods below

	if (!healthBarRegion)
		return;

	const Object *obj = getObject();

	Player *owner = obj->getControllingPlayer();
	Int groupNum = owner->getSquadNumberForObject(obj, ThePlayerList->getLocalSeat());

	Color color = TheDrawGroupInfo->m_usePlayerColor ? clientPlayerColor( owner ) : TheDrawGroupInfo->m_colorForText;

	if (groupNum > NO_HOTKEY_SQUAD && groupNum < NUM_HOTKEY_SQUADS ) 
	{
		Int xPos = groupNumberX( healthBarRegion );
		Int yPos = healthBarRegion->lo.y;

		if (TheDrawGroupInfo->m_usingPixelOffsetY) {
			yPos += TheDrawGroupInfo->m_pixelOffsetY;
		} else {
			yPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetY);
		}

		m_groupNumber = TheDisplayStringManager->getGroupNumeralString(groupNum);

		
		m_groupNumber->draw(xPos, yPos, color, 
												TheDrawGroupInfo->m_colorForTextDropShadow, 
												TheDrawGroupInfo->m_dropShadowOffsetX, 
												TheDrawGroupInfo->m_dropShadowOffsetY);
	}


	// Direct Strike puts every wave in a formation to hold it to its slowest unit's speed; the player
	// never made it, so it wears no F there
	if ( obj->getFormationID() != NO_FORMATION_ID && ( TheDirectStrikeDirector == NULL || !TheDirectStrikeDirector->isActive() ) )
	{
		//draw an F, here
		Coord3D p;
		ICoord2D screenCenter;
		obj->getHealthBoxPosition(p);
		if( ! TheTacticalView->worldToScreen( &p, &screenCenter ) )
			return;

		Real healthBoxWidth, healthBoxHeight;
		if ( ! obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
			return;

		Real scale = 1.3f/CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
		screenCenter.x += (healthBoxWidth * scale * 0.5f) + 10 ; 


		DisplayString *formationMarker = TheDisplayStringManager->getFormationLetterString();
		//static DisplayString *formationMarker = TheDisplayStringManager->getGroupNumeralString( 5 );
		if ( formationMarker )
			formationMarker->draw(screenCenter.x, screenCenter.y, color,
													TheDrawGroupInfo->m_colorForTextDropShadow, 
													TheDrawGroupInfo->m_dropShadowOffsetX, 
													TheDrawGroupInfo->m_dropShadowOffsetY);

	}
	
#ifdef KRIS_BRUTAL_HACK_FOR_AIRCRAFT_CARRIER_DEBUGGING
	if( obj->testStatus( OBJECT_STATUS_DECK_HEIGHT_OFFSET ) )
	{
		Object *carrier = TheGameLogic->findObjectByID( obj->getProducerID() );
		if( carrier )
		{
			for (BehaviorModule** i = carrier->getBehaviorModules(); *i; ++i)
			{
				ParkingPlaceBehaviorInterface *pp = (*i)->getParkingPlaceBehaviorInterface();
				if( pp )
				{
					Int index = pp->getSpaceIndex( obj->getID() );
					
					Int xPos = healthBarRegion->lo.x;
					Int yPos = healthBarRegion->lo.y;

					if (TheDrawGroupInfo->m_usingPixelOffsetX) {
						xPos += TheDrawGroupInfo->m_pixelOffsetX;
					} else {
						xPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetX);
					}

					if (TheDrawGroupInfo->m_usingPixelOffsetY) {
						yPos += TheDrawGroupInfo->m_pixelOffsetY;
					} else {
						yPos += (healthBarRegion->width() * TheDrawGroupInfo->m_percentOffsetY);
					}

					m_groupNumber = TheDisplayStringManager->getGroupNumeralString(index);

					
					m_groupNumber->draw(xPos, yPos, color, 
															TheDrawGroupInfo->m_colorForTextDropShadow, 
															TheDrawGroupInfo->m_dropShadowOffsetX, 
															TheDrawGroupInfo->m_dropShadowOffsetY);
					break;
				}
			}
		}
	}
#endif
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawHealing(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();			

	// we do show show icons for things that explicitly forbid it
	if( obj->isKindOf( KINDOF_NO_HEAL_ICON ) || obj->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return;


	// see if healing has been done to us recently
	Bool showHealing = FALSE;
	BodyModuleInterface *body = obj->getBodyModule();
	if( body->getHealth() != body->getMaxHealth() )
	{
//		const DamageInfo* lastDamage = body->getLastDamageInfo();
//		if( lastDamage != NULL && lastDamage->in.m_damageType == DAMAGE_HEALING 
//			&&(TheGameLogic->getFrame() - body->getLastHealingTimestamp()) <= HEALING_ICON_DISPLAY_TIME 
//			)
		if ( TheGameLogic->getFrame() > HEALING_ICON_DISPLAY_TIME && // because so many things init health early in game
			(TheGameLogic->getFrame() - body->getLastHealingTimestamp() <= HEALING_ICON_DISPLAY_TIME) )

			showHealing = TRUE;
	}

	// based on our own kind of we have certain icons to display at a size scale
	Real scale;
	DrawableIconType typeIndex;
	if( isKindOf( KINDOF_STRUCTURE ) )
	{
		typeIndex = ICON_STRUCTURE_HEAL;
		scale = 0.33f;
	}
	else if( isKindOf( KINDOF_VEHICLE ) )
	{
		typeIndex = ICON_VEHICLE_HEAL;
		scale = 0.7f;
	}
	else
	{
		typeIndex = ICON_DEFAULT_HEAL;
		scale = 0.7f;
	}

	//
	// if we are to show healing make sure we have the animation for it allocated, otherwise
	// free any animation we may have allocated back to the animation memory pool
	//
	if( showHealing ) /// @todo HERE, WE NEED TO LEAVE STUFF ALONE, IF WE ARE ALREADY SHOWING HEALING
	{
		if (healthBarRegion != NULL)
		{

			if( getIconInfo()->m_icon[ typeIndex ] == NULL )
				getIconInfo()->m_icon[ typeIndex ] = newInstance(Anim2D)( s_animationTemplates[ typeIndex ], TheAnim2DCollection );

			// draw the animation if present
			if( getIconInfo()->m_icon[ typeIndex ] != NULL)
			{
				
				//
				// we are going to draw the healing icon relative to the size of the health bar region
				// since that region takes into account hit point size and zoom factor of the camera too
				//
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;

				Int frameWidth = getIconInfo()->m_icon[ typeIndex ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ typeIndex ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
				// adjust the width to be a % of the health bar region size
				Int size = REAL_TO_INT( barWidth * scale );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;
#endif
				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.75f) - (frameWidth * 0.5f) );
				screen.y = REAL_TO_INT( healthBarRegion->lo.y - frameHeight );
				getIconInfo()->m_icon[ typeIndex ]->draw( screen.x, screen.y, frameWidth, frameHeight );
								
			}	
		}
	}
	else
	{
		killIcon(typeIndex);
	}

}

// ------------------------------------------------------------------------------------------------
/** This enthusiastic effect is TEMPORARY for the multiplayer test */
// ------------------------------------------------------------------------------------------------
void Drawable::drawEnthusiastic(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();			
	//
	// if we are to show effect make sure we have the animation for it allocated, otherwise
	// free any animation we may have allocated back to the animation memory pool
	//
	// only display if have enthusiasm
	
	if( obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_ENTHUSIASTIC ) == TRUE &&
			healthBarRegion != NULL )
	{

		DrawableIconType iconIndex = ICON_ENTHUSIASTIC;

		if (obj->testWeaponBonusCondition( WEAPONBONUSCONDITION_SUBLIMINAL ) == TRUE )// unless...
			iconIndex = ICON_ENTHUSIASTIC_SUBLIMINAL;




		if( getIconInfo()->m_icon[ iconIndex ] == NULL )
			getIconInfo()->m_icon[ iconIndex ] = newInstance(Anim2D)( s_animationTemplates[ iconIndex ], TheAnim2DCollection );

		// draw the animation if present
		if( getIconInfo()->m_icon[ iconIndex ] != NULL)
		{
			
			//
			// we are going to draw the healing icon relative to the size of the health bar region
			// since that region takes into account hit point size and zoom factor of the camera too
			//
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;// used for position

			// based on our own kind of we have certain icons to display at a size scale
			Real scale;
			if( isKindOf( KINDOF_STRUCTURE ) || isKindOf( KINDOF_HUGE_VEHICLE ) )
				scale = 1.00f;
			else if( isKindOf( KINDOF_VEHICLE ) )
				scale = 0.75f;
			else
				scale = 0.5f;
 
			Int frameWidth = getIconInfo()->m_icon[ iconIndex ]->getCurrentFrameWidth() * scale;
			Int frameHeight = getIconInfo()->m_icon[ iconIndex ]->getCurrentFrameHeight() * scale;

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int size = REAL_TO_INT( barWidth * scale );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the bottom left point to draw the image at
			ICoord2D screen;
			screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.25f) - (frameWidth * 0.5f) );
			screen.y = REAL_TO_INT( healthBarRegion->hi.y + (frameHeight * 0.25) );
			screen.y = max( (Int)screen.y, loadPipsBottom( healthBarRegion ) );	// under a Troop Crawler's seats, not over them
			getIconInfo()->m_icon[ iconIndex ]->draw( screen.x, screen.y, frameWidth, frameHeight );
							
		}	
	}
	else
	{
		killIcon(ICON_ENTHUSIASTIC);
		killIcon(ICON_ENTHUSIASTIC_SUBLIMINAL);
	}

}

#ifdef ALLOW_DEMORALIZE
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawDemoralized(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();			


	//
	// Demoralized
	//
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai)
		return;

	if( ai->isDemoralized() )
	{
		// draw the icon
		if( healthBarRegion )
		{
			// create icon if necessary
			if( getIconInfo()->m_icon[ ICON_DEMORALIZED ] == NULL )
				getIconInfo()->m_icon[ ICON_DEMORALIZED ] = newInstance(Anim2D)( s_animationTemplates[ ICON_DEMORALIZED ], TheAnim2DCollection );
			
			if (getIconInfo()->m_icon[ ICON_DEMORALIZED ])
			{

				Int frameWidth = getIconInfo()->m_icon[ ICON_DEMORALIZED ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ ICON_DEMORALIZED ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
				// adjust the width to be a % of the health bar region size
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
				Int size = REAL_TO_INT( barWidth * 0.3f );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;
#endif
				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = healthBarRegion->lo.x;
				screen.y = healthBarRegion->hi.y;
				getIconInfo()->m_icon[ ICON_DEMORALIZED ]->draw( screen.x, screen.y, frameWidth, frameHeight );
			}
		}
	}
	else
	{
		killIcon(ICON_DEMORALIZED);
	}
}
#endif

enum
{
	// The code tries to be below the health bar, but that pus it square under passenger pips.
	BOMB_ICON_EXTRA_OFFSET = 5
};
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::drawBombed(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();			


	UnsignedInt now = TheGameLogic->getFrame();

	if( obj->testWeaponSetFlag( WEAPONSET_CARBOMB ) &&
				obj->getControllingPlayer() == ThePlayerList->getLocalPlayer())
	{
		if( !getIconInfo()->m_icon[ ICON_CARBOMB ] )
			getIconInfo()->m_icon[ ICON_CARBOMB ] = newInstance(Anim2D)( s_animationTemplates[ ICON_CARBOMB ], TheAnim2DCollection );

		if( getIconInfo()->m_icon[ ICON_CARBOMB ] )
		{
			//
			// we are going to draw the healing icon relative to the size of the health bar region
			// since that region takes into account hit point size and zoom factor of the camera too
			//
			if( healthBarRegion )
			{
				Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
				Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

				Int frameWidth = getIconInfo()->m_icon[ ICON_CARBOMB ]->getCurrentFrameWidth();
				Int frameHeight = getIconInfo()->m_icon[ ICON_CARBOMB ]->getCurrentFrameHeight();

				// a share of the bar's width at the opening camera, at every zoom: the bar follows the
				// zoom to span the unit, a sign stays one size (the bomb icons below likewise)
				Int size = REAL_TO_INT( barWidth * TheTacticalView->getZoom() * 0.5f );
				frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
				frameWidth = size;

				// given our scaled width and height we need to find the top left point to draw the image at
				ICoord2D screen;
				screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
				screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

				getIconInfo()->m_icon[ ICON_CARBOMB ]->draw( screen.x, screen.y, frameWidth, frameHeight );	
				getIconInfo()->m_keepTillFrame[ ICON_CARBOMB ] = FOREVER;
			}
		}
}
	else
	{
		killIcon(ICON_CARBOMB);
	}

	//
	// Bombed?
	//
	StickyBombUpdate *update = hasIconModule( ICON_MODULE_STICKY_BOMB )
		? (StickyBombUpdate*)obj->findUpdateModule( stickyBombUpdateKey() ) : NULL;
	if( update )
	{
		//This case is tricky. The object that is bombed doesn't know it... but the bomb itself does.
		//So what we do is get it's target, then determine if the target has the icon or not.
		Object *target = update->getTargetObject();
		if( target )
		{
			if( update->isTimedBomb() )
			{
				//Timed bomb
				if( !getIconInfo()->m_icon[ ICON_BOMB_TIMED ] )
				{
					getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_REMOTE ], TheAnim2DCollection );
					getIconInfo()->m_icon[ ICON_BOMB_TIMED ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_TIMED ], TheAnim2DCollection );

					//Because this is a counter icon that ranges from 0-60 seconds, we need to calculate which frame to 
					//start the animation from. Because timers are second based -- 1000 ms equal 1 frame. So we simply
					//calculate the time via detonation frame.
					//
					// srj sez: this may sound familiar somehow, but let me reiterate, just in case you missed it:
					//
					// hardcoding is bad. 
					//
					// the anim got changed and now is only 20 seconds max, so the previous code was wrong. 
					// 
					// hey, I've got an idea! why don't we ASK the anim how long it is?
					//
					UnsignedInt dieFrame = update->getDetonationFrame();
					UnsignedInt seconds = ControlBar_secondsFromFrames( (Real)(dieFrame - now) );

					UnsignedInt numFrames = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getAnimTemplate()->getNumFrames();
					// this anim goes from "N" seconds down to zero, so the max seconds we can use is N-1.
					if (seconds > numFrames - 1)
						seconds = numFrames - 1;
					
					getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->setMinFrame(numFrames - seconds - 1);
					getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->reset();
				}
				if( getIconInfo()->m_icon[ ICON_BOMB_TIMED ] )
				{
					//
					// we are going to draw the healing icon relative to the size of the health bar region
					// since that region takes into account hit point size and zoom factor of the camera too
					//
					if( healthBarRegion )
					{
						Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
						Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

						Int frameWidth = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getCurrentFrameWidth();
						Int frameHeight = getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->getCurrentFrameHeight();

						// adjust the width to be a % of the health bar region size
						Int size = REAL_TO_INT( barWidth * TheTacticalView->getZoom() * 0.65f );
						frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
						frameWidth = size;

						// given our scaled width and height we need to find the top left point to draw the image at
						ICoord2D screen;
						screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
						screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

						getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->draw( screen.x, screen.y, frameWidth, frameHeight );	
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] = now + 1;
						getIconInfo()->m_icon[ ICON_BOMB_TIMED ]->draw( screen.x, screen.y, frameWidth, frameHeight );	
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_TIMED ] = now + 1;
					}
				}
			}
			else
			{
				//Remote charge
				//Timed bomb
				if( !getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] )
				{
					getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] = newInstance(Anim2D)( s_animationTemplates[ ICON_BOMB_REMOTE ], TheAnim2DCollection );
				}
				if( getIconInfo()->m_icon[ ICON_BOMB_REMOTE ] )
				{
					//
					// we are going to draw the healing icon relative to the size of the health bar region
					// since that region takes into account hit point size and zoom factor of the camera too
					//
					if( healthBarRegion )
					{
						Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
						Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

						Int frameWidth = getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->getCurrentFrameWidth();
						Int frameHeight = getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->getCurrentFrameHeight();


						// adjust the width to be a % of the health bar region size
						Int size = REAL_TO_INT( barWidth * TheTacticalView->getZoom() * 0.65f );
						frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
						frameWidth = size;

						// given our scaled width and height we need to find the top left point to draw the image at
						ICoord2D screen;
						screen.x = REAL_TO_INT( healthBarRegion->lo.x + (barWidth * 0.5f) - (frameWidth * 0.5f) );
						screen.y = REAL_TO_INT( healthBarRegion->lo.y + barHeight * 0.5f ) + BOMB_ICON_EXTRA_OFFSET;

						getIconInfo()->m_icon[ ICON_BOMB_REMOTE ]->draw( screen.x, screen.y, frameWidth, frameHeight );	
						getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] = now + 1;
					}
				}
			}
		}
	}

	if (hasIconInfo())
	{
		if(getIconInfo()->m_keepTillFrame[ ICON_BOMB_TIMED ] <= now )
		{
			killIcon(ICON_BOMB_TIMED);
		}
		if(getIconInfo()->m_keepTillFrame[ ICON_BOMB_REMOTE ] <= now )
		{
			killIcon(ICON_BOMB_REMOTE);
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Draw any icon information that needs to be drawn */
// ------------------------------------------------------------------------------------------------
void Drawable::drawDisabled(const IRegion2D* healthBarRegion)
{

	const Object *obj = getObject();			


	//
	// Disabled Emoticon /Lightning
	//                   7/
	if( obj->isDisabledByType( DISABLED_HACKED ) 
		|| obj->isDisabledByType( DISABLED_PARALYZED ) 
		|| obj->isDisabledByType( DISABLED_EMP ) 
		|| obj->isDisabledByType( DISABLED_SUBDUED ) 
		|| obj->isDisabledByType( DISABLED_UNDERPOWERED ) 
		)
	{
		// create icon if necessary
		if( getIconInfo()->m_icon[ ICON_DISABLED ] == NULL )
		{
			getIconInfo()->m_icon[ ICON_DISABLED ] = newInstance(Anim2D)
			( s_animationTemplates[ ICON_DISABLED ], TheAnim2DCollection );
		}

		// draw the icon
		if( healthBarRegion )
		{
			Int barHeight = healthBarRegion->hi.y - healthBarRegion->lo.y;

			Int frameWidth = getIconInfo()->m_icon[ ICON_DISABLED ]->getCurrentFrameWidth();
			Int frameHeight = getIconInfo()->m_icon[ ICON_DISABLED ]->getCurrentFrameHeight();

#ifdef SCALE_ICONS_WITH_ZOOM_ML
			// adjust the width to be a % of the health bar region size
			Int barWidth = healthBarRegion->hi.x - healthBarRegion->lo.x;
			Int size = REAL_TO_INT( barWidth * 0.3f );
			frameHeight = REAL_TO_INT((INT_TO_REAL(size) / INT_TO_REAL(frameWidth)) * frameHeight);
			frameWidth = size;
#endif
			// given our scaled width and height we need to find the top left point to draw the image at
			ICoord2D screen;
			screen.x = healthBarRegion->lo.x;
			screen.y = healthBarRegion->hi.y - (frameHeight + barHeight);
			getIconInfo()->m_icon[ ICON_DISABLED ]->draw( screen.x, screen.y, frameWidth, frameHeight );

		}  // end if
	}  // end if
	else
	{
		// delete icon if necessary
		killIcon(ICON_DISABLED);

	}  // end if

}

//-------------------------------------------------------------------------------------------------
/** Draw construction percent for drawables that have objects that are "under construction" */
//-------------------------------------------------------------------------------------------------
void Drawable::drawConstructPercent( const IRegion2D *healthBarRegion )
{

	// this data is in an attached object
	Object *obj = getObject();

	if( obj == NULL || !obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) ||
			obj->getStatusBits().test( OBJECT_STATUS_SOLD ) )
	{
		// no object, or we are now complete get rid of the string if we have one
		if( m_constructDisplayString )
		{
		
			TheDisplayStringManager->freeDisplayString( m_constructDisplayString );
			m_constructDisplayString = NULL;
		}
		return;
	}

	//if( obj->isEffectivelyDead() )
	//{
		//Don't render icons for dead things.
	//	return;
	//}

	// construction is partially complete, allocate a display string if we need one
	if( m_constructDisplayString == NULL )
		m_constructDisplayString = TheDisplayStringManager->newDisplayString();

	// set the string if the value has changed (seconds left, not percent)
	Int secondsLeft = obj->getConstructionSecondsRemaining();
	if( m_lastConstructDisplayed != INT_TO_REAL( secondsLeft ) )
	{
		UnicodeString buffer;
		buffer.format( u"%ds", secondsLeft );
		m_constructDisplayString->setText( buffer );

		// record this value as our last displayed so we don't un-necessarily rebuild the string
		m_lastConstructDisplayed = INT_TO_REAL( secondsLeft );
				
	}  // end if

	// get center position in drawable
	ICoord2D screen;
	Coord3D pos;
	getDrawableGeometryInfo().getCenterPosition(*getPosition(), pos);

	// convert drawable center position to screen coords
	TheTacticalView->worldToScreen( &pos, &screen );

  if ( screen.x < 1 )
    return;

	// draw the text
	Color color = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );
	screen.x -= (m_constructDisplayString->getWidth() / 2);
	m_constructDisplayString->draw( screen.x, screen.y, color, dropColor );

}  // end drawConstructPercent

//-------------------------------------------------------------------------------------------------
/** How much money is still in a supply pile, written over it.  The piles were readable only as
	* art - a full one and a nearly-empty one differ by a few boxes on the model - so deciding which
	* one to send workers to, or whether an expansion is worth taking, meant guessing.  Written as
	* cash rather than as boxes because cash is the number the decision is actually about.
	* Docks and warehouses (400 boxes at the start) show it all the time; the small piles (150 and
	* 50) litter the map and show it, smaller, only while the cursor is on or near them.  The class
	* comes from the starting box count, so a big source does not turn small as it drains. */
//-------------------------------------------------------------------------------------------------
void Drawable::drawSupplyCash( const IRegion2D *healthBarRegion )
{
	Object *obj = getObject();
	DockUpdateInterface *dock = obj && hasIconModule( ICON_MODULE_DOCK ) ? obj->getDockUpdateInterface() : NULL;
	Int cash = dock ? dock->getSupplyCashValue() : -1;

	if( cash <= 0 )
	{
		// not a supply source, or picked clean - drop the string rather than leave "$0" behind
		if( m_supplyCashDisplayString )
		{
			TheDisplayStringManager->freeDisplayString( m_supplyCashDisplayString );
			m_supplyCashDisplayString = NULL;
			m_lastSupplyCashDisplayed = -1;
		}
		return;
	}

	// shrouded ground keeps its secrets: what was there when you last looked is not news
	if( getShroudForDraw() != OBJECTSHROUD_CLEAR )
		return;

	// only a SupplyWarehouseDockUpdate answers getSupplyCashValue with cash, so this finds one
	static const NameKeyType warehouseModuleKey = TheNameKeyGenerator->nameToKey( "SupplyWarehouseDockUpdate" );
	const SupplyWarehouseDockUpdate *warehouse = (const SupplyWarehouseDockUpdate *)obj->findUpdateModule( warehouseModuleKey );
	const Bool largeSource = warehouse->getStartingBoxes() >= 300;

	Coord3D pos;
	obj->getHealthBoxPosition( pos );
	ICoord2D screen;
	if( !TheTacticalView->worldToScreen( &pos, &screen ) )
		return;

	if( !largeSource && TheInGameUI->getMousedOverDrawableID() != getID() )
	{
		// near enough counts too: a small pile's model is a narrow target to land the cursor on
		const ICoord2D &mouse = TheMouse->getMouseStatus()->pos;
		Int dx = mouse.x - screen.x;
		Int dy = mouse.y - screen.y;
		const Int nearPixels = 60;
		if( dx * dx + dy * dy > nearPixels * nearPixels )
			return;
	}

	if( m_supplyCashDisplayString == NULL )
	{
		Int pointSize = TheInGameUI->getDrawableCaptionPointSize();
		if( !largeSource )
			pointSize -= 2;
		m_supplyCashDisplayString = TheDisplayStringManager->newDisplayString();
		m_supplyCashDisplayString->setFont( TheFontLibrary->getFont( TheInGameUI->getDrawableCaptionFontName(),
											TheGlobalLanguageData->adjustFontSize( pointSize ),
											TheInGameUI->isDrawableCaptionBold() ) );
	}

	if( m_lastSupplyCashDisplayed != cash )
	{
		UnicodeString buffer;
		buffer.format( u"$%d", cash );
		m_supplyCashDisplayString->setText( buffer );
		m_lastSupplyCashDisplayed = cash;
	}

	Int width, height;
	m_supplyCashDisplayString->getSize( &width, &height );
	screen.x -= width / 2;
	screen.y -= height;

	m_supplyCashDisplayString->draw( screen.x, screen.y,
																	 GameMakeColor( 90, 220, 90, 255 ),
																	 GameMakeColor( 0, 0, 0, 255 ) );

}  // end drawSupplyCash

enum BusyMarking { BUSY_MARKING_NONE, BUSY_MARKING_BAR, BUSY_MARKING_BADGE };

//-------------------------------------------------------------------------------------------------
/** What stands over a building that makes or charges something (OptionsCatalog.h, "ProductionBadge").
	* The default, Reforged, is the badge in the Reforged game and the white bar with Classic Graphics
	* (no Options.ini is that game) and with the Classic bar.  A unit that makes something, an Overlord
	* fitting its Gattling cannon, wears neither. */
//-------------------------------------------------------------------------------------------------
static BusyMarking busyMarking( const Object *obj )
{
	if( !obj->isKindOf( KINDOF_STRUCTURE ) )
		return BUSY_MARKING_NONE;

	switch( TheGlobalData->m_productionBadge )
	{
		case PRODUCTION_BADGE_ALWAYS:
			return BUSY_MARKING_BADGE;
		case PRODUCTION_BADGE_THIN_BAR:
			return BUSY_MARKING_BAR;
		case PRODUCTION_BADGE_OFF:
			return BUSY_MARKING_NONE;
		default:
			return TheGlobalData->m_classicGraphics || TheGlobalData->m_hudLayout == HUD_LAYOUT_RETAIL ? BUSY_MARKING_BAR : BUSY_MARKING_BADGE;
	}
}

/// a power on its way to being fired, as its building shows it
struct ChargingPower
{
	const SpecialPowerTemplate *power;	///< NULL when nothing charges
	Real done;													///< 0 to 1
	UnsignedInt framesLeft;
};

//-------------------------------------------------------------------------------------------------
/** The least charged of a building's powers with a public timer, the flag the superweapon list in the
	* corner goes by.
	*
	* A power only counts while it is really counting down towards something the player can
	* fire. Every command centre carries one public-timer power from the first frame of the
	* game (crate drop, napalm strike, black market nuke), all of them locked behind a general's
	* promotion nobody has bought yet and all of them charging away regardless - so the main
	* base wore a permanent bar that stood for nothing. A power whose science the player does
	* not own is skipped, and so is one that has finished charging: a full bar that never
	* empties is the same clutter in a different colour. */
//-------------------------------------------------------------------------------------------------
static ChargingPower leastChargedPower( const Object *obj )
{
	ChargingPower least = { NULL, 0.0f, 0 };
	if( obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) || obj->getStatusBits().test( OBJECT_STATUS_SOLD ) )
		return least;

	const UnsignedInt now = TheGameLogic->getFrame();
	const Player *owner = obj->getControllingPlayer();
	for( BehaviorModule** m = obj->getBehaviorModules(); *m; ++m )
	{
		SpecialPowerModuleInterface* sp = (*m)->getSpecialPower();
		if( sp == NULL || sp->isReady() )
			continue;
		const SpecialPowerTemplate *power = sp->getSpecialPowerTemplate();
		if( power == NULL || !power->hasPublicTimer() )
			continue;

		const ScienceType needed = sp->getRequiredScience();
		if( needed != SCIENCE_INVALID && (owner == NULL || !owner->hasScience( needed )) )
			continue;

		const Real full = INT_TO_REAL( owner ? owner->getSpecialPowerReloadTime( power ) : power->getReloadTime() );
		const UnsignedInt ready = sp->getReadyFrame();
		if( full <= 0.0f || ready <= now )
			continue;

		const Real done = max( 0.0f, 1.0f - INT_TO_REAL( ready - now ) / full );
		if( least.power == NULL || done < least.done )
		{
			least.power = power;
			least.done = done;
			least.framesLeft = ready - now;
		}
	}
	return least;
}

// The badge's pieces (Tools/hud_production_badge.py, ReforgedProductionBadge.ini): a frame a side,
// 78x70 texels drawn one to one at 1920x1080 and grown with the interface past it.  The rects below
// are in those texels and the same on every side.  The count sits in the cameo's bottom right corner
// on a dark patch, the way the queue strip's cells carry theirs.
static const Real BADGE_TEXELS_PER_UI_SCALE = 1.0f / 1.8f;	// TheUIScale is 1.8 at 1080
static const Int BADGE_IMAGE_WIDTH = 78;
static const Int BADGE_IMAGE_HEIGHT = 70;
static const Int BADGE_PLATE_CENTRE = 39;
static const IRegion2D BADGE_CAMEO = { { 14, 11 }, { 64, 51 } };
static const IRegion2D BADGE_TRACK = { { 17, 54 }, { 61, 58 } };
static const Real BADGE_COUNT_DESIGN_POINTS = 11.0f;	// the queue strip's count, times the bar's scale
static const Int BADGE_COUNT_LEAST_POINTS = 7;
static const Int BADGE_FOOT = 67;											// the plate's point, the GLA's one higher
static const Int BADGE_ABOVE_BAR = 6;									// from the health bar's line to the foot
static const Int BADGE_FILL_LEAST_LUMA = 110;					// a darker house colour is lifted to this
static const Int BADGE_FILL_TOP_LIFT = 70;						// the fill's top row, lighter by this much
static const Int BADGE_MOST_RUN = MOST_PER_QUEUE_CELL;

enum BadgeSide { BADGE_AMERICA, BADGE_CHINA, BADGE_GLA, BADGE_SIDE_COUNT };

//-------------------------------------------------------------------------------------------------
/** Each side's frame, by the owner's base side: a general plays his country's plate */
//-------------------------------------------------------------------------------------------------
static const Image *badgeFrame( const Player *owner )
{
	static const char *SIDE_NAMES[ BADGE_SIDE_COUNT ] = { "America", "China", "Gla" };
	static const Image *frames[ BADGE_SIDE_COUNT ] = { NULL };
	if( frames[ BADGE_AMERICA ] == NULL )
		for( Int i = 0; i < BADGE_SIDE_COUNT; ++i )
		{
			AsciiString name;
			name.format( "ReforgedProductionBadgeFrame%s", SIDE_NAMES[ i ] );
			frames[ i ] = TheMappedImageCollection->findImageByName( name );
		}

	const AsciiString base = owner->getBaseSide();
	BadgeSide side = BADGE_AMERICA;
	if( base.compareNoCase( "GLA" ) == 0 )
		side = BADGE_GLA;
	else if( base.compareNoCase( "China" ) == 0 )
		side = BADGE_CHINA;
	return frames[ side ];
}

//-------------------------------------------------------------------------------------------------
/** The bar's fill: the owner's house colour, mixed toward white until it is no darker than
	* BADGE_FILL_LEAST_LUMA, so a black or navy player's bar still reads on the dark track */
//-------------------------------------------------------------------------------------------------
static void badgeFillColors( Color house, Color *fill, Color *top )
{
	UnsignedByte houseRed, houseGreen, houseBlue, houseAlpha;
	GameGetColorComponents( house, &houseRed, &houseGreen, &houseBlue, &houseAlpha );
	Int red = houseRed, green = houseGreen, blue = houseBlue;
	const Real luma = 0.299f * red + 0.587f * green + 0.114f * blue;
	if( luma < BADGE_FILL_LEAST_LUMA )
	{
		const Real toWhite = ( BADGE_FILL_LEAST_LUMA - luma ) / ( 255.0f - luma );
		red += REAL_TO_INT( ( 255 - red ) * toWhite );
		green += REAL_TO_INT( ( 255 - green ) * toWhite );
		blue += REAL_TO_INT( ( 255 - blue ) * toWhite );
	}
	*fill = GameMakeColor( red, green, blue, 255 );
	*top = GameMakeColor( min( 255, red + BADGE_FILL_TOP_LIFT ), min( 255, green + BADGE_FILL_TOP_LIFT ),
												min( 255, blue + BADGE_FILL_TOP_LIFT ), 255 );
}

/// the queue strip's count face and size (W3DPushButton's COUNT_BADGE_DESIGN_POINTS), so the badge's x8 and
/// the strip's x8 are one marking
static GameFont *badgeCornerFont( void )
{
	return TheFontLibrary->getFont( AsciiString( "Arial" ),
		max( BADGE_COUNT_LEAST_POINTS, REAL_TO_INT_FLOOR( BADGE_COUNT_DESIGN_POINTS * ControlBarHudScale() ) ), TRUE );
}

//-------------------------------------------------------------------------------------------------
/** "x8" in the badge's corner, one string a count, made again when the interface's scale moves */
//-------------------------------------------------------------------------------------------------
static DisplayString *badgeRunString( Int run )
{
	static DisplayString *strings[ BADGE_MOST_RUN + 1 ] = { NULL };
	static Real madeForScale = 0.0f;
	const Real scale = TheUIScale();
	if( scale != madeForScale )
	{
		for( Int i = 0; i <= BADGE_MOST_RUN; ++i )
			if( strings[ i ] )
			{
				TheDisplayStringManager->freeDisplayString( strings[ i ] );
				strings[ i ] = NULL;
			}
		madeForScale = scale;
	}

	run = min( run, (Int)BADGE_MOST_RUN );
	if( strings[ run ] == NULL )
	{
		strings[ run ] = TheDisplayStringManager->newDisplayString();
		strings[ run ]->setFont( badgeCornerFont() );
		UnicodeString text;
		text.format( u"x%d", run );
		strings[ run ]->setText( text );
	}
	return strings[ run ];
}

//-------------------------------------------------------------------------------------------------
/** One badge: the picture in the side's frame, the bar under it filled as far as `done` (0 to 1), and
	* `corner` in the picture's bottom right when there is one. `foot` is the middle of the health bar's
	* top edge, or of where it would be. */
//-------------------------------------------------------------------------------------------------
static void drawBadge( const ICoord2D &foot, const Player *owner, const Image *cameo, Real done, DisplayString *corner )
{
	const Image *frame = badgeFrame( owner );
	if( frame == NULL )
		return;

	// texel to screen: the plate's middle over the building, its foot just over the health bar
	const Real texel = TheUIScale() * BADGE_TEXELS_PER_UI_SCALE;
	const Int left = foot.x - REAL_TO_INT( BADGE_PLATE_CENTRE * texel );
	const Int top = foot.y - REAL_TO_INT( ( BADGE_FOOT + BADGE_ABOVE_BAR ) * texel );
	#define BADGE_X( texels ) ( left + REAL_TO_INT( ( texels ) * texel ) )
	#define BADGE_Y( texels ) ( top + REAL_TO_INT( ( texels ) * texel ) )

	const IRegion2D cameoCell = { { BADGE_X( BADGE_CAMEO.lo.x ), BADGE_Y( BADGE_CAMEO.lo.y ) },
																{ BADGE_X( BADGE_CAMEO.hi.x ), BADGE_Y( BADGE_CAMEO.hi.y ) } };
	TheDisplay->drawImage( frame, left, top, BADGE_X( BADGE_IMAGE_WIDTH ), BADGE_Y( BADGE_IMAGE_HEIGHT ) );
	if( cameo )
		TheDisplay->drawImage( cameo, cameoCell.lo.x, cameoCell.lo.y, cameoCell.hi.x, cameoCell.hi.y );

	const Int trackX = BADGE_X( BADGE_TRACK.lo.x );
	const Int trackY = BADGE_Y( BADGE_TRACK.lo.y );
	const Int fillW = REAL_TO_INT( ( BADGE_X( BADGE_TRACK.hi.x ) - trackX ) * done );
	const Int trackH = BADGE_Y( BADGE_TRACK.hi.y ) - trackY;
	const Int topRowH = max( 1, trackH / BADGE_TRACK.height() );
	#undef BADGE_X
	#undef BADGE_Y
	Color fill, fillTop;
	badgeFillColors( owner->getPlayerColor(), &fill, &fillTop );
	if( fillW > 0 )
	{
		TheDisplay->drawFillRect( trackX, trackY, fillW, topRowH, fillTop );
		TheDisplay->drawFillRect( trackX, trackY + topRowH, fillW, trackH - topRowH, fill );
	}

	if( corner )
		HudReadout_draw( corner, cameoCell, HUD_READOUT_BOTTOM_RIGHT, GameMakeColor( 255, 255, 255, 255 ) );
}

//-------------------------------------------------------------------------------------------------
/** The badges over a building: what it makes, with "x8" for eight of it queued in a row (the run the
	* command bar's queue shows on its first button), and the power it charges, with the seconds left. A
	* building that does both, a nuclear silo with an upgrade in it, wears them side by side.  Yours, and
	* everyone's for an observer, the same test the white bars go by. */
//-------------------------------------------------------------------------------------------------
static void drawBusyBadges( Drawable *draw, Object *obj, const IRegion2D *healthBarRegion, Bool hasPowerModule, DisplayString *&chargeCountdown )
{
	if( busyMarking( obj ) != BUSY_MARKING_BADGE )
		return;

	const Bool shown = ( draw->hasProductionModule() || hasPowerModule ) && showsOwnerDetail( obj ) && draw->getShroudForDraw() == OBJECTSHROUD_CLEAR;
	const Bool making = shown && !obj->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) && !obj->getStatusBits().test( OBJECT_STATUS_SOLD );
	ProductionUpdateInterface *pu = making && draw->hasProductionModule() ? obj->getProductionUpdateInterface() : NULL;
	const ProductionEntry *first = pu ? pu->firstProduction() : NULL;
	const ChargingPower nothing = { NULL, 0.0f, 0 };
	const ChargingPower charging = shown && hasPowerModule ? leastChargedPower( obj ) : nothing;
	if( charging.power == NULL )
		freeOwnCountdown( chargeCountdown );
	if( first == NULL && charging.power == NULL )
		return;

	// stood on the health bar's top edge, or where it would be when no bar is drawn
	ICoord2D foot;
	if( healthBarRegion )
	{
		foot.x = ( healthBarRegion->lo.x + healthBarRegion->hi.x ) / 2;
		foot.y = healthBarRegion->lo.y;
	}
	else
	{
		Coord3D pos;
		obj->getHealthBoxPosition( pos );
		if( !TheTacticalView->worldToScreen( &pos, &foot ) )
			return;
	}

	const Player *owner = obj->getControllingPlayer();
	const Int aside = first && charging.power ? REAL_TO_INT( BADGE_IMAGE_WIDTH * TheUIScale() * BADGE_TEXELS_PER_UI_SCALE ) / 2 : 0;
	if( first )
	{
		const Bool unit = first->getProductionType() == PRODUCTION_UNIT;
		Int run = 1;
		if( unit )
			for( const ProductionEntry *next = pu->nextProduction( first );
					 run < MOST_PER_QUEUE_CELL && next && next->getProductionType() == PRODUCTION_UNIT
					 && next->getProductionObject() == first->getProductionObject();
					 next = pu->nextProduction( next ) )
				++run;

		// the entry keeps counting past 100% while the finished unit waits for a free exit door
		const Real done = min( 100.0f, max( 0.0f, first->getPercentComplete() ) ) * 0.01f;
		const ICoord2D productionFoot = { foot.x - aside, foot.y };
		drawBadge( productionFoot, owner, unit ? first->getProductionObject()->getButtonImage() : first->getProductionUpgrade()->getButtonImage(),
							 done, run > 1 ? badgeRunString( run ) : NULL );
	}

	if( charging.power )
	{
		if( chargeCountdown == NULL )
			chargeCountdown = TheDisplayStringManager->newDisplayString();
		UnicodeString seconds;
		seconds.format( u"%ds", ControlBar_secondsFromFrames( INT_TO_REAL( charging.framesLeft ) ) );
		chargeCountdown->setFont( badgeCornerFont() );
		chargeCountdown->setText( seconds );
		const ICoord2D chargeFoot = { foot.x + aside, foot.y };
		drawBadge( chargeFoot, owner, superweaponCameo( charging.power ), charging.done, chargeCountdown );
	}

}  // end drawBusyBadges

//-------------------------------------------------------------------------------------------------
/** Draw caption */
//-------------------------------------------------------------------------------------------------
void Drawable::drawCaption( const IRegion2D *healthBarRegion )
{
	if (!m_captionDisplayString)
		return;

	// get center position in drawable
	ICoord2D screen;
	Coord3D pos;
	getDrawableGeometryInfo().getCenterPosition(*getPosition(), pos);

	// convert drawable center position to screen coords
	TheTacticalView->worldToScreen( &pos, &screen );
	screen.x -= (m_captionDisplayString->getWidth() / 2);

	// draw background
	{
		Int width, xPos;
		Int height, yPos;
		m_captionDisplayString->getSize(&width,&height);
		xPos = screen.x - 1;
		yPos = screen.y - 1;

		TheDisplay->drawFillRect(xPos, yPos, width + 2,height + 2, GameMakeColor(0,0,0,125));
		TheDisplay->drawOpenRect(xPos, yPos, width + 2,height + 2, 1.0, GameMakeColor(20,20,20,255));
	}

	// draw the text
	Color color = TheInGameUI->getDrawableCaptionColor();
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );
	m_captionDisplayString->draw( screen.x, screen.y, color, dropColor );

}  // end drawCaption

// ------------------------------------------------------------------------------------------------
/** Draw any veterency markers that should be displayed */
// ------------------------------------------------------------------------------------------------
void Drawable::drawVeterancy( const IRegion2D *healthBarRegion )
{
	// get object from drawble
	Object* obj = getObject();

	if( obj->getExperienceTracker() == NULL )
	{
		//Only objects with experience trackers can possibly have veterancy.
		return;
	}

	VeterancyLevel level = obj->getVeterancyLevel();
	const Image* image = s_veterancyImage[level];
	if (!image)
		return;

	Real scale = 1.3f/CLAMP_ICON_ZOOM_FACTOR( TheTacticalView->getZoom() );
#ifdef SCALE_ICONS_WITH_ZOOM_ML
	Real objScale = scale * 1.55f;
#else
	Real objScale = 1.0f;
#endif


	Real vetBoxWidth  = image->getImageWidth()*objScale;
	Real vetBoxHeight = image->getImageHeight()*objScale;

	const Bool isBurning = level == LEVEL_HEROIC && TankSkin_wearsScreen( TankSkin_ofPlayer( TankSkin_seenPlayerIndex( obj ) ), SKIN_SCREEN_BURNING_STAR );
	const auto drawStar = [ & ]( Int left, Int top, Int right, Int bottom )
	{
		const IRegion2D star = { { left, top }, { right, bottom } };
		if( isBurning )
			SkinScreen_drawStarFire( star, SkinScreen_clock(), obj->getID() );
		TheDisplay->drawImage( image, left, top, right, bottom );
	};

	//
	// With a bar, the chevrons stand just past its right end, centred on it. EA hung them from the
	// bar's middle over its right end, which sat on the old ammo strip: an amber chevron on the
	// last amber round. Beside the bar nothing else is drawn.
	//
	// Without one (smart mode on a unit nobody selected or hurt) the right end is empty air a
	// screen-scaled bar's width from a small unit: an ejected pilot, which select-all skips and
	// nothing shoots, wore his rank floating off to one side. They sit centred over the unit then,
	// just above where the bar would be.
	//
	if( healthBarRegion )
	{
		const Int w = REAL_TO_INT( vetBoxWidth );
		const Int h = REAL_TO_INT( vetBoxHeight );
		Int x, y;
		if( wearsHealthBar() )
		{
			const Int barHeight = max( 3, (Int)(healthBarRegion->hi.y - healthBarRegion->lo.y) );
			x = healthBarRegion->hi.x + 2;
			y = healthBarRegion->lo.y + barHeight / 2 - REAL_TO_INT( vetBoxHeight * 0.5f );
		}
		else
		{
			// the region runs from 0.45 of its width left of the unit to 0.55 right (computeHealthRegion)
			const Int unitX = healthBarRegion->lo.x + REAL_TO_INT( (healthBarRegion->hi.x - healthBarRegion->lo.x) * 0.45f );
			x = unitX - w / 2;
			y = healthBarRegion->lo.y - h;

			// the control group digit stands at the region's left end, about as high: start past it
			const Player *owner = obj->getControllingPlayer();
			const Int groupNum = owner ? owner->getSquadNumberForObject( obj, ThePlayerList->getLocalSeat() ) : NO_HOTKEY_SQUAD;
			if( obj->isLocallyControlled() && groupNum > NO_HOTKEY_SQUAD && groupNum < NUM_HOTKEY_SQUADS )
			{
				DisplayString *digit = TheDisplayStringManager->getGroupNumeralString( groupNum );
				if( digit )
					x = max( x, groupNumberX( healthBarRegion ) + digit->getWidth() + 1 );
			}

			// a disabled unit's lightning sits over the region's left end, its foot on the bar's line
			if( m_iconInfo && m_iconInfo->m_icon[ ICON_DISABLED ] )
				y -= m_iconInfo->m_icon[ ICON_DISABLED ]->getCurrentFrameHeight();
		}
		drawStar( x, y, x + w, y + h );
		return;
	}

	//
	// take the center position of the object, go down to it's bottom extent, and project
	// that point to the screen, that will be the "center" of our veterancy box
	//

	Coord3D p;
	ICoord2D screenCenter;
	obj->getHealthBoxPosition(p);
	if( !TheTacticalView->worldToScreen( &p, &screenCenter ) )
		return;

	Real healthBoxWidth, healthBoxHeight;
	if (!obj->getHealthBoxDimensions(healthBoxHeight, healthBoxWidth))
		return;

	screenCenter.x += healthBoxWidth * scale * 0.5f;

	// draw the image
	drawStar( screenCenter.x + 1, screenCenter.y + 1, screenCenter.x + 1 + vetBoxWidth, screenCenter.y + 1 + vetBoxHeight );

}  // end drawVeterancy

// ------------------------------------------------------------------------------------------------
/** The capture clock, drawn under the health bar of the building being taken.
	*
	* A capture is a man standing at a door for several seconds and a building that flashes while it
	* happens. The flash says somebody is taking it; it does not say whether that is nearly over or
	* barely started, so the choice between driving over to shoot him and carrying on with the fight
	* was made blind. The bar says how long is left.
	*
	* Drawn by the man rather than by the building, because he is the one who knows: a building being
	* captured is told nothing about it until it changes hands. So this runs in the captor's icon
	* pass and puts its rectangle under the target's health bar, in the capturing player's colour -
	* whose capture it is, is the other half of the question.
	*/
// ------------------------------------------------------------------------------------------------
void Drawable::drawCaptureProgress( void )
{
	const Object *obj = getObject();
	// a man taking a building is using his ability from the door to the end, and asking every
	// infantryman's modules was half the icon pass with 1443 units in view (2026-12-17)
	if( obj == NULL || !obj->isKindOf( KINDOF_INFANTRY ) || !obj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) )
		return;

	ObjectID targetID = INVALID_ID;
	Real progress = 0.0f;
	if( !obj->getCaptureProgress( &targetID, &progress ) )
		return;

	const Object *target = TheGameLogic->findObjectByID( targetID );
	const Drawable *targetDraw = target ? target->getDrawable() : NULL;
	if( targetDraw == NULL )
		return;

	IRegion2D healthBarRegion;
	if( !computeHealthRegion( targetDraw, healthBarRegion ) )
		return;

	const Real barWidth = healthBarRegion.hi.x - healthBarRegion.lo.x;
	const Real barHeight = max( 3, healthBarRegion.hi.y - healthBarRegion.lo.y );
	// clear of the health bar and its outline, and of the rounds and seats under it: a Bunker or a
	// garrisoned house being taken wears both
	const Real barTop = max( (Int)healthBarRegion.hi.y + 2, targetDraw->loadPipsBottom( &healthBarRegion ) );

	Color fillColor = GameMakeColor( 255, 255, 255, 255 );
	const Player *owner = obj->getControllingPlayer();
	if( owner != NULL && owner->getPlayerColor() != 0 )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents( clientPlayerColor( owner ), &r, &g, &b, &a );
		fillColor = GameMakeColor( r, g, b, 255 );
	}

	TheDisplay->drawOpenRect( healthBarRegion.lo.x, barTop, barWidth, barHeight,
														1.0f, GameDarkenColor( fillColor, 60 ) );
	TheDisplay->drawFillRect( healthBarRegion.lo.x + 1, barTop + 1,
														(barWidth - 2) * progress, barHeight - 2, fillColor );

}  // end drawCaptureProgress

// ------------------------------------------------------------------------------------------------
/** Draw health bar information for drawable */
// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
/** Seconds left, drawn just above a bar. The line belongs to this drawable. One string shared by
	* every building in view was set to a different countdown for each of them, and every change
	* built a new text texture, so a base full of timers paid that cost every frame. */
//-------------------------------------------------------------------------------------------------
static void freeOwnCountdown( DisplayString *&countdown )
{
	if( countdown == NULL )
		return;

	TheDisplayStringManager->freeDisplayString( countdown );
	countdown = NULL;
}

static void drawOwnCountdown( DisplayString *&countdown, Int seconds, Int x, Int y )
{
	if( countdown == NULL )
	{
		countdown = TheDisplayStringManager->newDisplayString();
		if( countdown == NULL )
			return;

		countdown->setFont( TheFontLibrary->getFont( TheInGameUI->getDrawableCaptionFontName(),
							TheGlobalLanguageData->adjustFontSize( TheInGameUI->getDrawableCaptionPointSize() ),
							TRUE ) );
	}

	UnicodeString text;
	text.format( u"%ds", seconds );
	countdown->setText( text );

	Int textW, textH;
	countdown->getSize( &textW, &textH );
	const Int textY = y - textH - 1;
	TheDisplay->drawFillRect( x - 2, textY - 1, textW + 4, textH + 2, GameMakeColor( 0, 0, 0, 175 ) );
	countdown->draw( x, textY, GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
}

//-------------------------------------------------------------------------------------------------
/** Whether a weapon is slow enough to earn a reload bar, from its data alone: the time a full clip
	* takes to fire and reload, divided by the shots in it, has to come to more than three seconds a
	* shot. A clip of 0 is endless and its delay between shots is the whole wait.
	*
	* Every direct-fire tank gun in the game waits two (the Laser General's Crusader 2.3). Above the
	* line sit the guns whose wait is the decision: the Nuke Cannon's ten seconds, the Inferno Cannon,
	* the artillery platform, the SCUD and Tomahawk launchers, the Scorpion's missile and the
	* Comanche's anti-tank missiles. Below it go the weapons that empty a quick clip and then reload
	* it - the Rocket Buggy's six rockets, the Comanche's rocket pods, the Paladin's point defence
	* laser - which fire about as often as a tank does. The old test was the
	* length of whichever wait was running, and those clip reloads all ran past three seconds, so a
	* Paladin that touched an infantryman with its laser wore an amber bar for the next four.
	*
	* A weapon of DamageType DISARM is not a gun at all. The Dozer's mine-clearing scoop is one shot
	* and a four-second reload, so the Dozer wore an amber bar after every mine it lifted. The
	* Worker's clearing weapon is DISARM too, and those two are the only DISARM weapons in the data. */
//-------------------------------------------------------------------------------------------------
Bool Drawable_weaponWearsReloadBar( Int clipSize, UnsignedInt delayFrames, UnsignedInt clipReloadFrames, Bool disarms )
{
	const UnsignedInt RELOAD_BAR_MIN_FRAMES = 3 * LOGICFRAMES_PER_GAME_SECOND;	// the weapon data's clock
	if( disarms )
		return FALSE;

	if( clipSize <= 0 )
		return delayFrames > RELOAD_BAR_MIN_FRAMES;

	return clipSize * delayFrames + clipReloadFrames > (UnsignedInt)clipSize * RELOAD_BAR_MIN_FRAMES;
}

//-------------------------------------------------------------------------------------------------
/** How far a wait from `started` to `ready` has come at `now`, 0 to 1, or -1 when it is not one
	* worth a bar. `longest` is the longest wait the weapon's data allows. The start frame is only
	* written when this weapon fires or reloads, so a launcher sharing its reload with another slot,
	* or a Combat Bike handing its gun to a new rider, is told when it can fire next and keeps an old
	* start - a wait that looked a minute long. The span is held to what the data allows. */
//-------------------------------------------------------------------------------------------------
Real Drawable_reloadBarFraction( UnsignedInt now, UnsignedInt started, UnsignedInt ready, UnsignedInt longest )
{
	const UnsignedInt RELOAD_BAR_MIN_FRAMES = 3 * LOGICFRAMES_PER_GAME_SECOND;	// as Drawable_weaponWearsReloadBar

	// 0x7fffffff is an empty clip that does not reload itself (a jet waiting for its airfield)
	if( ready <= now || ready == 0x7fffffff )
		return -1.0f;

	UnsignedInt span = ready > started ? ready - started : longest;
	if( span > longest )
		span = longest;
	if( span < ready - now )
		span = ready - now;
	if( span <= RELOAD_BAR_MIN_FRAMES )
		return -1.0f;

	return 1.0f - INT_TO_REAL( ready - now ) / INT_TO_REAL( span );
}

//-------------------------------------------------------------------------------------------------
/** The slowest long reload on this object, 0 to 1, or -1 when none is running.
	*
	* A weapon that does less than one point of damage is a dummy that only drives an animation
	* (the Battle Bus and Troop Crawler passengers' ten-second one, the angry mob's) and the SCUD
	* Storm's, whose launch already has its own charge bar; none of those is a reload anyone waits on.
	*
	* This reads frame numbers and template values and nothing else. Weapon::getStatus() writes
	* m_status and WeaponTemplate::getDelayBetweenShots() draws from the logic random stream, so
	* calling either from a draw would be the client writing logic state. */
//-------------------------------------------------------------------------------------------------
static Real reloadBarFraction( const Object *obj )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	Real least = -1.0f;

	for( Int i = 0; i < WEAPONSLOT_COUNT; ++i )
	{
		const Weapon *weapon = obj->getWeaponInWeaponSlot( (WeaponSlotType)i );
		if( weapon == NULL )
			continue;
		const WeaponTemplate *tmpl = weapon->getTemplate();
		if( tmpl->getPrimaryDamage( WeaponBonus() ) < 1.0f )
			continue;

		const UnsignedInt delay = (UnsignedInt)tmpl->getMaxDelayBetweenShots();
		const UnsignedInt clipReload = (UnsignedInt)tmpl->getClipReloadTime( WeaponBonus() );
		if( !Drawable_weaponWearsReloadBar( tmpl->getClipSize(), delay, clipReload, tmpl->getDamageType() == DAMAGE_DISARM ) )
			continue;

		const UnsignedInt longest = tmpl->getClipSize() > 0 && clipReload > delay ? clipReload : delay;
		const Real fraction = Drawable_reloadBarFraction( now, weapon->getLastReloadStartedFrame(),
																											weapon->getPossibleNextShotFrame(), longest );
		if( fraction >= 0.0f && ( least < 0.0f || fraction < least ) )
			least = fraction;
	}

	return least;
}

//-------------------------------------------------------------------------------------------------
Color Drawable_healthBarFillColor( Color ownerColor )
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents( ownerColor, &r, &g, &b, &a );

	Real rf = (Real)r;
	Real gf = (Real)g;
	Real bf = (Real)b;
	Real lum = 0.299f * rf + 0.587f * gf + 0.114f * bf;
	const Real minLum = 92.0f;

	if( lum < minLum )
	{
		const Real peak = max( rf, max( gf, bf ) );
		if( peak > 0.0f && lum > 1.0f )
		{
			Real scale = minLum / lum;
			const Real maxScale = min( 1.5f, 255.0f / peak );
			if( scale > maxScale )
				scale = maxScale;
			rf *= scale;
			gf *= scale;
			bf *= scale;
			lum = 0.299f * rf + 0.587f * gf + 0.114f * bf;
		}
		if( lum < minLum )
		{
			const Real t = (minLum - lum) / (255.0f - lum);
			rf += (255.0f - rf) * t;
			gf += (255.0f - gf) * t;
			bf += (255.0f - bf) * t;
		}
		r = (UnsignedByte)min( 255, max( 0, (Int)(rf + 0.5f) ) );
		g = (UnsignedByte)min( 255, max( 0, (Int)(gf + 0.5f) ) );
		b = (UnsignedByte)min( 255, max( 0, (Int)(bf + 0.5f) ) );
	}

	return GameMakeColor( r, g, b, 255 );
}

//-------------------------------------------------------------------------------------------------
Int Drawable_healthBarFillWidth( Int innerWidth, Real health, Real maxHealth )
{
	if( innerWidth <= 0 || health <= 0.0f || maxHealth <= 0.0f )
		return 0;
	if( health >= maxHealth )
		return innerWidth;

	Int fill = (Int)( innerWidth * (health / maxHealth) + 0.5f );
	if( fill < 1 )
		fill = 1;
	if( innerWidth >= 4 && fill >= innerWidth )
		fill = innerWidth - 1;
	return fill;
}

//-------------------------------------------------------------------------------------------------
/** The colours of this drawable's health bar at `healthRatio`: blue to cyan while disabled, the
	* owner's colour under HealthBarColors 1, otherwise retail's ramp from green through yellow to red.
	* The HUD's hero cell asks here too, so its bar reads like the one over the hero's head. */
//-------------------------------------------------------------------------------------------------
void Drawable::healthBarColors( Real healthRatio, Color *color, Color *outlineColor )
{
	Object *obj = getObject();
	if( obj != NULL && Drawable_disabledShowsBlueHealthBar( obj->getDisabledFlags() ) )
	{
		*color = GameMakeColor( 0, healthRatio * 255.0f, 255, 255 );//blue to cyan
		*outlineColor = GameMakeColor( 0, 0, 0, 240 );
	}
	else if( obj != NULL &&
					 TheGlobalData->m_healthBarColors == 1 &&
					 obj->getControllingPlayer() != NULL &&
					 obj->getControllingPlayer()->getPlayerColor() != 0 )
	{
		// HealthBarColors 1: the bar wears its owner's colour, lifted when dark (Charcoal, Forest,
		// Indigo, Navy, Maroon) so the filled stretch stays distinct from the dark empty slot.
		// Civilians, crates and anything else with no colour to borrow keep the ramp below.
		*color = Drawable_healthBarFillColor( clientPlayerColor( obj->getControllingPlayer() ) );
		*outlineColor = GameMakeColor( 0, 0, 0, 240 );
	}
	else //retail's ramp for every owner: green at full health, through yellow, to red
	{
		RGBColor inColor;
		inColor.blue = 0; // health bars do not display blue...

		if( healthRatio >= 0.5f )
		{
			inColor.red = 1.0f - ((healthRatio - 0.5f) / 0.5f);
			inColor.green = 1.0f;
		}
		else
		{
			inColor.red = 1.0f;
			inColor.green = 1.0f - ((0.5f - healthRatio) / 0.5f);
		}

		if( m_conditionState.test( MODELCONDITION_REALLY_DAMAGED ) == TRUE )
		{//average the above color with red
			inColor.red = (1.0f + inColor.red) * 0.5f;
			inColor.green *= 0.5f;
		}
		else if ( m_conditionState.test( MODELCONDITION_DAMAGED ) == FALSE )
		{//average the above color with green
			inColor.green = (1.0f + inColor.green) * 0.5f;
			inColor.red *= 0.5f;
		}

		*color =        GameMakeColor( 255.0 * inColor.red, 255.0 * inColor.green, 255.0 * inColor.blue, 255);
		*outlineColor = GameMakeColor( 0, 0, 0, 240 );
	}
}

//-------------------------------------------------------------------------------------------------
/** Whether this drawable wears a health bar this frame. drawHealthBar draws one only when this says
	* so, and drawVeterancy asks it too: chevrons beside a bar that is not there float off to one side
	* of the unit. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::wearsHealthBar( void ) const
{
	// m_showObjectHealth is the debug master switch (a cheat key toggles it); which units wear a bar
	// while it is on is the player's HealthBars setting, applied last once the health is known
	if( !TheGlobalData->m_showObjectHealth )
		return FALSE;

	const Object *obj = getObject();

	// if no object, nothing to do
	if( obj == NULL )
		return FALSE;

	// effect objects, scenery and death puppets wear none (Drawable_kindShowsHealthBar)
	if( !Drawable_kindShowsHealthBar( obj->getTemplate()->getKindOfMask() ) )
		return FALSE;

	if( obj->isKindOf( KINDOF_STRUCTURE ) )
	{
		const ContainModuleInterface *contain = obj->getContain();
		const Bool isBridge = obj->isKindOf( KINDOF_BRIDGE ) ||
													obj->isKindOf( KINDOF_LANDMARK_BRIDGE ) ||
													obj->isKindOf( KINDOF_BRIDGE_TOWER );
		//
		// "nobody's" is a side test, not a player-pointer test: a map hands its houses either to
		// the neutral player or to a Civilian-faction player of its own, and both are equally not
		// in the match. Every faction anyone plays is a playable side, so a captured tech building
		// or a rebuilt GLA hole is owned the moment it changes hands.
		//
		const Player *owner = obj->getControllingPlayer();
		const Bool isUnowned = owner == NULL || !owner->isPlayableSide();

		if( !Drawable_structureShowsHealthBar( isBridge, isUnowned,
																					 contain != NULL && contain->isGarrisonable(),
																					 obj->isKindOf( KINDOF_CAPTURABLE ) ) )
			return FALSE;
	}

	// get the health and max health
	const BodyModuleInterface *body = obj->getBodyModule();
	const Real health = body->getHealth();
	const Real maxHealth = body->getMaxHealth();

	// if no max health or health at all we will draw nothing
	if( maxHealth == 0.0f || health == 0.0f )
		return FALSE;

	// the player's setting decides who wears one.  It is tested last because smart mode needs the
	// health, and the health needs the body module.
	return Drawable_healthBarModeShows( TheGlobalData->m_healthBarMode,
																			isSelected(),
																			TheInGameUI != NULL &&
																				TheInGameUI->getMousedOverDrawableID() == getID(),
																			health < maxHealth );
}

//-------------------------------------------------------------------------------------------------
void Drawable::drawHealthBar(const IRegion2D* healthBarRegion)
{
	if (!healthBarRegion)
		return;

	if( wearsHealthBar() )
	{
		Object *obj = getObject();
		BodyModuleInterface *body = obj->getBodyModule();
		Real health = body->getHealth();
		Real maxHealth = body->getMaxHealth();

		// what is our health ratio
		Real healthRatio = health / maxHealth;

		Color color, outlineColor;
		healthBarColors( healthRatio, &color, &outlineColor );


		const Int boxX = healthBarRegion->lo.x;
		const Int boxY = healthBarRegion->lo.y;
		const Int boxW = max( 4, healthBarRegion->hi.x - healthBarRegion->lo.x );
		const Int boxH = max( 4, healthBarRegion->hi.y - healthBarRegion->lo.y );
		Real healthBoxWidth = (Real)boxW;
		Real healthBoxHeight = (Real)boxH;
		Real healthBoxOutlineSize = 1.0f;

		//
		// past every bail-out above, so this drawable really is wearing a bar this frame: hand the
		// rectangle to the client so a click that lands on it can find its way back here.  The bar is
		// 2D overlay and the pick ray only knows about the 3D scene, so without this a click on a bar
		// hits nothing at all.
		//
		TheGameClient->addHealthBarPickRegion( this, *healthBarRegion );

		// Solid dark backing gives an exact 1 px border on all four sides without Add_Outline's
		// sub-pixel overlap, and keeps colour out of the empty stretch so lost health reads clearly.
		TheDisplay->drawFillRect( boxX, boxY, boxW, boxH, outlineColor );

		// a selected drawable wears a white frame one pixel outside its bar, so a selection still
		// reads in a crowd where every unit carries a bar, without reserving a row above the bar for
		// a marker. It sits outside rather than replacing the dark border, so bright fill colours
		// stay separated from the selection frame.
		if( isSelected() )
			TheDisplay->drawOpenRect( boxX - 1, boxY - 1,
																boxW + 2, boxH + 2,
																healthBoxOutlineSize, GameMakeColor( 255, 255, 255, 255 ) );

		// The lost-health interior is a dark charcoal slot inside the black frame so the full bar
		// extent stays visible even on dark or night terrain, with the remaining health drawn over it.
		const Int innerW = boxW - 2;
		const Int innerH = boxH - 2;
		const Int healthFillWidth = Drawable_healthBarFillWidth( innerW, health, maxHealth );
		TheDisplay->drawFillRect( boxX + 1, boxY + 1, innerW, innerH, GameMakeColor( 28, 28, 32, 230 ) );
		if( healthFillWidth > 0 )
			TheDisplay->drawFillRect( boxX + 1, boxY + 1, healthFillWidth, innerH, color );

		// bars stack upwards from just above the health bar, each clearing what is drawn over the one below it
		Int stackY = healthBarRegion->lo.y - 3;

		// own buildings show a white production-progress bar above the health bar where no badge does
		const BusyMarking marking = busyMarking( obj );
		ProductionUpdateInterface *pu = hasIconModule( ICON_MODULE_PRODUCTION ) && showsOwnerDetail( obj ) && marking == BUSY_MARKING_BAR
			? obj->getProductionUpdateInterface() : NULL;
		const ProductionEntry *pe = pu ? pu->firstProduction() : NULL;
		if( pe )
		{
			Int prodY = stackY - healthBoxHeight;
			// the entry keeps counting past 100% while the finished unit waits for a free exit door, so clamp
			Real pct = pe->getPercentComplete();
			if( pct > 100.0f )
				pct = 100.0f;
			else if( pct < 0.0f )
				pct = 0.0f;
			TheDisplay->drawOpenRect( healthBarRegion->lo.x, prodY, healthBoxWidth, healthBoxHeight,
																healthBoxOutlineSize, GameMakeColor( 255, 255, 255, 255 ) );
			TheDisplay->drawFillRect( healthBarRegion->lo.x + 1, prodY + 1,
																(healthBoxWidth - 2) * pct * 0.01f, healthBoxHeight - 2,
																GameMakeColor( 255, 255, 255, 255 ) );

			stackY = prodY - 3;

			//
			// One white square over the bar's right end for each entry waiting behind the one being made,
			// as many as the queue's buttons less the one being made: a hundred go in a queue now.
			// The squares share a black outline, so they stay apart on any ground, follow the bar's own
			// thickness up the screen sizes, and start a new row when a far zoom makes the bar too short.
			//
			const Int waiting = min( (Int)pu->getProductionCount() - 1, (Int)MAX_BUILD_QUEUE_BUTTONS - 1 );
			if( waiting > 0 )
			{
				const Int side = (Int)healthBoxHeight + 2;
				const Int pitch = side - 1;
				const Int perRow = max( 1, ((Int)healthBoxWidth - 1) / pitch );
				const Int bottom = prodY - 1 - side;
				for( Int i = 0; i < waiting; ++i )
				{
					const Int x = healthBarRegion->lo.x + (Int)healthBoxWidth - side - (i % perRow) * pitch;
					const Int y = bottom - (i / perRow) * pitch;
					TheDisplay->drawFillRect( x, y, side, side, GameMakeColor( 0, 0, 0, 255 ) );
					TheDisplay->drawFillRect( x + 1, y + 1, side - 2, side - 2, GameMakeColor( 255, 255, 255, 255 ) );
				}
				stackY = bottom - ((waiting - 1) / perRow) * pitch - 3;
			}
		}

		//
		// A weapon on a long reload, on a unit of ours the player is looking at: selected or under
		// the cursor, the same two cases the ammo pips go by. Nothing else on screen said when a
		// Nuke Cannon could fire again; it just sat there for ten seconds after every shell. The
		// fill is amber rather than white so it does not read as production or a superweapon.
		//
		if( showsOwnerDetail( obj ) &&
				( isSelected() || ( TheInGameUI != NULL && TheInGameUI->getMousedOverDrawableID() == getID() ) ) )
		{
			const Real reload = reloadBarFraction( obj );
			if( reload >= 0.0f )
			{
				Int reloadY = stackY - healthBoxHeight;
				TheDisplay->drawOpenRect( healthBarRegion->lo.x, reloadY, healthBoxWidth, healthBoxHeight,
																	healthBoxOutlineSize, GameMakeColor( 255, 255, 255, 255 ) );
				TheDisplay->drawFillRect( healthBarRegion->lo.x + 1, reloadY + 1,
																	(healthBoxWidth - 2) * reload, healthBoxHeight - 2,
																	GameMakeColor( 255, 190, 40, 255 ) );
				stackY = reloadY - 3;
			}
		}

		//
		// A superweapon charging gets the same white bar the production queue uses, stacked above it: a
		// Chinese nuclear silo researching an upgrade while its missile charges used to draw two bars and
		// two countdowns in the same row of pixels.
		//
		const ChargingPower nothing = { NULL, 0.0f, 0 };
		const ChargingPower charging = marking == BUSY_MARKING_BAR && hasIconModule( ICON_MODULE_SPECIAL_POWER ) && showsOwnerDetail( obj )
			? leastChargedPower( obj ) : nothing;
		if( charging.power )
		{
			const Int chargeY = stackY - (Int)healthBoxHeight;
			TheDisplay->drawFillRect( boxX, chargeY, boxW, boxH, GameMakeColor( 0, 0, 0, 235 ) );
			TheDisplay->drawFillRect( boxX + 1, chargeY + 1, innerW, innerH, GameMakeColor( 28, 28, 32, 225 ) );
			TheDisplay->drawFillRect( boxX + 1, chargeY + 1,
																(Int)(innerW * charging.done), innerH,
																GameMakeColor( 255, 255, 255, 255 ) );

			// ... and how long that is, the same way a production bar says it
			drawOwnCountdown( m_chargeTimeDisplayString,
												ControlBar_secondsFromFrames( INT_TO_REAL( charging.framesLeft ) ),
												boxX, chargeY );
			stackY = chargeY - 18;
		}
		else if( marking != BUSY_MARKING_BADGE )
			freeOwnCountdown( m_chargeTimeDisplayString );

		// Single-selection overlay attached directly above the unit (moves smoothly with it):
		// shows active upgrade icons (object upgrades always; research for observers, own and allies),
		// and in observer mode a compact name + numeric HP/MaxHP pill right above the bar.
		if( isSelected() && TheInGameUI != NULL && TheInGameUI->getSelectCount() == 1 )
		{
			const ThingTemplate *thing = obj->getTemplate();
			const Player *owner = obj->getControllingPlayer();
			const Player *local = ThePlayerList != NULL ? ThePlayerList->getLocalPlayer() : NULL;
			const Bool isObserver = local != NULL && !local->isPlayerActive();
			const Bool researchShown = owner != NULL && ( local == NULL || isObserver || owner == local
				|| local->getRelationship( owner->getDefaultTeam() ) == ALLIES );
			const Real uiScale = TheUIScale();

			// 1) Active upgrade icons row right above stackY
			if( TheUpgradeCenter != NULL && thing != NULL )
			{
				const Image *icons[ MAX_UPGRADE_CAMEO_UPGRADES ];
				Int iconCount = 0;
				for( Int u = 0; u < MAX_UPGRADE_CAMEO_UPGRADES; ++u )
				{
					const AsciiString upgradeName = thing->getUpgradeCameoName( u );
					if( upgradeName.isEmpty() )
						continue;
					const UpgradeTemplate *ut = TheUpgradeCenter->findUpgrade( upgradeName );
					if( ut == NULL || ut->getButtonImage() == NULL )
						continue;
					if( obj->hasUpgrade( ut ) || ( researchShown && owner->hasUpgradeComplete( ut ) ) )
						icons[ iconCount++ ] = ut->getButtonImage();
				}

				if( iconCount > 0 )
				{
					const Int iconSize = max( 16, REAL_TO_INT( 17.0f * uiScale ) );
					const Int gap = max( 2, REAL_TO_INT( 2.0f * uiScale ) );
					const Int totalW = iconCount * iconSize + (iconCount - 1) * gap;
					const Int startX = boxX + (boxW - totalW) / 2;
					const Int topY = stackY - iconSize - 2;
					for( Int u = 0; u < iconCount; ++u )
					{
						const Int ix = startX + u * (iconSize + gap);
						TheDisplay->drawFillRect( ix - 1, topY - 1, iconSize + 2, iconSize + 2, GameMakeColor( 0, 0, 0, 235 ) );
						TheDisplay->drawImage( icons[ u ], ix, topY, ix + iconSize, topY + iconSize );
						TheDisplay->drawOpenRect( ix - 1, topY - 1, iconSize + 2, iconSize + 2, 1.0f, GameMakeColor( 235, 195, 70, 240 ) );
					}
					stackY = topY - 3;
				}
			}

			// 2) In observer mode, compact name + exact HP/MaxHP pill tracking the unit above its bar
			if( isObserver && thing != NULL )
			{
				DisplayString *obsUnitTag = TheDisplayStringManager->newDisplayString();
				if( obsUnitTag != NULL )
				{
					obsUnitTag->setFont( TheFontLibrary->getFont( TheInGameUI->getDrawableCaptionFontName(),
						TheGlobalLanguageData->adjustFontSize( TheInGameUI->getDrawableCaptionPointSize() ), TRUE ) );
					UnicodeString tag;
					tag.format( u"%s  %d/%d", thing->getDisplayName().str(),
						REAL_TO_INT( health + 0.5f ), REAL_TO_INT( maxHealth + 0.5f ) );
					obsUnitTag->setText( tag );
					Int tw = 0, th = 0;
					obsUnitTag->getSize( &tw, &th );
					const Int padX = max( 5, REAL_TO_INT( 5.0f * uiScale ) );
					const Int padY = max( 2, REAL_TO_INT( 2.0f * uiScale ) );
					const Int accentW = max( 2, REAL_TO_INT( 2.0f * uiScale ) );
					const Int pillW = accentW + padX + tw + padX;
					const Int pillH = th + padY * 2;
					const Int px = boxX + (boxW - pillW) / 2;
					const Int py = stackY - pillH;
					const Color ownerCol = owner != NULL ? Drawable_healthBarFillColor( clientPlayerColor( owner ) ) : GameMakeColor( 235, 195, 70, 255 );
					TheDisplay->drawFillRect( px, py, pillW, pillH, GameMakeColor( 10, 12, 16, 205 ) );
					TheDisplay->drawFillRect( px, py, accentW, pillH, ownerCol );
					TheDisplay->drawOpenRect( px, py, pillW, pillH, 1.0f, GameMakeColor( 95, 108, 126, 180 ) );
					obsUnitTag->draw( px + accentW + padX, py + padY, GameMakeColor( 255, 255, 255, 255 ), GameMakeColor( 0, 0, 0, 255 ) );
					TheDisplayStringManager->freeDisplayString( obsUnitTag );
				}
			}
		}

	}  // end if

}  // end drawHealthBar

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::clearAndSetModelConditionState( ModelConditionFlagType clr, ModelConditionFlagType set )
{
	ModelConditionFlags c, s;
	if (clr != MODELCONDITION_INVALID)
		c.set(clr);
	if (set != MODELCONDITION_INVALID)
		s.set(set);
	clearAndSetModelConditionFlags(c, s);
}

//-------------------------------------------------------------------------------------------------
DrawModule** Drawable::getDrawModulesNonDirty() 
{ 
	DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW); 
	return dm;
}

//-------------------------------------------------------------------------------------------------
DrawModule** Drawable::getDrawModules() 
{ 
	DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW);
#ifdef DIRTY_CONDITION_FLAGS
	// LOGIC-THREAD.md phase 3, step 3b: inside the overlap window the tick may be setting this drawable's
	// conditions; W3DDisplay's takeReadsForRender flushed the client's at the sync point
	if (LogicThread::isInsideWindow())
		return dm;
	if (m_isModelDirty)
	{
		if (TheGameLogic->isInGameLogicUpdate())
			deferModelConditionFlush();
		else
			flushModelCondition( FALSE );
	}
#endif
	return dm;
}

//-------------------------------------------------------------------------------------------------
DrawModule const** Drawable::getDrawModules() const 
{ 
	DrawModule const** dm = (DrawModule const**)getModuleList(MODULETYPE_DRAW);
#ifdef DIRTY_CONDITION_FLAGS
	if (LogicThread::isInsideWindow())
		return dm;
	if (m_isModelDirty)
	{
		if (TheGameLogic->isInGameLogicUpdate())
			deferModelConditionFlush();
		else
			flushModelCondition( FALSE );
	}
#endif
	return dm;
}

//-------------------------------------------------------------------------------------------------
/* LOGIC-THREAD.md phase 2, M1.  Inside a logic tick a drawable takes its new transform and model
	condition bits at once, so everything logic reads stays as it was, but the work they cause on the
	draw modules (render object transforms, tread edges, model and render object swaps) waits for
	LogicThread::runTick, which calls flushPendingClientWork right after the tick on the main thread.
	It keys on isInGameLogicUpdate rather than on the thread, so a tick on the main thread runs the same path. */
static std::vector<DrawableID> s_clientWorkQueue;

//-------------------------------------------------------------------------------------------------
void Drawable::queueClientWork() const
{
	if (m_clientWorkQueued)
		return;
	m_clientWorkQueued = TRUE;
	s_clientWorkQueue.push_back( getID() );
}

//-------------------------------------------------------------------------------------------------
/** The map load makes, places and throws away the batched trees and props in one go, and builds
	its loading screen and every render object of the map on the main thread anyway (LogicThread's
	tickNeedsMainThread), so it keeps the drawable lifetime it always had. */
Bool Drawable::tickDefersLifetime()
{
	return TheGameLogic != NULL && TheGameLogic->isInGameLogicUpdate() && !TheGameLogic->isLoadingMap();
}

//-------------------------------------------------------------------------------------------------
/** The second half of the constructor: what the draw modules make on the device, the asset manager
	and the scene, and the construction percent's string.  The census counts it from the logic
	thread, where only an on-demand flush of a shell inside the tick can run it. */
void Drawable::buildRenderObjects()
{
	LOGIC_CENSUS( CENSUS_NEW_DRAWABLE );
	const Bool madeInTick = m_renderPending;
	m_renderPending = FALSE;

	//Added By Sadullah Nader
	//Fix for the building percent
	m_constructDisplayString = TheDisplayStringManager->newDisplayString();
	m_constructDisplayString->setFont(TheFontLibrary->getFont(TheInGameUI->getDrawableCaptionFontName(),
																TheGlobalLanguageData->adjustFontSize(TheInGameUI->getDrawableCaptionPointSize()),
																TheInGameUI->isDrawableCaptionBold() ));

	for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		(*dm)->buildRenderObjects( madeInTick );
}

//-------------------------------------------------------------------------------------------------
/** The state the drawable holds now, as the next step, unless the last state step already is it. */
void Drawable::recordConditionStep() const
{
	for (size_t i = m_pendingSteps.size(); i-- > 0; )
	{
		if (m_pendingSteps[i].work)
			continue;
		if (m_pendingSteps[i].condition == m_conditionState)
			return;
		break;
	}
	PendingStep step;
	step.condition = m_conditionState;
	step.movesBones = FALSE;
	m_pendingSteps.push_back( step );
}

//-------------------------------------------------------------------------------------------------
/** Where a flush used to run inside the tick, the state it would have applied is kept, so the flush
	after the tick walks the same states in the same order and W3DModelDraw picks the same transition
	animations (a door, a deploy, an unpack set A then B in one tick) as an immediate flush did. */
void Drawable::deferModelConditionFlush() const
{
	recordConditionStep();
	queueClientWork();
}

//-------------------------------------------------------------------------------------------------
/** The drawable whose step's work is running: a doClientWork it calls on itself in turn is already
	in its place in the order and runs at once. */
static const Drawable* s_clientWorkOwner = NULL;

//-------------------------------------------------------------------------------------------------
/** The model condition flush, and phase 2 M3's deferred client work in its place between the states.
	The census counts it from the logic thread: on its own channel when a caller asked for it on
	demand, under modelcondition when anything else made it run there. */
void Drawable::flushModelCondition( Bool onDemand ) const
{
	// a work that sets a condition and then reaches getDrawModules: the state goes to the end of
	// the walk below rather than ahead of the older steps still in it
	if (s_clientWorkOwner == this)
	{
		recordConditionStep();
		m_isModelDirty = false;
		return;
	}
	// a shell another drawable's work reaches before its own turn in the flush: the render objects
	// come first, as they did in the constructor; one the same tick destroyed keeps its states unapplied
	// and is deleted at the flush unbuilt (doPendingClientWork)
	if (m_renderPending && m_doomed)
		return;
	if (m_renderPending)
		const_cast<Drawable*>(this)->buildRenderObjects();
	LogicThread::census( onDemand ? LogicThread::CENSUS_ON_DEMAND_FLUSH : LogicThread::CENSUS_MODEL_CONDITION );
	if (s_modelLockCount > 0)
	{
		DEBUG_CRASH(("Should not need to update dirty stuff while locked-for-iteration. Ignoring."));
		// this shouldn't happen, but if it does, just return the current (dirty) scenario.
		// we must NOT update the condition state, as someone is relying on the current
		// list of W3D render objects not being munged. (srj)
		return;
	}
	// the states a flush inside the tick would have applied first, then the one the tick ended on
	if (m_isModelDirty)
		recordConditionStep();
	m_isModelDirty = false;
	// a caller inside the tick that reads bones or barrels needs the states and the work that moves
	// bones; everything else stays for after the tick, in its order, on the newest state
	const Bool keepForLater = onDemand && TheGameLogic->isInGameLogicUpdate();
	std::vector<PendingStep> kept;
	// yeah, yeah, yeah... I know (srj)
	while (!m_pendingSteps.empty())
	{
		std::vector<PendingStep> steps;
		steps.swap( m_pendingSteps );
		for (size_t i = 0; i < steps.size(); ++i)
		{
			if (steps[i].work && keepForLater && !steps[i].movesBones)
			{
				kept.push_back( steps[i] );
				continue;
			}
			if (steps[i].work)
			{
				// client work on the logic thread: a bone read inside the tick needed it, which is the
				// on-demand flush's count, or it ran there for no reader, which is a push
				LogicThread::census( onDemand ? LogicThread::CENSUS_ON_DEMAND_FLUSH : LogicThread::CENSUS_DRAWABLE_PUSH );
				LatchRestore<const Drawable*> inWork( s_clientWorkOwner, this );
				steps[i].work();
				continue;
			}
			for (DrawModule** dm = (DrawModule**)getModuleList(MODULETYPE_DRAW); *dm; ++dm)
			{
				ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
				if (di)
					di->replaceModelConditionState( steps[i].condition );
			}
		}
	}
	m_pendingSteps.swap( kept );
}

//-------------------------------------------------------------------------------------------------
void Drawable::doPendingClientWork( Bool onDemand )
{
	// a shell the same tick destroyed is never drawn: a bone read on it (a queued FX, a death effect at
	// its bones) finds no render object, which every draw module answers as no bones, rather than
	// building one for flushDestroyedDrawables to delete
	if (m_renderPending && m_doomed)
		return;
	if (m_renderPending)
		buildRenderObjects();
	if (m_isModelDirty || !m_pendingSteps.empty())
		flushModelCondition( onDemand );
	flushPendingTransform( onDemand );
}

//-------------------------------------------------------------------------------------------------
/** LOGIC-THREAD.md phase 2, M3.  What logic tells a drawable keeps landing in the drawable's own
	fields at once, so a read from logic sees it; what that does to the draw modules, the render
	objects, the selection and the audio goes into the step list where the order puts it, and runs
	after the tick.  The census counts a work that runs on the logic thread all the same. */
void Drawable::doClientWork( const std::function<void()>& work, ClientWorkOrder order, Bool movesBones )
{
	if (s_clientWorkOwner == this)
	{
		work();
		return;
	}
	if (TheGameLogic->isInGameLogicUpdate())
	{
		PendingStep step;
		step.work = work;
		step.movesBones = movesBones;
		if (order == WORK_BEFORE_STATES)
		{
			size_t at = 0;
			while (at < m_pendingSteps.size() && m_pendingSteps[at].work)
				++at;
			m_pendingSteps.insert( m_pendingSteps.begin() + at, step );
		}
		else
		{
			if (order == WORK_AFTER_FLUSH && m_isModelDirty)
				recordConditionStep();
			m_pendingSteps.push_back( step );
		}
		queueClientWork();
		return;
	}
	LOGIC_CENSUS( CENSUS_DRAWABLE_PUSH );
	if (order == WORK_AFTER_FLUSH)
		getDrawModules();
	work();
}

//-------------------------------------------------------------------------------------------------
void Drawable::flushPendingTransform( Bool onDemand )
{
	if (m_transformPending)
	{
		m_transformPending = FALSE;
		LogicThread::census( onDemand ? LogicThread::CENSUS_ON_DEMAND_FLUSH : LogicThread::CENSUS_DRAWABLE );
		// no draw module reads the old transform, so the one the tick ended on stands in for it
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
			(*dm)->reactToTransformChange( getTransformMatrix(), getPosition(), getOrientation() );
	}
}

//-------------------------------------------------------------------------------------------------
/** The draw modules with whatever the tick has deferred applied now.  For the callers inside a tick
	that act on the render object as it stands (animation timing, weapon fire FX, live bones, ghost
	snapshots): the census counts these on their own channel, the list phase 3 has to resolve.
	Inside the overlap window the render asks too (a rider's model on its container's bone, an
	attach-to-bone model, both from doDrawModule), and the tick beside it may be adding steps to this
	same drawable: flushing there swapped m_pendingSteps out from under the logic thread's push_back,
	and flushAfterTick then ran a step whose work had been freed.  As getDrawModules does, the window
	reads the render objects as the sync point left them; flushAfterTick applies the rest. */
DrawModule** Drawable::getDrawModulesFlushed()
{
	if (!LogicThread::isInsideWindow())
		doPendingClientWork( TRUE );
	return getDrawModulesNonDirty();
}

//-------------------------------------------------------------------------------------------------
/** The whole of this drawable's client work, when it only moved and its models leave nothing behind.
	FALSE, with the work still owed, when there is more to it. */
Bool Drawable::finishMoveInJob()
{
	if (!m_transformPending || m_renderPending || m_isModelDirty || !m_pendingSteps.empty())
		return FALSE;
	for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		if (!(*dm)->reactToTransformChangeInJob())
			return FALSE;
	m_transformPending = FALSE;
	m_clientWorkQueued = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void Drawable::flushPendingClientWork()
{
	enum { DRAWABLES_PER_JOB = 64 };
	JobSystem::parallel_for( (Int)s_clientWorkQueue.size(), DRAWABLES_PER_JOB, []( Int index, void* )
	{
		Drawable* draw = TheGameClient->findDrawableByID( s_clientWorkQueue[index] );
		if (draw != NULL && draw->finishMoveInJob())
			s_clientWorkQueue[index] = INVALID_DRAWABLE_ID;
	}, NULL );

	for (size_t i = 0; i < s_clientWorkQueue.size(); ++i)
	{
		Drawable* draw = TheGameClient->findDrawableByID( s_clientWorkQueue[i] );
		if (draw == NULL)
			continue;		// finished in a job, or destroyed in the tick
		draw->m_clientWorkQueued = FALSE;
		draw->doPendingClientWork( FALSE );
	}
	s_clientWorkQueue.clear();
	// LogicThread's flushAfterTick deletes the drawables the tick destroyed after this and the
	// tick's effects, so a work above or an effect that holds one runs before it is deleted
}

//-------------------------------------------------------------------------------------------------
void Drawable::markModelDirty()
{
	m_isModelDirty = true;
	if (TheGameLogic->isInGameLogicUpdate())
		queueClientWork();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::clearAndSetModelConditionFlags(const ModelConditionFlags& clr, const ModelConditionFlags& setf)
{
	ModelConditionFlags oldFlags = m_conditionState;

	m_conditionState.clearAndSet(clr, setf);

	if (m_conditionState == oldFlags)
		return;

#ifdef DIRTY_CONDITION_FLAGS
	markModelDirty();
#else
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->replaceModelConditionState( m_conditionState );
	}
#endif
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void Drawable::replaceModelConditionFlags( const ModelConditionFlags &flags, Bool forceReplace )
{

	//
	// this is a no-op if the new flags are the same as our existing flags (unless we
	// have the forceReplace parameter set, in which case we will force the setting of the
	// new flags)
	//
	if( forceReplace == FALSE && m_conditionState == flags )
		return;
		
	m_conditionState = flags;
#ifdef DIRTY_CONDITION_FLAGS
	// when forcing a replace we won't use dirty flags, we will immediately do an update now
	if( forceReplace == TRUE )
	{
		if (!m_pendingSteps.empty())
			flushModelCondition( FALSE );
		for (DrawModule** dm = getDrawModules(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->replaceModelConditionState( m_conditionState );
		}
		m_isModelDirty = false;
	}
	else
		markModelDirty();
#else
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->replaceModelConditionState( m_conditionState );
	}
#endif
}

//-------------------------------------------------------------------------------------------------
void Drawable::setIndicatorColor(Color color)
{
	// The one gate the model tint goes through, whoever asked for it. Garrison, cave, stealth and
	// the disguise code all live in GameLogic and hand a player colour straight down here, so the
	// scheme is applied on this side of the fence rather than in any of them: they keep passing the
	// colour the match agreed on and only the picture changes. A colour that belongs to no player
	// comes back untouched.
	m_indicatorColorAsked = color;
	color = clientColor( color );

	// in front of the tick's condition states, as since 1f213c44: replaceIndicatorColor rebuilds the
	// current state and drops a transition the states have started
	doClientWork( [this, color]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->replaceIndicatorColor(color);
		}
	}, WORK_BEFORE_STATES, TRUE );
}

//-------------------------------------------------------------------------------------------------
void Drawable::refreshIndicatorColor( void )
{
	if( m_indicatorColorAsked != 0 )
	{
		setIndicatorColor( m_indicatorColorAsked );
		return;
	}

	// nobody has ever set one, so the model built itself from the object's own colour
	const Object *obj = getObject();
	if( obj != NULL )
	{
		setIndicatorColor( TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT
													? obj->getNightIndicatorColor()
													: obj->getIndicatorColor() );
		m_indicatorColorAsked = 0;		// still nothing anybody asked for, so keep following the object
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::refreshSkin( void )
{
	for( DrawModule **module = getDrawModulesNonDirty(); *module; ++module )
	{
		ObjectDrawInterface *objectDraw = (*module)->getObjectDrawInterface();
		if( objectDraw )
			objectDraw->refreshSkin();
	}
}

// ------------------------------------------------------------------------------------------------
const GeometryInfo& Drawable::getDrawableGeometryInfo() const 
{ 
	return getObject() ? getObject()->getGeometryInfo() : getTemplate()->getTemplateGeometryInfo(); 
}

// ------------------------------------------------------------------------------------------------
/** Set the id for this drawable */
// ------------------------------------------------------------------------------------------------
void Drawable::setID( DrawableID id )
{

	// if id hasn't changed do nothing
	if( m_id == id )
		return;

	// remove this objects previous id from the lookup table
	if( m_id != INVALID_DRAWABLE_ID )
		TheGameClient->removeDrawableFromLookupTable( this );

	// assign new id
	m_id = id;

	// add new id to lookup table
	if( m_id != INVALID_DRAWABLE_ID )
	{
		TheGameClient->addDrawableToLookupTable( this );
		if (m_ambientSound)
			m_ambientSound->m_event.setDrawableID(m_id);
	}

}  // end setID

// ------------------------------------------------------------------------------------------------
/** Return drawable ID, this ID is only good on the client */
// ------------------------------------------------------------------------------------------------
DrawableID Drawable::getID( void ) const
{

	// we should never be getting the ID of a drawable who doesn't yet have and ID assigned to it
	DEBUG_ASSERTCRASH( m_id != 0, ("Drawable::getID - Using ID before it was assigned!!!!\n") );

	return m_id;

}  // end get ID

//-------------------------------------------------------------------------------------------------
void Drawable::friend_bindToObject( Object *obj ) ///< bind this drawable to an object ID
{
	m_object = obj;
	if (getObject())
	{
		if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			setIndicatorColor(getObject()->getNightIndicatorColor());
		else
			setIndicatorColor(getObject()->getIndicatorColor());

		if (getObject()->isKindOf(KINDOF_FS_FAKE))
		{
			Relationship rel=ThePlayerList->getLocalPlayer()->getRelationship(getObject()->getTeam());
			if (rel == ALLIES || rel == NEUTRAL)
				setTerrainDecal(TERRAIN_DECAL_SHADOW_TEXTURE);
			else
				setTerrainDecal(TERRAIN_DECAL_NONE);
		}
	}

	doClientWork( [this]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
			(*dm)->onDrawableBoundToObject();
	}, WORK_AFTER_FLUSH );
}
//-------------------------------------------------------------------------------------------------
	// when our Object changes teams, it calls us to let us know, so
	// we can update our model, etc., if necessary. NOTE, we don't guarantee
	// that the new team is different from the old team, nor do we guarantee
	// that the team is nonnull.
void Drawable::changedTeam()
{
	Object *object = getObject();
	if( object )
	{
		if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			setIndicatorColor( object->getNightIndicatorColor() );
		else
			setIndicatorColor( object->getIndicatorColor() );

		if (object->isKindOf(KINDOF_FS_FAKE))
		{
			Relationship rel=ThePlayerList->getLocalPlayer()->getRelationship(object->getTeam());
			if (rel == ALLIES || rel == NEUTRAL)
				setTerrainDecal(TERRAIN_DECAL_SHADOW_TEXTURE);
			else
				setTerrainDecal(TERRAIN_DECAL_NONE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::setPosition(const Coord3D *pos) 
{
	// extend
	Thing::setPosition(pos);

}

//-------------------------------------------------------------------------------------------------
void Drawable::reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle)
{
	if (TheGameLogic->isInGameLogicUpdate())
	{
		m_transformPending = TRUE;
		if (m_isModelDirty)
			deferModelConditionFlush();		// the getDrawModules below flushed here
		else
			queueClientWork();
		return;
	}
	LOGIC_CENSUS( CENSUS_DRAWABLE );
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->reactToTransformChange(oldMtx, oldPos, oldAngle);
	}
} 

//-------------------------------------------------------------------------------------------------
void Drawable::reactToGeometryChange()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		(*dm)->reactToGeometryChange();
	}
} 

//-------------------------------------------------------------------------------------------------
void Drawable::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, Real recoilAmount, Real recoilAngle, const Coord3D* victimPos, Real damageRadius, Bool fxAtVictim, Int abilitySkin)
{
	// adjust recoil from absolute to relative, against the way the object faced when it fired
	if (recoilAmount != 0.0f && getObject())
		recoilAngle -= getObject()->getOrientation();
	const Coord3D victim = *victimPos;
	const ObjectID struck = m_struckObjectID;

	// After the tick, in its place among the condition states the tick set: the barrels, muzzle flash
	// and FX bone are the state the shot set, and the tick never flushes a render object to read them
	// (LOGIC-THREAD.md phase 3).  A drawable made in this tick has its render objects by then.
	doClientWork([=]()
	{
		if (recoilAmount != 0.0f && m_locoInfo)
		{
			// flip direction 180 degrees.
			const Real angle = recoilAngle + PI;
			m_locoInfo->m_accelerationPitchRate += recoilAmount * Cos(angle);
			m_locoInfo->m_accelerationRollRate += recoilAmount * Sin(angle);
		}

		const FXSkinScope burning(abilitySkin);
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di && di->handleWeaponFireFX(wslot, specificBarrelToUse, fxl, weaponSpeed, &victim, damageRadius))
				return;
		}

		// bah. just play it at the drawable's pos.
		if (fxl)
		{
			Coord3D at = fxAtVictim ? victim : *getPosition();
			if (struck != INVALID_ID)
			{
				// a shell meets a building where a tick's step ends, and a step is 15 to 25 long: that can be
				// deep in the model, whose walls hid the blast
				const Vector3 ahead = getTransformMatrix()->Get_X_Vector();
				Coord3D stepStart;
				stepStart.x = at.x - weaponSpeed * ahead.X;
				stepStart.y = at.y - weaponSpeed * ahead.Y;
				stepStart.z = at.z - weaponSpeed * ahead.Z;
				TheGameClient->moveToStruckFace(struck, stepStart, at);
			}
			FXList::doFXPos(fxl, &at, getTransformMatrix(), weaponSpeed, &victim, damageRadius);
		}
	}, WORK_AFTER_FLUSH, TRUE );
}

//-------------------------------------------------------------------------------------------------
Int Drawable::getBarrelCount(WeaponSlotType wslot) const
{
	for (const DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		if (skipsForLogic(*dm))
			continue;
		const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		Int count = di ? di->getBarrelCount(wslot) : 0;
		if (count != 0)
			return count;
	}
	return 0;
} 

//-------------------------------------------------------------------------------------------------
/** Set the Drawable's instance transform */
//-------------------------------------------------------------------------------------------------
void Drawable::setInstanceMatrix( const Matrix3D *instance ) 
{ 
	if (instance)
	{
		m_instance = *instance; 
		m_instanceIsIdentity = false;
	}
	else
	{
		m_instance.Make_Identity();
		m_instanceIsIdentity = true;
	}
}


//-------------------------------------------------------------------------------------------------
/** R1, smooth motion: at the start of a render pass, after a new logic tick, move the last position into
	m_smoothPrevPos and take the current one.  The blend is allowed only across one tick, with no marked
	discontinuity and no step longer than a unit could travel (the same 60 world units as the models'
	rule, W3DSmoothMotion.h's SMOOTH_SNAP_DISTANCE_UNITS). */
void Drawable::smoothMotionCapturePosition( UnsignedInt clientFrame )
{
	if (clientFrame == m_smoothFrame)
		return;
	const Bool nextTick = m_smoothFrame != 0xFFFFFFFFu && clientFrame == m_smoothFrame + 1;
	m_smoothPrevPos = m_smoothCurPos;
	m_smoothCurPos = *getPosition();
	const Real dx = m_smoothCurPos.x - m_smoothPrevPos.x;
	const Real dy = m_smoothCurPos.y - m_smoothPrevPos.y;
	const Real dz = m_smoothCurPos.z - m_smoothPrevPos.z;
	const Real SNAP_DISTANCE = 60.0f;
	m_smoothHavePrev = nextTick && !m_motionDiscontinuity && (dx * dx + dy * dy + dz * dz) <= SNAP_DISTANCE * SNAP_DISTANCE;
	m_smoothFrame = clientFrame;
}

//-------------------------------------------------------------------------------------------------
/** R1: where the picture shows this drawable, `alpha` of the way from its previous logic position to its
	current one.  The logic position, and FALSE, when there is no blend. */
Bool Drawable::getSmoothMotionPosition( Real alpha, Coord3D *pos ) const
{
	*pos = *getPosition();
	if (!m_smoothHavePrev)
		return FALSE;
	pos->x = m_smoothPrevPos.x + (m_smoothCurPos.x - m_smoothPrevPos.x) * alpha;
	pos->y = m_smoothPrevPos.y + (m_smoothCurPos.y - m_smoothPrevPos.y) * alpha;
	pos->z = m_smoothPrevPos.z + (m_smoothCurPos.z - m_smoothPrevPos.z) * alpha;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 
 * Return the Drawable's world transform.
 * If this Drawable is attached to an Object, return the Object's transform instead.
 */
const Matrix3D *Drawable::getTransformMatrix( void ) const
{
	const Object *obj = getObject();

	if (obj)
		return obj->getTransformMatrix();
	else
		return Thing::getTransformMatrix();
}

//-------------------------------------------------------------------------------------------------
/** 
 * Set and clear the drawable's caption text
 */
//-------------------------------------------------------------------------------------------------
void Drawable::setCaptionText( const UnicodeString& captionText )
{
	if (captionText.isEmpty())
	{
		clearCaptionText();
		return;
	}

	// a display string and a font: a beacon's text arrives in the tick's message dispatch
	doClientWork( [this, captionText]() {
		UnicodeString sanitizedString = captionText;
		TheLanguageFilter->filterLine(sanitizedString);

		if( m_captionDisplayString == NULL )
		{
			m_captionDisplayString = TheDisplayStringManager->newDisplayString();
			GameFont *font = TheFontLibrary->getFont(
				TheInGameUI->getDrawableCaptionFontName(),
				TheGlobalLanguageData->adjustFontSize(TheInGameUI->getDrawableCaptionPointSize()),
				TheInGameUI->isDrawableCaptionBold() );
			m_captionDisplayString->setFont( font );
			m_captionDisplayString->setText( sanitizedString );
		}
		else
		{
			// set the string if the value has changed
			if( m_captionDisplayString->getText().compare(sanitizedString) != 0 )
			{
				m_captionDisplayString->setText( sanitizedString );
			}
		}
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
void Drawable::clearCaptionText( void )
{
	doClientWork( [this]() {
		if (m_captionDisplayString)
			TheDisplayStringManager->freeDisplayString(m_captionDisplayString);
		m_captionDisplayString = NULL;
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
UnicodeString Drawable::getCaptionText( void )
{
	if (m_captionDisplayString)
		return m_captionDisplayString->getText();

	return UnicodeString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/** Attach and start playing an ambient sound to this drawable */
//-------------------------------------------------------------------------------------------------
void	Drawable::setTimeOfDay(TimeOfDay tod)
{
	BodyDamageType dt = BODY_PRISTINE;
	if (getObject() && getObject()->getBodyModule())
		dt = getObject()->getBodyModule()->getDamageState();

	startAmbientSound(dt, tod);

	ModelConditionFlags c = m_conditionState;
	// under the day and night cycle the object's own lights at this frame, never the hour (DayNightCycle.h)
	const Object *obj = getObject();
	const Bool night = DayNight_isOn()
		? (obj != NULL && TheGameLogic != NULL && DayNight_objectLightsOn(obj, TheGameLogic->getFrame()))
		: tod == TIME_OF_DAY_NIGHT;
	c.set(MODELCONDITION_NIGHT, night ? 1 : 0);
	replaceModelConditionFlags(c);
}


/** 
 * If you wish to change some parameters of the default ambient sound, but keep the rest, 
 * this function will give you the default ambient sound's info
 */
const AudioEventInfo * Drawable::getBaseSoundAmbientInfo() const
{
  const AudioEventRTS * baseAmbient = getTemplate()->getSoundAmbient();
  if ( baseAmbient )
    return baseAmbient->getAudioEventInfo();

  return NULL;
}

/** 
 * Produce a unique-across-entire-level name for this audio event
 */
void Drawable::mangleCustomAudioName( DynamicAudioEventInfo * audioToMangle ) const
{
  AsciiString customizedName;
  customizedName.format( " CUSTOM %d ", (Int)getID() ); // Note space at beginning prevents collision with any names from INI file
  customizedName.concat( audioToMangle->m_audioName );
  audioToMangle->overrideAudioName( customizedName );
}

/** 
 * Force the Drawable to not ever get an ambient sound attached to it (except possibly for RUBBLE)
 */
void Drawable::setCustomSoundAmbientOff()
{
  clearCustomSoundAmbient( false );
  
  m_customSoundAmbientInfo = getNoSoundMarker();  
}

/** 
 * Force the Drawable to use the sound described by customAmbientInfo as its ambient sound.
 * The Drawable expects TheAudio to own the actual info pointer
 */
void Drawable::setCustomSoundAmbientInfo( DynamicAudioEventInfo * customAmbientInfo )
{
  clearCustomSoundAmbient( false );

  // This is mostly to make sure no one delete's the no sound marker, causing it to be 
  // recycled as a new no sound marker
  DEBUG_ASSERTCRASH( customAmbientInfo != getNoSoundMarker(), ("No sound marker passed as custom ambient") );

  // Set name to something different so we don't get confused
 
  m_customSoundAmbientInfo = customAmbientInfo;

  startAmbientSound(); // Note: checks for enabled flag
}

/** 
 * Return to using default ambient sound
 */
void Drawable::clearCustomSoundAmbient( bool restartSound )
{
  if ( m_ambientSound )
  {
    // Make sure sound doesn't keep a reference to the deleted pointer
    m_ambientSound->m_event.setAudioEventInfo( NULL );
  }

  // Stop using old info
  stopAmbientSound();

  m_customSoundAmbientInfo = NULL;
  
  if ( restartSound )
  {
    startAmbientSound(); // Note: checks for enabled flag
  }
}


//-------------------------------------------------------------------------------------------------
/** Attach and start playing an ambient sound to this drawable */
//-------------------------------------------------------------------------------------------------
void Drawable::startAmbientSound(BodyDamageType dt, TimeOfDay tod, Bool onlyIfPermanent)
{
	// where the drawable stood at the call: one made in the tick is still at the origin here
	const Coord3D callPos = *getPosition();
	doClientWork( [this, dt, tod, onlyIfPermanent, callPos]() {
	stopAmbientSound();

  Bool trySound = FALSE;

  // Look for customized sound info
  if ( dt != BODY_RUBBLE && m_customSoundAmbientInfo != NULL )
  {
    if ( m_customSoundAmbientInfo != getNoSoundMarker() )
    {
      if (m_ambientSound == NULL)
        m_ambientSound = newInstance(DynamicAudioEventRTS);

      // Make sure m_event will accept the custom info
      m_ambientSound->m_event.setEventName( m_customSoundAmbientInfo->m_audioName );
      m_ambientSound->m_event.setAudioEventInfo( m_customSoundAmbientInfo );
      trySound = TRUE;
    }       
  }
  else
  {
    // Didn't get customized sound
    //Get the specific ambient sound for the damage type.
	  const AudioEventRTS& audio = getAmbientSoundByDamage(dt);
	  if( audio.getEventName().isNotEmpty() )
	  {
		  if (m_ambientSound == NULL)
			  m_ambientSound = newInstance(DynamicAudioEventRTS);

		  (m_ambientSound->m_event) = audio;
		  trySound = TRUE;
	  }
	  else if( dt != BODY_PRISTINE && dt != BODY_RUBBLE )
	  {
		  //If the ambient sound was absent in the case of non-pristine damage types,
		  //try getting the pristine one. Most of our cases actually specify just the
		  //pristine sound and want to use it for all states (except dead/rubble).
		  const AudioEventRTS& pristineAudio = getAmbientSoundByDamage( BODY_PRISTINE );
		  if( pristineAudio.getEventName().isNotEmpty() )
		  {
			  if (m_ambientSound == NULL)
				  m_ambientSound = newInstance(DynamicAudioEventRTS);
			  (m_ambientSound->m_event) = pristineAudio;
			  trySound = TRUE;
		  }
	  }
  }
  
	
	if( trySound && m_ambientSound )
	{
		const AudioEventInfo *info = m_ambientSound->m_event.getAudioEventInfo();
		if( info )
		{
      if ( !onlyIfPermanent || info->isPermanentSound() )
      {
			  if( BitTest( info->m_type, ST_GLOBAL) || info->m_priority == AP_CRITICAL )
			  {
				  //Play it anyways.
				  m_ambientSound->m_event.setDrawableID(getID());
				  m_ambientSound->m_event.setTimeOfDay(tod);
				  m_ambientSound->m_event.setPlayingHandle(TheAudio->addAudioEvent( &m_ambientSound->m_event ));
			  }
			  else
			  {
				  //Check if it's close enough to try playing (optimization)
				  Coord3D vector = callPos;
				  vector.sub( TheAudio->getListenerPosition() );
				  Real distSqr = vector.lengthSqr();
				  if( distSqr < sqr( info->m_maxDistance ) )
				  {
					  m_ambientSound->m_event.setDrawableID(getID());
					  m_ambientSound->m_event.setTimeOfDay(tod);
					  m_ambientSound->m_event.setPlayingHandle(TheAudio->addAudioEvent( &m_ambientSound->m_event ));
				  }
			  }
      }
		}
		else
		{
			DEBUG_CRASH( ("Ambient sound %s missing! Skipping...", m_ambientSound->m_event.getEventName().str() ) );
			m_ambientSound->deleteInstance();
			m_ambientSound = NULL;
		}
	}
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
// Attach and start playing an ambient sound to this drawable. Calculates states automatically.
//-------------------------------------------------------------------------------------------------
void Drawable::startAmbientSound( Bool onlyIfPermanent )
{
  // Must go through enableAmbientSound() if sound is disabled
  if ( !m_ambientSoundEnabled || !m_ambientSoundEnabledFromScript )
    return;
  
  stopAmbientSound();
	BodyDamageType bodyCondition = BODY_PRISTINE;
	Object *obj = getObject();
	if( obj )
	{
		bodyCondition = obj->getBodyModule()->getDamageState();
	}
	startAmbientSound( bodyCondition, TheGlobalData->m_timeOfDay, onlyIfPermanent );
}

//-------------------------------------------------------------------------------------------------
/** Stop playing the drawables ambient sound if it has one */
//-------------------------------------------------------------------------------------------------
void	Drawable::stopAmbientSound( void )
{
	doClientWork( [this]() {
	if (m_ambientSound)
  {
		TheAudio->removeAudioEvent(m_ambientSound->m_event.getPlayingHandle());
  }
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
// Enable and disable ambient sound from the game logic
void Drawable::enableAmbientSound( Bool enable )
{
	if( m_ambientSoundEnabled == enable )
	{
		return;
	}

	m_ambientSoundEnabled = enable;
	if( enable )
	{
    if ( m_ambientSoundEnabledFromScript )
    {
      startAmbientSound();
    }
	}
	else
	{
		stopAmbientSound();
	}
}

//-------------------------------------------------------------------------------------------------
// Enable and disable sound because the map designer wants us too
void Drawable::enableAmbientSoundFromScript( Bool enable )
{
  // Note: deliberately skipping if( m_ambientSoundEnabledFromScript == enable ) check here
  // Allow ENABLE_OBJECT_SOUND to trigger one-shot attached sound multiple times

  m_ambientSoundEnabledFromScript = enable;
  if( enable )
  {
    if ( m_ambientSoundEnabled )
    {
      startAmbientSound();
    }
  }
  else
  {
    stopAmbientSound();
  }
}


//-------------------------------------------------------------------------------------------------
/** add self to the linked list */
//-------------------------------------------------------------------------------------------------
void Drawable::prependToList(Drawable **pListHead)
{
	// add the object to the global list
	m_prevDrawable = NULL;
	m_nextDrawable = *pListHead;
	if (*pListHead)
		(*pListHead)->m_prevDrawable = this;
	*pListHead = this;
}

//-------------------------------------------------------------------------------------------------
/** remove self from the linked list */
//-------------------------------------------------------------------------------------------------
void Drawable::removeFromList(Drawable **pListHead)
{
	if (m_nextDrawable)
		m_nextDrawable->m_prevDrawable = m_prevDrawable;

	if (m_prevDrawable)
		m_prevDrawable->m_nextDrawable = m_nextDrawable;
	else
		*pListHead = m_nextDrawable;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::prefetchForWalk( Bool whole ) const
{
	prefetchLine( getPosition() );
	prefetchSpan( &m_object, whole ? (const void *)&m_isModelDirty : (const void *)&m_smoothFrame );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void Drawable::updateHiddenStatus()
{
	Bool hidden = m_hidden || m_hiddenByStealth;
	doClientWork( [this, hidden]() {
		if( hidden )
		{
			if( isSelected() )
				TheInGameUI->holdSelectionThroughTunnel( this );
			TheInGameUI->deselectDrawable( this );
		}
		else
			TheInGameUI->restoreSelectionAfterTunnel( this );

		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->setHidden(hidden != 0);
		}
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
/** Hide or un-hide drawable */
//-------------------------------------------------------------------------------------------------
void Drawable::setDrawableHidden( Bool hidden )
{
	if (hidden != m_hidden)
	{
		m_hidden = hidden;
		updateHiddenStatus();
	}
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateDrawableClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot )
{
	// every armed object asks every frame; only a model with projectile bones on this slot answers,
	// so the rest queue nothing. Those that do still ask every frame, which is what shows the bones
	// again after a model state change rebuilt the render object
	if ((m_clipFeedbackSlots & (1 << slot)) == 0)
		return;
	doClientWork( [this, shotsRemaining, maxShots, slot]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->updateProjectileClipStatus(shotsRemaining, maxShots, slot);
		}
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
void Drawable::updateDrawableSupplyStatus( Int maxSupply, Int currentSupply )
{
	// a model draw answers with the CARRYING condition, a condition like any other and so set here at
	// once, after the flush the call made, rather than by the draw module when the work runs after the
	// tick; the work (W3DSupplyDraw's bones) follows that flush and no new state, as it did in retail
	Bool modelDraw = FALSE;
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
		modelDraw = modelDraw || (*dm)->getObjectDrawInterface() != NULL;
	if( modelDraw )
	{
		if( currentSupply > 0 )
			setModelConditionState( MODELCONDITION_CARRYING );
		else
			clearModelConditionState( MODELCONDITION_CARRYING );
	}

	doClientWork( [this, maxSupply, currentSupply]() {
		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->updateDrawModuleSupplyStatus( maxSupply, currentSupply );
		}
	}, WORK_AFTER_APPLIED );
}

//-------------------------------------------------------------------------------------------------
void Drawable::notifyDrawableDependencyCleared()
{
	for (DrawModule** dm = getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
		if (di)
			di->notifyDrawModuleDependencyCleared();
	}
}

//-------------------------------------------------------------------------------------------------
/** Set as selectable or not. */
//-------------------------------------------------------------------------------------------------
void Drawable::setSelectable( Bool selectable )
{
	// onto the render object the tick's model condition builds; setModelState takes it from the template
	doClientWork( [this, selectable]() {
		// unselct drawable if it is no longer selectable.
		if( !selectable )
			TheInGameUI->deselectDrawable( this );

		for (DrawModule** dm = getDrawModulesNonDirty(); *dm; ++dm)
		{
			ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
			if (di)
				di->setSelectable(selectable);
		}
	}, WORK_AFTER_FLUSH );
}

//-------------------------------------------------------------------------------------------------
/** Return whether or not this Drawable is selectable. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::isSelectable( void ) const
{
	return getObject() && getObject()->isSelectable();
}

//-------------------------------------------------------------------------------------------------
/** Return whether or not this Drawable is selectable as part of a group. */
//-------------------------------------------------------------------------------------------------
Bool Drawable::isMassSelectable( void ) const
{
	// structures group too; SelectionXlat keeps them out of a selection of units
	return getObject() && getObject()->isMassSelectable();
}

//-------------------------------------------------------------------------------------------------
/** Preload all our assets that we can for all our possible states in this time of day */
//-------------------------------------------------------------------------------------------------
void Drawable::preloadAssets( TimeOfDay timeOfDay )
{

	/// walk all our modules and preload any assets we need to
	for( Int i = 0; i < NUM_DRAWABLE_MODULE_TYPES; ++i )
		for( Module** m = m_modules[i]; m && *m; ++m )
			(*m)->preloadAssets( timeOfDay );

}  // end preloadAssets

//-------------------------------------------------------------------------------------------------
// Simply searches for the first occurrence of a specified client update module.
//-------------------------------------------------------------------------------------------------
ClientUpdateModule* Drawable::findClientUpdateModule( NameKeyType key )
{
	ClientUpdateModule **clientModules = getClientUpdateModules();
	if( clientModules )
	{
		while( *clientModules )
		{
			if( (*clientModules)->getModuleNameKey() == key )
			{
				return *clientModules;
			}
		}
	}
	return NULL;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Drawable::crc( Xfer *xfer )
{

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer the drawable modules
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void Drawable::xferDrawableModules( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	//
	// when using dirty condition flags ... we want to make sure that the modules are updated to
	// the current state of the drawable
	//
#ifdef DIRTY_CONDITION_FLAGS
	if( xfer->getXferMode() == XFER_SAVE )
		getDrawModulesFlushed();  // will re-evaluate modules that are dirty and update them
#endif

	// xfer number of module types
	UnsignedShort moduleTypes = NUM_DRAWABLE_MODULE_TYPES;
	xfer->xferUnsignedShort( &moduleTypes );

	// xfer each set of modules for each type
	AsciiString moduleIdentifier;
	for( UnsignedShort curModuleType = 0; curModuleType < moduleTypes; ++curModuleType )
	{

		// how many modules are here for this type
		Module **m;
		UnsignedShort moduleCount = 0;
		for( m = m_modules[ curModuleType ]; m && *m; ++m )
			moduleCount++;
		xfer->xferUnsignedShort( &moduleCount );

		// xfer each module data
		if( xfer->getXferMode() == XFER_SAVE )
		{

			// save each module
			for( m = m_modules[ curModuleType ]; m && *m; ++m )
			{

				// write module identifier
				moduleIdentifier = TheNameKeyGenerator->keyToName( (*m)->getModuleTagNameKey() );
				DEBUG_ASSERTCRASH( moduleIdentifier != AsciiString::TheEmptyString,
													 ("Drawable::xferDrawableModules - module name key does not translate to a string!\n") );
				xfer->xferAsciiString( &moduleIdentifier );

				// begin data block
				xfer->beginBlock();

				// xfer data
				xfer->xferSnapshot( *m );

				// end data block
				xfer->endBlock();

			}  // end for, m

		}  // end if, save
		else
		{
			// read each module
			for( UnsignedShort j = 0; j < moduleCount; ++j )
			{

				// read module identifier
				xfer->xferAsciiString( &moduleIdentifier );
				NameKeyType moduleIdentifierKey = TheNameKeyGenerator->nameToKey(moduleIdentifier);

				// find module in the drawable module list
				Module* module = NULL;
				for( Module **m = m_modules[curModuleType]; m && *m; ++m )
				{
					if (moduleIdentifierKey == (*m)->getModuleTagNameKey())
					{

						module = *m;
						break;  // exit for m

					}  // end if

				}  // end for, m

				// new block of data
				Int dataSize = xfer->beginBlock();

				//
				// if we didn't find the module, it's quite possible that we have removed
				// it from the object definition in a future patch, if that is so, we need to
				// skip the module data in the file
				//
				if( module == NULL )
				{

					// for testing purposes, this module better be found
					DEBUG_CRASH(( "Drawable::xferDrawableModules - Module '%s' was indicated in file, but not found on Drawable %s %d\n",
												moduleIdentifier.str(), getTemplate()->getName().str(),getID() ));

					// skip this data in the file
					xfer->skip( dataSize );

				}  // end if
				else
				{

					// xfer the data into this module
					xfer->xferSnapshot( module );

				}  // end else

				// end of data block
				xfer->endBlock();

			}  // end for j

		}  // end else, load

	}  // end for curModuleType

}  // end xferDrawableModules

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info;
	* 1: Initial version
	* 2: Moved condition state xfer before module xfer so we can restore anim frame 
	*    during the module xfer (CBD)
	* 4: Added m_ambientSoundEnabled flag
	* 5: save full mtx, not pos+orient.
  * 6: Added m_ambientSoundEnabledFromScript flag
  * 7: Save the customize ambient sound info
	*/
// ------------------------------------------------------------------------------------------------
void Drawable::xfer( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 7;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	//Wow, because the constructor creates the ambient sound, the xfer can
	//change the ID the sound points to, therefore, we must remove it now
	//and restore it in loadPostProcess().
	if( xfer->getXferMode() == XFER_LOAD && m_ambientSound )
	{
		TheAudio->killAudioEventImmediately( m_ambientSound->m_event.getPlayingHandle() );
		m_ambientSound->deleteInstance();
		m_ambientSound = NULL;
	}

	// drawable id
	DrawableID id = getID();
	xfer->xferDrawableID( &id );
	setID( id );

	// condition state, note that when we're loading we need to force a replace of these flags
	if( version >= 2 )
	{

		m_conditionState.xfer( xfer );
		if( xfer->getXferMode() == XFER_LOAD	)
			replaceModelConditionFlags( m_conditionState, TRUE );

	}  // end if

	if( version >= 3 )
	{
		if (version >= 5)
		{
			Matrix3D mtx = *getTransformMatrix();
			xfer->xferMatrix3D(&mtx);

			// as in Object::xfer: a save has nothing to set, and a replay checkpoint is a save taken
			// mid-playback, which must leave the cached angle as it found it
			if( xfer->getXferMode() == XFER_LOAD )
				setTransformMatrix(&mtx);
		}
		else
		{
			// position
			Coord3D pos = *getPosition();
			xfer->xferCoord3D( &pos );
			setPosition( &pos );

			// orientation
			Real orientation = getOrientation();
			xfer->xferReal( &orientation );
			setOrientation( orientation );
		}
	}

	// selection flash envelope
	Bool selFlash = (m_selectionFlashEnvelope != NULL);
	xfer->xferBool( &selFlash );
	if( selFlash )
	{

		// allocate selection flash envelope if we need to
		if( m_selectionFlashEnvelope == NULL )
			m_selectionFlashEnvelope = newInstance( TintEnvelope );

		// xfer
		xfer->xferSnapshot( m_selectionFlashEnvelope );

	}  // end if

	// color tint envelope
	Bool colFlash = (m_colorTintEnvelope != NULL);
	xfer->xferBool( &colFlash );
	if( colFlash )
	{

		// allocate envelope if we need to
		if( m_colorTintEnvelope == NULL )
			m_colorTintEnvelope = newInstance( TintEnvelope );

		// xfer
		xfer->xferSnapshot( m_colorTintEnvelope );

	}  // end if

	// terrain decal type
	TerrainDecalType decal = getTerrainDecalType();
	xfer->xferUser( &decal, sizeof( TerrainDecalType ) );
	if( xfer->getXferMode() == XFER_LOAD )
		setTerrainDecal( decal );

	// explicit opacity
	xfer->xferReal( &m_explicitOpacity );

	// stealth opacity
	xfer->xferReal( &m_stealthOpacity );

	// effective stealth opacity
	xfer->xferReal( &m_effectiveStealthOpacity );

	// decalOpacityFadeTarget
	xfer->xferReal( &m_decalOpacityFadeTarget );

	// decalOpacityFadeRate
	xfer->xferReal( &m_decalOpacityFadeRate );

	// decalOpacityFadeRate
	xfer->xferReal( &m_decalOpacity );

	// object (if present)
	ObjectID objectID = m_object ? m_object->getID() : INVALID_ID;
	xfer->xferObjectID( &objectID );
	// sanity
	if( xfer->getXferMode() == XFER_LOAD )
	{

		if( m_object )
		{

			if( objectID != m_object->getID() )
			{
			
				DEBUG_CRASH(( "Drawable::xfer - Drawable '%s' is attached to wrong object '%s'\n",
											getTemplate()->getName().str(), m_object->getTemplate()->getName().str() ));
				throw SC_INVALID_DATA;

			}  // end if


		}  // end if
		else
		{

			if( objectID != INVALID_ID )
			{
#ifdef DEBUG_CRASHING
				Object *obj = TheGameLogic->findObjectByID( objectID );

				DEBUG_CRASH(( "Drawable::xfer - Drawable '%s' is not attached to an object but should be attached to object '%s' with id '%d'\n",
											getTemplate()->getName().str(),
											obj ? obj->getTemplate()->getName().str() : "Unknown",
											objectID ));
#endif
				throw SC_INVALID_DATA;

			}  // end if

		}  // end else

	}  // end if


	// particle
	// we don't need to worry about this, the particle itself will set it upon loading 

	// selected
	// we won't worry about selection, we'll let TheInGameUI take care of it all

	// status
	xfer->xferUnsignedInt( &m_status );

	// tint status
	xfer->xferUnsignedInt( &m_tintStatus );

	// prev tint status
	xfer->xferUnsignedInt( &m_prevTintStatus );

	// fading mode
	xfer->xferUser( &m_fadeMode, sizeof( FadingMode ) );

	// time elapsed fade
	xfer->xferUnsignedInt( &m_timeElapsedFade );

	// time to fade
	xfer->xferUnsignedInt( &m_timeToFade );

	Bool hasLocoInfo = (m_locoInfo != NULL);
	xfer->xferBool( &hasLocoInfo );
	if (hasLocoInfo)
	{
		if( xfer->getXferMode() == XFER_LOAD && m_locoInfo == NULL	)
			m_locoInfo = newInstance(DrawableLocoInfo);

		// pitch
		xfer->xferReal( &m_locoInfo->m_pitch );

		// pitch rate
		xfer->xferReal( &m_locoInfo->m_pitchRate );

		// roll
		xfer->xferReal( &m_locoInfo->m_roll );

		// roll rate
		xfer->xferReal( &m_locoInfo->m_rollRate );

		// yaw
		xfer->xferReal( &m_locoInfo->m_yaw );

		// acceleration pitch
		xfer->xferReal( &m_locoInfo->m_accelerationPitch );

		// acceleration pitch rate
		xfer->xferReal( &m_locoInfo->m_accelerationPitchRate );

		// acceleration roll
		xfer->xferReal( &m_locoInfo->m_accelerationRoll );

		// acceleration roll rate
		xfer->xferReal( &m_locoInfo->m_accelerationRollRate );

		// overlap z vel
		xfer->xferReal( &m_locoInfo->m_overlapZVel );

		// overlap z
		xfer->xferReal( &m_locoInfo->m_overlapZ );

		// wobble
		xfer->xferReal( &m_locoInfo->m_wobble );

		// wheel info
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_frontLeftHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_frontRightHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_rearLeftHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_rearRightHeightOffset );
		xfer->xferReal( &m_locoInfo->m_wheelInfo.m_wheelAngle );
		xfer->xferInt( &m_locoInfo->m_wheelInfo.m_framesAirborneCounter );
		xfer->xferInt( &m_locoInfo->m_wheelInfo.m_framesAirborne );
	}

	// modules
	xferDrawableModules( xfer );

	// stealth look
	xfer->xferUser( &m_stealthLook, sizeof( StealthLookType ) );


	// flash count
	xfer->xferInt( &m_flashCount );

	// flash color
	xfer->xferColor( &m_flashColor );

	// hidden
	xfer->xferBool( &m_hidden );

	// hidden by stealth
	xfer->xferBool( &m_hiddenByStealth );

	// heat vision opacity
	xfer->xferReal( &m_secondMaterialPassOpacity );

	// instance is identity
	xfer->xferBool( &m_instanceIsIdentity );

	// instance matrix
	xfer->xferUser( &m_instance, sizeof( Matrix3D ) );

	// instance scale
	xfer->xferReal( &m_instanceScale );

	// drawable Info - mostly hold FOW related data.
	xfer->xferObjectID(&m_drawableInfo.m_shroudStatusObjectID);

	// we do not need to save m_drawableInfo
	// m_drawableInfo <--- do nothing with this

	// condition state used to be here so we must keep it here for compatibility
	if( version < 2 )
	{

		// sanity, we don't write old versions we can only read them
		DEBUG_ASSERTCRASH( xfer->getXferMode() == XFER_LOAD, 
											 ("Drawable::xfer - Writing an old format!!!\n") );

		// condition state, note that when we're loading we need to force a replace of these flags
		m_conditionState.xfer( xfer );
		if( xfer->getXferMode() == XFER_LOAD	)
			replaceModelConditionFlags( m_conditionState, TRUE );

	}  // end if

	// expiration date
	xfer->xferUnsignedInt( &m_expirationDate );

	// icon count
	UnsignedByte iconCount = 0;
	if (hasIconInfo())
	{
		for( UnsignedByte i = 0; i < MAX_ICONS; ++i )
			if( getIconInfo()->m_icon[ i ] )
				iconCount++;
	}
	xfer->xferUnsignedByte( &iconCount );

	// icon data
	AsciiString iconIndexName;
	AsciiString iconTemplateName;
	UnsignedInt iconKeepFrame;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		for( UnsignedByte i = 0; i < MAX_ICONS; ++i )
		{

			// skip empty icon slots
			if( !hasIconInfo() || getIconInfo()->m_icon[ i ] == NULL )
				continue;

			// icon index name
			iconIndexName.set( drawableIconIndexToName( (DrawableIconType)i ) );
			xfer->xferAsciiString( &iconIndexName );

			// keep till frame
			iconKeepFrame = getIconInfo()->m_keepTillFrame[ i ];
			xfer->xferUnsignedInt( &iconKeepFrame );

			// icon template name
			iconTemplateName = getIconInfo()->m_icon[ i ]->getAnimTemplate()->getName();
			xfer->xferAsciiString( &iconTemplateName );

			// icon data
			xfer->xferSnapshot( getIconInfo()->m_icon[ i ] );

		}  // end for, i

	}  // end if, save
	else
	{
		Int i;

		// destroy any icons that might be present right now in favor of what we'll load from the file
		if (hasIconInfo())
			getIconInfo()->clear();

		// read each data segment from the file
		DrawableIconType iconIndex;
		Anim2DTemplate *animTemplate;
		for( i = 0; i < iconCount; ++i )
		{

			// icon index name
			xfer->xferAsciiString( &iconIndexName );
			iconIndex = drawableIconNameToIndex( iconIndexName.str() );

			// keep till frame
			xfer->xferUnsignedInt( &iconKeepFrame );
			getIconInfo()->m_keepTillFrame[ iconIndex ] = iconKeepFrame;

			// icon template name
			xfer->xferAsciiString( &iconTemplateName );
			animTemplate = TheAnim2DCollection->findTemplate( iconTemplateName );
			if( animTemplate == NULL )
			{

				DEBUG_CRASH(( "Drawable::xfer - Unknown icon template '%s'\n", iconTemplateName.str() ));
				throw SC_INVALID_DATA;

			}  // end if

			// create icon
			getIconInfo()->m_icon[ iconIndex ] = newInstance(Anim2D)( animTemplate, TheAnim2DCollection );

			// icon data
			xfer->xferSnapshot( getIconInfo()->m_icon[ iconIndex ] );

		}  // end for, i

	}  // end else, load

	if( xfer->getXferMode() == XFER_LOAD )
	{
		// On load, we want to set it to none, because stealthlook updates
		// when it changes.  So in the next stealth update, it will be set to 
		// it's correct value, and the drawable updated (hide shadows and such).  jba.
		m_stealthLook = STEALTHLOOK_NONE;
		m_stealthDrawnLook = STEALTHLOOK_NONE;
		m_stealthFade = 0.0f;
		m_stealthOverPaint = FALSE;
		m_stealthHeatHeld = 0.0f;
		m_stealthAmber = 0.0f;
		m_stealthShownSinceMs = 0;
		m_stealthShownLastMs = 0;
		m_stealthClockMs = 0;
		m_stealthLookKnown = FALSE;
		m_stealthEnemy = FALSE;
		// a loaded unit is not a new one: no provisional look (takeLookForDraw)
		m_stealthProvisionChecked = TRUE;
		m_stealthProvisionalFrame = 0;
		// Also, need to update the hidden status for all sub-modules.
		if (m_hidden || m_hiddenByStealth) {
			updateHiddenStatus();
		}
	}


	//
	// when saving we should never have dirty modules, but when loading we will force the modules
	// to be dirty just to be sure that they get re-evaluated after the load
	//
#ifdef DIRTY_CONDITION_FLAGS
	if( xfer->getXferMode() == XFER_SAVE )
		DEBUG_ASSERTCRASH( m_isModelDirty == FALSE, ("Drawble::xfer - m_isModelDirty is not FALSE!\n") );
	else
		m_isModelDirty = TRUE;
#endif

  if( xfer->getXferMode() == XFER_LOAD )
  {
    stopAmbientSound(); // Restarted in loadPostProcess()
  }

  if( version >= 4 )
	{
		xfer->xferBool( &m_ambientSoundEnabled );
	}

  if( version >= 6 )
  {
    xfer->xferBool( &m_ambientSoundEnabledFromScript );
  }


  if ( version >= 7 )
  {
    Bool customized = ( m_customSoundAmbientInfo != NULL );
    xfer->xferBool( &customized );

    if ( customized )
    {
      Bool customizedToSilence = ( m_customSoundAmbientInfo == getNoSoundMarker() );

      xfer->xferBool( &customizedToSilence );
      if ( xfer->getXferMode() == XFER_LOAD )
      {
        if ( customizedToSilence )
        {
          setCustomSoundAmbientOff();
        }
        else
        {
          AsciiString baseInfoName;
          xfer->xferAsciiString( &baseInfoName );

          const AudioEventInfo * baseInfo = TheAudio->findAudioEventInfo( baseInfoName );
          DynamicAudioEventInfo * customizedInfo;
          Bool successfulLoad = true;

          if ( baseInfo == NULL )
          {
            DEBUG_CRASH( ( "Load failed to load customized ambient sound because sound '%s' no longer exists", baseInfoName.str() ) );
            
            // Keep trying to load if we possibly can... Don't completely ruin save files just because an old sound
            // entry in the INI files was removed or renamed
            customizedInfo = newInstance( DynamicAudioEventInfo );
            successfulLoad = false;
          }
          else
          {
            customizedInfo = newInstance( DynamicAudioEventInfo )( *baseInfo );
          }

          try
          {
            // Get custom name back
            mangleCustomAudioName( customizedInfo );
        
            customizedInfo->xferNoName( xfer );

            if ( successfulLoad )
            {
              TheAudio->addAudioEventInfo( customizedInfo );

              clearCustomSoundAmbient( false );
              m_customSoundAmbientInfo = customizedInfo;
              
              customizedInfo = NULL; // Belongs to TheAudio now
            }
            else
            {
              customizedInfo->deleteInstance();
              customizedInfo = NULL;
            }
          }
          catch( ... )
          {
            // since Xfer can throw exceptions -- don't leak memory!
            if ( customizedInfo != NULL ) 
              customizedInfo->deleteInstance();

            throw; //rethrow
          }
        }
      }
      else // else we are saving...
      {
        if ( !customizedToSilence )
        {
          AsciiString baseInfoName = m_customSoundAmbientInfo->getOriginalName();
          xfer->xferAsciiString( &baseInfoName );
          m_customSoundAmbientInfo->xferNoName( xfer );
        }
      }
    }
  }
}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Drawable::loadPostProcess( void )
{
		// if we have an object, we don't need to save/load the pos, just restore it.
		// if we don't, we'd better save it!
	if (m_object != NULL)
	{
		setTransformMatrix(m_object->getTransformMatrix());
	}
	
	if( m_ambientSoundEnabled && m_ambientSoundEnabledFromScript )
	{
    // Do we actually want to start the ambient sound up? 
    // If it is a permanent sound, then yes; but if it is
    // a one-shot sound, we don't want to start it even
    // if it's enabled (because the sound might have finished
    // playing long ago). This is what the "onlyIfPermanent"
    // parameter does -- almost like it was added just for
    // this special case! 
    startAmbientSound( true );
	}
	else
	{
		stopAmbientSound();
	}

}  // end loadPostProcess

//=================================================================================================
//=================================================================================================
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ void Drawable::friend_lockDirtyStuffForIteration()
{
	// the walk ran at the sync point, and the tick reads s_modelLockCount beside the render
	if (LogicThread::isInsideWindow())
		return;
	if (s_modelLockCount == 0)
	{
		if (TheGameClient)	// WB has no GameClient!
		{
			for (Drawable* d = TheGameClient->firstDrawable(); d != NULL; d = d->getNextDrawable())
			{
				// this will force us to update stuff.
				d->getDrawModules();
			}
		}
	}
	++s_modelLockCount;
}
#endif

//=================================================================================================
//=================================================================================================
#ifdef DIRTY_CONDITION_FLAGS
/*static*/ void Drawable::friend_unlockDirtyStuffForIteration()
{
	if (LogicThread::isInsideWindow())
		return;
	if (s_modelLockCount > 0)
		--s_modelLockCount;
}
#endif

//=================================================================================================
//=================================================================================================
TintEnvelope::TintEnvelope(void)
{
	m_attackRate.Set(0,0,0);
	m_decayRate.Set(0,0,0);
	m_peakColor.Set(0,0,0);
	m_currentColor.Set(0,0,0);
	m_envState = ENVELOPE_STATE_REST;
	m_sustainCounter = 0;
	m_affect = FALSE;
}

//-------------------------------------------------------------------------------------------------
const Real FADE_RATE_EPSILON = (0.001f);

//-------------------------------------------------------------------------------------------------
void TintEnvelope::play(const RGBColor *peak, UnsignedInt atackFrames, UnsignedInt decayFrames, UnsignedInt sustainAtPeak )    
{
	setPeakColor( peak );

	setAttackFrames( atackFrames );
	setDecayFrames( decayFrames );

	m_envState = ENVELOPE_STATE_ATTACK;
	m_sustainCounter = sustainAtPeak;
	m_affect = TRUE;

	Vector3 delta;
	Vector3::Subtract(m_currentColor, m_peakColor, &delta);

	if ( delta.Length() <= FADE_RATE_EPSILON ) // we are practically already at this color
		m_envState = ENVELOPE_STATE_SUSTAIN;

}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::setAttackFrames(UnsignedInt frames) 
{
	Real recipFrames = 1.0f / (Real)MAX(1,frames);
	m_attackRate.Set( m_currentColor );
	Vector3::Subtract( m_peakColor, m_attackRate, &m_attackRate);
	m_attackRate.Scale( Vector3(recipFrames, recipFrames, recipFrames) );
}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::setDecayFrames( UnsignedInt frames )
{
	Real recipFrames = ( -1.0f ) / (Real)MAX(1,frames);
	m_decayRate.Set( m_peakColor );
	m_decayRate.Scale( Vector3(recipFrames, recipFrames, recipFrames) );
}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::release(void)
{
	/* play() aims the decay at the peak it was given, which is only right when the tint got there.
		 An EMP running out under a Frenzy starts the frenzy red from the disabled grey, and a frenzy
		 that ends before that attack finishes decayed the grey along the red: away from zero, into a
		 cyan that never met the rest test. Decay from the colour we are at, at the same pace. */
	const Real peakLength = m_peakColor.Length();
	if (peakLength > FADE_RATE_EPSILON)
		m_decayRate = m_currentColor * ( -m_decayRate.Length() / peakLength );
	m_envState = ENVELOPE_STATE_DECAY;
}

//-------------------------------------------------------------------------------------------------
void TintEnvelope::update(void)
{
	switch ( m_envState )
	{
		case ( ENVELOPE_STATE_REST ) : //most likely case
		{
			m_currentColor.Set(0,0,0);
			m_affect = FALSE;
			break;
		}
		case ( ENVELOPE_STATE_DECAY ) : // much more likely than attack
		{
			if (m_decayRate.Length() > m_currentColor.Length() || m_currentColor.Length() <= FADE_RATE_EPSILON) //we are at rest
			{
				m_envState = ENVELOPE_STATE_REST;
				m_affect = FALSE;
			}
			else
			{
				Vector3::Add( m_decayRate, m_currentColor, &m_currentColor );//Add the decayRate to the current color;
				m_affect = TRUE;
			}
			break;
		}
		case ( ENVELOPE_STATE_ATTACK ) : 
		{
			Vector3 delta;
			Vector3::Subtract(m_currentColor, m_peakColor, &delta);
			
			if (m_attackRate.Length() > delta.Length() || delta.Length() <= FADE_RATE_EPSILON) //we are at the peak
			{
				if ( m_sustainCounter )
				{
					m_envState = ENVELOPE_STATE_SUSTAIN;
				}
				else
				{
					m_envState = ENVELOPE_STATE_DECAY;
				}

			}
			else
			{
				Vector3::Add( m_attackRate, m_currentColor, &m_currentColor );//Add the attackRate to the current color;
				m_affect = TRUE;
			}
			
			break;
		}
		case ( ENVELOPE_STATE_SUSTAIN ) :
		{
			if ( m_sustainCounter > 0 )
				--m_sustainCounter;
			else
				release();
				
			break;
		}
		default:
		{
			//do nothing, we are sustaining until externally triggered to release (decay)
			break;
		}
	}
	// here we transition the color from current to peak to release, according to 

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void TintEnvelope::crc( Xfer *xfer )
{

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer Method
	* Version Info;
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void TintEnvelope::xfer( Xfer *xfer )
{

	// version 
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// attack rate
	xfer->xferUser( &m_attackRate, sizeof( Vector3 ) );

	// decay rate
	xfer->xferUser( &m_decayRate, sizeof( Vector3 ) );

	// peak color
	xfer->xferUser( &m_peakColor, sizeof( Vector3 ) );

	// current color
	xfer->xferUser( &m_currentColor, sizeof( Vector3 ) );

	// sustain counter
	xfer->xferUnsignedInt( &m_sustainCounter );

	// affect
	xfer->xferBool( &m_affect );

	// state
	xfer->xferByte( &m_envState );

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load Post Process */
// ------------------------------------------------------------------------------------------------
void TintEnvelope::loadPostProcess( void )
{

}  // end loadPostProcess

