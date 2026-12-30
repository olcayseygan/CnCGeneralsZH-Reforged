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

// FILE: W3DModelDraw.h /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Default client update module
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __W3DModelDraw_H_
#define __W3DModelDraw_H_

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/ModelState.h"
#include "Common/DrawModule.h" 
#ifdef BRUTAL_TIMING_HACK // hack for collecting model timing info.  jba.
class RenderObjClass {
public:
	enum AnimMode 
	{
		ANIM_MODE_MANUAL		= 0,
		ANIM_MODE_LOOP,
		ANIM_MODE_ONCE,
		ANIM_MODE_LOOP_PINGPONG,
		ANIM_MODE_LOOP_BACKWARDS,	//make sure only backwards playing animations after this one
		ANIM_MODE_ONCE_BACKWARDS,
	};
};

#else
#include "WW3D2/rendobj.h"
#include "W3DDevice/GameClient/W3DSmoothMotion.h"
#endif
#include "Common/SparseMatchFinder.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/TankSkin.h"
#include "Common/STLTypedefs.h"
#include "W3DDevice/GameClient/W3DRagdoll.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Thing;
class ThingTemplate;
class RenderObjClass;
class Shadow;
class TerrainTracksRenderObjClass;
class HAnimClass;
class CameraClass;
class RenderInfoClass;
namespace NightLights { struct Light; }
//-------------------------------------------------------------------------------------------------
/** The default client update module */
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
typedef UnsignedInt64 TransitionSig;

const TransitionSig NO_TRANSITION = 0;

inline TransitionSig buildTransitionSig(NameKeyType src, NameKeyType dst)
{
	return (((UnsignedInt64)src) << 32) | ((UnsignedInt64)dst);
}

inline NameKeyType recoverSrcState(TransitionSig sig)
{
	return (NameKeyType)((sig >> 32) & 0xffffffff);
}

inline NameKeyType recoverDstState(TransitionSig sig)
{
	return (NameKeyType)((sig) & 0xffffffff);
}

//-------------------------------------------------------------------------------------------------
// please do not define RETAIN_ANIM_HANDLES. It prevents us from ever releasing animations.
// old code should be deleting by mid-Jan 2003. (srj)
#define NO_RETAIN_ANIM_HANDLES

//-------------------------------------------------------------------------------------------------
class W3DAnimationInfo
{
private:
	AsciiString						m_name;
#ifdef RETAIN_ANIM_HANDLES
	mutable HAnimClass*		m_handle;
#endif
	Real									m_distanceCovered;		// if nonzero, the distance covered by a single loop of the anim
	mutable Real					m_naturalDurationInMsec;
	Bool									m_isIdleAnim;					// if true, we pick another animation at random when this one completes

public:
	W3DAnimationInfo(const AsciiString& name, Bool isIdle, Real distanceCovered);
	W3DAnimationInfo(const W3DAnimationInfo &r);
	W3DAnimationInfo &operator=(const W3DAnimationInfo& r);

	~W3DAnimationInfo();
	
	HAnimClass* getAnimHandle() const;
	const AsciiString& getName() const { return m_name; }
	Bool isIdleAnim() const { return m_isIdleAnim; }
	Real getDistanceCovered() const { return m_distanceCovered; }
	Real getNaturalDurationInMsec() const { return m_naturalDurationInMsec; }

};
typedef std::vector<W3DAnimationInfo>	W3DAnimationVector;

//-------------------------------------------------------------------------------------------------
struct ParticleSysBoneInfo 
{
	AsciiString boneName;
	const ParticleSystemTemplate* particleSystemTemplate;
};

typedef std::vector<ParticleSysBoneInfo> ParticleSysBoneInfoVector;

//-------------------------------------------------------------------------------------------------
struct PristineBoneInfo
{
	Matrix3D mtx;
	Int boneIndex;
};
//typedef std::hash_map< NameKeyType, PristineBoneInfo, rts::hash<NameKeyType>, rts::equal_to<NameKeyType> > PristineBoneInfoMap;
typedef std::map< NameKeyType, PristineBoneInfo, std::less<NameKeyType> > PristineBoneInfoMap;

