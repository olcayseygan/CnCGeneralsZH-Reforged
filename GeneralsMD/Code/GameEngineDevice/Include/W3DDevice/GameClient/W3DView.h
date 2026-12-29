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

// FILE: W3DView.h ////////////////////////////////////////////////////////////////////////////////
//
// W3D implementation of the game view window.  View windows are literally
// a window into the game world that have width, height, and camera 
// controls for what to look at
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __W3DVIEW_H_
#define __W3DVIEW_H_

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/LogicThread.h"
#include "Common/STLTypedefs.h"
#include "GameClient/Display.h"
#include "GameClient/ParabolicEase.h"
#include "GameClient/View.h"
#include "GameClient/CameraScrollClock.h"
#include "W3DDevice/GameClient/W3DDrawableUpdate.h"
#include "W3DDevice/GameClient/W3DCinematicCamera.h"
#include "WW3D2/camera.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Drawable;

///////////////////////////////////////////////////////////////////////////////////////////////////
enum {MAX_WAYPOINTS=25};

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
typedef struct 
{
	Int			numWaypoints;
	Coord3D	waypoints[MAX_WAYPOINTS+2];		// We pad first & last for interpolation.
	Real		waySegLength[MAX_WAYPOINTS+2];	// Length of each segment;
	Real		cameraAngle[MAX_WAYPOINTS+2];	// Camera Angle;
	Int			timeMultiplier[MAX_WAYPOINTS+2];	// Time speedup factor.
	Real		groundHeight[MAX_WAYPOINTS+1];	// Ground height.
	Int			totalTimeMilliseconds;					// Num of ms to do this movement.
	Int			elapsedTimeMilliseconds;				// Time since start.
	Real		totalDistance;								// Total length of paths.
	Real		curSegDistance;								// How far we are along the current seg.
	Int			shutter;
	Int			curSegment;										// The current segment.
	Int			curShutter;										// The current shutter.
	Int			rollingAverageFrames;					// Number of frames to roll.
	ParabolicEase ease;										// Ease in/out function.
} TMoveAlongWaypointPathInfo;

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
typedef struct 
{
	Int			numFrames;						///< Number of frames to rotate.
	Int			curFrame;							///< Current frame.
	Int			startTimeMultiplier;
	Int			endTimeMultiplier;
	Int			numHoldFrames;				///< Number of frames to hold the camera before finishing the movement
	ParabolicEase ease;
	Bool		trackObject;					///< Are we tracking an object or just rotating?
	struct Target {
		ObjectID targetObjectID;			///< Target if we are tracking an object instead of just rotating
		Coord3D	targetObjectPos;			///< Target's position (so we can stay looking at that spot if he dies)
	};
	struct Angle {
		Real startAngle;
		Real endAngle;
	};
	union {
		Target target;
		Angle angle;
	};
} TRotateCameraInfo;

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
typedef struct 
{
	Int			numFrames;						///< Number of frames to pitch.
	Int			curFrame;							///< Current frame.
	Real		angle;
	Real		startPitch;
	Real		endPitch;
	Int			startTimeMultiplier;
	Int			endTimeMultiplier;
	ParabolicEase ease;
} TPitchCameraInfo;

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
typedef struct 
{
	Int			numFrames;						///< Number of frames to zoom.
	Int			curFrame;							///< Current frame.
	Real		startZoom;
	Real		endZoom;
	Int			startTimeMultiplier;
	Int			endTimeMultiplier;
	ParabolicEase ease;
} TZoomCameraInfo;

// ------------------------------------------------------------------------------------------------
/** W3DView implementation of the game view class.  This allows us to create
  * a "window" into the game world that can be sized and contains controls
	* for manipulating the camera */
// ------------------------------------------------------------------------------------------------
class W3DView : public View, public SubsystemInterface
{

public:
	W3DView();
	~W3DView();

	virtual void init( void );  ///< init/re-init the W3DView
	virtual void reset( void );
	virtual void drawView( void );  ///< draw this view
	virtual void updateView(void);	///<called once per frame to determine the final camera and object transforms