//-------------------------------------------------------------------------------------------------

struct ModelConditionInfo
{
	struct HideShowSubObjInfo
	{
		AsciiString subObjName;
		Bool hide;
	};

	struct TurretInfo
	{
		// read from INI
		NameKeyType		m_turretAngleNameKey;
		NameKeyType		m_turretPitchNameKey;
		Real					m_turretArtAngle;
		Real					m_turretArtPitch;
		// calculated at runtime
		Int						m_turretAngleBone;
		Int						m_turretPitchBone;

		void clear()
		{
			m_turretAngleNameKey = NAMEKEY_INVALID;
			m_turretPitchNameKey = NAMEKEY_INVALID;
			m_turretArtAngle = 0;
			m_turretArtPitch = 0;
			m_turretAngleBone = 0;
			m_turretPitchBone = 0;
		}
	};

	struct WeaponBarrelInfo
	{
		Int							m_recoilBone;									///< the W3D bone for this barrel (zero == no bone)
		Int							m_fxBone;											///< the FX bone for this barrel (zero == no bone)
		Int							m_muzzleFlashBone;						///< the muzzle-flash subobj bone for this barrel (zero == none)
		Matrix3D				m_projectileOffsetMtx;				///< where the projectile fires from
		Bool						m_hasProjectileLaunchBone;		///< m_projectileOffsetMtx is a launch bone, posed the way the turret's art faces; else identity
#if defined(_DEBUG) || defined(_INTERNAL)
		AsciiString			m_muzzleFlashBoneName;
#endif

		WeaponBarrelInfo()
		{
			clear();
		}

		void clear()
		{
			m_recoilBone = 0;
			m_fxBone = 0;
			m_muzzleFlashBone = 0;
			m_projectileOffsetMtx.Make_Identity();
			m_hasProjectileLaunchBone = false;
#if defined(_DEBUG) || defined(_INTERNAL)
			m_muzzleFlashBoneName.clear();
#endif
		}

		void setMuzzleFlashHidden(RenderObjClass *fullObject, Bool hide) const;
	}; 
	typedef std::vector<WeaponBarrelInfo>	WeaponBarrelInfoVec;

#if defined(_DEBUG) || defined(_INTERNAL)
	AsciiString												m_description;
#endif
	std::vector<ModelConditionFlags>	m_conditionsYesVec;
	AsciiString												m_modelName;
	std::vector<HideShowSubObjInfo>		m_hideShowVec;
	mutable std::vector<AsciiString>	m_publicBones;
	AsciiString												m_weaponFireFXBoneName[WEAPONSLOT_COUNT];
	AsciiString												m_weaponRecoilBoneName[WEAPONSLOT_COUNT];
	AsciiString												m_weaponMuzzleFlashName[WEAPONSLOT_COUNT];
	AsciiString												m_weaponProjectileLaunchBoneName[WEAPONSLOT_COUNT];
	AsciiString												m_weaponProjectileHideShowName[WEAPONSLOT_COUNT];
	W3DAnimationVector								m_animations;
	NameKeyType												m_transitionKey;
	NameKeyType												m_allowToFinishKey;
	Int																m_flags;
	Int																m_iniReadFlags;	// not read from ini, but used for helping with default states														
	RenderObjClass::AnimMode					m_mode;
	ParticleSysBoneInfoVector					m_particleSysBones;			///< Bone names and attached particle systems.
	TransitionSig											m_transitionSig;
	Real															m_animMinSpeedFactor; //Min speed factor (randomized each time it's played)
	Real															m_animMaxSpeedFactor; //Max speed factor (randomized each time it's played)

	mutable PristineBoneInfoMap				m_pristineBones;
	mutable TurretInfo								m_turrets[MAX_TURRETS];
	mutable WeaponBarrelInfoVec				m_weaponBarrelInfoVec[WEAPONSLOT_COUNT];
	mutable Bool											m_hasRecoilBonesOrMuzzleFlashes[WEAPONSLOT_COUNT];
	mutable Byte											m_validStuff;

	enum
	{
		PRISTINE_BONES_VALID		= 0x0001,
		TURRETS_VALID						= 0x0002,
		HAS_PROJECTILE_BONES		= 0x0004,
		BARRELS_VALID						= 0x0008,
		PUBLIC_BONES_VALID			= 0x0010
	};

	inline ModelConditionInfo()
	{ 
		clear();
	}

	void clear();
	void loadAnimations() const;
	void preloadAssets( TimeOfDay timeOfDay, Real scale );			///< preload any assets for time of day

	inline Int getConditionsYesCount() const { DEBUG_ASSERTCRASH(m_conditionsYesVec.size() > 0, ("empty m_conditionsYesVec.size(), see srj")); return m_conditionsYesVec.size(); }
	inline const ModelConditionFlags& getNthConditionsYes(Int i) const { return m_conditionsYesVec[i]; }
#if defined(_DEBUG) || defined(_INTERNAL)
	inline AsciiString getDescription() const { return m_description; }
#endif

	const Matrix3D* findPristineBone(NameKeyType boneName, Int* boneIndex) const;
	Bool findPristineBonePos(NameKeyType boneName, Coord3D& pos) const;
	void addPublicBone(const AsciiString& boneName) const;
	Bool matchesMode(Bool night, Bool snowy) const;

	void validateStuff(RenderObjClass* robj, Real scale, const std::vector<AsciiString>& extraPublicBones) const;

private:
	void validateWeaponBarrelInfo() const;
	void validateTurretInfo() const;
	void validateCachedBones(RenderObjClass* robj, Real scale) const;
};
typedef std::vector<ModelConditionInfo> ModelConditionVector;

//-------------------------------------------------------------------------------------------------
//typedef std::hash_map< TransitionSig, ModelConditionInfo, std::hash<TransitionSig>, std::equal_to<TransitionSig> > TransitionMap;
typedef std::map< TransitionSig, ModelConditionInfo, std::less<TransitionSig> > TransitionMap;

/// a ShowSubObject or HideSubObject line on one model, every level of detail and the bones below; FALSE when nothing has the name
Bool hideShowSubObject(RenderObjClass *fullObject, const char *name, Bool hide);

//-------------------------------------------------------------------------------------------------
// this is more efficient and also helps solve a projectile-launch-offset problem for double-upgraded
// technicals. it is not within risk, however, and WILL NOT WORK if the attach-to-module is animated
// in any meaningful way, so be careful. (srj)
#define CACHE_ATTACH_BONE

//-------------------------------------------------------------------------------------------------
class W3DModelDrawModuleData : public ModuleData
{
public:

	mutable ModelConditionVector			m_conditionStates;
	mutable SparseMatchFinder< ModelConditionInfo, ModelConditionFlags >	
																		m_conditionStateMap;
	mutable TransitionMap							m_transitionMap;
	std::vector<AsciiString>					m_extraPublicBones;
	AsciiString												m_trackFile;						///< if present, leaves tracks using this texture
	AsciiString												m_attachToDrawableBone;
	AsciiString												m_replaceTextureOld;		///< with m_replaceTextureNew, one texture this module draws in place of another on every model
	AsciiString												m_replaceTextureNew;
#ifdef CACHE_ATTACH_BONE
	mutable Vector3										m_attachToDrawableBoneOffset;
#endif
	Int																m_defaultState;
	Int																m_projectileBoneFeedbackEnabledSlots;	///< Hide and show the launch bone geometries according to clip status adjustments.
	VelocityPerFrame															m_initialRecoil;
	Real															m_maxRecoil;
	RetailPerFrameFactor															m_recoilDamping;
	VelocityPerFrame															m_recoilSettle;
	StaticGameLODLevel								m_minLODRequired;				///< minumum game LOD level necessary to use this module.
	ModelConditionFlags								m_ignoreConditionStates;
	Bool															m_okToChangeModelColor;
	Bool															m_animationsRequirePower;///< Should UnderPowered disable type pause animations in this draw module?
	Bool															m_stabilizedTurretPitch;	///< draw a pitch bone at the logic's pitch against level ground, whatever the drawn hull's tilt
	Real															m_barrelArtPitch;					///< with that: how far the barrel's mesh is modelled above level at rest, taken off the drawn pitch
	AsciiString												m_landingGearSubObject;		///< a sub-object shown on the ground and hidden once the object is m_landingGearUpHeight above it
	Real															m_landingGearUpHeight;
#ifdef CACHE_ATTACH_BONE
	mutable Bool											m_attachToDrawableBoneOffsetValid;
#endif
	mutable Byte											m_validated;