	virtual void draw( );  ///< draw this view
	void recordPostDraw( void );	///< the post draw over the world, recorded at the sync point for draw to replay
	/** LOGIC-THREAD.md phase 4: the camera of a picture drawn again while a tick runs on, built from what the
		* scroll moved; the lock, the scripted moves, the shake and the height settle wait for the next update. */
	void updateCameraBesideTick( void );
	/// how far the ground under the camera moved on the screen since recordPostDraw; 0 unless a
	/// picture drawn again beside the tick scrolled, for the world-anchored overlays recorded there
	ICoord2D overlayShift( void );
	virtual void update( );	///<called once per frame to determine the final camera and object transforms

	virtual Drawable *pickDrawable( const ICoord2D *screen, Bool forceAttack, PickType pickType );  ///< pick drawable given the screen pixel coords.  If force attack, picks bridges.
	virtual Bool pickRememberedStructure( const ICoord2D *screen, RememberedStructure *remembered );

	/// all drawables in the 2D screen region will call the 'callback'
	virtual Int iterateDrawablesInRegion( IRegion2D *screenRegion,
																Bool (*callback)( Drawable *draw, void *userData ),
																void *userData );

	virtual void setWidth( Int width );
	virtual void setHeight( Int height );
	virtual void setOrigin( Int x, Int y);			///< Sets location of top-left view corner on display 

	virtual void scrollBy( Coord2D *delta );  ///< Shift the view by the given delta

	virtual void forceRedraw();

	virtual void setAngle( Real angle );										///< Rotate the view around the up axis by the given angle
	virtual void setPitch( Real angle );											///< Rotate the view around the horizontal axis to the given angle
	virtual void setAngleAndPitchToDefault( void );							///< Set the view angle back to default 

	virtual void lookAt( const Coord3D *o );											///< Center the view on the given coordinate
	virtual void initHeightForMap( void );												///<  Init the camera height for the map at the current position.
	virtual void moveCameraTo(const Coord3D *o, Int miliseconds,  Int shutter, Bool orient, Real easeIn, Real easeOut);
	virtual void moveCameraAlongWaypointPath(Waypoint *pWay, Int frames, Int shutter, Bool orient, Real easeIn, Real easeOut);
	virtual Bool isCameraMovementFinished(void);
	virtual Bool isCameraMoving(void) { return m_doingMoveCameraOnWaypointPath || m_doingRotateCamera || m_doingPitchCamera || m_doingZoomCamera; }
	virtual Bool isCameraMotionBlurring(void);
	virtual Bool isCameraMovementAtWaypointAlongPath(void);
 	virtual void resetCamera(const Coord3D *location, Int frames, Real easeIn, Real easeOut);	///< Move camera to location, and reset to default angle & zoom.
 	virtual void rotateCamera(Real rotations, Int frames, Real easeIn, Real easeOut);					///< Rotate camera about current viewpoint.
	virtual void rotateCameraTowardObject(ObjectID id, Int milliseconds, Int holdMilliseconds, Real easeIn, Real easeOut);	///< Rotate camera to face an object, and hold on it
	virtual void rotateCameraTowardPosition(const Coord3D *pLoc, Int milliseconds, Real easeIn, Real easeOut, Bool reverseRotation);	///< Rotate camera to face a location.
	virtual void cameraModFreezeTime(void){ m_freezeTimeForCameraMovement = true;}					///< Freezes time during the next camera movement.
	virtual void cameraModFreezeAngle(void);												///< Freezes time during the next camera movement.
	virtual Bool isTimeFrozen(void){ LOGIC_CENSUS( CENSUS_CLIENT_READ ); return m_freezeTimeForCameraMovement;}					///< Freezes time during the next camera movement.
	virtual void cameraModFinalZoom(Real finalZoom, Real easeIn, Real easeOut);	///< Final zoom for current camera movement.
	virtual void cameraModRollingAverage(Int framesToAverage);			///< Number of frames to average movement for current camera movement.
	virtual void cameraModFinalTimeMultiplier(Int finalMultiplier); ///< Final time multiplier for current camera movement.
	virtual void cameraModFinalPitch(Real finalPitch, Real easeIn, Real easeOut);	///< Final pitch for current camera movement.
	virtual void cameraModLookToward(Coord3D *pLoc);								///< Sets a look at point during camera movement.
	virtual void cameraModFinalLookToward(Coord3D *pLoc);						///< Sets a look at point during camera movement.
	virtual void cameraModFinalMoveTo(Coord3D *pLoc);			///< Sets a final move to.
	// (gth) C&C3 animation controlled camera feature
	virtual void cameraEnableSlaveMode(const AsciiString & thingtemplateName, const AsciiString & boneName);
	virtual void cameraDisableSlaveMode(void);
	virtual void cameraEnableRealZoomMode(void); //WST 10.18.2002
	virtual void cameraDisableRealZoomMode(void);