  Bool                              m_particlesAttachedToAnimatedBones;

  Bool                              m_receivesDynamicLights; ///< just like it sounds... it sets a property of Drawable, actually


	W3DModelDrawModuleData();
	~W3DModelDrawModuleData();
	void validateStuffForTimeAndWeather(const Drawable* draw, Bool night, Bool snowy) const;
	static void buildFieldParse(MultiIniFieldParse& p);
 	AsciiString getBestModelNameForWB(const ModelConditionFlags& c) const;
	const ModelConditionInfo* findBestInfo(const ModelConditionFlags& c) const;
	void preloadAssets( TimeOfDay timeOfDay, Real scale ) const;
#ifdef CACHE_ATTACH_BONE
	const Vector3* getAttachToDrawableBoneOffset(const Drawable* draw) const;
#endif

	// ugh, hack
	virtual const W3DModelDrawModuleData* getAsW3DModelDrawModuleData() const { return this; }
	virtual StaticGameLODLevel getMinimumRequiredGameLOD() const { return m_minLODRequired;}
	virtual void appendModelNames( std::vector<AsciiString> &names ) const;

private:
	static void parseConditionState( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );
	static void parseReplaceTexture( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ );

public:
 	virtual void crc( Xfer *xfer );
 	virtual void xfer( Xfer *xfer );
 	virtual void loadPostProcess( void );
};

//-------------------------------------------------------------------------------------------------
class W3DModelDraw : public DrawModule, public ObjectDrawInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( W3DModelDraw, "W3DModelDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( W3DModelDraw, W3DModelDrawModuleData )

public:

	W3DModelDraw( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

  /// preloading assets
	virtual void preloadAssets( TimeOfDay timeOfDay );

	/// the draw method
	virtual void doDrawModule(const Matrix3D* transformMtx);
	virtual Bool canDrawInJob() const;
	static void startDrawPass();	///< before the drawables are drawn: what they find lit replaces the last pass's
	virtual void buildRenderObjects( Bool madeInTick );

	/// the name the render object was made from; under a mod it keeps the "M<n>~" its Get_Name drops
	const AsciiString& getCurrentModelName() const { return m_curState->m_modelName; }
	/// Hands the frame's lit headlights to the Direct3D 11 frame, nearest the camera first.  Once a
	/// frame, after the smooth motion has placed every model and before anything is drawn.
	static void lightHeadlights(const Vector3& cameraPosition);
	/// What a model's showing HEADLIGHT beams light in front of it, as one of RenderLighting::SetHeadlights';
	/// FALSE when none shows.
	static Bool headlightOf(RenderObjClass *model, float light[8]);
	/// The night lights for the frame's per pixel slots (FireLights.h's NightLights): of the lit
	/// structures, lamps and searchlights last drawn and the lamp props, the NightLights::MAX_LIGHTS in
	/// view nearest the camera into out; returns how many.  Keeps every lamp card in view for drawNightGlows,
	/// and the skins' cards (TankSkin_nightGlow) placed on their bones as this frame draws them.
	static Int pickNightLights(const CameraClass &camera, NightLights::Light *out);
	/// The cards on the lamps and searchlights the last pickNightLights found in view.
	static void drawNightGlows(RenderInfoClass &rinfo);
	/// For a render object whose animation carries it out of its bind pose, which is the volume W3D
	/// culls by: the sphere round its parts posed at this frame.  FALSE, and the sphere untouched,
	/// for every other render object.
	static Bool getPosedBoundingSphere(RenderObjClass *robj, SphereClass &sphere);
	/// one getPosedBoundingSphere has a sphere for
	static Bool isCulledByPose(const RenderObjClass *robj);
	virtual void setShadowsEnabled(Bool enable);
	void holdShadowOff(void);			///< this model's own shadow off, not the contact patch (W3DFractureDraw's fragments cast instead); asked again each picture
	virtual void releaseShadows(void);	///< frees all shadow resources used by this module - used by Options screen.
	virtual void allocateShadows(void); ///< create shadow resources if not already present. Used by Options screen.
	Shadow *createOwnShadow(Drawable *draw);	///< the one its skin gives it, or the one the template asks for
	static Shadow *createModelShadow(const ThingTemplate *tmplate, RenderObjClass *robj, Drawable *draw = NULL);	///< what the template asks for, for this model or the fog's picture of it
	void allocateContactShadow(void);		///< the soft patch under a structure, which is what stands it on the ground
	Bool isShadowHiddenByShroud(void) const;	///< obscured, and not something that keeps its shadow in fog
	Bool registerModelShadow(void);			///< hand this model's shape to the tree buffer to cast; TRUE if it took it
	void unregisterModelShadow(void);		///< take it back when the model changes or the drawable goes

#if defined(_DEBUG) || defined(_INTERNAL)	
	virtual void getRenderCost(RenderCost & rc) const;  ///< estimates the render cost of this draw module
	void getRenderCostRecursive(RenderCost & rc,RenderObjClass * robj) const; 
#endif

	virtual void setFullyObscuredByShroud(Bool fullyObscured);
	virtual void setTerrainDecal(TerrainDecalType type);

	virtual Bool isVisible() const;
	virtual void reactToTransformChange(const Matrix3D* oldMtx, const Coord3D* oldPos, Real oldAngle);
	virtual Bool reactToTransformChangeInJob();
	virtual void reactToGeometryChange() { }
	/// Ragdoll option: the last hit, which pushes the body when the soldier dies (W3DRagdoll.h)
	virtual void reactToImpact( const Coord3D &pos, Real radius, const Coord3D *source, DamageType damageType );

	// R1, smooth motion (W3DSmoothMotion.h): W3DDisplay::draw's capture, blend and restore.
	virtual void smoothMotionCapture(UnsignedInt clientFrame, Bool marked);
	virtual void smoothMotionApply(Real alpha);
	virtual void smoothMotionRestore();
	// Read-only time of the displayed transform, for client effects that estimate motion.
	Real clientOnly_getRenderMotionSamplePhase() const {
		return m_smoothMotion.Applied && m_smoothMotion.Model == m_renderObject ? TheSmoothMotionAlpha : 1.0f;
	}

	// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
	virtual Bool clientOnly_getRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform) const;
	virtual Bool clientOnly_getRenderObjBoundBox(OBBoxClass * boundbox) const;
	virtual Bool clientOnly_getRenderObjBoneTransform(const AsciiString & boneName,Matrix3D * set_tm) const;
	virtual Int getPristineBonePositionsForConditionState(const ModelConditionFlags& condition, const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;
	virtual Int getCurrentBonePositions(const char* boneNamePrefix, Int startIndex, Coord3D* positions, Matrix3D* transforms, Int maxBones) const;
	virtual Bool getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const;
	virtual Bool getProjectileLaunchOffset(const ModelConditionFlags& condition, WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D* launchPos, WhichTurretType tur, Coord3D* turretRotPos, Coord3D* turretPitchPos = NULL) const;
	virtual void updateProjectileClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot ); ///< This will do the show/hide work if ProjectileBoneFeedbackEnabled is set.
	virtual Int getProjectileClipFeedbackSlots() const;
	virtual void updateDrawModuleSupplyStatus( Int maxSupply, Int currentSupply ); ///< This will do visual feedback on Supplies carried
	virtual void notifyDrawModuleDependencyCleared( ){}///< if you were waiting for something before you drew, it's ready now

	virtual void setHidden(Bool h);
	virtual void replaceModelConditionState(const ModelConditionFlags& c);
	virtual void replaceIndicatorColor(Color color);
	virtual void refreshSkin();
	virtual Bool handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, const Coord3D* victimPos, Real damageRadius);
	virtual Int getBarrelCount(WeaponSlotType wslot) const;
	virtual void setSelectable(Bool selectable); // Change the selectability of the model.

	/**
		This call says, "I want the current animation (if any) to take n frames to complete a single cycle". 
		If it's a looping anim, each loop will take n frames. someday, we may want to add the option to insert
		"pad" frames at the start and/or end, but for now, we always just "stretch" the animation to fit.
		Note that you must call this AFTER setting the condition codes.
	*/
	virtual void setAnimationLoopDuration(UnsignedInt numFrames);

	/**
		similar to the above, but assumes that the current state is a "ONCE",
		and is smart about transition states... if there is a transition state 
		"inbetween", it is included in the completion time.
	*/
	virtual void setAnimationCompletionTime(UnsignedInt numFrames);

	/**
	  This call is used to pause or resume an animation.
	*/
	virtual void setPauseAnimation(Bool pauseAnim);

	//Kris: Manually set a drawable's current animation to specific frame.
	virtual void setAnimationFrame( int frame );

	virtual void updateSubObjects();
	virtual void showSubObject( const AsciiString& name, Bool show );