	virtual	void Add_Camera_Shake(const Coord3D & position,float radius, float duration, float power); //WST 10.18.2002
	virtual Int	 getTimeMultiplier(void) {return m_timeMultiplier;};///< Get the time multiplier.
	virtual void setTimeMultiplier(Int multiple) {m_timeMultiplier = multiple;}; ///< Set the time multiplier.
	virtual void setDefaultView(Real pitch, Real angle, Real maxHeight);
	virtual void zoomCamera( Real finalZoom, Int milliseconds, Real easeIn, Real easeOut );
	virtual void pitchCamera( Real finalPitch, Int milliseconds, Real easeIn, Real easeOut );

	virtual void setHeightAboveGround(Real z);
	virtual void setZoom(Real z);
	virtual void setZoomToDefault( void );									///< Set zoom to default value
	virtual void setZoomToMax( void );												///< Set zoom as far out as the player may zoom by hand
	virtual void setZoomToHeight( Real heightAboveGround );				///< Frame the camera at this height above the terrain
	virtual Real getZoomForHeight( Real heightAboveGround );				///< the zoom setZoomToHeight would set, without setting it
	virtual void anchorZoomAt( const ICoord2D *pixel );

	virtual void setFieldOfView( Real angle );							///< Set the horizontal field of view angle

  virtual WorldToScreenReturn worldToScreenTriReturn( const Coord3D *w, ICoord2D *s );	///< Transform world coordinate "w" into screen coordinate "s"
	virtual Bool worldToScreenScaled( const Coord3D &world, Coord2D *pixel, Real *pixelsPerUnit );
	virtual void screenToWorld( const ICoord2D *s, Coord3D *w );	///< Transform screen coordinate "s" into world coordinate "w"
	virtual Bool screenToTerrain( const ICoord2D *screen, Coord3D *world );  ///< transform screen coord to a point on the 3D terrain
	virtual void screenToWorldAtZ( const ICoord2D *s, Coord3D *w, Real z );  ///< transform screen point to world point at the specified world Z value

	CameraClass *get3DCamera() const { return m_3DCamera; }
	
	virtual const Coord3D& get3DCameraPosition() const;

	virtual void setCameraLock(ObjectID id);
	virtual void setSnapMode( CameraLockType lockType, Real lockDist );

	/// Add an impulse force to shake the camera
	virtual void shake( const Coord3D *epicenter, CameraShakeType shakeType );

	virtual void addScreenDistortion( const Coord3D *epicenter, const ScreenDistortionInfo &info );

	virtual Real getFXPitch( void ) const { return m_FXPitch; }					///< returns the FX pitch angle
	/// the camera transform setCameraTransform builds, without moving the terrain's drawn window or
	/// telling the radar
	virtual void aimCamera( void );

	virtual Bool setViewFilterMode(enum FilterModes filterMode);			///< Turns on viewport special effect (black & white mode)
	virtual Bool setViewFilter(enum FilterTypes filter);			///< Turns on viewport special effect (black & white mode)
	virtual void setViewFilterPos(const Coord3D *pos);			///<  Passes a position to the special effect filter.
	virtual enum FilterModes getViewFilterMode(void) {return m_viewFilterMode;}			///< Turns on viewport special effect (black & white mode)
	virtual enum FilterTypes getViewFilterType(void) {return m_viewFilter;}			///< Turns on viewport special effect (black & white mode)
	virtual void setFadeParameters(Int fadeFrames, Int direction);
	virtual void set3DWireFrameMode(Bool enable);	///<enables custom wireframe rendering of 3D viewport