#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
	virtual Real getAnimationScrubScalar( void ) const;
#endif

	virtual ObjectDrawInterface* getObjectDrawInterface() { return this; }
	virtual const ObjectDrawInterface* getObjectDrawInterface() const { return this; }

	///@todo: I had to make this public because W3DDevice needs access for casting shadows -MW 
	inline RenderObjClass *getRenderObject() const { return m_renderObject; }
	virtual Bool updateBonesForClientParticleSystems( void );///< this will reposition particle systems on the fly ML

	virtual void onDrawableBoundToObject();
	virtual void setTerrainDecalSize(Real x, Real y);
	virtual void setTerrainDecalOpacity(Real o);
	virtual void leaveObject();
	virtual void returnToScene();

protected:

	virtual void onRenderObjRecreated(void){};
	virtual void onLoadoutChanged( void ) {}		///< the owner's shown skins changed: remake what was dressed as it was made

	inline const ModelConditionInfo* getCurState() const { return m_curState; }

	void dressModel(Int hexColor);

	void setModelState(const ModelConditionInfo* newState);
	const ModelConditionInfo* findBestInfo(const ModelConditionFlags& c) const;
	void handleClientTurretPositioning();
	void handleClientRecoil();
	void recalcBonesForClientParticleSystems();
	/// the skin that system burns in on this model: its own effect skin's, a building's, an ability's or one for all, 0 for none
	Int particleSkin(const ParticleSystemTemplate* particles) const;
	ParticleSystem* startBoneParticles(const AsciiString& boneName, const ParticleSystemTemplate* particles, Int abilitySkin);	///< NULL for none started
	void updateBurns();		///< the effect skins' own systems, each while its conditions hold
	virtual void stopClientParticleSystems();
	void doHideShowSubObjs(const std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec);
	virtual void adjustTransformMtx(Matrix3D& mtx) const;
	void moveRenderObject();		///< to where the drawable stands
	Bool isWading() const;			///< on a wadeDepth map, on the bed of its water: no dust and no tread marks there
	Bool leavesNothingBehind() const;	///< this move adds no track, no cap on one and no step through snow
	/** What wheels and treads throw up is white where the map's author painted snow and earth elsewhere.  A
		* system keeps the colours it was made with, so a vehicle that has come off snow or onto it lets its
		* systems go and makes new ones, with m_isDustSnow turned over. */
	ParticleSystem* createDust(const ParticleSystemTemplate* kind) const;
	Bool isDustStale() const;
	Bool m_isDustSnow;

	Real getCurAnimDistanceCovered() const;
	Bool setCurAnimDurationInMsec(Real duration);

	UnsignedInt stepGroundMotion(Real& forward, Real& turn);	///< distance driven along the heading and angle turned since the last call; returns the logic frames between


	inline Bool getFullyObscuredByShroud() const { return m_fullyObscuredByShroud; }

private:

	struct WeaponRecoilInfo
	{
		enum RecoilState
		{
			IDLE, RECOIL_START, RECOIL, SETTLE
		};

		RecoilState			m_state;											///< what state this gun is in
		Real						m_shift;											///< how far the gun barrel has recoiled
		Real						m_recoilRate;									///< how fast the gun barrel is recoiling

		WeaponRecoilInfo()
		{
			clear();
		}

		void clear()
		{
			m_state = IDLE;
			m_shift = 0.0f;
			m_recoilRate = 0.0f;
		}
	}; 


	struct ParticleSysTrackerType
	{
		ParticleSystemID id;
		Int				boneIndex;
		Int				burn;						///< which of its skin's Burns it is, NO_BURN for the model state's own
		Int				skin;						///< the effect skin whose Burn it is
	};
	enum { NO_BURN = -1 };

	void placeBurn(ParticleSystem& system, const TankSkinBurn& burn, Int boneIndex) const;
	void updateBurnsOf(Int effectSkin);
	void findCommonEffects(std::vector<Int>& ids);		///< what m_commonEffects should hold now
	Bool hasSkinLamps() const;


	typedef std::vector<WeaponRecoilInfo>	WeaponRecoilInfoVec;
	typedef std::vector<ParticleSysTrackerType>	ParticleSystemIDVec;
	//typedef std::vector<ParticleSystemID>	ParticleSystemIDVec;

	
	const ModelConditionInfo*			m_curState;
	const ModelConditionInfo*			m_nextState;
	UnsignedInt										m_nextStateAnimLoopDuration;			
	Int														m_hexColor;
	SkinLoadout										m_loadout;												///< the owner's as it was drawn when the render object was made
	Int														m_skin;														///< his skin id the render object was made with (TankSkin.h), 0 for none
	Int														m_effectSkin;											///< the owner's effect skin for that model, 0 for none
	std::vector<Int>							m_commonEffects;									///< his effect skins for every building that burn or glow, on a building's first model alone
	Int														m_whichAnimInCurState;						///< the index of the currently playing anim in cur state (if any)
	WeaponRecoilInfoVec						m_weaponRecoilInfoVec[WEAPONSLOT_COUNT];
	Real													m_drawnTurretPitch[MAX_TURRETS];		///< the pitch handleClientTurretPositioning gave each turret's pitch bone this frame
	Bool													m_needRecalcBoneParticleSystems;
	Coord3D												m_groundMotionPos;								///< where stepGroundMotion last saw the unit
	Real													m_groundMotionAngle;
	UnsignedInt										m_groundMotionFrame;							///< and on which logic frame, 0 before the first call
	Bool													m_fullyObscuredByShroud;
	Bool													m_shadowEnabled;	///< cached state of shadow.  Used to determine if shadows should be enabled via options screen.
	Bool													m_hasModelShadow;	///< this drawable's shape is being cast by the tree buffer, so it wants no decal of its own
	RenderObjClass*								m_renderObject;										///< W3D Render object for this drawable
	Shadow*												m_shadow;													///< Updates/Renders shadows of this object
	Shadow*												m_contactShadow;									///< the soft patch under a structure's footprint, which is what makes it stand on the ground rather than sit on it
	Shadow*												m_terrainDecal;
	Real													m_terrainDecalSizeX;							///< the size setTerrainDecalSize last asked for, 0 for the template's; put back on every rebuilt decal
	Real													m_terrainDecalSizeY;
	TerrainTracksRenderObjClass*	m_trackRenderObject;							///< This is rendered under object
	Vector3												m_wadedFrom;											///< where a soldier's trail through lying snow has come to
	ParticleSystemIDVec						m_particleSystemIDs;							///< The ID numbers of the particle systems currently running.
	std::vector<ModelConditionInfo::HideShowSubObjInfo>		m_subObjectVec;
	Bool													m_hideHeadlights;
	Bool													m_hasHeadlights;	///< the model has a HEADLIGHT sub-object, counted by hideAllHeadlights
	Bool													m_headlightQueued;	///< on lightHeadlights' list of lit models
	UnsignedInt										m_headlightPass;	///< the draw pass that last found its lights on
	Bool													m_skinGlowQueued;	///< on pickNightLights' list of models whose skin lights cards at night
	UnsignedInt										m_skinGlowPass;	///< the draw pass that last found its skin's cards lit
	Bool													m_pauseAnimation;
	Int														m_animationMode;
	SmoothMotionTrack							m_smoothMotion;										///< R1: the render object's last two logic transforms
	struct ProjectileShown
	{
		const ModelConditionInfo*		state;							///< NULL: nothing applied since the last hide/show from elsewhere
		const RenderObjClass*				robj;
		UnsignedInt									showCount;
		UnsignedInt									maxCount;
		UnsignedInt									askedFrame;					///< the logic frame of this slot's last ask
	};
	ProjectileShown								m_projectileShown[WEAPONSLOT_COUNT];	///< what doHideShowProjectileObjects last applied to each slot
	Bool													m_flashesHidden;	///< handleClientRecoil left every muzzle flash hidden, and no part was shown or hidden by name since
	void applyConditionStateSubObjects(const ModelConditionInfo& state);
	void applyHideShowSubObjs(const std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec);
	void applySubObjectVec();
	void forgetProjectileShown();

	void adjustAnimation(const ModelConditionInfo* prevState, Real prevAnimFraction);
	Real getCurrentAnimFraction() const;
	void applyCorrectModelStateAnimation();
	const ModelConditionInfo* findTransitionForSig(TransitionSig sig) const;
	void rebuildWeaponRecoilInfo(const ModelConditionInfo* state);
	void doHideShowProjectileObjects( UnsignedInt showCount, UnsignedInt maxCount, WeaponSlotType slot );///< Means effectively, show m of n.
	void nukeCurrentRender(Matrix3D* xform);
	void doStartOrStopParticleSys();
	void adjustAnimSpeedToMovementSpeed();
	static void hideAllMuzzleFlashes(const ModelConditionInfo* state, RenderObjClass* renderObject);
	void hideAllHeadlights(Bool hide);