	Bool updateCameraMovements(void);
	/// a picture that stepped the scripted camera itself (W3DDisplay's script fast branch) skipped update():
	/// the next update starts the scripted clock afresh instead of paying that time again
	static void resyncScriptedClock(void);
	virtual void forceCameraConstraintRecalc(void) { m_scriptedConstraintValid = false; calcCameraConstraints(); }
	virtual void applyCameraConstraint( void );

	virtual void setGuardBandBias( const Coord2D *gb ) { m_guardBandBias.x = gb->x; m_guardBandBias.y = gb->y; }

	virtual void setFreeCamera( Bool on );
	virtual Bool isFreeCamera( void ) const { return m_freeCamera; }
	virtual void setFreeCameraPose( const Coord3D *eye, Real heading, Real tilt, Real roll = 0.0f );
	virtual void setFreeCameraScripted( Bool scripted ) { m_freeCameraScripted = scripted; }
	virtual void getFreeCameraPose( Coord3D *eye, Real *heading, Real *tilt ) const;
	virtual void setFreeCameraFov( Real angle );
	virtual Real getFreeCameraFov( void ) const;
	virtual void setFreeCameraRoll( Real roll );
	virtual Real getFreeCameraRoll( void ) const { return m_freeCameraRoll; }
	virtual void setFreeCameraKeys( UnsignedInt keys ) { m_freeCameraKeys = keys; }
	virtual void setOpeningFlight( Real distance, Real steepness, Real turn, Real roll, const Coord3D &target, Real aim );
	virtual void setFilterTear( Int look, Int picture );


private:
		friend struct CinematicCameraTestAccess;
		Bool m_cinematicCameraSmooth; // automatic eligibility captured by the ordinary client update
		Bool m_cinematicCameraPoseValid;
		Bool m_cinematicCameraExtraPictures;
		UnsignedInt m_cinematicCameraClockTime;
		Real m_cinematicCameraClockPhase, m_cinematicCameraClockRate;
		Real m_cinematicCameraZoom, m_cinematicCameraAngle, m_cinematicCameraPitch;
		CinematicCameraProgress m_cinematicZoomProgress, m_cinematicAngleProgress, m_cinematicPitchProgress;
		void invalidateCinematicCameraPose();
		void captureCinematicCameraEligibility(const CinematicAnimationClockMode &mode);
		Bool updateCinematicCameraPose(Real phase, Bool movesAllowed, Bool eligible);
		Bool advanceCinematicCameraPicture(UnsignedInt now);
		Real cameraPresentationPitch() const;
		enum CameraTransformSource { CAMERA_AUTHORITATIVE_POSE, CAMERA_PRESENTED_POSE, CAMERA_PRESENTED_BESIDE_TICK };
		void aimCamera(CameraTransformSource source);
		Vector3 aimOpening( const Vector3 &ownLook ) const;
		void flyOpening( Matrix3D *cameraTransform ) const;
	W3DDrawableUpdate m_drawableUpdate;
	Bool drawsDrawables( void );

	Real m_openingDistance, m_openingSteepness, m_openingTurn, m_openingRoll, m_openingAim;	///< View::setOpeningFlight
	Vector3 m_openingTarget;

	Bool m_freeCamera;															///< the console's freecam has the view
	Vector3 m_freeCameraEye;
	Real m_freeCameraHeading;												///< radians, 0 looks along +x
	Real m_freeCameraTilt;													///< radians, 0 is level, up positive
	Real m_freeCameraRoll;													///< radians, positive drops the right side of the picture
	Real m_freeCameraFov;														///< radians, horizontal; 0 is the player's lens
	Bool m_freeCameraScripted;											///< a shot list flies it; keys and mouse do nothing
	UnsignedInt m_freeCameraKeys;										///< View::FreeCameraKeys held
	UnsignedInt m_freeCameraLastStep;								///< Clock_Milliseconds of the last flight step
	ICoord2D m_freeCameraMouse;											///< where the pointer was left after the last step
	Bool m_freeCameraMouseValid;
	Bool m_freeCameraLooking;												///< the mouse turns the view and its pointer is hidden
	ICoord2D m_freeCameraPointer;										///< where the pointer was when it began to, put back there after
	Vector3 m_freeCameraVelocity;										///< world units a second, eased toward what the keys ask
	void stepFreeCamera( void );										///< fly and turn by what the keys and the mouse did since the last step
	void setFreeCameraTransform( void );						///< the freecam's view, clip planes out to the far corner of the map