#if defined(_DEBUG) || defined(_INTERNAL)	//art wants to see buildings without flags as a test.
	void hideGarrisonFlags(Bool hide);
#endif
	void updateRagdoll();
	void dropRagdoll();

	W3DRagdoll*										m_ragdoll;					///< Ragdoll option: the limp body that has taken over the bones, or NULL
	RagdollImpact									m_ragdollImpact;		///< the last hit, for the push
	Bool													m_ragdollWanted;		///< the template is infantry, so its death may go limp
	Bool													m_ragdollRefused;		///< tried and fell back to the animation; never again for this drawable
	Bool													m_ragdollDying;			///< the condition flags this module last applied hold DYING
	W3DRagdoll::SavedPose*				m_ragdollSaved;			///< a loaded save's body, put on the ragdoll that is made for it, or NULL
};

/// the skin this machine sees in that slot of draw's object when it shows this model, 0 for none; the debris asks too
Int ownerSkin( const Drawable *draw, const AsciiString &modelName, TankSkinSlot slot = TANK_SKIN_LOOK );

/// whether this model of the drawable's is a machine lying as its own wreck, whose paint DRAW_EFFECT_WRECK burns
Bool isShaderWreck( Drawable &draw, const RenderObjClass &model );

/// what the weather and the hurt lay on this model's paint, as DRAW_PAINT_* flags; no drawable for a building's ghost in the fog
UnsignedInt shaderPaint( const Drawable *draw, const RenderObjClass &model );

/// whether this thrown piece is a part its shader wreck still has: a turret the last blow was too light to tear off
Bool isPieceStillOnWreck( const Drawable &piece, const AsciiString &modelName );

#endif // __W3DModelDraw_H_