	CameraClass *m_3DCamera;												///< camera representation for 3D scene
	CameraClass *m_2DCamera;												///< camera for UI overlayed on top of 3D scene
	enum FilterModes m_viewFilterMode;
	enum FilterTypes m_viewFilter;
	Bool m_isWireFrameEnabled;
	Bool m_nextWireFrameEnabled;											///< used to delay wireframe changes by 1 frame (needed for transitions).


	Coord2D m_shakeOffset;													///< the offset to add to the camera position
	Real m_shakeAngleCos;														///< the cosine of the orientation of the oscillation
	Real m_shakeAngleSin;														///< the sine of the orientation of the oscillation
	Real m_shakeIntensity;													///< the intensity of the oscillation
	Bool m_shakeKick;																///< a nuke's or a falling building's: settles at the hard rate
	Vector3 m_shakerAngles;													//WST 11/12/2002 new multiple instance camera shaker system

	enum { MAX_SCREEN_DISTORTIONS = 4 };						///< the post chain's warp limit
	enum { MAX_BLASTS_KEPT = 16 };									///< blasts aged at once, in the picture or out of it
	struct ScreenDistortion
	{
		Coord3D m_epicenter;
		UnsignedInt m_startFrame;											///< client frame the blast went off on
		ScreenDistortionInfo m_info;
	};
	ScreenDistortion m_distortions[MAX_BLASTS_KEPT];
	Int m_distortionCount;
	void updateScreenDistortions( void );						///< age the blasts and hand the live ones to the post chain in screen terms

	TRotateCameraInfo	m_rcInfo;
	Bool		m_doingRotateCamera;										///< True if we are doing a camera rotate.

	TPitchCameraInfo m_pcInfo;
	Bool m_doingPitchCamera;
	TZoomCameraInfo m_zcInfo;
	Bool m_doingZoomCamera;
	
	Bool m_doingScriptedCameraLock;									///< True if we are following a unit via script

	Real		m_FXPitch;															///< Camera effects pitch.  0 = flat, infinite = look down, 1 = normal.

	TMoveAlongWaypointPathInfo m_mcwpInfo;					///< Move camera along waypoint path info.
	Bool	m_doingMoveCameraOnWaypointPath;				///< If true, moving camera along waypoint path.
	Bool	m_CameraArrivedAtWaypointOnPathFlag;

	Bool		m_freezeTimeForCameraMovement;
	Int			m_timeMultiplier;												///< Time speedup multiplier.

	// screenToTerrain's last ground hit, keyed by the pick ray it cast, the logic frame it was cast on
	// and the drawn ground's revision.  The ray carries every camera, viewport and origin change, the
	// frame every change logic makes to bridges, the revision every change to what Cast_Ray reads.
	Bool		m_lastPickValid;
	UnsignedInt	m_lastPickFrame;
	UnsignedInt	m_lastPickGround;
	Vector3	m_lastPickRayStart;
	Vector3	m_lastPickRayEnd;
	Coord3D	m_lastPickWorld;

	Coord3D m_cameraOffset;													///< offset for camera from view center
	Coord3D m_previousLookAtPosition;													///< offset for camera from view center
	Coord2D m_scrollAmount;													///< scroll speed
	CameraScrollClock m_scrollClock;	///< elapsed render time, also sampled while idle
	Real m_scrollAmountCutoff;											///< scroll speed at which we do not adjust height
	Real m_scrollWheelHeight;												///< height the wheel asked for during a scroll that the zoom has not eased through yet

	Real m_groundLevel;															///< height of ground.
	
	Region2D m_cameraConstraint;										///< m_pos should be constrained to be within this area
	Bool m_cameraConstraintValid;										///< if f, recalc cam constraints
	IRegion2D m_cameraConstraintOpen;								///< the open view (screen less interface) the constraint was built for
	Region2D m_scriptedConstraint;									///< where scripted moves took the camera, kept across rebuilds retail never made
	Bool m_scriptedConstraintValid;									///< if f, no scripted move has widened the constraint since retail would have dropped it
	void widenCameraConstraintForScript( const Coord3D &pos );	///< let a scripted move's position stand
	Bool m_recalcCamera;														///< if t, rebuild the camera transform in the next render update
	Bool m_isometricApplied;												///< the camera was last built isometric; the option differing rebuilds it

	Bool m_zoomAnchorValid;													///< a wheel zoom is holding the ground under the cursor
	ICoord2D m_zoomAnchorPixel;											///< the pixel the wheel was spun over
	Coord3D m_zoomAnchorWorld;											///< the ground that has to stay under it
	Real m_zoomAnchorTerrainHeight;									///< the ground height the zoom settles against while it is held
	void holdZoomAnchor( Bool zoomMoved );					///< move the camera so the anchored ground is back under its pixel

	Bool isDoingScriptedCamera( void ) const;				///< True while any scripted camera movement owns the view
	void stopDoingScriptedCamera( void );						///< Hand the view back to the user, whatever the script was doing
	void setCameraTransform( void );								///< set the transform matrix of m_3DCamera, based on m_pos & m_angle
	Bool wantsIsometric( void ) const;							///< the option is on and no cinematic has the camera
	void buildCameraTransform( Matrix3D *transform, CameraTransformSource source = CAMERA_PRESENTED_POSE ) ;			///< calculate (but do not set) the transform matrix of m_3DCamera, based on m_pos & m_angle
	void calcCameraConstraints() ;			///< recalc m_cameraConstraint
	void moveAlongWaypointPath(Int milliseconds); ///< Move camera along path.
	void getPickRay(const ICoord2D *screen, Vector3 *rayStart, Vector3 *rayEnd);	///<returns a line segment (ray) originating at the given screen position
	const DrawableInfo *pickRenderObject( const ICoord2D *screen, Bool forceAttack, PickType pickType );	///< what the first render object under the pixel belongs to
	void setupWaypointPath(Bool orient);					///< Calculates distances & angles for moving along a waypoint path.
	void rotateCameraOneFrame(void);							///< Do one frame of a rotate camera movement.
	void zoomCameraOneFrame(void);							///< Do one frame of a zoom camera movement.
	void pitchCameraOneFrame(void);							///< Do one frame of a pitch camera movement.
	void getAxisAlignedViewRegion(Region3D &axisAlignedRegion);	///< Find 3D Region enclosing all possible drawables.
	void calcDeltaScroll(Coord2D &screenDelta);

	// (gth) C&C3 animation controlled camera feature
	Bool				m_isCameraSlaved;
	Bool				m_useRealZoomCam;
	AsciiString		m_cameraSlaveObjectName;
	AsciiString		m_cameraSlaveObjectBoneName;

	Display::DrawCalls m_postDraw;	///< recordPostDraw's calls, replayed by draw
	Coord3D m_postDrawAnchor = { 0, 0, 0 };		///< the ground under the camera when recordPostDraw ran
	ICoord2D m_postDrawAnchorAt = { 0, 0 };		///< where m_postDrawAnchor was on the screen then
	Bool m_postDrawAnchorProjected = FALSE;		///< m_postDrawAnchorAt holds a projection, not WTS_INVALID's zero
	Drawable *m_cameraLockDrawForDraw = NULL;	///< the camera lock's drawable, looked up by recordPostDraw for a filtered draw
};  // end class W3DView

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern Real TheW3DFrameLengthInMsec;	// one logic tick in milliseconds, MSEC_PER_LOGICFRAME_REAL; a Real, since 1000/30 is no whole number

#endif  // end __W3DVIEW_H_
