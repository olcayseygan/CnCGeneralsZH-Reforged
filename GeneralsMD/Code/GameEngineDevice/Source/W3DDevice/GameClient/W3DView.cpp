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

// FILE: W3DView.cpp //////////////////////////////////////////////////////////////////////////////
//
// W3D implementation of the game view class.  This view allows us to have
// a "window" into the game world that can change its width, height as 
// well as camera positioning controls
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////////////////////////
#include "Platform/RenderPost.h"
#include <stdlib.h>
#include "Lib/Clock.h"
#if defined(_WIN32)
#include <windows.h>
#endif

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/BuildAssistant.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/Radar.h"
#include "Common/Module.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingSort.h"
#include "Common/PerfTimer.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"

#include "GameClient/Color.h"
#include "GameClient/CameraBoundary.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/SecondDawn.h"
#include "Common/OptionsCatalog.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/CinemaDirector.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameConsole.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/PhotoMode.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Line2D.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/Shell.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"

#include "GameLogic/AI.h"			///< For AI debug (yes, I'm cheating for now)
#include "GameLogic/AIPathfind.h"			///< For AI debug (yes, I'm cheating for now)
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"									///< @todo This should be TerrainVisual (client side)
#include "Common/AudioEventInfo.h"

#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "W3DDevice/GameClient/W3DSmoothMotion.h"
#include "d3dx9math.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"

#include "WW3D2/dx8renderer.h"
#include "WW3D2/light.h"
#include "WW3D2/camera.h"
#include "WW3D2/coltype.h"
#include "WW3D2/predlod.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/dx11runtime.h"
#if defined(_WIN32)
#include "dx11post.h"	//DX11Post_Set_Warps; the library is not built off Windows
#endif

#include "W3DDevice/GameClient/camerashakesystem.h"

#if defined(_WIN32)
#include "WinMain.h"  /** @todo Remove this, it's only here because we
													are using timeGetTime, but we can remove that
													when we have our own timer */
#endif
#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif



// one logic frame; GameClient::init sets it
Real TheW3DFrameLengthInMsec = MSEC_PER_LOGICFRAME_REAL;
// The camera's steppers - the smoothing, the scripted moves counted in steps, the scroll - were tuned for
// one step a retail logic frame and step on that cadence whatever the logic rate is.
static const Int CAMERA_STEP_MSEC = 1000/RETAIL_LOGICFRAMES_PER_SECOND;
static const Real DRAWABLE_OVERSCAN = 75.0f;  ///< 3D world coords of how much to overscan in the 3D screen region

/* A tick flushed after rendering can replace model poses with raw logic transforms. Recompose that
	 new client state even when pause has frozen W3D's animation clock, retaining instance rocking and
	 aircraft physics. Later -recordfps pictures still leave the models to smooth motion. */
Bool W3DView::drawsDrawables( void )
{
	return m_drawableUpdate.needsUpdate(TheGameClient->getFrame(), WW3D::Get_Frame_Time() != 0,
		GameEngine_videoPicture());
}

/* The camera's own clock: the wall clock, and while a -video range records the time of the picture
	 being drawn, which is what the footage shows however long the picture took to draw and save.  A
	 scripted pan that freezes the logic keeps the wall clock: the picture's time stands still with the
	 logic, and W3DDisplay::draw loops until the pan is done.  A skipped scene (Space, CutsceneSkip_start)
	 runs its logic as fast as the machine goes, so its camera keeps the logic's time too and lands with
	 the script that waits for it. */
static Bool onPictureClock( View *view )
{
	return ( GameEngine_isVideoFrame() || CutsceneSkip_active() )
		&& !( view->isTimeFrozen() && !view->isCameraMovementFinished() );
}

static UnsignedInt cameraClockMilliseconds( View *view )
{
	return onPictureClock( view ) ? GameEngine_pictureMilliseconds() : Clock_Milliseconds();
}

// set by a picture that stepped the scripted camera without update() (resyncScriptedClock), taken by update()
static Bool s_resyncScriptedClock = FALSE;

void W3DView::resyncScriptedClock( void )
{
	s_resyncScriptedClock = TRUE;
}






//=================================================================================================
inline Real minf(Real a, Real b) { if (a < b) return a; else return b; }
inline Real maxf(Real a, Real b) { if (a > b) return a; else return b; }

//-------------------------------------------------------------------------------------------------
// Normalizes angle to +- PI.
//-------------------------------------------------------------------------------------------------
static void normAngle(Real &angle)
{
	if (angle < -10*PI) {
		angle = 0;
	}
	if (angle > 10*PI) {
		angle = 0;
	}
	while (angle < -PI) {
		angle += 2*PI;
	}
	while (angle > PI) {
		angle -= 2*PI;
	}
}

#define TERRAIN_SAMPLE_SIZE 40.0f
/* What W3DTerrainLogic::getGroundHeight answers, asked of the terrain object directly: the camera of a
	 picture drawn beside a tick (LOGIC-THREAD.md phase 4) builds inside the overlap window, where the
	 object reads the drawn map, and the logic accessor would count it as a read of logic's heights. */
static Real cameraGroundHeight(Real x, Real y)
{
	return TheTerrainRenderObject ? TheTerrainRenderObject->getHeightMapHeight(x, y, NULL) : 0.0f;
}

static Real getHeightAroundPos(Real x, Real y)
{
	// terrain height + desired height offset == cameraOffset * actual zoom
	Real terrainHeight = cameraGroundHeight(x, y);

	// find best approximation of max terrain height we can see
	Real terrainHeightMax = terrainHeight;
	terrainHeightMax = max(terrainHeightMax, cameraGroundHeight(x+TERRAIN_SAMPLE_SIZE, y-TERRAIN_SAMPLE_SIZE));
	terrainHeightMax = max(terrainHeightMax, cameraGroundHeight(x-TERRAIN_SAMPLE_SIZE, y-TERRAIN_SAMPLE_SIZE));
	terrainHeightMax = max(terrainHeightMax, cameraGroundHeight(x+TERRAIN_SAMPLE_SIZE, y+TERRAIN_SAMPLE_SIZE));
	terrainHeightMax = max(terrainHeightMax, cameraGroundHeight(x-TERRAIN_SAMPLE_SIZE, y+TERRAIN_SAMPLE_SIZE));

	return terrainHeightMax;
}

//-------------------------------------------------------------------------------------------------
/** A scripted pitch above 1 slides the eye in over its target since Zero Hour.  Generals kept the eye
	* and tilted it down, and its missions place their shots by that: at GLA 6's pitch of 2 the slide
	* puts the eye at half its distance from the target. */
//-------------------------------------------------------------------------------------------------
static Bool pitchSlidesEye( Real fxPitch )
{
	const Campaign *campaign = TheCampaignManager ? TheCampaignManager->getCurrentCampaign() : NULL;
	return fxPitch > 1.0f && ( campaign == NULL || !campaign->m_name.startsWithNoCase( "GEN_" ) );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DView::W3DView()
{
	m_cinematicCameraSmooth = false;
	invalidateCinematicCameraPose();
	
	m_3DCamera = NULL;
	m_2DCamera = NULL;
	m_groundLevel = 10.0;
	m_cameraOffset.z = TheGlobalData->m_cameraHeight;
	m_cameraOffset.y = -(m_cameraOffset.z / tan(TheGlobalData->m_cameraPitch * (PI / 180.0)));
	m_cameraOffset.x = -(m_cameraOffset.y * tan(TheGlobalData->m_cameraYaw * (PI / 180.0)));

	m_viewFilterMode = FM_VIEW_DEFAULT;
	m_viewFilter = FT_VIEW_DEFAULT;
	m_isWireFrameEnabled = m_nextWireFrameEnabled = FALSE;
	m_shakeOffset.x = 0.0f;
	m_shakeOffset.y = 0.0f;
	m_shakeIntensity = 0.0f;
	m_shakeKick = FALSE;
	m_FXPitch = 1.0f;
	m_freezeTimeForCameraMovement = false;
	m_lastPickValid = false;
	m_lastPickFrame = 0;
	m_lastPickGround = 0;
	m_lastPickWorld.zero();
	// Scripted pans may expand this region even while map constraints are disabled.
	m_cameraConstraint.lo.x = m_cameraConstraint.lo.y = 0.0f;
	m_cameraConstraint.hi.x = m_cameraConstraint.hi.y = 0.0f;
	m_cameraConstraintValid = false;
	m_cameraConstraintOpen.lo.x = m_cameraConstraintOpen.lo.y = m_cameraConstraintOpen.hi.x = m_cameraConstraintOpen.hi.y = 0;
	m_scriptedConstraint = m_cameraConstraint;
	m_scriptedConstraintValid = false;

	//Enhancements from CNC3 WST 4/15/2003. JSC Integrated 5/20/03.
	m_CameraArrivedAtWaypointOnPathFlag = false;	// Scripts for polling camera reached targets
	m_isCameraSlaved = false;						// This is for 3DSMax camera playback
	m_useRealZoomCam = false;						// true;	//WST 10/18/2002
	m_shakerAngles.X =0.0f;							// Proper camera shake generator & sources
	m_shakerAngles.Y =0.0f;
	m_shakerAngles.Z =0.0f;
	m_distortionCount = 0;

	m_recalcCamera = false;
	m_isometricApplied = false;
	m_zoomAnchorValid = false;
	m_zoomAnchorTerrainHeight = 0.0f;
	m_scrollWheelHeight = 0.0f;

	m_openingDistance = 1.0f;
	m_openingSteepness = 0.0f;
	m_openingTurn = 0.0f;
	m_openingRoll = 0.0f;
	m_openingAim = 0.0f;
	m_openingTarget.Set( 0.0f, 0.0f, 0.0f );

	m_freeCamera = FALSE;
	m_freeCameraEye.Set( 0.0f, 0.0f, 0.0f );
	m_freeCameraHeading = 0.0f;
	m_freeCameraTilt = 0.0f;
	m_freeCameraRoll = 0.0f;
	m_freeCameraFov = 0.0f;
	m_freeCameraScripted = FALSE;
	m_freeCameraKeys = 0;
	m_freeCameraLastStep = 0;
	m_freeCameraMouse.x = m_freeCameraMouse.y = 0;
	m_freeCameraMouseValid = FALSE;
	m_freeCameraLooking = FALSE;
	m_freeCameraPointer.x = m_freeCameraPointer.y = 0;
	m_freeCameraVelocity.Set( 0.0f, 0.0f, 0.0f );

}  // end W3DView

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DView::~W3DView()
{

	CameraShakerSystem.Reset();
	REF_PTR_RELEASE( m_2DCamera );
	REF_PTR_RELEASE( m_3DCamera );

}  // end ~W3DView

//-------------------------------------------------------------------------------------------------
/** Sets the height of the viewport, while maintaining original camera perspective. */
//-------------------------------------------------------------------------------------------------
void W3DView::setHeight(Int height)
{
	// extend View functionality
	View::setHeight(height);

	// the visible area just changed shape - showing or hiding the control bar comes through here
	m_cameraConstraintValid = false;

	Vector2 vMin,vMax;
	m_3DCamera->Set_Aspect_Ratio((Real)getWidth()/(Real)height);
 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMax.Y=(Real)(m_originY+height)/(Real)TheDisplay->getHeight();
 	m_3DCamera->Set_Viewport(vMin,vMax);
}

//-------------------------------------------------------------------------------------------------
// The horizontal field of view the perspective camera has at this view width; see setWidth.
static Real perspectiveHorizontalFov( Int viewWidth )
{
	return (Real)viewWidth / (Real)TheDisplay->getWidth()
		* ViewHorizontalFovForScreen( TheDisplay->getWidth(), TheDisplay->getHeight() );
}

//-------------------------------------------------------------------------------------------------
// The world direction through a point of the camera's screen, -1 to 1 on both axes.  Un_Project
// hands back the camera position plus this, and taking the position off again is what every
// caller did.  15000 units out, where the isometric camera stands, a float keeps two decimals of
// that position, and a direction one pixel wide came back rounded to ten pixels.
static Vector3 viewDirectionThrough( const CameraClass& camera, Real logicalX, Real logicalY )
{
	Vector2 planeMin, planeMax;
	camera.Get_View_Plane( planeMin, planeMax );
	const Vector3 onViewPlane( planeMin.X + ( planeMax.X - planeMin.X ) * ( logicalX + 1.0f ) * 0.5f,
		planeMin.Y + ( planeMax.Y - planeMin.Y ) * ( logicalY + 1.0f ) * 0.5f, -1.0f );
	Vector3 direction;
	Matrix3D::Rotate_Vector( camera.Get_Transform(), onViewPlane, &direction );
	direction.Normalize();
	return direction;
}

//-------------------------------------------------------------------------------------------------
// How far the drawn terrain, border ring included, reaches from an eye: its box's furthest corner.
// The box's top is the ground's, so a far plane set by it gets this much more for whatever stands
// on the edge or flies beyond it.
static const Real TERRAIN_REACH_MARGIN = 1000.0f;
static Real drawnTerrainReach( const Vector3& eye, Real *lowestGround )
{
	Region3D extent;
	TheTerrainRenderObject->getDrawnExtent( &extent );
	Real farthest = 0.0f;
	for (Int corner = 0; corner < 8; ++corner)
	{
		const Vector3 at( (corner & 1) ? extent.hi.x : extent.lo.x, (corner & 2) ? extent.hi.y : extent.lo.y,
			(corner & 4) ? extent.hi.z : extent.lo.z );
		farthest = WWMath::Max( farthest, (at - eye).Length() );
	}
	*lowestGround = extent.lo.z;
	return farthest;
}

//-------------------------------------------------------------------------------------------------
// The depth along the camera's sight of the furthest ground its frame can show.  Over flat ground
// the deepest point under a rectangle of screen is under a corner, and ground higher than the
// lowest is met nearer, so it is where the corner rays meet the lowest drawn ground.  A corner
// that looks over the horizon, or meets that ground past the terrain's reach, can see the whole
// terrain, and a distance is never less than a depth.  0 with no map loaded (the shell).
static Real frameGroundDepth( const CameraClass& camera )
{
	if (TheTerrainRenderObject == NULL || TheTerrainRenderObject->getMap() == NULL)
		return 0.0f;
	const Vector3 eye = camera.Get_Position();
	Real lowest;
	const Real reach = drawnTerrainReach( eye, &lowest );
	const Vector3 sight = -camera.Get_Transform().Get_Z_Vector();
	const Real drop = eye.Z - lowest;
	Real deepest = 0.0f;
	for (Int corner = 0; corner < 4; ++corner)
	{
		const Vector3 ray = viewDirectionThrough( camera, (corner & 1) ? 1.0f : -1.0f, (corner & 2) ? 1.0f : -1.0f );
		const Real down = -ray.Z;
		if (down > 0.0f && drop < reach * down)
			deepest = WWMath::Max( deepest, drop / down * Vector3::Dot_Product( ray, sight ) + MAP_XY_FACTOR );
		else
			return reach + TERRAIN_REACH_MARGIN;
	}
	return deepest;
}

//-------------------------------------------------------------------------------------------------
/** Sets the width of the viewport, while maintaining original camera perspective. */
//-------------------------------------------------------------------------------------------------
void W3DView::setWidth(Int width)
{
	// extend View functionality
	View::setWidth(width);

	Vector2 vMin,vMax;
	m_3DCamera->Set_Aspect_Ratio((Real)width/(Real)getHeight());
 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMax.X=(Real)(m_originX+width)/(Real)TheDisplay->getWidth();
 	m_3DCamera->Set_Viewport(vMin,vMax);

	//we want to maintain the same scale, so we'll need to adjust the fov.
	//default W3D fov for full-screen is 50 degrees, and a view narrower than the
	//display gets that same angle scaled down by its share of the width, so the
	//world keeps the same size per pixel however much of the screen it owns.
	//
	//What the whole screen covers is ViewHorizontalFovForScreen's business: 50
	//degrees up to 16:9, and past that the cone opens sideways instead of the
	//vertical one closing.  Retail's flat 50 pins the world scale to the screen's
	//width, which on a 32:9 monitor is a 2.7x zoom over the same camera at 16:9 -
	//the two screenshots do not overlay at any scale.  A previous attempt at this
	//pinned the vertical cone to 4:3 and was reverted for opening the map's own
	//edges; 16:9 is the shape the game is played at, so nothing below it moves,
	//and the terrain is drawn whole - what the wider view reaches is the map
	//boundary, not black.
	m_3DCamera->Set_View_Plane(perspectiveHorizontalFov(width),-1);
	// the isometric camera narrows the cone again in setCameraTransform
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Sets location of top-left view corner on display */
//-------------------------------------------------------------------------------------------------
void W3DView::setOrigin( Int x, Int y)
{
	// extend View functionality
	View::setOrigin(x,y);

	Vector2 vMin,vMax;

 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMin.X=(Real)x/(Real)TheDisplay->getWidth();
	vMin.Y=(Real)y/(Real)TheDisplay->getHeight();
 	m_3DCamera->Set_Viewport(vMin,vMax);

	// bottom-right border was also moved my this call, so force an update of extents.
	setWidth(m_width);
	setHeight(m_height);
}

//-------------------------------------------------------------------------------------------------
/** @todo This is inefficient. We should construct the matrix directly using vectors. */
//-------------------------------------------------------------------------------------------------
#define MIN_CAPPED_ZOOM (0.5f) //WST 10.19.2002. JSC integrated 5/20/03.
// how far past the map's default max camera height the player may zoom out by hand.
// only the manual zoom limit is stretched - the default/scripted views still use
// m_maxHeightAboveGround, so a map still opens framed the way its author meant it to.
// 2.9 puts the ceiling at 899 over GameData.ini's MaxCameraHeight of 310; it was 3.2 (992).
// The wheel keeps EA's 10 unit step (View.cpp).
#define ZOOM_OUT_LIMIT_FACTOR (2.9f)
void W3DView::buildCameraTransform( Matrix3D *transform, CameraTransformSource source )
{
	Vector3 sourcePos, targetPos;

	Real groundLevel = m_groundLevel; // 93.0f; 

	const Bool presented = source != CAMERA_AUTHORITATIVE_POSE && m_cinematicCameraPoseValid;
	Real zoom = presented ? m_cinematicCameraZoom : getZoom();
	Real angle = presented ? m_cinematicCameraAngle : getAngle();
	Real pitch = getPitch();
	Real fxPitch = presented ? m_cinematicCameraPitch : m_FXPitch;
	Coord3D pos = *getPosition();

	// add in the camera shake, if any
	pos.x += m_shakeOffset.x;
	pos.y += m_shakeOffset.y;

	if (TheGlobalData->m_useCameraConstraints && m_cameraConstraintValid)
	{
		pos = constrainCameraPosition(pos, m_cameraConstraint);
	}

	// set position of camera itself
	if (m_useRealZoomCam) //WST 10/10/2002 Real Zoom using FOV
	{
		sourcePos.X = m_cameraOffset.x;
		sourcePos.Y = m_cameraOffset.y;
		sourcePos.Z = m_cameraOffset.z;
		Real capped_zoom = zoom;
		if (capped_zoom > 1.0f)
		{
			capped_zoom= 1.0f;
		}
		if (capped_zoom < MIN_CAPPED_ZOOM)
		{
			capped_zoom = MIN_CAPPED_ZOOM;
		}
		m_FOV = 50.0f * PI/180.0f * capped_zoom * capped_zoom;
	}
	else
	{
		sourcePos.X = m_cameraOffset.x*zoom;
		sourcePos.Y = m_cameraOffset.y*zoom;
		sourcePos.Z = m_cameraOffset.z*zoom;
	}

#ifdef NOT_IN_USE
	if (TheGlobalData->m_isOffsetCameraZ && TheTerrainLogic)
	{
		sourcePos.Z += TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		if (m_prevSourcePosZ != SOURCEPOS_INVALID)
		{
			const Real MAX_SPZ_VARIATION = 0.05f;
			Real spzMin = m_prevSourcePosZ*(1.0-MAX_SPZ_VARIATION);
			Real spzMax			Coord3D center;
 = m_prevSourcePosZ*(1.0+MAX_SPZ_VARIATION);
			if (sourcePos.Z < spzMin) sourcePos.Z = spzMin;
			if (sourcePos.Z > spzMax) sourcePos.Z = spzMax;
		}
		m_prevSourcePosZ = sourcePos.Z;
	}
#endif

	// camera looking at origin
	targetPos.X = 0;
	targetPos.Y = 0;
	targetPos.Z = 0;


	Real factor = 1.0 - (groundLevel/sourcePos.Z );

	// construct a matrix to rotate around the up vector by the given angle
	Matrix3D angleTransform( Vector3( 0.0f, 0.0f, 1.0f ), angle );

	// construct a matrix to rotate around the horizontal vector by the given angle
	Matrix3D pitchTransform( Vector3( 1.0f, 0.0f, 0.0f ), pitch );

	// rotate camera position (pitch, then angle)
#ifdef ALLOW_TEMPORARIES
	sourcePos = pitchTransform * sourcePos;
	sourcePos = angleTransform * sourcePos;
#else
	pitchTransform.mulVector3(sourcePos);
	angleTransform.mulVector3(sourcePos);
#endif
	sourcePos *= factor;

	// translate to current XY position
	sourcePos.X += pos.x;
	sourcePos.Y += pos.y;
	sourcePos.Z += groundLevel;
	
	targetPos.X += pos.x;
	targetPos.Y += pos.y;
	targetPos.Z += groundLevel;

	// do m_FXPitch adjustment.
	//WST Real height = sourcePos.Z - targetPos.Z;
	//WST height *= m_FXPitch;
	//WST targetPos.Z = sourcePos.Z - height;


	// The following code moves camera down and pitch up when player zooms in.
	// Use scripts to switch to useRealZoomCam
	if (m_useRealZoomCam)
	{	
		Real pitch_adjust = 1.0f;

		if (!TheDisplay->isLetterBoxed())
		{
			Real capped_zoom = zoom;
			if (capped_zoom > 1.0f)
			{
				 capped_zoom= 1.0f;
			}
			if (capped_zoom < MIN_CAPPED_ZOOM)
			{
				capped_zoom = MIN_CAPPED_ZOOM;
			}
			sourcePos.Z = sourcePos.Z * ( 0.5f + capped_zoom * 0.5f); // move camera down physically
			pitch_adjust = capped_zoom;	// adjust camera to pitch up
		}
		m_FXPitch = 1.0f * (0.25f + pitch_adjust*0.75f);
	}


	if (m_useRealZoomCam) fxPitch = m_FXPitch; // this legacy mode computes its own pitch above
	// do fxPitch adjustment
	if (m_useRealZoomCam)
	{
		sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / fxPitch);
		sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / fxPitch);
	}
	else
	{
		if (!pitchSlidesEye( fxPitch ))
		{
			Real height = sourcePos.Z - targetPos.Z;
			height *= fxPitch;
			targetPos.Z = sourcePos.Z - height;
		}
		else
		{
			sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / fxPitch);
			sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / fxPitch);
		}
	}

	// Keep the eye above the ground.  Zoomed right in on a slope, or pitched up, the camera ends up
	// inside the hill it is looking over and the near plane cuts the world open.  Lift both the eye
	// and what it is looking at by the same amount, so the shot is the same shot, just above the
	// dirt.  The height is sampled around the point rather than at it, so a bumpy slope does not
	// make the camera jitter.
	if( TheTerrainLogic )		// the view is built once before the terrain exists
	{
		const Real minAcceptableCameraHeight = getHeightAroundPos( sourcePos.X, sourcePos.Y ) + MAP_XY_FACTOR;
		if( sourcePos.Z < minAcceptableCameraHeight )
		{
			const Real repositionZ = minAcceptableCameraHeight - sourcePos.Z;
			sourcePos.Z += repositionZ;
			targetPos.Z += repositionZ;
		}
	}

	//m_3DCamera->Set_View_Plane(DEG_TO_RADF(50.0f));
	//DEBUG_LOG(("zoom %f, SourceZ %f, posZ %f, groundLevel %f CamOffZ %f\n",
	//			zoom, sourcePos.Z, pos.z, groundLevel,m_cameraOffset.z));

	// build new camera transform
	transform->Make_Identity();
	transform->Look_At( sourcePos, targetPos, 0 );

	// Extra pictures reuse the sampled shake instead of integrating it beside the logic tick.
	if (source != CAMERA_PRESENTED_BESIDE_TICK)
	{
		//WST 11/12/2002 New camera shaker system
		// This runs once per render frame (and again on every scrollBy), not once per 30Hz
		// tick, so step the shaker by real elapsed time to keep shakes framerate-independent.
		static UnsignedInt prevShakeTime = cameraClockMilliseconds( this );
		UnsignedInt nowShakeTime = cameraClockMilliseconds( this );
		Real shakeDt = (nowShakeTime - prevShakeTime) * 0.001f;
		prevShakeTime = nowShakeTime;
		if (shakeDt > 1.0f/30.0f)
			shakeDt = 1.0f/30.0f;
		CameraShakerSystem.Timestep(shakeDt);
		CameraShakerSystem.Update_Camera_Shaker(sourcePos, &m_shakerAngles);
	}
	transform->Rotate_X(m_shakerAngles.X);
	transform->Rotate_Y(m_shakerAngles.Y);
	transform->Rotate_Z(m_shakerAngles.Z);

	//if (m_shakerAngles.X >= 0.0f)
	//{
	//	DEBUG_LOG(("m_shakerAngles %f, %f, %f\n", m_shakerAngles.X, m_shakerAngles.Y, m_shakerAngles.Z));
	//}

	// (gth) check if the camera is being controlled by an animation
	if (m_isCameraSlaved) {
		// find object named m_cameraSlaveObjectName
		Object * obj = TheScriptEngine->getUnitNamed(m_cameraSlaveObjectName);
		
		if (obj != NULL) {
			// dig out the drawable
			Drawable * draw = obj->getDrawable();
			if (draw != NULL) {

				// dig out the first draw module with an ObjectDrawInterface
				for (DrawModule ** dm = draw->getDrawModules(); *dm; ++dm) {
					const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
					if (di) {
						Matrix3D tm;
						di->clientOnly_getRenderObjBoneTransform(m_cameraSlaveObjectBoneName,&tm);

						// Ok, slam it into the camera!
						*transform = tm;

						//--------------------------------------------------------------------
						// WST 10.22.2002. Update the Listener positions used by audio system
						//--------------------------------------------------------------------
						Vector3 position = transform->Get_Translation();
						m_pos.x = position.X; 
						m_pos.y = position.Y; 
						m_pos.z = position.Z; 
						

						//DEBUG_LOG(("mpos x%f, y%f, z%f\n", m_pos.x, m_pos.y, m_pos.z ));

						break;
					}
				}

			} else {
				m_isCameraSlaved = false;
			}
		} else {
			m_isCameraSlaved = false;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** The look point inside the constraint, built first if a zoom, a pitch or a move of the ground
	* threw it away.  The draw does this every frame; the observer camera does it as soon as it has
	* moved the view, to know where the draw will put it. */
//-------------------------------------------------------------------------------------------------
/** The part of a view the interface leaves open, in screen pixels: the whole view less the command
	* bar's window along the bottom (wherever its stage put it).  A hidden bar covers nothing. */
static IRegion2D cameraOpenView( Int originX, Int originY, Int width, Int height )
{
	IRegion2D open;
	open.lo.x = originX;
	open.lo.y = originY;
	open.hi.x = originX + width;
	open.hi.y = originY + height;
	// ControlBarParent reads hidden in a match while the Classic panels draw (they are laid out on
	// their own), so the hidden HUD is asked of the hide-HUD switch, and the frame's top is the bar's
	GameWindow *bar = TheControlBar ? TheControlBar->getMasterParent() : NULL;
	if (bar == NULL || CinemaDirector_isHudHidden() || TheDisplay == NULL)
		return open;

	Int x, y;
	bar->winGetScreenPosition( &x, &y );
	if (y > open.lo.y)
		open.hi.y = min( open.hi.y, y );
	return open;
}

static void widenRegion( Region2D &region, const Region2D &by )
{
	region.lo.x = minf( region.lo.x, by.lo.x );
	region.hi.x = maxf( region.hi.x, by.hi.x );
	region.lo.y = minf( region.lo.y, by.lo.y );
	region.hi.y = maxf( region.hi.y, by.hi.y );
}

static Bool isFiniteTransform( const Matrix3D &transform )
{
	return transform[ 0 ].Is_Valid() && transform[ 1 ].Is_Valid() && transform[ 2 ].Is_Valid();
}

void W3DView::applyCameraConstraint( void )
{
	// the freecam owns the camera and is held to no constraint, as in setCameraTransform
	if (m_freeCamera || !TheGlobalData->m_useCameraConstraints)
		return;

	if (!m_cameraConstraintValid)
	{
		Matrix3D cameraTransform;
		buildCameraTransform(&cameraTransform, CAMERA_AUTHORITATIVE_POSE);
		if (!isFiniteTransform(cameraTransform))
			return;	// aimCamera keeps the last good camera and logs this one
		m_3DCamera->Set_Transform( cameraTransform );
		calcCameraConstraints();
	}
	DEBUG_ASSERTLOG(m_cameraConstraintValid,("*** cam constraints are not valid!!!\n"));

	if (m_cameraConstraintValid)
	{
		Coord3D pos = constrainCameraPosition(*getPosition(), m_cameraConstraint);
		setPosition(&pos);
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::calcCameraConstraints()
{
//	const Matrix3D& cameraTransform = m_3DCamera->Get_Transform();

//	DEBUG_LOG(("*** rebuilding cam constraints\n"));

	// ok, now check to ensure that we can't see outside the map region,
	// and twiddle the camera if needed
	if (TheTerrainLogic)
	{
		Region3D mapRegion;
		TheTerrainLogic->getExtent( &mapRegion );
		if (TheGlobalData->m_cameraBoundaryMargin > 0)
		{
			// A fixed margin follows the map rather than shrinking with zoom or camera angle.
			m_cameraConstraint = cameraBoundaryFromMap(mapRegion, (Real)TheGlobalData->m_cameraBoundaryMargin);
			m_cameraConstraintValid = true;
			if (m_scriptedConstraintValid)
				widenRegion( m_cameraConstraint, m_scriptedConstraint );
			return;
		}
		
	/*
		Note the following restrictions on camera constraints!

		-- they assume that all maps are height 'm_groundLevel' at the edges.
				(since you need to add some "buffer" around the edges of your map
				anyway, this shouldn't be an issue.)

		-- for angles/pitches other than zero, it may show boundaries.
				since we currently plan the game to be restricted to this,
				it shouldn't be an issue.

	*/
		Real maxEdgeZ = m_groundLevel;
		Coord3D center;
		ICoord2D screen;
		Vector3 rayStart,rayEnd;

		//Pick at the center
		screen.x=0.5f*getWidth()+m_originX;
		screen.y=0.5f*getHeight()+m_originY;
		getPickRay(&screen,&rayStart,&rayEnd);
		center.x = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
		center.y = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);
		center.z = maxEdgeZ;

		// the near (bottom) screen edge may reach the map edge, like retail - the player can
		// look at the map corners; the terrain is drawn whole so nothing past the edge is
		// visible but the true map boundary
		Coord3D bottom;
		screen.y = m_originY+ 0.95f*getHeight();
 		getPickRay(&screen,&rayStart,&rayEnd);
 		bottom.x = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
		bottom.y = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);
		bottom.z = maxEdgeZ;
		Coord3D retailOffset = center;
		retailOffset.x -= bottom.x;
		retailOffset.y -= bottom.y;

		Real offset = retailOffset.length();

		if (TheGlobalData->m_debugAI) {
			offset = -1000; // push out the constraints so we can look at staging areas.
		}

		/* Retail held every side of the world to that one distance, so the bar over the bottom of the
			 screen hid the map's last rows at the bottom edge: only hiding the interface showed them.  Each side now goes as far as the part
			 of the view the interface leaves open needs to bring the map's edge up to it, the same 5%
			 short of that edge as retail stops short of the screen's, and never less far than retail did.
			 The open view's edges are measured on the ground through their midpoints and taken along the
			 world's axes, so a turned camera gets the same. */
		Region2D reach;
		reach.lo.x = reach.hi.x = reach.lo.y = reach.hi.y = offset;
		const IRegion2D open = cameraOpenView( m_originX, m_originY, getWidth(), getHeight() );
		const Int inset = REAL_TO_INT( 0.05f * getHeight() );
		const Int midX = ( open.lo.x + open.hi.x ) / 2;
		const Int midY = ( open.lo.y + open.hi.y ) / 2;
		const ICoord2D edges[ 4 ] = {
			{ midX, open.hi.y - inset }, { midX, open.lo.y + inset }, { open.lo.x + inset, midY }, { open.hi.x - inset, midY } };
		Region2D openReach;
		openReach.lo.x = openReach.hi.x = openReach.lo.y = openReach.hi.y = 0.0f;
		Bool measured = TRUE;
		for (Int i = 0; i < 4; ++i)
		{
			screen = edges[ i ];
			getPickRay(&screen,&rayStart,&rayEnd);
			if (!(rayStart.Z > maxEdgeZ && rayEnd.Z < maxEdgeZ))
			{
				measured = FALSE;	// a ray that never comes down to the ground measures nothing
				break;
			}
			const Real dx = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd) - center.x;
			const Real dy = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd) - center.y;
			openReach.lo.x = max( openReach.lo.x, -dx );
			openReach.hi.x = max( openReach.hi.x, dx );
			openReach.lo.y = max( openReach.lo.y, -dy );
			openReach.hi.y = max( openReach.hi.y, dy );
		}
		if (measured)
		{
			reach.lo.x = min( reach.lo.x, openReach.lo.x );
			reach.hi.x = min( reach.hi.x, openReach.hi.x );
			reach.lo.y = min( reach.lo.y, openReach.lo.y );
			reach.hi.y = min( reach.hi.y, openReach.hi.y );
		}
		m_cameraConstraintOpen = open;

		// a map smaller than the view on an axis centres on it
		m_cameraConstraint = cameraBoundaryFromReach( mapRegion, reach );
		m_cameraConstraintValid = true;
		/* Retail rebuilt the limits only on a zoom or a new map, so a scripted move's widening (below, in
			 moveAlongWaypointPath) stood until then.  The fork also rebuilds them when the bar comes or goes,
			 and a cinematic's letterbox lifting dropped the widening and pulled the camera back in. */
		if (m_scriptedConstraintValid)
			widenRegion( m_cameraConstraint, m_scriptedConstraint );
	}
}

//-------------------------------------------------------------------------------------------------
/** Returns a world-space ray originating at a given screen pixel position
	and ending at the far clip plane for current camera.  Screen coordinates
	assumed in absolute values relative to full display resolution.*/
//-------------------------------------------------------------------------------------------------
void W3DView::getPickRay(const ICoord2D *screen, Vector3 *rayStart, Vector3 *rayEnd)
{
	Real logX,logY;

	//W3D Screen coordinates are -1 to 1, so we need to do some conversion:
	PixelScreenToW3DLogicalScreen(screen->x - m_originX,screen->y - m_originY, &logX, &logY,getWidth(),getHeight());

	*rayStart = m_3DCamera->Get_Position();	//get camera location
	*rayEnd = viewDirectionThrough(*m_3DCamera, logX, logY);
	*rayEnd *= m_3DCamera->Get_Depth();	//adjust length to reach far clip plane
	*rayEnd += *rayStart;	//get point on far clip plane along ray from camera.
}

//-------------------------------------------------------------------------------------------------
/** set the transform matrix of m_3DCamera, based on m_pos & m_angle */
//-------------------------------------------------------------------------------------------------
Bool W3DView::isDoingScriptedCamera( void ) const
{
	return m_doingRotateCamera || m_doingMoveCameraOnWaypointPath || m_doingPitchCamera
		|| m_doingZoomCamera || m_doingScriptedCameraLock;
}

//-------------------------------------------------------------------------------------------------
// Every user camera action takes the view away from whatever the script was doing with it.  This
// used to be five assignments copied into each setter, and the copies had drifted: lookAt left a
// scripted pitch and zoom running, and setPitch left the waypoint-arrival flag set.
void W3DView::stopDoingScriptedCamera( void )
{
	invalidateCinematicCameraPose();
	m_doingMoveCameraOnWaypointPath = false;
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_doingRotateCamera = false;
	m_doingPitchCamera = false;
	m_doingZoomCamera = false;
	m_doingScriptedCameraLock = false;
}

//-------------------------------------------------------------------------------------------------
// The isometric camera's frame, fitted to what the perspective camera sees.  The perspective
// frame's four corners, the middles of its four edges and its centre are cast onto a flat plane at
// the view's ground level, and the isometric frame is the one that puts those nine points closest to the same places on
// its own screen, measured in world units.  An orthographic frame is a rectangle on the view plane
// and the perspective one lands on the ground as a trapezoid, so the corners cannot all meet: the
// fit leaves the perspective frame a little more at the far corners and the isometric one the
// same amount more at the near corners, and neither camera reaches further than the other.  The
// heading is the player's; the fit picks the look-at point, the width and the elevation.  The
// plane is flat on purpose: cast onto the terrain, a hill passing under the frame changed the
// width and the elevation, and the picture jumped in and out while the player panned over it.
class IsometricFrameFit
{
public:
	enum { POINT_COUNT = 9 };

	IsometricFrameFit( const Matrix3D& perspective, Real groundLevel, Real tanHalfWidth, Real heightOverWidth )
		: m_heightOverWidth( heightOverWidth )
	{
		// a corner ray at the horizon would reach no ground at all
		const Real shallowestRay = DEG_TO_RADF( 5.0f );

		const Vector3 eye = perspective.Get_Translation();
		const Vector3 forward = -perspective.Get_Z_Vector();	// a W3D camera looks down its -Z
		const Vector3 up = perspective.Get_Y_Vector();
		const Vector3 right = perspective.Get_X_Vector();
		m_right = Vector3( right.X, right.Y, 0.0f );
		m_right.Normalize();
		m_ahead = Vector3( forward.X, forward.Y, 0.0f );
		m_ahead.Normalize();

		Int point = 0;
		for( Int row = -1; row <= 1; ++row )
		{
			for( Int column = -1; column <= 1; ++column )
			{
				Vector3 direction = forward + right * ( column * tanHalfWidth )
					+ up * ( row * tanHalfWidth * heightOverWidth );
				direction.Normalize();
				if( direction.Z > -sin( shallowestRay ) )
				{
					Vector3 flat( direction.X, direction.Y, 0.0f );
					flat.Normalize();
					direction = flat * cos( shallowestRay ) + Vector3( 0.0f, 0.0f, -sin( shallowestRay ) );
				}
				const Vector3 ground = eye + direction * ( ( groundLevel - eye.Z ) / direction.Z );
				m_screenX[ point ] = (Real)column;
				m_screenY[ point ] = (Real)row;
				m_acrossScreen[ point ] = Vector3::Dot_Product( ground, m_right );
				m_along[ point ] = Vector3::Dot_Product( ground, m_ahead );
				m_height[ point ] = ground.Z;
				m_ground[ point ] = ground;
				++point;
			}
		}

		const Real goldenSection = 0.618034f;
		const Int searchSteps = 40;
		Real low = DEG_TO_RADF( 15.0f );
		Real high = DEG_TO_RADF( 75.0f );
		for( Int step = 0; step < searchSteps; ++step )
		{
			const Real lower = high - ( high - low ) * goldenSection;
			const Real upper = low + ( high - low ) * goldenSection;
			if( errorAt( lower ) < errorAt( upper ) )
				high = upper;
			else
				low = lower;
		}
		m_elevation = ( low + high ) * 0.5f;
		errorAt( m_elevation );
	}

	Real getHalfWidth( void ) const { return m_halfWidth; }

	/// the line of sight, pointing into the screen
	Vector3 getSight( void ) const { return m_ahead * cos( m_elevation ) + Vector3( 0.0f, 0.0f, -sin( m_elevation ) ); }

	/// the middle of the fitted frame, halfway through the fitted points along the line of sight
	Vector3 getTarget( void ) const
	{
		const Vector3 sight = getSight();
		Real alongSight = 0.0f;
		for( Int point = 0; point < POINT_COUNT; ++point )
			alongSight += Vector3::Dot_Product( m_ground[ point ], sight );
		alongSight /= POINT_COUNT;
		return m_right * m_acrossCentre + screenUp() * m_upCentre + sight * alongSight;
	}

	/// how far the fitted points lie in front of and behind the target along the line of sight
	Real getDepthSpread( void ) const
	{
		const Vector3 sight = getSight();
		const Real centre = Vector3::Dot_Product( getTarget(), sight );
		Real spread = 0.0f;
		for( Int point = 0; point < POINT_COUNT; ++point )
			spread = max( spread, (Real)fabs( Vector3::Dot_Product( m_ground[ point ], sight ) - centre ) );
		return spread;
	}

private:
	Vector3 screenUp( void ) const { return m_ahead * sin( m_elevation ) + Vector3( 0.0f, 0.0f, cos( m_elevation ) ); }

	/** The summed squared distance, in world units on the view plane, between where the nine
		* points land and where they belong at this elevation, with the look-at point and the width
		* that are best for it.  Both of those have a closed form once the elevation is fixed,
		* because the screen positions are symmetric about the middle. */
	Real errorAt( Real elevation )
	{
		const Real sinElevation = sin( elevation );
		const Real cosElevation = cos( elevation );
		Real upOnViewPlane[ POINT_COUNT ];
		m_acrossCentre = 0.0f;
		m_upCentre = 0.0f;
		for( Int point = 0; point < POINT_COUNT; ++point )
		{
			upOnViewPlane[ point ] = m_along[ point ] * sinElevation + m_height[ point ] * cosElevation;
			m_acrossCentre += m_acrossScreen[ point ];
			m_upCentre += upOnViewPlane[ point ];
		}
		m_acrossCentre /= POINT_COUNT;
		m_upCentre /= POINT_COUNT;

		Real numerator = 0.0f;
		Real denominator = 0.0f;
		for( Int point = 0; point < POINT_COUNT; ++point )
		{
			const Real screenUpInWidths = m_screenY[ point ] * m_heightOverWidth;
			numerator += m_screenX[ point ] * ( m_acrossScreen[ point ] - m_acrossCentre )
				+ screenUpInWidths * ( upOnViewPlane[ point ] - m_upCentre );
			denominator += m_screenX[ point ] * m_screenX[ point ] + screenUpInWidths * screenUpInWidths;
		}
		m_halfWidth = numerator / denominator;

		Real error = 0.0f;
		for( Int point = 0; point < POINT_COUNT; ++point )
		{
			const Real acrossMiss = m_acrossScreen[ point ] - m_acrossCentre - m_screenX[ point ] * m_halfWidth;
			const Real upMiss = upOnViewPlane[ point ] - m_upCentre - m_screenY[ point ] * m_heightOverWidth * m_halfWidth;
			error += acrossMiss * acrossMiss + upMiss * upMiss;
		}
		return error;
	}

	Real m_heightOverWidth;
	Vector3 m_right;
	Vector3 m_ahead;
	Vector3 m_ground[ POINT_COUNT ];
	Real m_screenX[ POINT_COUNT ];
	Real m_screenY[ POINT_COUNT ];
	Real m_acrossScreen[ POINT_COUNT ];
	Real m_along[ POINT_COUNT ];
	Real m_height[ POINT_COUNT ];
	Real m_elevation;
	Real m_halfWidth;
	Real m_acrossCentre;
	Real m_upCentre;
};

//-------------------------------------------------------------------------------------------------
// The isometric camera is the player's.  A cinematic is shot for the perspective lens: the scripts
// drop the eye to ten units off the ground and tilt it up at a rocket or the skyline (m_FXPitch
// runs from -1.5 to 52 in USA01's intro), and there is no ground in that frame for
// IsometricFrameFit to fit.  Its elevation search then sits on one end of its range or the other,
// so each shot came out as a view from above of somewhere else, jumping as the pitch changed, and
// a shallow one looked past the edge of the map into white.  So the letterbox, which a scripted
// cinematic puts up, hands the camera back to perspective until it comes down.
Bool W3DView::wantsIsometric( void ) const
{
	return TheGlobalData->m_isometricCamera && !(TheDisplay && TheDisplay->isLetterBoxed());
}

//-------------------------------------------------------------------------------------------------
void W3DView::setCameraTransform( void )
{
	aimCamera();
	if (m_freeCamera)
		return;

	if (TheTerrainRenderObject)
	{
		RefRenderObjListIterator *it = W3DDisplay::m_3DScene->createLightsIterator();
		TheTerrainRenderObject->updateCenter(m_3DCamera, it);
		if (it)
		{
		 W3DDisplay::m_3DScene->destroyLightsIterator(it);
		 it = NULL;
		}
	}

	// tell the radar its view box is stale, whatever it was that moved - it used to work that out
	// itself by comparing the zoom and the angle, so panning left the box behind
	if (TheRadar)
		TheRadar->notifyViewChanged();
}

//-------------------------------------------------------------------------------------------------
/** The camera itself, built from the location now.  The observer camera aims the view at a pane's
	* place and asks it where things land before the draw does this for real. */
//-------------------------------------------------------------------------------------------------
void W3DView::aimCamera( void )
{
	aimCamera(CAMERA_PRESENTED_POSE);
}

void W3DView::aimCamera(CameraTransformSource source)
{
	if (m_freeCamera)
	{
		// every setter that dirties the player's camera ends here, and none of them owns the view now
		setFreeCameraTransform();
		return;
	}
	Matrix3D cameraTransform( 1 );
	
	Real nearZ, farZ;
	// m_3DCamera->Get_Clip_Planes(nearZ, farZ);
	// Set the near to MAP_XY_FACTOR.  Improves zbuffer resolution.
	nearZ = MAP_XY_FACTOR;

	// 1200 was a number, not a distance: at the stock ceiling and pitch the far plane already cuts
	// the terrain the game means to draw, and this fork zooms further out than the stock game did.
	// Take the distance the terrain is actually drawn over instead, and open it with the height -
	// at twice the height you see twice as far.  That is a floor: once the camera is built, the far
	// plane is opened to the ground the frame's corners reach, below.
	static const Real VIEW_DEFAULT_MAX_HEIGHT_ABOVE_TERRAIN = 310.0f;
	farZ = (WorldHeightMap::NORMAL_DRAW_WIDTH * 1.08f) * MAP_XY_FACTOR;
	const Real heightMultiplier = m_heightAboveGround / VIEW_DEFAULT_MAX_HEIGHT_ABOVE_TERRAIN;
	if (heightMultiplier > 1.0f)
		farZ *= heightMultiplier;

	const Real fxPitch = source != CAMERA_AUTHORITATIVE_POSE ? cameraPresentationPitch() : m_FXPitch;
	if (m_useRealZoomCam)	//WST 10.19.2002
	{
		if (fxPitch<0.95f)
		{
			farZ = farZ / fxPitch; //Extend far Z when we pitch up for RealZoomCam
		}
	}
	else
	{
		if ((TheGlobalData && TheGlobalData->m_drawEntireTerrain) || fxPitch<0.95f)
		{	//need to extend far clip plane so entire terrain can be visible
			farZ *= 10.0f;
		}
	}

	Real heldNearZ, heldFarZ;
	m_3DCamera->Get_Clip_Planes(heldNearZ, heldFarZ);
	m_3DCamera->Set_Clip_Planes(nearZ, farZ);
	if (source != CAMERA_PRESENTED_BESIDE_TICK) applyCameraConstraint();

#if defined(_DEBUG) || defined(_INTERNAL)
	m_3DCamera->Set_View_Plane( m_FOV, -1 );
#endif

	// rebuild it (even if we just did it due to camera constraints)
	buildCameraTransform( &cameraTransform, source );

	/* The observer's director reads the ground under the camera's own corners to pick its next place, so
		 one frame of a camera that is not a number stayed one for good, and the water drew from wherever
		 that pointed (report 6783).  The last good camera stands instead, its clip planes with it, and the
		 log says what built this one. */
	if (!isFiniteTransform(cameraTransform))
	{
		m_3DCamera->Set_Clip_Planes(heldNearZ, heldFarZ);
		static UnsignedInt s_lastLoggedFrame = 0xFFFFFFFFu;
		const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		if (frame / LOGICFRAMES_PER_SECOND != s_lastLoggedFrame / LOGICFRAMES_PER_SECOND)
		{
			s_lastLoggedFrame = frame;
			DEBUG_LOG(("CAMERA NOT A NUMBER frame %u: at %g %g %g, zoom %g, angle %g, pitch %g %g, ground %g, offset %g %g %g, shake %g %g, shaker %g %g %g, height %g\n",
				frame, m_pos.x, m_pos.y, m_pos.z, getZoom(), getAngle(), getPitch(), m_FXPitch, m_groundLevel,
				m_cameraOffset.x, m_cameraOffset.y, m_cameraOffset.z, m_shakeOffset.x, m_shakeOffset.y,
				m_shakerAngles.X, m_shakerAngles.Y, m_shakerAngles.Z, m_heightAboveGround));
		}
		return;
	}

	flyOpening( &cameraTransform );

	// The isometric camera: a 4 degree cone from far away is near enough orthographic that a tank
	// is drawn the same size at the top of the screen as at the bottom.  It is not a real
	// orthographic projection because CameraClass::Update_Frustum always builds a perspective
	// culling frustum.  IsometricFrameFit decides where it looks from, so that it sees the ground
	// the perspective camera would, on any screen shape.  Rotating and zooming work as they always
	// did, because the perspective camera they move is still built first.
	const Bool wasIsometric = m_isometricApplied;
	m_isometricApplied = wantsIsometric();
	const Real perspectiveFov = perspectiveHorizontalFov(getWidth());
	if (m_isometricApplied)
	{
		const Real isometricFov = DEG_TO_RADF(4.0f);
		// the tallest thing standing on the frame's ground, above and below the depth it spans
		const Real depthMargin = 1000.0f;

		const IsometricFrameFit fit(cameraTransform, m_groundLevel, tan(perspectiveFov * 0.5f), (Real)getHeight() / (Real)getWidth());
		const Vector3 target = aimOpening( fit.getTarget() );
		const Real distance = fit.getHalfWidth() / tan(isometricFov * 0.5f);
		const Real depthSpread = fit.getDepthSpread();
		cameraTransform.Make_Identity();
		cameraTransform.Look_At(target - fit.getSight() * distance, target, m_openingRoll);
		m_3DCamera->Set_View_Plane(isometricFov, -1);
		m_3DCamera->Set_Clip_Planes(distance - depthSpread - depthMargin, distance + depthSpread + depthMargin);
	}
	else if (wasIsometric)
	{
		m_3DCamera->Set_View_Plane(perspectiveFov, -1);
	}

	m_3DCamera->Set_Transform( cameraTransform );

	// Never short of the ground the frame shows: the height above says how far the player asked to
	// be, not where this camera stands or how it is tilted.
	if (!m_isometricApplied)
	{
		const Real reach = frameGroundDepth(*m_3DCamera);
		if (reach > farZ)
			m_3DCamera->Set_Clip_Planes(nearZ, reach);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DView::setOpeningFlight( Real distance, Real steepness, Real turn, Real roll, const Coord3D &target, Real aim )
{
	m_openingDistance = distance;
	m_openingSteepness = steepness;
	m_openingTurn = turn;
	m_openingRoll = roll;
	m_openingTarget.Set( target.x, target.y, target.z );
	m_openingAim = aim;
	m_recalcCamera = true;
}

/// where the opening looks in place of a point the player's own view has in its middle
Vector3 W3DView::aimOpening( const Vector3 &ownLook ) const
{
	return ownLook + ( m_openingTarget - ownLook ) * m_openingAim;
}

/** The base in the middle of the screen, seen from further away and from higher up.  The player's own pose is not touched,
	* so the flight ends exactly on it, wherever the player has scrolled to meanwhile. */
void W3DView::flyOpening( Matrix3D *cameraTransform ) const
{
	static const Real STEEPEST = DEG_TO_RADF( 88.0f );		// Look_At has no up straight down
	const Vector3 sight = -cameraTransform->Get_Z_Vector();
	const Bool isAtHome = m_openingDistance == 1.0f && m_openingSteepness == 0.0f && m_openingTurn == 0.0f && m_openingRoll == 0.0f && m_openingAim == 0.0f;
	if (isAtHome || sight.Z >= 0.0f)
		return;
	const Vector3 eye = cameraTransform->Get_Translation();
	const Real toGround = ( eye.Z - m_groundLevel ) / -sight.Z;
	const Vector3 look = aimOpening( eye + sight * toGround );
	const Real ownPitch = asinf( min( -sight.Z, 1.0f ) );
	const Real pitch = ownPitch + ( STEEPEST - ownPitch ) * m_openingSteepness;
	const Real heading = atan2f( sight.Y, sight.X ) + m_openingTurn;
	const Vector3 back( -cosf( heading ) * cosf( pitch ), -sinf( heading ) * cosf( pitch ), sinf( pitch ) );
	cameraTransform->Make_Identity();
	cameraTransform->Look_At( look + back * ( toGround * m_openingDistance ), look, m_openingRoll );
}

//-------------------------------------------------------------------------------------------------
// The freecam.  A map cell is ten units, so a 300 cell map is 3000 across and the plain speed
// crosses it in seven and a half seconds; Shift is four times that.
static const Real FREECAM_SPEED = 400.0f;									///< world units a second
static const Real FREECAM_FAST = 4.0f;
static const Real FREECAM_SLOW = 0.25f;										///< Ctrl, for the last few steps to a frame
static const Real FREECAM_EASE = 9.0f;										///< how fast the flight takes up its speed, the share left falling by e^-9 a second
static const Real FREECAM_TURN_PER_PIXEL = 0.0025f;				///< radians of heading or tilt per pixel of mouse
static const Real FREECAM_FULL_TURN_FOV = DEG_TO_RADF( 45.0f );	///< under this the turn shrinks with the lens, so a long one can be aimed
static const Real FREECAM_ROLL_A_SECOND = DEG_TO_RADF( 30.0f );
static const Real FREECAM_MOST_ROLL = DEG_TO_RADF( 90.0f );
// Look_At has no up straight up or straight down; half a degree short of either is the only limit
static const Real FREECAM_STEEPEST = DEG_TO_RADF( 89.5f );
// the wheel's lens, horizontal: a long lens for a face in the crowd, a wide one for a whole base up close
static const Real FREECAM_FOV_NARROWEST = DEG_TO_RADF( 10.0f );
static const Real FREECAM_FOV_WIDEST = DEG_TO_RADF( 120.0f );

static Real freeCameraTilt( Real tilt )
{
	return WWMath::Clamp( tilt, -FREECAM_STEEPEST, FREECAM_STEEPEST );
}

static Vector3 freeCameraForward( Real heading, Real tilt )
{
	const Real level = cos( tilt );
	return Vector3( level * cos( heading ), level * sin( heading ), sin( tilt ) );
}

//-------------------------------------------------------------------------------------------------
void W3DView::setFreeCamera( Bool on )
{
	if (on == m_freeCamera)
		return;

	const Real flownFov = getFreeCameraFov();
	if (on)
	{
		// take off from where the player's camera is, looking where it looks (a W3D camera looks down -Z)
		const Matrix3D &transform = m_3DCamera->Get_Transform();
		const Vector3 forward = -transform.Get_Z_Vector();
		m_freeCameraEye = transform.Get_Translation();
		m_freeCameraHeading = atan2( forward.Y, forward.X );
		m_freeCameraTilt = freeCameraTilt( asin( WWMath::Clamp( forward.Z, -1.0f, 1.0f ) ) );
		m_freeCameraRoll = 0.0f;
	}
	else if (TheMouse)
	{
		TheMouse->setVisibility( TRUE );
	}

	m_freeCamera = on;
	// every flight starts on the player's lens, and landing gives it back
	m_freeCameraFov = 0.0f;
	// landing ends whatever flew it; a shot list that wants it again says so after taking off
	if (!on)
		m_freeCameraScripted = FALSE;
	m_freeCameraKeys = 0;
	m_freeCameraMouseValid = FALSE;
	m_freeCameraLooking = FALSE;
	m_freeCameraVelocity.Set( 0.0f, 0.0f, 0.0f );
	m_freeCameraLastStep = Clock_Milliseconds();
	// the wheel's lens stays in the camera until something sets it again, and only the isometric
	// switch does: landing puts the player's lens back itself
	if (!on)
		m_3DCamera->Set_View_Plane( perspectiveHorizontalFov( getWidth() ), -1 );
	// leaving, the player's camera is rebuilt from its look point, which never moved
	setCameraTransform();
	DEBUG_LOG(( "FREECAM: %s at %.0f %.0f %.0f %.1f %.1f, flown on %.1f deg, the camera's lens now %.1f deg\n", on ? "up" : "landed",
		m_freeCameraEye.X, m_freeCameraEye.Y, m_freeCameraEye.Z, m_freeCameraHeading * 180.0f / PI, m_freeCameraTilt * 180.0f / PI,
		flownFov * 180.0f / PI, m_3DCamera->Get_Horizontal_FOV() * 180.0f / PI ));
}

//-------------------------------------------------------------------------------------------------
void W3DView::setFreeCameraPose( const Coord3D *eye, Real heading, Real tilt, Real roll )
{
	m_freeCameraEye.Set( eye->x, eye->y, eye->z );
	m_freeCameraHeading = heading;
	m_freeCameraTilt = freeCameraTilt( tilt );
	m_freeCameraRoll = roll;
	if (m_freeCamera)
		setFreeCameraTransform();
}

//-------------------------------------------------------------------------------------------------
void W3DView::getFreeCameraPose( Coord3D *eye, Real *heading, Real *tilt ) const
{
	eye->set( m_freeCameraEye.X, m_freeCameraEye.Y, m_freeCameraEye.Z );
	*heading = m_freeCameraHeading;
	*tilt = m_freeCameraTilt;
}

//-------------------------------------------------------------------------------------------------
void W3DView::setFreeCameraFov( Real angle )
{
	m_freeCameraFov = WWMath::Clamp( angle, FREECAM_FOV_NARROWEST, FREECAM_FOV_WIDEST );
	if (m_freeCamera)
		setFreeCameraTransform();
}

//-------------------------------------------------------------------------------------------------
Real W3DView::getFreeCameraFov( void ) const
{
	return m_freeCameraFov > 0.0f ? m_freeCameraFov : perspectiveHorizontalFov( m_width );
}

//-------------------------------------------------------------------------------------------------
void W3DView::setFreeCameraRoll( Real roll )
{
	m_freeCameraRoll = WWMath::Clamp( roll, -FREECAM_MOST_ROLL, FREECAM_MOST_ROLL );
	if (m_freeCamera)
		setFreeCameraTransform();
}

//-------------------------------------------------------------------------------------------------
/** One render frame of flight.  The mouse turns the view with no button held: the pointer is put
	* back in the middle of the view after every step, so it never stops at a screen edge, and it is
	* hidden.  Only Win32Mouse can move the pointer so far, so on SDL the mouse does not turn the
	* freecam yet (ponytail: SdlMouse::warpCursor through SDL_WarpMouseInWindow would add it).
	* While the console is open the pointer and the keys are the console's, and over the photo mode's
	* panel the pointer is free until the right button is held. */
//-------------------------------------------------------------------------------------------------
void W3DView::stepFreeCamera( void )
{
	const UnsignedInt now = Clock_Milliseconds();
	Real seconds = (Real)(now - m_freeCameraLastStep) * 0.001f;
	m_freeCameraLastStep = now;
	if (seconds > 0.1f)
		seconds = 0.1f;	// a hitch is not a reason to jump across the map

	const Bool consoleOpen = TheGameConsole && TheGameConsole->isOpen();
	const Bool looks = !consoleOpen && (!PhotoMode_isOn() || PhotoMode_looksWithMouse());
	if (TheMouse && looks)
	{
		const ICoord2D pos = TheMouse->getMouseStatus()->pos;
		if (!m_freeCameraLooking)
		{
			m_freeCameraLooking = TRUE;
			m_freeCameraPointer = pos;
		}
		const Real turnPerPixel = FREECAM_TURN_PER_PIXEL * min( getFreeCameraFov() / FREECAM_FULL_TURN_FOV, 1.0f );
		if (m_freeCameraMouseValid)
		{
			m_freeCameraHeading -= (Real)(pos.x - m_freeCameraMouse.x) * turnPerPixel;
			m_freeCameraTilt = freeCameraTilt( m_freeCameraTilt - (Real)(pos.y - m_freeCameraMouse.y) * turnPerPixel );
			m_freeCameraHeading = WWMath::Wrap( m_freeCameraHeading, (Real)-PI, (Real)PI );
		}
		ICoord2D middle;
		middle.x = m_originX + m_width / 2;
		middle.y = m_originY + m_height / 2;
		// a step that could not put the pointer back turns nothing next time either: the pointer is
		// another window's while ours is not in front, and whatever it did there is not a turn
		m_freeCameraMouse = middle;
		m_freeCameraMouseValid = TheMouse->warpCursor( middle.x, middle.y );
		if (TheMouse->getVisibility())
			TheMouse->setVisibility( FALSE );
	}
	else
	{
		m_freeCameraMouseValid = FALSE;
		if (TheMouse && m_freeCameraLooking)
			TheMouse->warpCursor( m_freeCameraPointer.x, m_freeCameraPointer.y );
		m_freeCameraLooking = FALSE;
		if (TheMouse && !TheMouse->getVisibility())
			TheMouse->setVisibility( TRUE );
	}

	const Vector3 forward = freeCameraForward( m_freeCameraHeading, m_freeCameraTilt );
	const Vector3 right( sin( m_freeCameraHeading ), -cos( m_freeCameraHeading ), 0.0f );
	const Vector3 up( 0.0f, 0.0f, 1.0f );
	Vector3 move( 0.0f, 0.0f, 0.0f );
	const UnsignedInt keys = consoleOpen ? 0 : m_freeCameraKeys;
	if (keys & FREECAM_FORWARD)	move += forward;
	if (keys & FREECAM_BACK)			move -= forward;
	if (keys & FREECAM_RIGHT)		move += right;
	if (keys & FREECAM_LEFT)			move -= right;
	if (keys & FREECAM_UP)				move += up;
	if (keys & FREECAM_DOWN)			move -= up;
	const Real pace = (TheKeyboard && TheKeyboard->isShift()) ? FREECAM_FAST : (TheKeyboard && TheKeyboard->isCtrl()) ? FREECAM_SLOW : 1.0f;
	const Vector3 asked = move * (FREECAM_SPEED * pace * PhotoMode_flightSpeed());
	m_freeCameraVelocity += (asked - m_freeCameraVelocity) * (1.0f - (Real)exp( -FREECAM_EASE * seconds ));
	m_freeCameraEye += m_freeCameraVelocity * seconds;

	if (keys & FREECAM_ROLL_LEFT)		m_freeCameraRoll -= FREECAM_ROLL_A_SECOND * seconds;
	if (keys & FREECAM_ROLL_RIGHT)	m_freeCameraRoll += FREECAM_ROLL_A_SECOND * seconds;
	m_freeCameraRoll = WWMath::Clamp( m_freeCameraRoll, -FREECAM_MOST_ROLL, FREECAM_MOST_ROLL );
}

//-------------------------------------------------------------------------------------------------
/** The freecam's camera.  The far plane reaches the furthest corner of the map from wherever the
	* eye is, so the whole map draws to its edges: every terrain, tree, water, particle and shadow
	* cull in the renderer is a test against this frustum, and the terrain itself is the whole map
	* on every map.  The perspective lens is the player's, never the isometric one. */
//-------------------------------------------------------------------------------------------------
void W3DView::setFreeCameraTransform( void )
{
	Matrix3D transform( 1 );
	transform.Look_At( m_freeCameraEye, m_freeCameraEye + freeCameraForward( m_freeCameraHeading, m_freeCameraTilt ), m_freeCameraRoll );

	Real farthest = 0.0f;
	Real lowest;
	if (TheTerrainRenderObject && TheTerrainRenderObject->getMap())
		farthest = drawnTerrainReach( m_freeCameraEye, &lowest );
	m_3DCamera->Set_Clip_Planes( MAP_XY_FACTOR, farthest + TERRAIN_REACH_MARGIN );
	m_3DCamera->Set_View_Plane( getFreeCameraFov(), -1 );
	m_isometricApplied = false;
	m_3DCamera->Set_Transform( transform );

	if (TheTerrainRenderObject)
	{
		RefRenderObjListIterator *it = W3DDisplay::m_3DScene->createLightsIterator();
		TheTerrainRenderObject->updateCenter( m_3DCamera, it );
		if (it)
			W3DDisplay::m_3DScene->destroyLightsIterator( it );
	}
	if (TheRadar)
		TheRadar->notifyViewChanged();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::init( void )
{
	// extend View functionality
	View::init();
	setName("W3DView");
	// set default camera "lookat" point
	Coord3D pos;
	pos.x = 87.0f;
	pos.y = 77.0f;
	pos.z = 0;

	pos.x *= MAP_XY_FACTOR;
	pos.y *= MAP_XY_FACTOR;

	setPosition(&pos);

	// create our 3D camera
	m_3DCamera = NEW_REF( CameraClass, () );

	m_recalcCamera = true;

	// create our 2D camera for the GUI overlay
	m_2DCamera = NEW_REF( CameraClass, () );
	m_2DCamera->Set_Position( Vector3( 0, 0, 1 ) );
	Vector2 min = Vector2( -1, -0.75f );
	Vector2 max = Vector2( +1, +0.75f );
	m_2DCamera->Set_View_Plane( min, max );		
	m_2DCamera->Set_Clip_Planes( 0.995f, 2.0f );

	m_cameraConstraintValid = false;
	m_scriptedConstraintValid = false;

	m_scrollAmountCutoff = TheGlobalData->m_scrollAmountCutoff;

}  // end init

//-------------------------------------------------------------------------------------------------
const Coord3D& W3DView::get3DCameraPosition() const
{
	Vector3 camera = m_3DCamera->Get_Position();
	static Coord3D pos;
	pos.set( camera.X, camera.Y, camera.Z );
	return pos;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// The first picture of a match says where the camera looks, beside GameLogic's CAMERA START line, so a
// match that opens off the map says so in the log (draw).  reset arms it again for the next match.
static Bool s_matchFirstDrawLogged = FALSE;

void W3DView::reset( void )
{
	invalidateCinematicCameraPose();
	View::reset();
	CameraShakerSystem.Reset();
	m_drawableUpdate.reset();
	// the recording outlives its replays now (Display::replay); its strings go with Display::reset
	m_postDraw.clear();

	// a match that ends in the freecam leaves it there; the next one starts on the player's camera
	if (m_freeCamera)
	{
		m_freeCamera = FALSE;
		m_freeCameraScripted = FALSE;
		m_freeCameraRoll = 0.0f;
		m_freeCameraFov = 0.0f;
		m_freeCameraKeys = 0;
		if (TheMouse)
			TheMouse->setVisibility( TRUE );
		m_3DCamera->Set_View_Plane( perspectiveHorizontalFov( getWidth() ), -1 );
	}

	// Just in case...
	setTimeMultiplier(1); // Set time rate back to 1.

	Coord3D arbitraryPos = { 0, 0, 0 };
	// Just move the camera to 0, 0, 0. It'll get repositioned at the beginning of the next game
	// anyways.
	resetCamera(&arbitraryPos, 1, 0.0f, 0.0f);

	setViewFilter(FT_VIEW_DEFAULT);

	Coord2D gb = { 0,0 };
	setGuardBandBias( &gb );

	// a blast from the last game must not come back on the first frames of the next one
	m_distortionCount = 0;

	s_matchFirstDrawLogged = FALSE;	// the next match's first picture logs its camera (draw)

	// the next map's ground is another one, and its logic frames count from nought again
	m_lastPickValid = false;
}

//-------------------------------------------------------------------------------------------------
/** draw worker for drawables in the view region */
//-------------------------------------------------------------------------------------------------
static void drawDrawable( Drawable *draw, void *userData )
{

	draw->draw( (View *)userData );

}  // end drawDrawable

/// GameClient::iterateDrawablesInRegion's job: drawDrawable for one whose draw is its own affair
static Bool drawDrawableInJob( Drawable *draw, void *view )
{
	if (!draw->canDrawInJob())
		return FALSE;
	// the frame's own guard is the main thread's alone, and which units are drawn differs by seat
	Thing::CachePeek drawingLeavesNoCache;
	drawDrawable( draw, view );
	return TRUE;
}

static void drawDrawablesInRegion( Region3D &region, View *view )
{
	Drawable::stepDrawClock();
	W3DModelDraw::startDrawPass();
	TheGameClient->iterateDrawablesInRegion( &region, drawDrawable, view, drawDrawableInJob );
}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawTerrainNormal( Drawable *draw, void *userData )
{
	UnsignedInt color = GameMakeColor( 255, 255, 0, 255 );
  if (TheTerrainLogic)
  {
    Coord3D pos = *draw->getPosition();
    Coord3D normal;
    pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y, &normal);
    const Real NORMLEN = 20;
    normal.x = pos.x + normal.x * NORMLEN;
    normal.y = pos.y + normal.y * NORMLEN;
    normal.z = pos.z + normal.z * NORMLEN;
    ICoord2D start, end;
		TheTacticalView->worldToScreen(&pos, &start);
		TheTacticalView->worldToScreen(&normal, &end);
		TheDisplay->drawLine(start.x, start.y, end.x, end.y, 1.0f, color);
  }
}

#if defined(_DEBUG) || defined(_INTERNAL)
// ------------------------------------------------------------------------------------------------
// Draw a crude circle. Appears on top of any world geometry
// ------------------------------------------------------------------------------------------------
void drawDebugCircle( const Coord3D & center, Real radius, Real width, Color color )
{
  const Real inc = PI/4.0f;
  Real angle = 0.0f;
  Coord3D pnt, lastPnt;
  ICoord2D start, end;
  Bool endValid, startValid;

  lastPnt.x = center.x + radius * (Real)cos(angle);
  lastPnt.y = center.y + radius * (Real)sin(angle);
  lastPnt.z = center.z;
  endValid = ( TheTacticalView->worldToScreenTriReturn( &lastPnt, &end ) != View::WTS_INVALID );
  
  for( angle = inc; angle <= 2.0f * PI; angle += inc )
  {
    pnt.x = center.x + radius * (Real)cos(angle);
    pnt.y = center.y + radius * (Real)sin(angle);
    pnt.z = center.z;
    startValid = ( TheTacticalView->worldToScreenTriReturn( &pnt, &start ) != View::WTS_INVALID );
    
    if ( startValid && endValid ) 
      TheDisplay->drawLine( start.x, start.y, end.x, end.y, width, color );
    
    lastPnt = pnt;
    end = start;
    endValid = startValid;
  }
}

void drawDrawableExtents( Drawable *draw, void *userData );  // FORWARD DECLARATION
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static void drawContainedDrawable( Object *obj, void *userData )
{
	Drawable *draw = obj->getDrawable();

	if( draw )
		drawDrawableExtents( draw, userData );

}  // end drawContainedDrawable

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawDrawableExtents( Drawable *draw, void *userData )
{
	UnsignedInt color = GameMakeColor( 0, 255, 0, 255 );

	switch( draw->getDrawableGeometryInfo().getGeomType() )
	{

		//---------------------------------------------------------------------------------------------
		case GEOMETRY_BOX:
		{
			Real angle = draw->getOrientation();
			Real c = (Real)cos(angle);
			Real s = (Real)sin(angle);
			Real exc = draw->getDrawableGeometryInfo().getMajorRadius()*c;
			Real eyc = draw->getDrawableGeometryInfo().getMinorRadius()*c;
			Real exs = draw->getDrawableGeometryInfo().getMajorRadius()*s;
			Real eys = draw->getDrawableGeometryInfo().getMinorRadius()*s;
			Coord3D pts[4];
			pts[0].x = draw->getPosition()->x - exc - eys;
			pts[0].y = draw->getPosition()->y + eyc - exs;
			pts[0].z = 0;
			pts[1].x = draw->getPosition()->x + exc - eys;
			pts[1].y = draw->getPosition()->y + eyc + exs;
			pts[1].z = 0;
			pts[2].x = draw->getPosition()->x + exc + eys;
			pts[2].y = draw->getPosition()->y - eyc + exs;
			pts[2].z = 0;
			pts[3].x = draw->getPosition()->x - exc + eys;
			pts[3].y = draw->getPosition()->y - eyc - exs;
			pts[3].z = 0;
			Real z = draw->getPosition()->z;
			for( int i = 0; i < 2; i++ )
			{

				for (int corner = 0; corner < 4; corner++)
				{
					ICoord2D start, end;
					pts[corner].z = z;
					pts[(corner+1)&3].z = z;
					TheTacticalView->worldToScreen(&pts[corner], &start);
					TheTacticalView->worldToScreen(&pts[(corner+1)&3], &end);
					TheDisplay->drawLine(start.x, start.y, end.x, end.y, 1.0f, color);
				}

				z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();

			}  // end for i

			break;

		}  // end case box

		//---------------------------------------------------------------------------------------------
		case GEOMETRY_SPHERE:	// not quite right, but close enough
		case GEOMETRY_CYLINDER:
		{ 
      Coord3D center = *draw->getPosition();
      const Real radius = draw->getDrawableGeometryInfo().getMajorRadius();

			// draw cylinder
			for( int i=0; i<2; i++ )
			{
        drawDebugCircle( center, radius, 1.0f, color );

        // next time 'round, draw the top of the cylinder
        center.z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();
			}	// end for i

			// draw centerline
      ICoord2D start, end;
      center = *draw->getPosition();
      TheTacticalView->worldToScreen( &center, &start );
      center.z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();
      TheTacticalView->worldToScreen( &center, &end );
			TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );

			break;

		}	// case CYLINDER

	} // end switch

	// draw any extents for things that are contained by this
	Object *obj = draw->getObject();
	if( obj )
	{
		ContainModuleInterface *contain = obj->getContain();

		if( contain )
			contain->iterateContained( drawContainedDrawable, userData, FALSE );

	}  // end if

}  // end drawDrawableExtents


void drawAudioLocations( Drawable *draw, void *userData );
// ------------------------------------------------------------------------------------------------
// Helper for drawAudioLocations
// ------------------------------------------------------------------------------------------------
static void drawContainedAudioLocations( Object *obj, void *userData )
{
  Drawable *draw = obj->getDrawable();
  
  if( draw )
    drawAudioLocations( draw, userData );
  
}  // end drawContainedAudio


//-------------------------------------------------------------------------------------------------
// Draw the location of audio objects in the world
//-------------------------------------------------------------------------------------------------
static void drawAudioLocations( Drawable *draw, void *userData )
{
  // draw audio for things that are contained by this
  Object *obj = draw->getObject();
  if( obj )
  {
    ContainModuleInterface *contain = obj->getContain();
    
    if( contain )
      contain->iterateContained( drawContainedAudioLocations, userData, FALSE );
    
  }  // end if

  const ThingTemplate * thingTemplate = draw->getTemplate();

  if ( thingTemplate == NULL || thingTemplate->getEditorSorting() != ES_AUDIO )
  {
    return; // All done
  }

  // Copied in hideously inappropriate code copying ways from DrawObject.cpp
  // Should definately be a global, probably read in from an INI file <gasp>
  static const Int poleHeight = 20;
  static const Int flagHeight = 10;
  static const Int flagWidth = 10;
  const Color color = GameMakeColor(0x25, 0x25, 0xEF, 0xFF);

  // Draw flag for audio-only objects:
  //  *
  //  * *
  //  *   *
  //  *     *
  //  *   *
  //  * *
  //  *
  //  *
  //  *
  //  *
  //  *

  Coord3D worldPoint;
  ICoord2D start, end;

  worldPoint = *draw->getPosition();
  TheTacticalView->worldToScreen( &worldPoint, &start );
  worldPoint.z += poleHeight;
  TheTacticalView->worldToScreen( &worldPoint, &end );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );
  
  worldPoint.z -= flagHeight / 2;
  worldPoint.x += flagWidth;
  TheTacticalView->worldToScreen( &worldPoint, &start );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );

  worldPoint.z -= flagHeight / 2;
  worldPoint.x -= flagWidth;
  TheTacticalView->worldToScreen( &worldPoint, &end );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );
}

//-------------------------------------------------------------------------------------------------
// Draw the radii of sounds attached to any type of object. 
//-------------------------------------------------------------------------------------------------
static void drawAudioRadii( const Drawable * drawable )
{
  
  // Draw radii, if sound is playing
  const AudioEventRTS * ambientSound = drawable->getAmbientSound();
  
  if ( ambientSound && ambientSound->isCurrentlyPlaying() )
  {
    const AudioEventInfo * ambientInfo = ambientSound->getAudioEventInfo();
    
    if ( ambientInfo == NULL )
    {
      // I don't think that's right...
      OutputDebugString( ("Playing sound has NULL AudioEventInfo?\n" ) );
      
      if ( TheAudio != NULL )
      {
        ambientInfo = TheAudio->findAudioEventInfo( ambientSound->getEventName() );
      }
    }
    
    if ( ambientInfo != NULL )
    {
      // Colors match those used in WorldBuilder
      drawDebugCircle( *drawable->getPosition(), ambientInfo->m_minDistance, 1.0f, GameMakeColor(0x00, 0x00, 0xFF, 0xFF) );
      drawDebugCircle( *drawable->getPosition(), ambientInfo->m_maxDistance, 1.0f, GameMakeColor(0xFF, 0x00, 0xFF, 0xFF) );
    }
  }
}

#endif

//-------------------------------------------------------------------------------------------------
/** An opportunity to draw something after all drawables have been drawn once */
//-------------------------------------------------------------------------------------------------
static void drawablePostDraw( Drawable *draw, void *userData )
{
	Real FXPitch = TheTacticalView->getFXPitch();
	if (draw->isDrawableEffectivelyHidden() || FXPitch < 0.0f)
		return;

	// -cinema: no health bars, ranks or captions over the units (-directorrecord keeps the bars,
	// Drawable::drawIconUI)
	if (CinemaDirector_hidesHud() && !TheGlobalData->m_directorRecord)
		return;

	// the shroud as GameClient::update's pass asked it, ahead of the draw (LOGIC-THREAD.md phase 3)
	Object* obj = draw->getObject();
#if defined(_DEBUG) || defined(_INTERNAL)
	ObjectShroudStatus ss = (!obj || !TheGlobalData->m_shroudOn) ? OBJECTSHROUD_CLEAR : draw->getShroudForDraw();
#else
	ObjectShroudStatus ss = (!obj) ? OBJECTSHROUD_CLEAR : draw->getShroudForDraw();
#endif
	if (ss > OBJECTSHROUD_PARTIAL_CLEAR)
		return;

	// draw the any "icon" UI for a drawable (health bars, veterency, etc);
	
	//*****
	//@TODO: Create a way to reject this call easily -- like objects that have no compatible modules.
	//*****
	//if( draw->getStatusBits() )
	//{
			draw->drawIconUI();
	//}

#if defined(_DEBUG) || defined(_INTERNAL)
	// debug collision extents
	if( TheGlobalData->m_showCollisionExtents )
	  drawDrawableExtents( draw, userData );

  if ( TheGlobalData->m_showAudioLocations )
    drawAudioLocations( draw, userData );
#endif

	// debug terrain normals at object positions
	if( TheGlobalData->m_showTerrainNormals )
	  drawTerrainNormal( draw, userData );

	TheGameClient->incrementRenderedObjectCount();

}  // end drawablePostDraw

//-------------------------------------------------------------------------------------------------
// Display AI debug visuals
//-------------------------------------------------------------------------------------------------
static void renderAIDebug( void )
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool W3DView::updateCameraMovements()
{
	Bool didUpdate = false;

	if (m_doingZoomCamera)
	{
		zoomCameraOneFrame();
		didUpdate = true;
	}
	if (m_doingPitchCamera)
	{
		pitchCameraOneFrame();
		didUpdate = true;
	}
	if (m_doingRotateCamera) {
		m_previousLookAtPosition = *getPosition();
		rotateCameraOneFrame();
		didUpdate = true;
	}
	// note: waypoint path movement is NOT stepped here anymore - it interpolates by
	// milliseconds, so W3DView::update() advances it every render frame with real
	// elapsed time.  Only the whole-frame-counting movers stay on the 33ms gate.
	if (m_doingScriptedCameraLock)
	{
		didUpdate = true;
	}
	return didUpdate;
}


/** This function performs all actions which affect the camera transform or 3D objects
	rendered in this frame.

   MW: I moved this code out out W3DView::draw() so that we can get final camera and object
   positions before any rendering begins.  This was necessary so that reflection textures
   (which update before the main rendering loop) could get a correct version of the scene.
   Without this change, the reflections were always 1 frame behind the non-reflected view.
*/
void W3DView::updateView(void)
{
	UPDATE();
}

void W3DView::updateCameraBesideTick( void )
{
	if (advanceCinematicCameraPicture(Clock_Milliseconds()))
	{
		// Publish only a transform/clip planes from the captured presentation clock.
		aimCamera(CAMERA_PRESENTED_BESIDE_TICK);
		m_recalcCamera = false;
		return;
	}
	// a slaved camera (the 3DS Max playback) looks its unit up through the script engine as it builds
	if (m_recalcCamera && !m_freeCamera && !m_isCameraSlaved)
		setCameraTransform();
	m_recalcCamera = false;
}

ICoord2D W3DView::overlayShift( void )
{
	ICoord2D shift = { 0, 0 };
	ICoord2D anchorNow;
	if( m_postDrawAnchorProjected && worldToScreenTriReturn( &m_postDrawAnchor, &anchorNow ) != WTS_INVALID )
	{
		shift.x = anchorNow.x - m_postDrawAnchorAt.x;
		shift.y = anchorNow.y - m_postDrawAnchorAt.y;
	}
	return shift;
}

/** Every drawable on the map, past its edge by the overscan and at any height. */
static void getWholeMapRegion( Region3D &wholeMap )
{
	TheTerrainRenderObject->getDrawnExtent( &wholeMap );
	wholeMap.lo.x -= DRAWABLE_OVERSCAN;
	wholeMap.lo.y -= DRAWABLE_OVERSCAN;
	wholeMap.hi.x += DRAWABLE_OVERSCAN;
	wholeMap.hi.y += DRAWABLE_OVERSCAN;
	wholeMap.lo.z -= 999999.0f;
	wholeMap.hi.z += 999999.0f;
}

DECLARE_PERF_TIMER(W3DView_updateView)
void W3DView::update(void)
{
	USE_PERF_TIMER(W3DView_updateView)
	// The camera transform is rebuilt once, here, rather than at every setter that dirtied it.
	// Setting angle, pitch and zoom in one breath used to build it three times.
	captureCinematicCameraEligibility(CinematicCameraModeForClientUpdate());

	// the bar coming, going, dropping low or changing layout moves the open view's edges, and the
	// camera's limits with them
	if (m_cameraConstraintValid && !m_freeCamera && TheGlobalData->m_useCameraConstraints && TheGlobalData->m_cameraBoundaryMargin <= 0)
	{
		const IRegion2D open = cameraOpenView( m_originX, m_originY, getWidth(), getHeight() );
		if (open.lo.x != m_cameraConstraintOpen.lo.x || open.lo.y != m_cameraConstraintOpen.lo.y
				|| open.hi.x != m_cameraConstraintOpen.hi.x || open.hi.y != m_cameraConstraintOpen.hi.y)
		{
			m_cameraConstraintValid = false;
			m_recalcCamera = true;
		}
	}

	Bool recalcCamera = m_recalcCamera;
	Bool didScriptedMovement = false;
#ifdef LOG_FRAME_TIMES
	Int64 curTime64,freq64;
	static Int64 prevTime64=0;
	freq64 = Clock_Ticks_Per_Second();
	curTime64 = Clock_Ticks();
	freq64 /= 1000;

	Int elapsedTimeMs = (curTime64 - prevTime64)/freq64;
	prevTime64 = curTime64;

#endif

//	Int elapsedTimeMs = CAMERA_STEP_MSEC; // Assume a constant time flow.  It just works out better.  jba.

	// The camera smoothing and scripted one-frame movements below were tuned for one
	// call per 30Hz engine tick; update() now runs once per render frame. Step them on
	// the original wall-clock cadence so camera motion speed is framerate-independent,
	// while the camera transform itself still updates every render frame.
	static UnsignedInt prevCameraStepTime = 0;
	const Bool pictureClock = onPictureClock( this );
	UnsignedInt nowCameraStepTime = cameraClockMilliseconds( this );
	Bool stepTime = (nowCameraStepTime - prevCameraStepTime) >= (UnsignedInt)CAMERA_STEP_MSEC;
	// During a scripted frozen-time pan, W3DDisplay::draw's inner loop calls us and
	// paces itself to ~30fps already; gating on top of that ran the pan at half speed.
	if (isTimeFrozen() && !isCameraMovementFinished())
		stepTime = TRUE;
	Int pictureScriptedSteps = 0;	// scripted steps this picture owes: a retail frame is GAME_SPEED_PERCENT / 100 of them
	if (pictureClock)
	{
		// a recorded logic frame steps once, on its last picture: not on a -recordfps picture before it,
		// whose 16 or 17 ms would put the step on every second picture in a phase that drifts, nor on a
		// -directorrecord pane's second draw.  Once a retail frame, every second logic frame, like the
		// wall clock's step
		static UnsignedInt steppedFrame = 0xFFFFFFFFu;
		const UnsignedInt retailFrame = TheGameLogic->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
		stepTime = GameEngine_videoPicture() == GameEngine_videoPictures() - 1 && retailFrame != steppedFrame;
		if (stepTime)
		{
			steppedFrame = retailFrame;
			static Int pictureStepHundredths = 0;
			pictureStepHundredths += GAME_SPEED_PERCENT;
			while (pictureStepHundredths >= 100)
			{
				pictureStepHundredths -= 100;
				++pictureScriptedSteps;
			}
		}
		prevCameraStepTime = nowCameraStepTime;
	}
	else if (stepTime)
	{
		// carry the remainder instead of discarding it: with a render cadence that is not
		// a multiple of 33ms (the shell caps at 45fps), discarding ran the steppers at a
		// fraction of real speed and beat against the render rate as visible judder
		prevCameraStepTime += (UnsignedInt)CAMERA_STEP_MSEC;
		if (nowCameraStepTime - prevCameraStepTime >= (UnsignedInt)CAMERA_STEP_MSEC)
			prevCameraStepTime = nowCameraStepTime;	// fell far behind (hitch, pause) - resync
	}

	// the scripted waypoint pan interpolates by milliseconds, so it does not need the
	// 33ms gate at all: advance it below by the real time this render frame took, which
	// is what makes shell-map camera moves smooth at any framerate
	static UnsignedInt prevWaypointTime = 0;
	const Bool resyncScripted = s_resyncScriptedClock;
	s_resyncScriptedClock = FALSE;
	if (resyncScripted)
		prevWaypointTime = nowCameraStepTime;	// the fast branch already stepped that time
	Int waypointElapsedMs = (Int)(nowCameraStepTime - prevWaypointTime);
	prevWaypointTime = nowCameraStepTime;
	if (waypointElapsedMs < 0)
		waypointElapsedMs = 0;
	if (waypointElapsedMs > 100)
		waypointElapsedMs = 100;	// a hitch should not teleport the camera down the path

	/* EA stepped a scripted move once an engine frame, so a move kept time with the script's timers at
		 whatever speed the map ran.  On the wall clock it arrives early in a cinematic that slowed the game
		 and late at a fast game speed or replay speed, and the timer that starts the next shot cuts it off
		 (GameEngine_missionTimeRate follows the pacer both ways).  A pan that froze the
		 logic has no other clock, and a recorded picture is a logic frame already.  The script's timers count
		 game time, GAME_SPEED_PERCENT of the wall's, so the move does too. */
	const Real gameSpeedRate = (Real)GAME_SPEED_PERCENT / 100.0f;
	const Real scriptedRate = isTimeFrozen() && !isCameraMovementFinished() ? 1.0f
		: pictureClock ? gameSpeedRate : GameEngine_missionTimeRate() * gameSpeedRate;
	static Real scriptedWaypointMs = 0.0f;
	if (resyncScripted)
		scriptedWaypointMs = 0.0f;
	scriptedWaypointMs += waypointElapsedMs * scriptedRate;
	const Int scriptedElapsedMs = (Int)scriptedWaypointMs;
	scriptedWaypointMs -= scriptedElapsedMs;
	Real scriptedCameraPhase = (Real)(nowCameraStepTime - prevCameraStepTime) / (Real)CAMERA_STEP_MSEC;
	Real scriptedCameraStepMS = (Real)CAMERA_STEP_MSEC;
	// a recorded picture steps on its logic frame's last picture (above), so its steps are counted there
	Int scriptedSteps = pictureClock ? pictureScriptedSteps : ( stepTime ? 1 : 0 );
	// a frozen pan while a video records keeps one step a call (stepTime is forced on above): the encode
	// runs slower than the wall, and the wall's time would hand each picture several steps
	const Bool recordedFrozenPan = isTimeFrozen() && !isCameraMovementFinished() && GameEngine_isVideoFrame();
	if (!pictureClock && !recordedFrozenPan)
	{
		/* As many steps as the scaled time holds, at every rate, 1.0 included (20 ticks a second, a frozen
			 pan), so a fast game speed under a slow picture rate keeps up (200 percent at 12 pictures is 5
			 steps a picture).  No cap on the steps: waypointElapsedMs is held to 100 ms above, which is
			 what keeps a hitch's backlog from playing a later move too fast. */
		// a retail frame exactly (33.3 ms), not the gate's whole 33, so a pan ends with the script's timers
		const Real RETAIL_STEP_MS = 1000.0f / (Real)RETAIL_LOGICFRAMES_PER_SECOND;
		static Real scriptedStepMs = 0.0f;
		if (resyncScripted)
			scriptedStepMs = 0.0f;
		scriptedStepMs += waypointElapsedMs * scriptedRate;
		scriptedSteps = 0;
		while (scriptedStepMs >= RETAIL_STEP_MS)
		{
			scriptedStepMs -= RETAIL_STEP_MS;
			++scriptedSteps;
		}
		scriptedCameraPhase = scriptedStepMs / RETAIL_STEP_MS;
		scriptedCameraStepMS = RETAIL_STEP_MS;
	}

	IRegion2D dirtyTerrain;
	if (TheTerrainRenderObject->doesNeedFullUpdate()) {
		RefRenderObjListIterator *it = W3DDisplay::m_3DScene->createLightsIterator();
		TheTerrainRenderObject->updateCenter(m_3DCamera, it);
		if (it)
		{
		 W3DDisplay::m_3DScene->destroyLightsIterator(it);
		 it = NULL;
		}
	}
	else if (TheTerrainRenderObject->takeDirtyRegion(dirtyTerrain)) {
		/* Ground that moved since the last frame - a building foundation flattening its footprint,
			 mostly.  Rebuilt here rather than through the whole-map path above, which costs 61 ms and
			 is a stutter the player sees.  Skipped entirely while a full update is already pending,
			 because that redoes everything anyway. */
		RefRenderObjListIterator *it = W3DDisplay::m_3DScene->createLightsIterator();
		TheTerrainRenderObject->doPartialUpdate(dirtyTerrain, TheTerrainRenderObject->getMap(), it);
		if (it)
		{
			W3DDisplay::m_3DScene->destroyLightsIterator(it);
			it = NULL;
		}
	}

	/* The freecam owns the view outright: no lock, no script, no shake, no height settle.  The look
		 point is left where it was, and every drawable on the map is updated, not just the ones under
		 the player's frame, because the freecam can see the whole map at once. */
	if (m_freeCamera)
	{
		if (!m_freeCameraScripted)
			stepFreeCamera();
		setFreeCameraTransform();
		m_recalcCamera = false;
		if (TheScriptEngine->isTimeFast() || TheTerrainRenderObject == NULL || TheTerrainRenderObject->getMap() == NULL)
			return;
		Region3D wholeMap;
		getWholeMapRegion( wholeMap );
		if (drawsDrawables())
			drawDrawablesInRegion( wholeMap, this );
		return;
	}

	static Real followFactor = -1;
	ObjectID cameraLock = getCameraLock();
	if (cameraLock == INVALID_ID) 
	{
		followFactor = -1;
	}
	// The lock follows on every render frame, each per-retail-frame factor scaled to this frame's
	// length (1-(1-f)^steps), so it keeps retail's pull at any frame rate. Stepping it once a retail
	// frame while the unit moved every logic frame, twice as often at 60 ticks a second, put the camera
	// a frame behind on every second one, a 2:1 judder. With smooth motion on it aims at the drawable's blended position as well, except
	// on a picture a whole tick behind, which captured nothing and would find a stale one.
	// The steps count game time, as a scripted move's do: the unit moves GAME_SPEED_PERCENT of retail's
	// way each wall second, and a pull counted on the wall alone fell behind it and let it slide off.
	const Bool smoothLock = TheSmoothMotionActive && TheSmoothMotionAlpha < 1.0f;
	const Real lockSteps = (Real)waypointElapsedMs * scriptedRate / (Real)CAMERA_STEP_MSEC;
	auto perStep = [lockSteps](Real f) -> Real { return 1.0f - powf(1.0f - f, lockSteps); };
	if (lockSteps > 0.0f && cameraLock != INVALID_ID)
	{
		m_doingMoveCameraOnWaypointPath = false;
		m_CameraArrivedAtWaypointOnPathFlag = false;

		Object* cameraLockObj = TheGameLogic->findObjectByID(cameraLock);
		Bool loseLock = false;

		// check if object has been destroyed or is dead -> lose lock
		if (cameraLockObj == NULL)
		{
			loseLock = true;
		}
#if 0
		else
		{
			AIUpdateInterface *ai = cameraLockObj->getAIUpdateInterface();
			if (ai && ai->isDead())
				loseLock = true;
		}
#endif


		if (loseLock)
		{
			setCameraLock(INVALID_ID);
			setCameraLockDrawable(NULL);
			followFactor = -1;
		}
		else
		{
			if (followFactor<0) {
				followFactor = 0.05f;
			} else {
				followFactor += 0.05f * lockSteps;
				if (followFactor>1.0f) followFactor = 1.0f;
			}
			if (getCameraLockDrawable() != NULL)
			{
				Drawable* cameraLockDrawable = (Drawable *)getCameraLockDrawable();

				if (!cameraLockDrawable)
				{
					setCameraLockDrawable(NULL);
				}
				else
				{
					Coord3D pos;
					Real boundingSphereRadius;
					Matrix3D transform;
					// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
					if (cameraLockDrawable->clientOnly_getFirstRenderObjInfo(&pos, &boundingSphereRadius, &transform))
					{
						Coord3D shown;
						if (smoothLock && cameraLockDrawable->getSmoothMotionPosition(TheSmoothMotionAlpha, &shown))
						{
							const Coord3D *logicPos = cameraLockDrawable->getPosition();
							pos.x += shown.x - logicPos->x;
							pos.y += shown.y - logicPos->y;
							pos.z += shown.z - logicPos->z;
						}
						Vector3 zaxis(0,0,1);

						Vector3 objPos;
						objPos.X = pos.x;
						objPos.Y = pos.y;
						objPos.Z = pos.z;

						//get position of top of object, assuming world z roughly along local z.
						objPos += boundingSphereRadius * 1.0f * zaxis;
						Vector3 objview = transform.Get_X_Vector();	//get view vector of object
						//move camera back behind object far enough not to intersect bounding sphere
						Vector3 camtran = objPos - objview * boundingSphereRadius*4.5f;

						Vector3 prevCamTran = m_3DCamera->Get_Position();	//get current camera position.

						Vector3 tranDiff = (camtran - prevCamTran);	//vector old position to new position.

						camtran = prevCamTran + tranDiff * perStep(0.1f);	//slowly move camera to new position.

						Matrix3D camXForm;
						camXForm.Look_At(camtran,objPos,0);
						m_3DCamera->Set_Transform(camXForm);

						recalcCamera = false;	//we already did it
					}
				}
			}
			else
			{	Coord3D objpos = *cameraLockObj->getPosition();
				if (smoothLock && cameraLockObj->getDrawable() != NULL)
					cameraLockObj->getDrawable()->getSmoothMotionPosition(TheSmoothMotionAlpha, &objpos);
				Coord3D curpos = *getPosition();
				// don't "snap" directly to the pos, but move there smoothly.
				Real snapThreshSqr = sqr(TheGlobalData->m_partitionCellSize);
				Real curDistSqr = sqr(curpos.x - objpos.x) + sqr(curpos.y - objpos.y);
				if ( m_snapImmediate)
				{
					// close enough.
					curpos.x = objpos.x;
					curpos.y = objpos.y;
				}
				else
				{
//					Real ratio = 1.0f - snapThreshSqr/curDistSqr;
					Real dx = objpos.x-curpos.x;
					Real dy = objpos.y-curpos.y;
					if (m_lockType == LOCK_TETHER)
					{
						//snapThreshSqr = sqr( m_lockDist * TheGlobalData->m_partitionCellSize );
						if (curDistSqr >= snapThreshSqr)
						{
							Real ratio = 1.0f - snapThreshSqr/curDistSqr;
							
							// move halfway there.
							curpos.x += dx*ratio*perStep(0.5f);
							curpos.y += dy*ratio*perStep(0.5f);
						}
						else
						{
							// we're inside our 'play' tolerance.  Move slowly to the obj
							Real ratio = perStep(0.01f * m_lockDist);
							Real dx = objpos.x-curpos.x;
							Real dy = objpos.y-curpos.y;
							curpos.x += dx*ratio;
							curpos.y += dy*ratio;
						}
					}
					else
					{
						curpos.x += dx*perStep(followFactor);
						curpos.y += dy*perStep(followFactor);
					}
				}
				if (!(TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript()) && !TheGameLogic->isGamePaused()) {
					m_previousLookAtPosition = *getPosition();
				}
				setPosition(&curpos);

				if (m_lockType == LOCK_FOLLOW)
				{
					// camera follow objects if they are flying
					if (cameraLockObj->isUsingAirborneLocomotor() && cameraLockObj->isAboveTerrainOrWater())
					{
						Matrix3D camXForm;
						Real oldZRot = m_angle;
						Real idealZRot = cameraLockObj->getOrientation() - M_PI_2;
						normAngle(oldZRot);
						normAngle(idealZRot);
						Real diff = idealZRot - oldZRot;
						normAngle(diff);

						if (m_snapImmediate)
						{
							m_angle = idealZRot;
						}
						else
						{
							m_angle += diff * perStep(0.1f);
						}
						normAngle(m_angle);
					}
				}
				if (m_snapImmediate)
					m_snapImmediate = FALSE;

				m_groundLevel = objpos.z;
				didScriptedMovement = true;
				recalcCamera = true;
			}
		}
	}	

	Bool scriptMovesAllowed = CinematicCameraMovesAllowed(TheGameLogic->isGamePaused(),
		TheScriptEngine->isTimeFrozenDebug(), TheScriptEngine->isTimeFrozenScript());

	// the waypoint pan is ms-interpolated: advance it by the real time this render frame
	// took, every render frame - no 33ms gate, no judder (rotate still owns the camera
	// when both are scripted, as before)
	if (scriptMovesAllowed && m_doingMoveCameraOnWaypointPath && !m_doingRotateCamera) {
		m_previousLookAtPosition = *getPosition();
		moveAlongWaypointPath(scriptedElapsedMs);
		didScriptedMovement = true;
		recalcCamera = true;
	}

	if (scriptedSteps > 0 && scriptMovesAllowed) {
		// If we aren't frozen for debug, allow the camera to follow scripted movements.
		for (Int step = 0; step < scriptedSteps; ++step) {
			if (updateCameraMovements()) {
				didScriptedMovement = true;
				recalcCamera = true;
			}
		}
	} else {
		if (isDoingScriptedCamera()) {
			didScriptedMovement = true; // don't mess up the scripted movement
		}
	}
	//
	// Process camera shake
	/// @todo Make this framerate-independent
	//
	if (stepTime)
	{
		if (m_shakeIntensity > 0.01f)
		{
			m_shakeOffset.x = m_shakeIntensity * m_shakeAngleCos;
			m_shakeOffset.y = m_shakeIntensity * m_shakeAngleSin;

			// fake a stiff spring/damper.  A big kick settles at EA's rate and what is left of it rumbles
			// on: the damping eases from 0.75 a step at an intensity of two or more to 0.88 near rest, so
			// a heavy blast trails off over about a second instead of stopping dead after half of one.  A
			// kick (shake) keeps the hard rate all the way down: over in a quarter of a second, no rumble.
			const Real HARD_DAMPING = 0.75f;
			const Real TAIL_DAMPING = m_shakeKick ? HARD_DAMPING : 0.88f;
			const Real hardness = WWMath::Clamp(m_shakeIntensity * 0.5f, 0.0f, 1.0f);
			const Real dampingCoeff = TAIL_DAMPING + (HARD_DAMPING - TAIL_DAMPING) * hardness;
			m_shakeIntensity *= dampingCoeff;

			// spring is so "stiff", it pulls 180 degrees opposite each frame
			m_shakeAngleCos = -m_shakeAngleCos;
			m_shakeAngleSin = -m_shakeAngleSin;

			recalcCamera = true;
		}
		else
		{
			m_shakeIntensity = 0.0f;
			m_shakeOffset.x = 0.0f;
			m_shakeOffset.y = 0.0f;
			m_shakeKick = FALSE;
		}
	}

	//Process New C3 Camera Shaker system
	if (CameraShakerSystem.IsCameraShaking())
	{
		recalcCamera = true;
	}

	/*
	 * In order to have the camera follow the terrain in a non-dizzying way, we will have a
	 * "desired height" value that the user sets.  While scrolling, the actual height (set by
	 * zoom) will not get updated unless we are scrolling uphill and our view either goes
	 * underground or higher than the max allowed height.  When the camera is at rest (not
	 * scrolling), the zoom will move toward matching the desired height.
	 */
	//
	// While a wheel zoom is held on the cursor, the ground height is the one under the camera when
	// the wheel turned.  Read afresh, it closed a loop: the settle moved the zoom, holdZoomAnchor
	// moved the camera to keep the cursor's ground still, the camera stood over other ground, the
	// highest of the five samples jumped, and the settle went the other way.  Zoomed in on uneven
	// ground that never stopped, and the camera rocked forward and back.
	//
	// The isometric camera holds its height over the view's ground level instead, for the reason
	// IsometricFrameFit gives: following the hills made the picture grow and shrink under the pan.
	//
	if (wantsIsometric())
		m_terrainHeightUnderCamera = m_groundLevel;
	else
		m_terrainHeightUnderCamera = m_zoomAnchorValid ? m_zoomAnchorTerrainHeight : getHeightAroundPos(m_pos.x, m_pos.y);
	m_currentHeightAboveGround = m_cameraOffset.z * m_zoom - m_terrainHeightUnderCamera;
	const Real zoomBeforeSettle = m_zoom;
	//
	// The settle below is an exponential approach tuned for one 30Hz step. Gating it on
	// stepTime made the zoom crawl in visible 30Hz jumps on a faster display; run it every
	// render frame instead and convert m_cameraAdjustSpeed into the equivalent rate for the
	// time this frame actually took, so the zoom is smooth and its speed stays the same.
	//
	static UnsignedInt prevZoomStepTime = 0;
	Real zoomSteps = (Real)(nowCameraStepTime - prevZoomStepTime) / (Real)CAMERA_STEP_MSEC;
	prevZoomStepTime = nowCameraStepTime;
	// first frame ever, or a hitch: take one plain step.  A recorded picture's second draw, a
	// -directorrecord pane, is no time at all and takes none
	if ((zoomSteps <= 0.0f && !pictureClock) || zoomSteps > 10.0f)
		zoomSteps = 1.0f;
	Real cameraAdjustSpeed = 1.0f - (Real)pow(1.0f - TheGlobalData->m_cameraAdjustSpeed, zoomSteps);
	// The director asks for a slower settle: at CameraAdjustSpeed's third of a second every ridge
	// the five height samples crossed during a glide stepped the picture in and out.
	if (m_heightSettleSeconds > 0.0f)
		cameraAdjustSpeed = 1.0f - expf(-zoomSteps * CAMERA_STEP_MSEC / (1000.0f * m_heightSettleSeconds));
	if (TheTerrainLogic && TheGlobalData && TheInGameUI && m_okToAdjustHeight && !TheGameLogic->isGamePaused())
	{
		Real desiredHeight = (m_terrainHeightUnderCamera + m_heightAboveGround);
		Real desiredZoom = desiredHeight / m_cameraOffset.z;
  	// TheSuperHackers @bugfix Watching a replay pinned the height to whatever the camera happened
  	// to be at, so the camera stopped following the terrain under it for the whole playback.
  	if (didScriptedMovement)
  	{
  		// if we are in a scripted camera movement, take its height above ground as our desired height.
  		m_heightAboveGround = m_currentHeightAboveGround;
			//DEBUG_LOG(("Frame %d: height above ground: %g %g %g %g\n", TheGameLogic->getFrame(), m_heightAboveGround,
			//	m_cameraOffset.z, m_zoom, m_terrainHeightUnderCamera));
  	}
		if (TheInGameUI->isScrolling())
		{
			// if scrolling, only adjust if we're too close or too far
			if (m_scrollAmount.length() < m_scrollAmountCutoff || (m_currentHeightAboveGround < m_minHeightAboveGround) || (TheGlobalData->m_enforceMaxCameraHeight && m_currentHeightAboveGround > m_maxHeightAboveGround * ZOOM_OUT_LIMIT_FACTOR))
			{
				Real zoomAdj = (desiredZoom - m_zoom)*cameraAdjustSpeed;
				if (fabs(zoomAdj) >= 0.0001)	// only do positive
				{
					m_zoom += zoomAdj;
					recalcCamera = true;
				}
				m_scrollWheelHeight = 0.0f;
			}
			else if (m_scrollWheelHeight != 0.0f)
			{
				// the wheel still moves the camera while it pans; the terrain under it does not
				Real heightAdj = m_scrollWheelHeight*cameraAdjustSpeed;
				if (fabs(heightAdj) < 0.01f)
					heightAdj = m_scrollWheelHeight;
				m_scrollWheelHeight -= heightAdj;
				m_zoom += heightAdj / m_cameraOffset.z;
				recalcCamera = true;
			}
		}
		else
		{
			m_scrollWheelHeight = 0.0f;
			// we're not scrolling; settle toward desired height above ground
			Real zoomAdj = (m_zoom - desiredZoom)*cameraAdjustSpeed;
			Real zoomAdjAbs = fabs(zoomAdj);
			if (zoomAdjAbs >= 0.0001 && !didScriptedMovement)
			{
				//DEBUG_LOG(("W3DView::update() - m_zoom=%g, desiredHeight=%g\n", m_zoom, desiredZoom));
				m_zoom -= zoomAdj;
				recalcCamera = true;
			}
		}
	}
	if (m_zoomAnchorValid)
		holdZoomAnchor( m_zoom != zoomBeforeSettle && !didScriptedMovement );
	if (TheScriptEngine->isTimeFast()) {
		return; // don't draw - makes it faster :) jba.
	}
	
	if (updateCinematicCameraPose(scriptedCameraPhase, scriptMovesAllowed,
		!(isTimeFrozen() && !isCameraMovementFinished())))
		recalcCamera = true;
	m_cinematicCameraExtraPictures = m_cinematicCameraPoseValid && scriptMovesAllowed && !pictureClock
		&& !(isTimeFrozen() && !isCameraMovementFinished());
	m_cinematicCameraClockTime = nowCameraStepTime;
	m_cinematicCameraClockPhase = CinematicCameraProgress::clamp(scriptedCameraPhase);
	// Preserve the active clock's exact interval: wall clock steps use 1000/30, a recorded picture's phase 33.
	m_cinematicCameraClockRate = scriptedRate * CAMERA_STEP_MSEC / scriptedCameraStepMS;

	// (gth) C&C3 if m_isCameraSlaved then force the camera to update each frame
	if ((recalcCamera) || (m_isCameraSlaved) || wantsIsometric() != m_isometricApplied) {
		setCameraTransform();
	}
	m_recalcCamera = false;


#ifdef DO_SEISMIC_SIMULATIONS
  // Give the terrain a chance to refresh animaing (Seismic) regions, if any.
  TheTerrainVisual->updateSeismicSimulations();
	m_lastPickValid = false;	// the ground moved under the cached pick, on no logic frame of its own
#endif
  
	/* -directorrecord's corner window draws first on its client frames and takes the frame's one
		 drawable update, so it poses the whole map: under its own camera alone, a unit on the main
		 picture and off the window's would keep its last pose for as long as the window was up.
		 -recordfps's pictures of one tick share its drawable update the same way, and a -cinema script may
		 cut to another camera between them: a missile out of the first one's sight lost its skin's lamps in all. */
	Region3D axisAlignedRegion;
	if ((TheObserverCamera.isWindowDrawn() || GameEngine_videoPictures() > 1) && TheTerrainRenderObject != NULL && TheTerrainRenderObject->getMap() != NULL)
		getWholeMapRegion(axisAlignedRegion);
	else
		getAxisAlignedViewRegion(axisAlignedRegion);

	// render all of the visible Drawables
	/// @todo this needs to use a real region partition or something
	if (drawsDrawables())
		drawDrawablesInRegion( axisAlignedRegion, this );
}

//-------------------------------------------------------------------------------------------------
/** Find region which contains all drawables in 3D space. */
//-------------------------------------------------------------------------------------------------
void W3DView::getAxisAlignedViewRegion(Region3D &axisAlignedRegion)
{
	//
	// get the 4 points in 3D space of the 4 corners of the view, we will use a z = 0.0f
	// value so that we can get everything ... even stuff below the terrain
	//
	Coord3D box[ 4 ];
	getScreenCornerWorldPointsAtZ( &box[ 0 ], &box[ 1 ], &box[ 2 ], &box[ 3 ], 0.0f );

	//
	// take those 4 corners projected into the world and create an axis aligned bounding
	// box, we will use this box to iterate the drawables in 3D space
	//
	axisAlignedRegion.lo = box[ 0 ];
	axisAlignedRegion.hi = box[ 0 ];
	for( Int i = 0; i < 4; i++ )
	{

		if( box[ i ].x < axisAlignedRegion.lo.x )
			axisAlignedRegion.lo.x = box[ i ].x;
		if( box[ i ].y < axisAlignedRegion.lo.y )
			axisAlignedRegion.lo.y = box[ i ].y;
		if( box[ i ].x > axisAlignedRegion.hi.x )
		  axisAlignedRegion.hi.x = box[ i ].x;
		if( box[ i ].y > axisAlignedRegion.hi.y )
		  axisAlignedRegion.hi.y = box[ i ].y;

	}  // end for i

	// low and high regions will be based of the extent of the map
	Region3D mapExtent;
	Real safeValue = 999999;
	TheTerrainLogic->getExtent( &mapExtent );
	axisAlignedRegion.lo.z = mapExtent.lo.z - safeValue;
	axisAlignedRegion.hi.z = mapExtent.hi.z + safeValue;

	// we want to overscan a little bit so that we get objects that are partially offscreen
	axisAlignedRegion.lo.x -= (DRAWABLE_OVERSCAN + m_guardBandBias.x);
	axisAlignedRegion.lo.y -= (DRAWABLE_OVERSCAN + m_guardBandBias.y + 60.0f );
	axisAlignedRegion.hi.x += (DRAWABLE_OVERSCAN + m_guardBandBias.x);
	axisAlignedRegion.hi.y += (DRAWABLE_OVERSCAN + m_guardBandBias.y);

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setFadeParameters(Int fadeFrames, Int direction)
{
	ScreenBWFilter::setFadeParameters(fadeFrames, direction);
	ScreenCrossFadeFilter::setFadeParameters(fadeFrames,direction);
}

void W3DView::setFilterTear( Int look, Int picture )
{
	ScreenBWFilter::setTear( look, picture );
}

void W3DView::set3DWireFrameMode(Bool enable)
{
	m_nextWireFrameEnabled = enable;
}

//-------------------------------------------------------------------------------------------------
/** Sets the view filter mode. */
//-------------------------------------------------------------------------------------------------
void W3DView::setViewFilterPos(const Coord3D *pos)
{
	ScreenMotionBlurFilter::setZoomToPos(pos);
}
//-------------------------------------------------------------------------------------------------
/** Sets the view filter mode. */
//-------------------------------------------------------------------------------------------------
Bool W3DView::setViewFilterMode(enum FilterModes filterMode)
{
	FilterModes oldMode = m_viewFilterMode;	//save previous mode in case setup fails.

	m_viewFilterMode = filterMode;
	if (m_viewFilterMode != FM_NULL_MODE && 
		m_viewFilter != FT_NULL_FILTER) {
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{	//setup failed so restore previous mode.
			m_viewFilterMode = oldMode;
			return FALSE;
		}
	}
	return TRUE;
}
//-------------------------------------------------------------------------------------------------
/** Sets the view filter. */
//-------------------------------------------------------------------------------------------------
Bool W3DView::setViewFilter(enum FilterTypes filter)
{
	LOGIC_CENSUS( CENSUS_TACTICALVIEW );
	FilterTypes oldFilter = m_viewFilter;	//save previous filter in case setup fails.

	m_viewFilter = filter;
	if (m_viewFilterMode != FM_NULL_MODE && 
		m_viewFilter != FT_NULL_FILTER) {
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{	//setup failed so restore previous mode.
			m_viewFilter = oldFilter;
			return FALSE;
		};
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Calculates how many pixels we scrolled since last frame for motion blur calculations. */
//-------------------------------------------------------------------------------------------------
void W3DView::calcDeltaScroll(Coord2D &screenDelta)
{
	screenDelta.x = 0;
	screenDelta.y = 0;
	Vector3 prevPos(m_previousLookAtPosition.x,m_previousLookAtPosition.y, m_groundLevel);
	Vector3 prevScreen;
	if (m_3DCamera->Project( prevScreen, prevPos ) != CameraClass::INSIDE_FRUSTUM)
	{
		return;
	}
	Vector3 pos(m_pos.x,m_pos.y, m_groundLevel);
	Vector3 screen;
	if (m_3DCamera->Project( screen, pos ) != CameraClass::INSIDE_FRUSTUM)
	{
		return;
	}
	screenDelta.x = screen.X-prevScreen.X;
	screenDelta.y = screen.Y-prevScreen.Y;
}


//-------------------------------------------------------------------------------------------------
/** One world-space segment, projected and clipped to the screen. The AI path overlay above spells
	* this out by hand; the lane overlay below draws hundreds of segments a frame and wants it once. */
//-------------------------------------------------------------------------------------------------
static void drawWorldLine( View *view, IRegion2D *clipRegion, const Coord3D *a, const Coord3D *b,
													 UnsignedInt color )
{
	ICoord2D start, end, clipStart, clipEnd;
	Bool onScreenA = view->worldToScreen( a, &start );
	Bool onScreenB = view->worldToScreen( b, &end );
	if( !onScreenA && !onScreenB )
		return;

	if( ClipLine2D( &start, &end, &clipStart, &clipEnd, clipRegion ) )
		TheDisplay->drawLine( clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, 1.0f, color );
}

//-------------------------------------------------------------------------------------------------
/** Draw member for the W3D window, this will literally draw the window
  * for this view */
//-------------------------------------------------------------------------------------------------
void W3DView::drawView( void )
{
	DRAW();
}

DECLARE_PERF_TIMER(W3DView_drawView)

#ifdef DEBUG_LOGGING
extern Real ThePostChainMS;
extern Real TheIconDrawMS;
static Real viewElapsedMS( const Int64 &from, const Int64 &to )
{
	Int64 freq;
	freq = Clock_Ticks_Per_Second();
	if( freq < 1 )
		return 0.0f;
	return (Real)((double)(to - from) * 1000.0 / (double)freq);
}
#endif

//-------------------------------------------------------------------------------------------------
/** LOGIC-THREAD.md phase 3.  The post draw over the finished world - health bars, ranks, ammo, the
	* capture clock, captions, group numbers - asks each object what to show, so it runs here, at the
	* sync point before the render, and records what it draws; draw replays it where it always went.
	* The view's camera is the one updateViews left, which the render draws with. */
//-------------------------------------------------------------------------------------------------
void W3DView::recordPostDraw( void )
{
	// a view filter draws the camera's locked object on its own, over the filtered scene (draw)
	const Object *cameraLockObj = getCameraLock() != INVALID_ID ? TheGameLogic->findObjectByID( getCameraLock() ) : NULL;
	m_cameraLockDrawForDraw = cameraLockObj ? cameraLockObj->getDrawable() : NULL;

	Region3D axisAlignedRegion;
	getAxisAlignedViewRegion(axisAlignedRegion);

	TheGameClient->resetRenderedObjectCount();
	// the post draw is where health bars are drawn, and each one records where it landed
	TheGameClient->clearHealthBarPickRegions();
#ifdef DEBUG_LOGGING
	Int64 tIconStart = Clock_Ticks();
#endif
	TheDisplay->beginRecording( &m_postDraw );
	// a crowd's health bars are three rectangles each, and one after another they are one draw
	TheDisplay->beginBatch2D();
	TheGameClient->iterateDrawablesInRegion( &axisAlignedRegion, drawablePostDraw, this );
	TheGameClient->flushTextBearingDrawables();
	TheDisplay->endBatch2D();
	TheDisplay->endRecording();

	// a picture drawn again beside the tick (phase 4) moves this list with its camera, by how far
	// the ground under the camera moved on the screen
	getPosition( &m_postDrawAnchor );
	m_postDrawAnchor.z = cameraGroundHeight( m_postDrawAnchor.x, m_postDrawAnchor.y );
	m_postDrawAnchorProjected = worldToScreenTriReturn( &m_postDrawAnchor, &m_postDrawAnchorAt ) != WTS_INVALID;
#ifdef DEBUG_LOGGING
	TheIconDrawMS = viewElapsedMS( tIconStart, Clock_Ticks() );
#endif
}

/* LOGIC-THREAD.md phase 3, step 3b: the locked drawable is left out of a filtered scene and drawn alone
	 over it by hiding its render objects.  It used to go through Drawable::setDrawableHidden, which writes
	 a field the tick writes beside the render and deselected the unit for the frame; shown again, the
	 render objects take the drawable's own look. */
static void hideLockedDrawable( Drawable *draw, Bool hide )
{
	for( DrawModule **dm = draw->getDrawModulesNonDirty(); *dm; ++dm )
	{
		ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		if( di )
			di->setHidden( hide );
	}
}

void W3DView::draw( void )
{
	USE_PERF_TIMER(W3DView_drawView)
	if (!s_matchFirstDrawLogged && this == TheTacticalView && TheGameLogic && TheGameLogic->isInGame()
		&& !TheGameLogic->isInShellGame() && !TheGameLogic->isLoadingMap() && TheTerrainLogic)
	{
		s_matchFirstDrawLogged = TRUE;
		Region3D extent;
		TheTerrainLogic->getExtent( &extent );
		DEBUG_LOG(( "CAMERA FIRST DRAW look point %.1f %.1f, map %.1f %.1f to %.1f %.1f, logic frame %d\n",
			m_pos.x, m_pos.y, extent.lo.x, extent.lo.y, extent.hi.x, extent.hi.y, TheGameLogic->getFrame() ));
	}
	Bool skipRender = false;
	Bool doExtraRender = false;
	CustomScenePassModes customScenePassMode  = SCENE_PASS_DEFAULT;
	Bool preRenderResult = false;

	if (m_viewFilterMode && 
			m_viewFilter > FT_NULL_FILTER && 
			m_viewFilter < FT_MAX)
	{	
		// Most likely will redirect rendering to a texture.
		preRenderResult=W3DShaderManager::filterPreRender(m_viewFilter, skipRender, customScenePassMode);
		if (!skipRender && m_cameraLockDrawForDraw)
			hideLockedDrawable( m_cameraLockDrawForDraw, TRUE );
	}

	if (!skipRender) 
	{
		// Render 3D scene from our camera
		W3DDisplay::m_3DScene->setCustomPassMode(customScenePassMode);
		if (m_isWireFrameEnabled)
			W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_CLEAR_LINE);
		W3DDisplay::m_3DScene->doRender( m_3DCamera );
		W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_DISABLE);
		m_isWireFrameEnabled = m_nextWireFrameEnabled;
	}

	if (m_viewFilterMode && 
			m_viewFilter > FT_NULL_FILTER && 
			m_viewFilter < FT_MAX)
	{	
		Coord2D deltaScroll;
		calcDeltaScroll(deltaScroll);
		Bool continueTheEffect = false;
		if (preRenderResult)	//if prerender passed, do the post render.
			continueTheEffect = W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll,doExtraRender);

		//
		// A filter that took the scene into a texture and then failed to put it back leaves the
		// world black under a live UI - the smudge/bloom filter runs on any frame with heat haze
		// in it, so this is a frame the player sees, not a corner case. Name the filter, rate
		// limited, so the log says what the eyes only saw.
		//
		if (preRenderResult && !continueTheEffect && !skipRender)
		{
			static UnsignedInt lastFilterComplaintMs = 0;
			const UnsignedInt nowMs = Clock_Milliseconds();
			if (lastFilterComplaintMs == 0 || nowMs - lastFilterComplaintMs >= 1000)
			{
				lastFilterComplaintMs = nowMs;
				DEBUG_LOG(("ViewFilter %d mode %d: postRender failed, the scene may not have reached the screen\n",
									 (Int)m_viewFilter, (Int)m_viewFilterMode));
			}
		}
		if (!skipRender && m_cameraLockDrawForDraw)
		{
			{
				Drawable *drawable = m_cameraLockDrawForDraw;
				hideLockedDrawable( drawable, drawable->isDrawableEffectivelyHidden() );
				RenderInfoClass rinfo(*m_3DCamera);
				// Apply the camera and viewport (including depth range)
				m_3DCamera->Apply();
				TheDX8MeshRenderer.Set_Camera(&rinfo.Camera);
				W3DDisplay::m_3DScene->renderSpecificDrawables(rinfo, 1, &drawable);
				WW3D::Flush(rinfo);
			}
		}
		if (!continueTheEffect) 
		{
			// shut it down.
			m_viewFilter = FT_VIEW_DEFAULT;
			m_viewFilterMode = FM_VIEW_DEFAULT;
		}
	}

	//Some effects require that we render a modified version of the scene into a texture but also require
	//an unaltered version in the framebuffer.  So we re-render again into framebuffer after texture rendering
	//was turned off by filterPostRender().
	if (doExtraRender)
	{
		//Reset to normal scene rendering.
		//The pass that rendered into a texture may have left the z-buffer in a weird state
		//so clear it before rendering normal scene.
		///@todo: Don't clear z-buffer unless shader uses z-bias or anything else that would cause <= z to fail on normal render.
		DX8Wrapper::Clear(false, true, Vector3(0.0f,0.0f,0.0f), TheWaterTransparency->m_minWaterOpacity);	// Clear z but not color
		W3DDisplay::m_3DScene->setCustomPassMode(SCENE_PASS_DEFAULT);
		W3DDisplay::m_3DScene->doRender( m_3DCamera );
		Coord2D deltaScroll;
		W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll, doExtraRender);
	}

	if( TheGlobalData->m_debugAI )
	{
		if (TheAI->pathfinder()->getDebugPath())
		{
			// setup screen clipping region
			IRegion2D clipRegion;
			clipRegion.lo.x = 0;
			clipRegion.lo.y = 0;
			clipRegion.hi.x = getWidth();
			clipRegion.hi.y = getHeight();

			UnsignedInt color = 0xFFFFFF00;  //0xAARRGGBB
			ICoord2D start, end;
			PathNode *prevNode = TheAI->pathfinder()->getDebugPath()->getFirstNode();

			if (worldToScreen( prevNode->getPosition(), &start )) {
				TheDisplay->drawLine( start.x-3, start.y-3, start.x+3, start.y-3, 1.0f, color );
				TheDisplay->drawLine( start.x+3, start.y-3, start.x+3, start.y+3, 1.0f, color );
				TheDisplay->drawLine( start.x+3, start.y+3, start.x-3, start.y+3, 1.0f, color );
				TheDisplay->drawLine( start.x-3, start.y+3, start.x-3, start.y-3, 1.0f, color );
			}
			for( PathNode *node = prevNode->getNext(); node; node = node->getNext() )
			{
				Int k;
				Coord3D s, e;
				Coord3D delta;
				s = *node->getPosition();
				e = *prevNode->getPosition();
				delta.x = e.x-s.x;
				delta.y = e.y-s.y;
				delta.z = e.z-s.z;
				for (k = 0; k<10; k++) {
					Real factor1 = (k)/10.0;
					Real factor2 = (k+1)/10.0;
					s = *node->getPosition();
					e = *node->getPosition();
					s.x += delta.x*factor1;
					s.y += delta.y*factor1;
					s.z += delta.z*factor1;
					e.x += delta.x*factor2;
					e.y += delta.y*factor2;
					e.z += delta.z*factor2;
					Bool onScreen1 = worldToScreen( &e, &end );
					Bool onScreen2 = worldToScreen( &s, &start );
					if (!onScreen1 && !onScreen2) {
						continue; // neither point visible.
					}
					ICoord2D clipStart, clipEnd;

					if( ClipLine2D( &start, &end, &clipStart, &clipEnd, &clipRegion ) ) {
						TheDisplay->drawLine( clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, 1.0f, color );
					}
				}
				prevNode = node;
				if (node->getNext()) {
					if (worldToScreen( node->getPosition(), &start )) {
 						TheDisplay->drawLine( start.x-4, start.y, start.x+3, start.y, 1.0f, color );
					}
				}
			}
			if (prevNode && worldToScreen( prevNode->getPosition(), &start )) {
 				TheDisplay->drawLine( start.x-4, start.y, start.x+3, start.y, 1.0f, color );
				TheDisplay->drawLine( start.x, start.y-4, start.x, start.y+3, 1.0f, color );
			}
			color = 0xFFFF0000;  //0xAARRGGBB
			if (worldToScreen( TheAI->pathfinder()->getDebugPathPosition(), &start )) {
				TheDisplay->drawLine( start.x-3, start.y, start.x+3, start.y, 1.0f, color );
				TheDisplay->drawLine( start.x, start.y-3, start.x, start.y+3, 1.0f, color );
			}
		}

	}  // end if, show debug AI

	/* -showlanes: the band, drawn on the ground.

		 Three things per moving unit, and the point of separating them is that two different failures
		 look identical from the camera - a unit that was never handed a lane, and a unit that was
		 handed one and then had it refused.

		 blue     its route, so twenty units sent to the same place show whether they were even given
						  twenty different routes;
		 yellow   from the unit, sideways across its route, the lane it holds - length is how far off
						  centre that lane sits, and the side is which side. No yellow means no lane;
		 green    from the centre line of the route to the point the unit is actually steering at,
						  which is the offset that survived the passability check and the taper. Yellow
						  with no green is a lane that was measured and thrown away.

		 It draws every unit on the map, not the selected ones: a group's shape is the thing being
		 looked at and half a group is not a shape. Client-side only, and it reads nothing the logic
		 does not already have - closestPointAndDir does no query and no caching. */
	if( TheGlobalData->m_showLanes )
	{
		IRegion2D clipRegion;
		clipRegion.lo.x = 0;
		clipRegion.lo.y = 0;
		clipRegion.hi.x = getWidth();
		clipRegion.hi.y = getHeight();

		for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if( ai == NULL )
				continue;

			Path *path = ai->getPath();
			if( path == NULL )
				continue;

			const Coord3D *unitPos = obj->getPosition();

			// the route itself
			PathNode *prevNode = path->getFirstNode();
			for( PathNode *node = (prevNode ? prevNode->getNext() : NULL); node; node = node->getNext() )
			{
				drawWorldLine( this, &clipRegion, prevNode->getPosition(), node->getPosition(), 0xFF3060C0 );
				prevNode = node;
			}

			Coord3D centre;
			Coord2D dir;
			if( !path->closestPointAndDir( *unitPos, &centre, &dir ) )
				continue;

			// the lane this unit holds, drawn sideways from the unit itself. 120 feet at the edge of
			// the band, which is about a tank and a half - long enough to read at normal zoom.
			if( ai->hasLaneFraction() )
			{
				Real off = (ai->getLaneFraction() - 0.5f) * 120.0f;
				Coord3D tip = *unitPos;
				tip.x += -dir.y * off;
				tip.y +=  dir.x * off;
				tip.z = TheTerrainLogic->getGroundHeight( tip.x, tip.y );
				drawWorldLine( this, &clipRegion, unitPos, &tip, 0xFFFFFF00 );
			}

			// and the offset it actually kept
			if( path->hasCachedPointOnPath() )
			{
				Coord3D steer;
				path->peekCachedPointOnPath( steer );
				drawWorldLine( this, &clipRegion, &centre, &steer, 0xFF00FF00 );

				ICoord2D s;
				if( worldToScreen( &steer, &s ) )
				{
					TheDisplay->drawLine( s.x-3, s.y, s.x+3, s.y, 1.0f, 0xFF00FF00 );
					TheDisplay->drawLine( s.x, s.y-3, s.x, s.y+3, 1.0f, 0xFF00FF00 );
				}
			}
		}
	}  // end if, show lanes

#if defined(_DEBUG) || defined(_INTERNAL)
	if( TheGlobalData->m_debugCamera )
	{
		UnsignedInt c = 0xaaffffff;
		Coord3D worldPos = *getPosition();
		worldPos.z = TheTerrainLogic->getGroundHeight(worldPos.x, worldPos.y);

		Coord3D p1, p2;
		ICoord2D s1, s2;
		p1 = worldPos;
		p1.x += TERRAIN_SAMPLE_SIZE;
		p1.y += TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x += TERRAIN_SAMPLE_SIZE;
		p2.y -= TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x += TERRAIN_SAMPLE_SIZE;
		p1.y -= TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x -= TERRAIN_SAMPLE_SIZE;
		p2.y -= TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x -= TERRAIN_SAMPLE_SIZE;
		p1.y -= TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x -= TERRAIN_SAMPLE_SIZE;
		p2.y += TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x -= TERRAIN_SAMPLE_SIZE;
		p1.y += TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x += TERRAIN_SAMPLE_SIZE;
		p2.y += TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

	}

  if ( TheGlobalData->m_showAudioLocations )
  {
    // Draw audio radii for ALL drawables, not just those on screen
    const Drawable * drawable = TheGameClient->getDrawableList();

    while ( drawable != NULL )
    {
      drawAudioRadii( drawable );
      drawable = drawable->getNextDrawable();
    }
  }
#endif // DEBUG or INTERNAL

	//
	// The world is finished here and everything below this line is drawn over it: health bars,
	// veterancy chevrons, unit names, the 2D scene.  So this is where -dx11post's chain runs, and
	// the reason it is here rather than at the end of the frame is a health bar.  Its border is one
	// pixel of dark blue and an edge filter cannot tell a one pixel line from the edge of something
	// bigger: run FXAA over it and the border is blended into the fill at one end and into the
	// grass at the other, which reads as a bar with a frayed edge.  The same argument moved it off
	// the command bar first, where it was doubling the strokes of the font.
	//
	// Nothing happens here unless a chain was asked for, and only the first view of a frame runs it.
#ifdef DEBUG_LOGGING
	Int64 tPostChainStart, tPostChainEnd;
	tPostChainStart = Clock_Ticks();
#endif
	updateScreenDistortions();
	RenderPost::FinishScene();
	if( this == TheTacticalView )
		SecondDawn_draw();
#ifdef DEBUG_LOGGING
	tPostChainEnd = Clock_Ticks();
	ThePostChainMS = viewElapsedMS( tPostChainStart, tPostChainEnd );
#endif

	// the health bars and the rest of the post draw, recorded at the sync point by recordPostDraw.  A
	// picture drawn again beside the tick has a camera that scrolled since, so the list moves with
	// the ground under the camera.  ponytail: one shift for the whole screen, so on a scroll a bar
	// near the camera or far from it is off by the perspective difference for one picture, and a
	// rotation or zoom keeps the sync point's layout; recording world anchors per entry fixes both
	const ICoord2D shift = overlayShift();
	TheDisplay->replayShifted( m_postDraw, shift.x, shift.y );
	Direct3D11_World_Overlays_Drawn();

	// Render 2D scene
	W3DDisplay::m_2DScene->doRender( m_2DCamera );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setCameraLock(ObjectID id)
{		 
	// If we're disabling camera movements, don't lock onto the object.
	if (TheGlobalData->m_disableCameraMovement && id!=INVALID_ID) {
		return;
	}
	View::setCameraLock(id);
	m_doingScriptedCameraLock = FALSE;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setSnapMode( CameraLockType lockType, Real lockDist )
{
	View::setSnapMode(lockType, lockDist);
	m_doingScriptedCameraLock = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Scroll the view by the given delta in SCREEN COORDINATES, this interface 
	* assumes we will be scrolling along the X,Y plane */
//-------------------------------------------------------------------------------------------------
void W3DView::invalidateCinematicCameraPose()
{
	m_cinematicCameraPoseValid = false;
	m_cinematicCameraExtraPictures = false;
	m_cinematicZoomProgress.reset();
	m_cinematicAngleProgress.reset();
	m_cinematicPitchProgress.reset();
}

Real W3DView::cameraPresentationPitch() const
{
	return m_cinematicCameraPoseValid ? m_cinematicCameraPitch : m_FXPitch;
}

void W3DView::captureCinematicCameraEligibility(const CinematicAnimationClockMode &mode)
{
	m_cinematicCameraSmooth = mode.allowsRenderTime();
	if (!m_cinematicCameraSmooth)
	{
		if (m_cinematicCameraPoseValid) m_recalcCamera = true;
		invalidateCinematicCameraPose();
	}
}

Bool W3DView::updateCinematicCameraPose(Real phase, Bool movesAllowed, Bool eligible)
{
	const Bool wasValid = m_cinematicCameraPoseValid;
	// One-step actions are cuts. Tracking an object uses an incremental recurrence, not the fixed
	// start/end curve below; RealZoom and the frozen-time inner draw loop retain their legacy path.
	const Bool zooming = m_doingZoomCamera && m_zcInfo.numFrames > 1;
	const Bool pitching = m_doingPitchCamera && m_pcInfo.numFrames > 1;
	const Bool rotating = m_doingRotateCamera && !m_rcInfo.trackObject && m_rcInfo.numFrames > 1;
	if (!m_cinematicCameraSmooth || !eligible || m_useRealZoomCam || m_freeCamera || m_isCameraSlaved
		|| getCameraLockDrawable() != NULL || !(zooming || pitching || rotating))
	{
		invalidateCinematicCameraPose();
		return wasValid;
	}
	m_cinematicCameraZoom = m_zoom;
	m_cinematicCameraAngle = m_angle;
	m_cinematicCameraPitch = m_FXPitch;
	if (zooming)
	{
		const Real step = m_cinematicZoomProgress.sample(m_zcInfo.curFrame, m_zcInfo.numFrames, phase, !movesAllowed);
		m_cinematicCameraZoom = CinematicCameraProgress::value(m_zcInfo.startZoom, m_zcInfo.endZoom,
			m_zcInfo.numFrames, step, m_zcInfo.ease);
	}
	if (pitching)
	{
		const Real step = m_cinematicPitchProgress.sample(m_pcInfo.curFrame, m_pcInfo.numFrames, phase, !movesAllowed);
		m_cinematicCameraPitch = CinematicCameraProgress::value(m_pcInfo.startPitch, m_pcInfo.endPitch,
			m_pcInfo.numFrames, step, m_pcInfo.ease);
	}
	if (rotating)
	{
		const Real step = m_cinematicAngleProgress.sample(m_rcInfo.curFrame, m_rcInfo.numFrames, phase, !movesAllowed);
		// Keep the authored, unwrapped sweep: a full turn or a reverse rotation is intentional.
		m_cinematicCameraAngle = CinematicCameraProgress::value(m_rcInfo.angle.startAngle, m_rcInfo.angle.endAngle,
			m_rcInfo.numFrames, step, m_rcInfo.ease);
		normAngle(m_cinematicCameraAngle);
	}
	m_cinematicCameraPoseValid = true;
	return true; // The render camera also changes on pictures between authoritative steps.
}

Bool W3DView::advanceCinematicCameraPicture(UnsignedInt now)
{
	if (!m_cinematicCameraExtraPictures || !m_cinematicCameraPoseValid)
		return false;
	// Only the already captured render clock is used beside the tick. In particular, do not ask
	// GameEngine_missionTimeRate, script state or a logic-frame getter from this overlap window.
	const Real phase = m_cinematicCameraClockPhase
		+ (Real)(now - m_cinematicCameraClockTime) * m_cinematicCameraClockRate / (Real)CAMERA_STEP_MSEC;
	return updateCinematicCameraPose(CinematicCameraProgress::clamp(phase), true, true);
}


void W3DView::scrollBy( Coord2D *delta )
{
	// Sample every render tick, including zero movement. Measuring only nonzero scrolls
	// includes all the idle time in the first move and produces a jump on every restart.
	const Real scrollDtFactor = m_scrollClock.sample(Clock_Milliseconds(), CAMERA_STEP_MSEC);
	if (delta)
		m_scrollAmount = *delta;

	if( delta && (delta->x != 0 || delta->y != 0) )
	{
		const Real SCROLL_RESOLUTION = 250.0f;

		Vector3 world, worldStart, worldEnd;
		Vector2 screen, start, end;

		screen.X = delta->x;
		screen.Y = delta->y;
													  
		start.X = getWidth();
		start.Y = getHeight();
		Real aspect = getWidth()/getHeight();
		end.X = start.X + delta->x * SCROLL_RESOLUTION;
		end.Y = start.Y + delta->y * SCROLL_RESOLUTION*aspect;

		m_3DCamera->Device_To_World_Space( start, &worldStart );
		m_3DCamera->Device_To_World_Space( end, &worldEnd );

		world.X = (worldEnd.X - worldStart.X) * scrollDtFactor;
		world.Y = (worldEnd.Y - worldStart.Y) * scrollDtFactor;
		world.Z = (worldEnd.Z - worldStart.Z) * scrollDtFactor;

		// the step is measured on the view plane, which a 4 degree cone makes 13 times smaller
		if (m_isometricApplied)
		{
			const Real coneScale = tan(perspectiveHorizontalFov(getWidth()) * 0.5f)
				/ tan(m_3DCamera->Get_Horizontal_FOV() * 0.5f);
			world.X *= coneScale;
			world.Y *= coneScale;
		}

		// scroll by delta
		Coord3D pos = *getPosition();
		pos.x += world.X;
		pos.y += world.Y;
		//DEBUG_LOG(("Delta %.2f, %.2f\n", world.X, world.Z));
		// no change to z
		setPosition(&pos);

		//m_cameraConstraintValid = false;	// pos change does NOT invalidate cam constraints

		m_doingRotateCamera = false;
		m_recalcCamera = true;

	}  // end if

}  // end scrollBy

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::forceRedraw()
{
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the view around the up axis to the given angle. */
//-------------------------------------------------------------------------------------------------
void W3DView::setAngle( Real angle )
{
	// Normalize to +-PI.
	normAngle(angle);
	// call our base class, we are adding functionality
	View::setAngle( angle );


	stopDoingScriptedCamera();
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the view around the horizontal (X) axis to the given angle. */
//-------------------------------------------------------------------------------------------------
void W3DView::setPitch( Real angle )
{
	// call our base class, we are extending functionality
	View::setPitch( angle );

	// how close to the map edge the camera may come depends on the pitch - pitched up it sees
	// further, so the same position shows more of the world past the border
	m_cameraConstraintValid = false;


	stopDoingScriptedCamera();
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Set the view angle & pitch back to default */
//-------------------------------------------------------------------------------------------------
void W3DView::setAngleAndPitchToDefault( void )
{ 
	// call our base class, we are adding functionality
	View::setAngleAndPitchToDefault();

	this->m_FXPitch = 1.0;

	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setDefaultView(Real pitch, Real angle, Real maxHeight)
{
	// MDC - we no longer want to rotate maps (design made all of them right to begin with)
	//	m_defaultAngle = angle * M_PI/180.0f;
	m_defaultPitchAngle = pitch;
	m_maxHeightAboveGround = TheGlobalData->m_maxCameraHeight*maxHeight;
	if (m_minHeightAboveGround > m_maxHeightAboveGround)
		m_maxHeightAboveGround = m_minHeightAboveGround;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setHeightAboveGround(Real z)
{
	const Real previousHeightAboveGround = m_heightAboveGround;
	m_heightAboveGround = z;

  // if our zoom is limited, we will stay within a predefined distance from the terrain
	if( m_zoomLimited )
	{

		if (m_heightAboveGround < m_minHeightAboveGround)
			m_heightAboveGround = m_minHeightAboveGround;

		if (m_heightAboveGround > m_maxHeightAboveGround * ZOOM_OUT_LIMIT_FACTOR)
			m_heightAboveGround = m_maxHeightAboveGround * ZOOM_OUT_LIMIT_FACTOR;

	}  // end if

	// A fast scroll does not settle the zoom on the terrain, so it would not move towards this height
	// either; update() eases the wheel's part of it on its own until the scroll ends.
	if (TheInGameUI->isScrolling())
		m_scrollWheelHeight += m_heightAboveGround - previousHeightAboveGround;

	stopDoingScriptedCamera();
	m_cameraConstraintValid = false; // recalc it.
	m_scriptedConstraintValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix setZoom is no longer clamped by a min and max zoom; the camera height is
// clamped in setHeightAboveGround instead. A zoom clamp fought camera playback in a replay, where a
// rise in the terrain under the camera could not raise the camera with it.
void W3DView::setZoom(Real z)
{
	View::setZoom(z);
	m_zoomAnchorValid = false;	// a saved view or a script set this zoom, not the wheel

	stopDoingScriptedCamera();
	m_cameraConstraintValid = false; // recalc it.
	m_scriptedConstraintValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setZoomToHeight( Real heightAboveGround )
{
	// terrain height + desired height offset == cameraOffset * actual zoom
	// find best approximation of max terrain height we can see
	Real terrainHeightMax = getHeightAroundPos(m_pos.x, m_pos.y);

	Real desiredHeight = (terrainHeightMax + heightAboveGround);
	Real desiredZoom = desiredHeight / m_cameraOffset.z;

	//DEBUG_LOG(("W3DView::setZoomToHeight() Current zoom: %g  Desired zoom: %g\n", m_zoom, desiredZoom));

	m_zoom = desiredZoom;
	m_heightAboveGround = heightAboveGround;

	stopDoingScriptedCamera();
	m_cameraConstraintValid = false; // recalc it.
	m_scriptedConstraintValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getZoomForHeight( Real heightAboveGround )
{
	return (getHeightAroundPos(m_pos.x, m_pos.y) + heightAboveGround) / m_cameraOffset.z;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setZoomToDefault( void )
{
	// default zoom has to be max, otherwise players will just zoom to max always
	setZoomToHeight( m_maxHeightAboveGround );
}

//-------------------------------------------------------------------------------------------------
/** As far out as the wheel itself may go: the manual limit stretches the map's own maximum by
ZOOM_OUT_LIMIT_FACTOR, and this is where a game opens when StartAtMaxZoom is on. */
//-------------------------------------------------------------------------------------------------
void W3DView::setZoomToMax( void )
{
	setZoomToHeight( m_zoomLimited ? m_maxHeightAboveGround * ZOOM_OUT_LIMIT_FACTOR
														 : m_maxHeightAboveGround );
}

//-------------------------------------------------------------------------------------------------
/** Set the horizontal field of view angle */
//-------------------------------------------------------------------------------------------------
void W3DView::setFieldOfView( Real angle )
{
	View::setFieldOfView( angle );

	// a wider field of view sees further past the map edge from the same place
	m_cameraConstraintValid = false;

#if defined(_DEBUG) || defined(_INTERNAL)
	// this is only for testing, and recalculating the
	// camera every frame is wasteful
	m_recalcCamera = true;
#endif
}

//-------------------------------------------------------------------------------------------------
/** Using the W3D camera translate the world coordinate to a screen coord.
	Screen coordinates returned in absolute values relative to full display resolution.  
  Returns if the point is on screen, off screen, or not transformable */
//-------------------------------------------------------------------------------------------------
View::WorldToScreenReturn W3DView::worldToScreenTriReturn( const Coord3D *w, ICoord2D *s )
{
	// sanity
	if( w == NULL || s == NULL )
    return WTS_INVALID;

	if( m_3DCamera )
	{
		Vector3 world;
		Vector3 screen;

		world.Set( w->x, w->y, w->z );
		enum CameraClass::ProjectionResType projection = m_3DCamera->Project( screen, world );
		if (projection != CameraClass::INSIDE_FRUSTUM && projection!=CameraClass::OUTSIDE_FRUSTUM)
		{
			// Can't get a valid number if it's beyond the clip planes.  jba
			s->x = 0;
			s->y = 0;
      return WTS_INVALID;
		}

		//
		// note that the screen coord returned from the project W3D camera 
		// gave us a screen coords that range from (-1,-1) bottom left to
		// (1,1) top right ... we are turning that into (0,0) upper left
		// coords now
		//
		W3DLogicalScreenToPixelScreen( screen.X, screen.Y,
																	 &s->x, &s->y,
																	 getWidth(), getHeight());
		s->x += m_originX;	//convert viewport coordinates to full screen coordinates
		s->y += m_originY;

//		s->x = (getWidth()  * (screen.X + 1.0f)) / 2.0f;
//		s->y = (getHeight() * (-screen.Y + 1.0f)) / 2.0f;
		if (projection != CameraClass::INSIDE_FRUSTUM)
		{
      return WTS_OUTSIDE_FRUSTUM;
		}

    return WTS_INSIDE_FRUSTUM;

	}  // end if

  return WTS_INVALID;
}  // end worldToScreenTriReturn

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool W3DView::worldToScreenScaled( const Coord3D &world, Coord2D *pixel, Real *pixelsPerUnit )
{
	if( m_3DCamera == NULL )
		return FALSE;

	const Vector3 point( world.x, world.y, world.z );
	Vector3 logical;
	const CameraClass::ProjectionResType projection = m_3DCamera->Project( logical, point );
	if( projection != CameraClass::INSIDE_FRUSTUM && projection != CameraClass::OUTSIDE_FRUSTUM )
		return FALSE;
	pixel->x = m_originX + ( logical.X + 1.0f ) * 0.5f * getWidth();
	pixel->y = m_originY + ( 1.0f - logical.Y ) * 0.5f * getHeight();

	// the view plane is a unit from the camera, which looks down its own -Z
	Vector3 inCamera;
	Matrix3D::Inverse_Transform_Vector( m_3DCamera->Get_Transform(), point, &inCamera );
	Vector2 planeLow, planeHigh;
	m_3DCamera->Get_View_Plane( planeLow, planeHigh );
	*pixelsPerUnit = getHeight() / ( ( planeHigh.Y - planeLow.Y ) * -inCamera.Z );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Using the W3D camera translate the screen coord to world coord */
//-------------------------------------------------------------------------------------------------
void W3DView::screenToWorld( const ICoord2D *s, Coord3D *w )
{

	// sanity
	if( s == NULL || w == NULL )
		return;

	if( m_3DCamera )
	{
		DEBUG_CRASH(("implement me"));
	}  // end if

}  // end screenToWorld

//-------------------------------------------------------------------------------------------------
/** all the drawables in the view, that fall within the 2D screen region
	* will call the callback function.  The number of drawables that passed
	* the test are returned.
	Screen coordinates assumed in absolute values relative to full display resolution. */
//-------------------------------------------------------------------------------------------------
Int W3DView::iterateDrawablesInRegion( IRegion2D *screenRegion,
																			 Bool (*callback)( Drawable *draw, void *userData ),
																			 void *userData )
{
	Bool inside = FALSE;
	Int count = 0;
	Drawable *draw;
	Vector3 screen, world;
	Coord3D pos;
	Region2D normalizedRegion;

	/** @todo we need to have partitions of which drawables are in the
	view so we don't have to march through the whole list */

	//
	// to do this we are projecting the drawable centers onto the screen,
	// the W3D camera->project method is used to do this and that method
	// will return normalized screen coords from (-1,-1) bottom left to 
	// (1,1) top right, normalize our screen region for comparison
	//
	/// @todo use fast int->real type casts here later

	Bool regionIsPoint = FALSE;

	if( screenRegion )
	{
		if (screenRegion->height() == 0 && screenRegion->width() == 0)
		{
			regionIsPoint = TRUE;
		} 

		normalizedRegion.lo.x = ((Real)(screenRegion->lo.x - m_originX) / (Real)getWidth()) * 2.0f - 1.0f;
		normalizedRegion.lo.y = -(((Real)(screenRegion->hi.y - m_originY) / (Real)getHeight()) * 2.0f - 1.0f);
		normalizedRegion.hi.x = ((Real)(screenRegion->hi.x - m_originX) / (Real)getWidth()) * 2.0f - 1.0f;
		normalizedRegion.hi.y = -(((Real)(screenRegion->lo.y - m_originY) / (Real)getHeight()) * 2.0f - 1.0f);

	}  // end if


	Drawable *onlyDrawableToTest = NULL;
	if (regionIsPoint)
	{
		// Allow all drawables to be picked.
		onlyDrawableToTest = pickDrawable(&screenRegion->lo, TRUE, (PickType) getPickTypesForContext(TheInGameUI->isForceFireOn()));

		//
		// Nothing under the cursor in the scene, so a health bar is allowed to answer for its owner.
		// Every bar is on in this fork, which makes a unit's bar the one part of it that is never
		// hidden behind a building or lost in a crowd - and infantry at full zoom out is a handful of
		// pixels of model under a bar that is easier to hit than the man.  Fallback order matters: a
		// bar hangs in the air above its own unit and so overlaps whatever stands behind it, so it may
		// only answer a click that would otherwise have missed everything.
		//
		if (onlyDrawableToTest == NULL)
			onlyDrawableToTest = TheGameClient->pickDrawableByHealthBar(&screenRegion->lo);

		if (onlyDrawableToTest == NULL) {
			return 0;
		}
	}

	for( draw = TheGameClient->firstDrawable();
			 draw;
			 draw = draw->getNextDrawable() )
	{
		if (onlyDrawableToTest)
		{
		 draw = onlyDrawableToTest;
		 inside = TRUE;
		}
		else
		{

			// not inside	
			inside = FALSE;

			// no screen region, means all drawbles
			if( screenRegion == NULL )
				inside = TRUE;
			else
			{

				// project the center of the drawable to the screen
				/// @todo use a real 3D position in the drawable
				pos = *draw->getPosition();
				world.X = pos.x;
				world.Y = pos.y;
				world.Z = pos.z;

				// project the world point to the screen.  Near-clip returns 0,0,0 and is a miss.
				// Far-clip still writes x,y, and those feet can sit in the 2D view: skipping them
				// is why a double-click missed units that were on screen.
				enum CameraClass::ProjectionResType projection = m_3DCamera->Project( screen, world );
				if( projection != CameraClass::OUTSIDE_NEAR_CLIP &&
						screen.X >= normalizedRegion.lo.x && 
						screen.X <= normalizedRegion.hi.x &&
						screen.Y >= normalizedRegion.lo.y && 
						screen.Y <= normalizedRegion.hi.y )
				{

					inside = TRUE;

				}  // end if
			}
	
		}  //end else

		// if inside do the callback and count up
		if( inside )
		{
			
			if( callback( draw, userData ) )
				++count;

		}  // end if

		// If onlyDrawableToTest, then we should bail out now.
		if (onlyDrawableToTest != NULL)
			break;

	}  // end for draw

	return count;

}  // end iterateDrawablesInRegion

//-------------------------------------------------------------------------------------------------
/** cast a ray from the screen coords into the scene and return a drawable
  * there if present. Screen coordinates assumed in absolute values relative
  * to full display resolution. */
//-------------------------------------------------------------------------------------------------
Drawable *W3DView::pickDrawable( const ICoord2D *screen, Bool forceAttack, PickType pickType )
{
	const DrawableInfo *drawInfo = pickRenderObject( screen, forceAttack, pickType );
	return drawInfo ? drawInfo->m_drawable : NULL;
}

//-------------------------------------------------------------------------------------------------
Bool W3DView::pickRememberedStructure( const ICoord2D *screen, RememberedStructure *remembered )
{
	const DrawableInfo *drawInfo = pickRenderObject( screen, FALSE, PICK_TYPE_SELECTABLE );
	return drawInfo && drawInfo->m_ghostObject && drawInfo->m_ghostObject->recall( remembered );
}

//-------------------------------------------------------------------------------------------------
const DrawableInfo *W3DView::pickRenderObject( const ICoord2D *screen, Bool forceAttack, PickType pickType )
{
	RenderObjClass *renderObj = NULL;

	// sanity
	if( screen == NULL )
		return NULL;

	// don't pick a drawable if there is a window under the cursor
	GameWindow *window = NULL;
	if (TheWindowManager)
		window = TheWindowManager->getWindowUnderCursor(screen->x, screen->y);

	while (window)
	{
		// check to see if it or any of its parents are opaque.  If so, we can't select anything.
		if (!BitTest( window->winGetStatus(), WIN_STATUS_SEE_THRU ))
			return NULL;

		window = window->winGetParent();
	}

	Vector3 rayStart,rayEnd;
	getPickRay(screen,&rayStart,&rayEnd);

	LineSegClass lineseg;
	lineseg.Set(rayStart,rayEnd);

	CastResultStruct result;

	if (forceAttack) 
		result.ComputeContactPoint = true;

	//Don't check against translucent or hidden objects
	RayCollisionTestClass raytest(lineseg,&result,COLL_TYPE_ALL,false,false);

	if( W3DDisplay::m_3DScene->castRay( raytest, (Int)pickType ) )
		renderObj = raytest.CollidedRenderObj;

	// for right now there is no drawable data in a render object which is
	// the terrain, therefore the userdata is NULL
	/// @todo terrain and picking!
	return renderObj ? (const DrawableInfo *)renderObj->Get_User_Data() : NULL;
}

//-------------------------------------------------------------------------------------------------
/** convert a pixel (x,y) to a location in the world on the terrain.
	Screen coordinates assumed in absolute values relative to full display resolution.  */
//-------------------------------------------------------------------------------------------------
Bool W3DView::screenToTerrain( const ICoord2D *screen, Coord3D *world )
{
	// sanity
	if( screen == NULL || world == NULL || TheTerrainRenderObject == NULL )
		return FALSE;

	Vector3 rayStart,rayEnd;
	LineSegClass lineseg;
	CastResultStruct result;
	Vector3 intersection(0,0,0);

	getPickRay(screen,&rayStart,&rayEnd);

	//
	// The cursor asks for the same pixel several times a frame, and often frame after frame.  EA kept
	// forty answers by pixel and threw them out only when the camera moved, so a bridge going down
	// or the ground being raised under a still cursor went on answering the old height.  One answer
	// is kept now, and its key is what the cast reads: the ray, which any camera, viewport or origin
	// change moves; the logic frame, which every bridge change moves; and the drawn ground's
	// revision, which moves with the heights, the subdivided shape, the half cell table and the
	// diagonals, however late the draw refills them.  The same ray over the same ground casts the
	// same point, so a hit gives what a cast would.
	//
	const UnsignedInt pickFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const UnsignedInt pickGround = TheTerrainRenderObject->drawnRevision();
	if (m_lastPickValid && m_lastPickFrame == pickFrame && m_lastPickGround == pickGround
		&& m_lastPickRayStart == rayStart && m_lastPickRayEnd == rayEnd)
	{
		*world = m_lastPickWorld;
		return TRUE;
	}

	lineseg.Set(rayStart,rayEnd);

	RayCollisionTestClass raytest(lineseg,&result);

	Bool hit = FALSE;

	if( TheTerrainRenderObject->Cast_Ray(raytest) )
	{
		// get the point of intersection according to W3D
		intersection = result.ContactPoint;
		hit = TRUE;

	}  // end if

	// Pick bridges.
	Vector3 bridgePt;
	Drawable *bridge = TheTerrainLogic->pickBridge(rayStart, rayEnd, &bridgePt);
	if (bridge && bridgePt.Z > intersection.Z) {
		intersection = bridgePt;
		hit = TRUE;
	}

	//
	// A ray aimed above the horizon reaches no ground at all, and this used to hand the caller
	// (0,0,0) without a word - a real place, the corner of the map, which is why the radius cursor
	// and the building ghost jumped there.  The out parameter still gets that value so the callers
	// that ignore the answer behave exactly as before; the answer is now available to the ones that
	// should not draw anything at all.
	//
	world->x = intersection.X;
	world->y = intersection.Y;
	world->z = intersection.Z;

	if (!hit)
		return FALSE;

	m_lastPickValid = true;
	m_lastPickFrame = pickFrame;
	m_lastPickGround = pickGround;
	m_lastPickRayStart = rayStart;
	m_lastPickRayEnd = rayEnd;
	m_lastPickWorld = *world;

	return TRUE;

}  // end screenToTerrain

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::lookAt( const Coord3D *o )
{
	LOGIC_CENSUS( CENSUS_TACTICALVIEW );
	Coord3D pos = *o;


// no, don't call the super-lookAt, since it will munge our coords
// as for a 2d view. just call setPosition.
//View::lookAt(&pos);

	if (o->z > PATHFIND_CELL_SIZE_F+TheTerrainLogic->getGroundHeight(pos.x, pos.y)) {
		// Pos.z is not used, so if we want to look at something off the ground, 
		// we have to look at the spot on the ground such that the object intersects
		// with the look at vector in the center of the screen.  jba.
		//
		// The sight line is the one this view's own angle and pitch give, as buildCameraTransform turns
		// the eye about its target.  It used to be m_3DCamera's, which is whatever the last draw left: at
		// a match's start that is the previous match's or the shell map's camera, and a ray along it from
		// a raised start waypoint could land anywhere, the map's corner included, which opened the match
		// on black past the map's edge.  A hit that is not on the map, or no hit, keeps the point itself.
		Vector3 eye( m_cameraOffset.x, m_cameraOffset.y, m_cameraOffset.z );
		Matrix3D pitchTransform( Vector3( 1.0f, 0.0f, 0.0f ), getPitch() );
		Matrix3D angleTransform( Vector3( 0.0f, 0.0f, 1.0f ), getAngle() );
		pitchTransform.mulVector3( eye );
		angleTransform.mulVector3( eye );
		// the scripted pitch, as buildCameraTransform applies it about the target
		if (m_useRealZoomCam || pitchSlidesEye( m_FXPitch ))
		{
			eye.X /= m_FXPitch;
			eye.Y /= m_FXPitch;
		}
		else
		{
			eye.Z *= m_FXPitch;
		}
		Vector3 sight = -eye;
		sight.Normalize();
		Region3D extent;
		TheTerrainLogic->getExtent( &extent );
		if (sight.Z < -0.05f && extent.hi.x > extent.lo.x && extent.hi.y > extent.lo.y)
		{
			LineSegClass lineseg;
			CastResultStruct result;
			// far enough along the sight to come down past the map's lowest ground
			const Real length = (o->z - extent.lo.z + MAP_XY_FACTOR) / -sight.Z;
			const Vector3 rayStart(pos.x, pos.y, pos.z);
			lineseg.Set(rayStart, rayStart + sight*length);

			RayCollisionTestClass raytest(lineseg,&result);

			if( TheTerrainRenderObject && TheTerrainRenderObject->Cast_Ray(raytest) && !result.StartBad
				&& result.ContactPoint.X >= extent.lo.x && result.ContactPoint.X <= extent.hi.x
				&& result.ContactPoint.Y >= extent.lo.y && result.ContactPoint.Y <= extent.hi.y )
			{
				// get the point of intersection according to W3D
				pos.x = result.ContactPoint.X;
				pos.y = result.ContactPoint.Y;
			}  // end if
		}
	}
	pos.z = 0;
	setPosition(&pos);
	stopDoingScriptedCamera();
	// a jump across the map mid-zoom goes where it was sent, not back to the ground the wheel was on
	m_zoomAnchorValid = false;

	m_recalcCamera = true;

}

//-------------------------------------------------------------------------------------------------
/** ZoomToCursor.  The wheel only moves the height the camera settles towards, and update() eases the
	* real zoom there over the frames that follow, so the ground the wheel was spun over is held under
	* its pixel by holdZoomAnchor for as long as that easing lasts.  A pixel over no ground has nothing
	* to hold: screenToTerrain hands back the map corner for it, and holding that ran the camera off to
	* the edge of the map. */
//-------------------------------------------------------------------------------------------------
void W3DView::anchorZoomAt( const ICoord2D *pixel )
{
	m_zoomAnchorPixel = *pixel;
	m_zoomAnchorValid = screenToTerrain( pixel, &m_zoomAnchorWorld );
	m_zoomAnchorTerrainHeight = getHeightAroundPos( m_pos.x, m_pos.y );
}

//-------------------------------------------------------------------------------------------------
/** Runs inside update(), after the zoom has eased and before the frame's camera is built.  The pin
	* used to run in the message stream, after the frame was already drawn, so every frame showed the
	* ground sliding off the cursor and the next one pulled it back; the last correction landed after
	* the zoom had stopped and read as a snap towards the cursor. */
//-------------------------------------------------------------------------------------------------
void W3DView::holdZoomAnchor( Bool zoomMoved )
{
	if (!zoomMoved || TheInGameUI->isScrolling())
	{
		m_zoomAnchorValid = false;
		return;
	}

	setCameraTransform();
	Coord3D world;
	if (!screenToTerrain( &m_zoomAnchorPixel, &world ))
	{
		m_zoomAnchorValid = false;
		return;
	}

	Coord3D pos = *getPosition();
	pos.x += m_zoomAnchorWorld.x - world.x;
	pos.y += m_zoomAnchorWorld.y - world.y;
	setPosition( &pos );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::initHeightForMap( void ) 
{
	m_groundLevel = TheTerrainLogic->getGroundHeight(m_pos.x, m_pos.y);
	const Real MAX_GROUND_LEVEL = 120.0; // jba - starting ground level can't exceed this height.
	if (m_groundLevel>MAX_GROUND_LEVEL) {
		m_groundLevel = MAX_GROUND_LEVEL;
	}

	m_cameraOffset.z = m_groundLevel+TheGlobalData->m_cameraHeight;
	m_cameraOffset.y = -(m_cameraOffset.z / tan(TheGlobalData->m_cameraPitch * (PI / 180.0)));
	m_cameraOffset.x = -(m_cameraOffset.y * tan(TheGlobalData->m_cameraYaw * (PI / 180.0)));
	m_cameraConstraintValid = false;	// possible ground level change invalidates cam constraints
	m_scriptedConstraintValid = false;
	m_recalcCamera = true;

}

//-------------------------------------------------------------------------------------------------
/** Move camera to in an interesting fashion.  Sets up parameters that get
 * evaluated in draw(). */
//-------------------------------------------------------------------------------------------------
void W3DView::moveCameraTo(const Coord3D *o, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	LOGIC_CENSUS( CENSUS_TACTICALVIEW );
	m_mcwpInfo.waypoints[0] = *getPosition();	
	m_mcwpInfo.cameraAngle[0] = getAngle();	
	m_mcwpInfo.waySegLength[0] = 0;	

	m_mcwpInfo.waypoints[1] = *getPosition();	
	m_mcwpInfo.waySegLength[1] = 0;	

	m_mcwpInfo.waypoints[2] = *o;	
	m_mcwpInfo.waySegLength[2] = 0;	

	m_mcwpInfo.numWaypoints = 2;
	if (milliseconds<1) milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = milliseconds;
	m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0;
	m_mcwpInfo.totalDistance = 0;

	setupWaypointPath(orient);
	if (m_mcwpInfo.totalTimeMilliseconds==1) {
		// do it instantly.
		moveAlongWaypointPath(1);
		m_doingMoveCameraOnWaypointPath = true;
		m_CameraArrivedAtWaypointOnPathFlag = false;
	}
}

//-------------------------------------------------------------------------------------------------
/** Rotate the camera */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCamera(Real rotations, Int milliseconds, Real easeIn, Real easeOut)
{
	m_cinematicAngleProgress.reset();
	m_cinematicCameraPoseValid = false;
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/CAMERA_STEP_MSEC;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	m_rcInfo.curFrame = 0;
	m_doingRotateCamera = true;
	m_rcInfo.angle.startAngle = m_angle;
	m_rcInfo.angle.endAngle = m_angle + 2*PI*rotations;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	m_doingMoveCameraOnWaypointPath = false;
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the camera to follow a unit */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCameraTowardObject(ObjectID id, Int milliseconds, Int holdMilliseconds, Real easeIn, Real easeOut)
{
	m_cinematicAngleProgress.reset();
	m_cinematicCameraPoseValid = false;
	m_rcInfo.trackObject = TRUE;
	if (holdMilliseconds<1) holdMilliseconds = 0;
	m_rcInfo.numHoldFrames = holdMilliseconds/CAMERA_STEP_MSEC;
	if (m_rcInfo.numHoldFrames < 1) {
		m_rcInfo.numHoldFrames = 0;
	}

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/CAMERA_STEP_MSEC;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	m_rcInfo.curFrame = 0;
	m_doingRotateCamera = true;
	m_rcInfo.target.targetObjectID = id;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	m_doingMoveCameraOnWaypointPath = false;
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
/** Rotate camera to face a location */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCameraTowardPosition(const Coord3D *pLoc, Int milliseconds, Real easeIn, Real easeOut, Bool reverseRotation)
{
	m_cinematicAngleProgress.reset();
	m_cinematicCameraPoseValid = false;
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/CAMERA_STEP_MSEC;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	Coord3D curPos = *getPosition();
	Vector2 dir(pLoc->x-curPos.x, pLoc->y-curPos.y);
	const Real dirLength = dir.Length();
	if (dirLength<0.1f) return;
	Real angle = WWMath::Acos(dir.X/dirLength);
	if (dir.Y<0.0f) {
		angle = -angle;
	}
	// Default camera is rotated 90 degrees, so match.
	angle -= PI/2;
	normAngle(angle);

	if (reverseRotation) {
		if (m_angle < angle) {
			angle -= 2.0f*WWMATH_PI;
		} else {
			angle += 2.0f*WWMATH_PI;
		}
	}

	m_rcInfo.curFrame = 0;
	m_doingRotateCamera = true;
	m_rcInfo.angle.startAngle = m_angle;
	m_rcInfo.angle.endAngle = angle;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	m_doingMoveCameraOnWaypointPath = false;
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::zoomCamera( Real finalZoom, Int milliseconds, Real easeIn, Real easeOut )
{
	m_cinematicZoomProgress.reset();
	m_cinematicCameraPoseValid = false;
	if (milliseconds<1) milliseconds = 1;
	m_zcInfo.numFrames = milliseconds/CAMERA_STEP_MSEC;
	if (m_zcInfo.numFrames < 1) {
		m_zcInfo.numFrames = 1;
	}
	m_zcInfo.curFrame = 0;
	m_doingZoomCamera = TRUE;
	m_zcInfo.startZoom = m_zoom;
	m_zcInfo.endZoom = finalZoom;
	m_zcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::pitchCamera( Real finalPitch, Int milliseconds, Real easeIn, Real easeOut )
{
	m_cinematicPitchProgress.reset();
	m_cinematicCameraPoseValid = false;
	if (milliseconds<1) milliseconds = 1;
	m_pcInfo.numFrames = milliseconds/CAMERA_STEP_MSEC;
	if (m_pcInfo.numFrames < 1) {
		m_pcInfo.numFrames = 1;
	}
	m_pcInfo.curFrame = 0;
	m_doingPitchCamera = TRUE;
	m_pcInfo.startPitch = m_FXPitch;
	m_pcInfo.endPitch = finalPitch;
	m_pcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
}

//-------------------------------------------------------------------------------------------------
/** Sets the final zoom for a camera movement. */
//-------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalZoom( Real finalZoom, Real easeIn, Real easeOut ) 
{

	if (m_doingRotateCamera) 
	{
		Real terrainHeightMax = getHeightAroundPos(m_pos.x, m_pos.y);
		Real maxHeight = (terrainHeightMax + m_maxHeightAboveGround);
		Real maxZoom = maxHeight / m_cameraOffset.z;

		Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame)*CAMERA_STEP_MSEC;
		zoomCamera( finalZoom*maxZoom, time, time*easeIn, time*easeOut );
	}
	if (m_doingMoveCameraOnWaypointPath) 
	{
		Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		Real terrainHeightMax = getHeightAroundPos(pos.x, pos.y);
		Real maxHeight = (terrainHeightMax + m_maxHeightAboveGround);
		Real maxZoom = maxHeight / m_cameraOffset.z;

		Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
		zoomCamera( finalZoom*maxZoom, time, time*easeIn, time*easeOut );
	}
}

//-------------------------------------------------------------------------------------------------
/** Sets the final zoom for a camera movement. */
//-------------------------------------------------------------------------------------------------
void W3DView::cameraModFreezeAngle(void) 
{
	if (m_doingRotateCamera) {
		if (m_rcInfo.trackObject) {
			m_rcInfo.target.targetObjectID = INVALID_ID;
		} else {
			m_rcInfo.angle.startAngle = m_rcInfo.angle.endAngle = m_angle; // Silly, but consistent.
		}
	}
	if (m_doingMoveCameraOnWaypointPath) {
		Int i;
//		Real curDistance = 0;
		for (i=0; i<m_mcwpInfo.numWaypoints; i++) {
			m_mcwpInfo.cameraAngle[i+1] = m_mcwpInfo.cameraAngle[0];
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModLookToward(Coord3D *pLoc) 
{
	if (m_doingRotateCamera) {
		return; // Doesn't apply to rotate about a point.
	}
	if (m_doingMoveCameraOnWaypointPath) {
		Int i;
//		Real curDistance = 0;
		for (i=2; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D start, mid, end;
			Real factor = 0.5;
			start = m_mcwpInfo.waypoints[i-1];
			start.x += m_mcwpInfo.waypoints[i].x;
			start.y += m_mcwpInfo.waypoints[i].y;
			start.x /= 2;
			start.y /= 2;
			mid = m_mcwpInfo.waypoints[i];
			end = m_mcwpInfo.waypoints[i];
			end.x += m_mcwpInfo.waypoints[i+1].x;
			end.y += m_mcwpInfo.waypoints[i+1].y;
			end.x /= 2;
			end.y /= 2;
			Coord3D result = start;
			result.x += factor*(end.x-start.x);
			result.y += factor*(end.y-start.y);
			result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
			result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
			result.z = 0;
			Vector2 dir(pLoc->x-result.x, pLoc->y-result.y);
			const Real dirLength = dir.Length();
			if (dirLength<0.1f) continue;
			Real angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
			m_mcwpInfo.cameraAngle[i] = angle;
		}
		if (m_mcwpInfo.totalTimeMilliseconds==1) {
			// do it instantly.
			moveAlongWaypointPath(1);
			m_doingMoveCameraOnWaypointPath = true;
			m_CameraArrivedAtWaypointOnPathFlag = false;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for the end of a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalMoveTo(Coord3D *pLoc) 
{
	if (m_doingRotateCamera) {
		return; // Doesn't apply to rotate about a point.
	}
	if (m_doingMoveCameraOnWaypointPath) {
		Int i;
		Coord3D start, delta;
		start = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		delta.x = pLoc->x - start.x;
		delta.y = pLoc->y - start.y;
		for (i=2; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D result = m_mcwpInfo.waypoints[i];
			result.x += delta.x;
			result.y += delta.y;
			m_mcwpInfo.waypoints[i] = result;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for the end of a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalLookToward(Coord3D *pLoc) 
{
	if (m_doingRotateCamera) {
		return; // Doesn't apply to rotate about a point.
	}
	if (m_doingMoveCameraOnWaypointPath) {
		Int i;
		Int min = m_mcwpInfo.numWaypoints-1;
		if (min<2) min=2;
//		Real curDistance = 0;
		for (i=min; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D start, mid, end;
			Real factor = 0.5;
			start = m_mcwpInfo.waypoints[i-1];
			start.x += m_mcwpInfo.waypoints[i].x;
			start.y += m_mcwpInfo.waypoints[i].y;
			start.x /= 2;
			start.y /= 2;
			mid = m_mcwpInfo.waypoints[i];
			end = m_mcwpInfo.waypoints[i];
			end.x += m_mcwpInfo.waypoints[i+1].x;
			end.y += m_mcwpInfo.waypoints[i+1].y;
			end.x /= 2;
			end.y /= 2;
			Coord3D result = start;
			result.x += factor*(end.x-start.x);
			result.y += factor*(end.y-start.y);
			result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
			result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
			result.z = 0;
			Vector2 dir(pLoc->x-result.x, pLoc->y-result.y);
			const Real dirLength = dir.Length();
			if (dirLength<0.1f) continue;
			Real angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
			if (i==m_mcwpInfo.numWaypoints) { 
				m_mcwpInfo.cameraAngle[i] = angle;
			} else {
				Real deltaAngle = angle - m_mcwpInfo.cameraAngle[i];
				normAngle(deltaAngle);
				angle = m_mcwpInfo.cameraAngle[i] + deltaAngle/2;
				normAngle(angle);
				m_mcwpInfo.cameraAngle[i] = angle;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the final time multiplier for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalTimeMultiplier(Int finalMultiplier) 
{
	if (m_doingZoomCamera)
		m_zcInfo.endTimeMultiplier = finalMultiplier;
	if (m_doingPitchCamera)
		m_pcInfo.endTimeMultiplier = finalMultiplier;
	if (m_doingRotateCamera) {
		m_rcInfo.endTimeMultiplier = finalMultiplier;
	} else if (m_doingMoveCameraOnWaypointPath) {
		Int i;
		Real curDistance = 0;
		for (i=0; i<m_mcwpInfo.numWaypoints; i++) {
			curDistance += m_mcwpInfo.waySegLength[i];
			Real factor2 = curDistance / m_mcwpInfo.totalDistance;
			Real factor1 = 1.0-factor2;
			m_mcwpInfo.timeMultiplier[i+1] = REAL_TO_INT_FLOOR(0.5+m_mcwpInfo.timeMultiplier[i+1]*factor1 + finalMultiplier*factor2);
		}
	} else {
		// If we aren't doing a camera movement, just set the time.
		m_timeMultiplier = finalMultiplier;
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the number of frames to average motion for a camera movement */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModRollingAverage(Int framesToAverage) 
{
	if (framesToAverage < 1) framesToAverage = 1;
	m_mcwpInfo.rollingAverageFrames = framesToAverage;
}
 
// ------------------------------------------------------------------------------------------------
/** Sets the final pitch for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalPitch(Real finalPitch, Real easeIn, Real easeOut) {
	if (m_doingRotateCamera) {
		Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame)*CAMERA_STEP_MSEC;
		pitchCamera( finalPitch, time, time*easeIn, time*easeOut );
	}
	if (m_doingMoveCameraOnWaypointPath) {
		Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
		pitchCamera( finalPitch, time, time*easeIn, time*easeOut );
	}
}

// ------------------------------------------------------------------------------------------------
/** Move camera to a waypoint, resetting the default angle, pitch & zoom along the way.. */
// ------------------------------------------------------------------------------------------------
void W3DView::resetCamera(const Coord3D *location, Int milliseconds, Real easeIn, Real easeOut)
{
	moveCameraTo(location, milliseconds, 0, false, easeIn, easeOut);
	m_mcwpInfo.cameraAngle[2] = 0.0; // default angle.
	// m_mcwpInfo.cameraAngle[2] = m_defaultAngle;
	m_angle = m_mcwpInfo.cameraAngle[0];

	// terrain height + desired height offset == cameraOffset * actual zoom
	// find best approximation of max terrain height we can see
	//Real terrainHeightMax = getHeightAroundPos(m_pos.x, m_pos.y);
	Real terrainHeightMax = getHeightAroundPos(location->x, location->y);
	Real desiredHeight = (terrainHeightMax + m_maxHeightAboveGround);
	Real desiredZoom = desiredHeight / m_cameraOffset.z;

	zoomCamera( desiredZoom, milliseconds, easeIn, easeOut );	// this isn't right... or is it?

	pitchCamera( 1.0, milliseconds, easeIn, easeOut );
	// pitchCamera( m_defaultPitchAngle, milliseconds, easeIn, easeOut );
	//DEBUG_LOG(("W3DView::resetCamera() Current zoom: %g  Desired zoom: %g  Current pitch: %g  Desired pitch: %g\n",
	//	m_zoom, desiredZoom, m_pitchAngle, m_defaultPitchAngle));
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool W3DView::isCameraMovementFinished(void)
{
	LOGIC_CENSUS( CENSUS_CLIENT_READ );
	return isCameraMotionBlurring() || !isCameraMoving();
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool W3DView::isCameraMotionBlurring(void)
{
	// Several of the motion blur effects are similar to camera movements.
	return m_viewFilter == FT_VIEW_MOTION_BLUR_FILTER &&
		(m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_ALPHA ||
		 m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_SATURATE ||
		 m_viewFilterMode == FM_VIEW_MB_IN_ALPHA ||
		 m_viewFilterMode == FM_VIEW_MB_OUT_ALPHA ||
		 m_viewFilterMode == FM_VIEW_MB_IN_SATURATE ||
		 m_viewFilterMode == FM_VIEW_MB_OUT_SATURATE);
}


Bool W3DView::isCameraMovementAtWaypointAlongPath(void)
{
	// WWDEBUG_SAY((( "MBL: Polling W3DView::isCameraMovementAtWaypointAlongPath\n" )));
	
	Bool return_value = m_CameraArrivedAtWaypointOnPathFlag;
	#pragma message( "MBL: Clearing variable after polling - for scripting - see Adam.\n" )
	m_CameraArrivedAtWaypointOnPathFlag = false;
	return( return_value );
}

// ------------------------------------------------------------------------------------------------
/** Move camera along a waypoint path in an interesting fashion.  Sets up parameters that get
 * evaluated in draw(). */
 // ------------------------------------------------------------------------------------------------
void W3DView::moveCameraAlongWaypointPath(Waypoint *pWay, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	const Real MIN_DELTA = MAP_XY_FACTOR;

	m_mcwpInfo.waypoints[0] = *getPosition();	
	m_mcwpInfo.cameraAngle[0] = getAngle();	
	m_mcwpInfo.waySegLength[0] = 0;	
	m_mcwpInfo.waypoints[1] = *getPosition();	
	m_mcwpInfo.numWaypoints = 1;
	if (milliseconds<1) milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = milliseconds;
	m_mcwpInfo.shutter = shutter/CAMERA_STEP_MSEC;
	if (m_mcwpInfo.shutter<1) m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	while (pWay && m_mcwpInfo.numWaypoints <MAX_WAYPOINTS) {
		m_mcwpInfo.numWaypoints++;
		m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints] = *pWay->getLocation();
		if (pWay->getNumLinks()>0) {
			pWay = pWay->getLink(0);
		} else {
			pWay = NULL;
		}	
		Vector2 dir(m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].x-m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1].x, m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].y-m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1].y);
		if (dir.Length()<MIN_DELTA) {
			if (pWay) {
				m_mcwpInfo.numWaypoints--; // drop this one.
			} else {
				m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
				m_mcwpInfo.numWaypoints--; // Push this one back.
			}
		}
	}
	setupWaypointPath(orient);
}

// ------------------------------------------------------------------------------------------------
/** Calculates angles and distances for moving along a waypoint path.  Sets up parameters that get
 * evaluated in draw(). */
// ------------------------------------------------------------------------------------------------
void W3DView::setupWaypointPath(Bool orient)
{
	m_cinematicAngleProgress.reset();
	m_cinematicCameraPoseValid = false;
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0;
	m_mcwpInfo.totalDistance = 0;
	m_mcwpInfo.rollingAverageFrames = 1;
	Int i;
	Real angle = getAngle();
	for (i=1; i<m_mcwpInfo.numWaypoints; i++) {
		Vector2 dir(m_mcwpInfo.waypoints[i+1].x-m_mcwpInfo.waypoints[i].x, m_mcwpInfo.waypoints[i+1].y-m_mcwpInfo.waypoints[i].y);
		m_mcwpInfo.waySegLength[i] = dir.Length();
		m_mcwpInfo.totalDistance += m_mcwpInfo.waySegLength[i];
		if (orient) {
			angle = WWMath::Acos(dir.X/m_mcwpInfo.waySegLength[i]);
			if (dir.Y<0.0f) {
				angle = -angle;
			}

			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
		}
		//DEBUG_LOG(("Original Index %d, angle %.2f\n", i, angle*180/PI));
		m_mcwpInfo.cameraAngle[i] = angle;
	}
	m_mcwpInfo.cameraAngle[1] = getAngle();	
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints-1];	
	for (i=m_mcwpInfo.numWaypoints-1; i>1; i--) {
		m_mcwpInfo.cameraAngle[i] = (m_mcwpInfo.cameraAngle[i] + m_mcwpInfo.cameraAngle[i-1]) / 2;  
	}
	m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints];	

	// Prevent a possible divide by zero.
	if (m_mcwpInfo.totalDistance<1.0) {
		m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints-1] += 1.0-m_mcwpInfo.totalDistance;
		m_mcwpInfo.totalDistance = 1.0;
	}

	Real curDistance = 0;
	Coord3D finalPos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Real newGround = TheTerrainLogic->getGroundHeight(finalPos.x, finalPos.y);
	for (i=0; i<=m_mcwpInfo.numWaypoints+1; i++) {
		Real factor2 = curDistance / m_mcwpInfo.totalDistance;
		Real factor1 = 1.0-factor2;
		m_mcwpInfo.timeMultiplier[i] = m_timeMultiplier;
		m_mcwpInfo.groundHeight[i] = m_groundLevel*factor1 + newGround*factor2;
		curDistance += m_mcwpInfo.waySegLength[i];
		//DEBUG_LOG(("New Index %d, angle %.2f\n", i, m_mcwpInfo.cameraAngle[i]*180/PI));
	}

	// Pad the end.
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D cur = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D prev = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1];
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1].x += cur.x-prev.x;
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1].y += cur.y-prev.y;
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints];	
	m_mcwpInfo.groundHeight[m_mcwpInfo.numWaypoints+1] = newGround;	


	cur = m_mcwpInfo.waypoints[2];
	prev = m_mcwpInfo.waypoints[1];
	m_mcwpInfo.waypoints[0].x -= cur.x-prev.x;
	m_mcwpInfo.waypoints[0].y -= cur.y-prev.y;

	m_doingMoveCameraOnWaypointPath = m_mcwpInfo.numWaypoints>1;
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_doingRotateCamera = false;

	m_mcwpInfo.elapsedTimeMilliseconds = 0;
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static Real makeQuadraticS(Real t) 
{
	// for t = linear 0-1, convert to quadratic s where 0==0, 0.5==0.5 && 1.0 == 1.0.
	Real tPrime = t;
	if (t<0.5) {
		tPrime = 0.5 * (2*t*2*t);
	} else {
		tPrime = (t-0.5)*2;
		tPrime = WWMath::Sqrt(tPrime);
		tPrime = 0.5 + 0.5*(tPrime);
	}
	return tPrime*0.5 + t*0.5;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::rotateCameraOneFrame(void)
{
	m_rcInfo.curFrame++;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames) {
			m_doingRotateCamera = false;
			m_freezeTimeForCameraMovement = false;
		}
		return;
	}

	if (m_rcInfo.trackObject)
	{
		if (m_rcInfo.curFrame <= m_rcInfo.numFrames + m_rcInfo.numHoldFrames)
		{
			const Object *obj = TheGameLogic->findObjectByID(m_rcInfo.target.targetObjectID);
			if (obj)
			{
				// object has not been destroyed
				m_rcInfo.target.targetObjectPos = *obj->getPosition();
			}

			const Vector2 dir(m_rcInfo.target.targetObjectPos.x - m_pos.x, m_rcInfo.target.targetObjectPos.y - m_pos.y);
			const Real dirLength = dir.Length();
			if (dirLength>=0.1f)
			{
				Real angle = WWMath::Acos(dir.X/dirLength);
				if (dir.Y<0.0f) {
					angle = -angle;
				}
				// Default camera is rotated 90 degrees, so match.
				angle -= PI/2;
				normAngle(angle);

				if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
				{
					Real factor = m_rcInfo.ease(((Real)m_rcInfo.curFrame)/m_rcInfo.numFrames);
					Real angleDiff = angle - m_angle;
					normAngle(angleDiff);
					angleDiff *= factor;
					m_angle += angleDiff;
					normAngle(m_angle);
					m_timeMultiplier = m_rcInfo.startTimeMultiplier + REAL_TO_INT_FLOOR(0.5 + (m_rcInfo.endTimeMultiplier-m_rcInfo.startTimeMultiplier)*factor);
				}
				else
				{
					m_angle = angle;
				}
			}
		}
	}
	else if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
	{
		Real factor = m_rcInfo.ease(((Real)m_rcInfo.curFrame)/m_rcInfo.numFrames);
		m_angle = WWMath::Lerp(m_rcInfo.angle.startAngle, m_rcInfo.angle.endAngle, factor);
		normAngle(m_angle);
		m_timeMultiplier = m_rcInfo.startTimeMultiplier + REAL_TO_INT_FLOOR(0.5 + (m_rcInfo.endTimeMultiplier-m_rcInfo.startTimeMultiplier)*factor);
	}


	if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames) {
		m_doingRotateCamera = false;
		m_freezeTimeForCameraMovement = false;
		if (! m_rcInfo.trackObject)
		{
			m_angle = m_rcInfo.angle.endAngle;
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::zoomCameraOneFrame(void)
{
	m_zcInfo.curFrame++;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_zcInfo.curFrame >= m_zcInfo.numFrames) {
			m_doingZoomCamera = false;
		}
		return;
	}
	if (m_zcInfo.curFrame <= m_zcInfo.numFrames)
	{
		// not just holding; do the camera adjustment
		Real factor = m_zcInfo.ease(((Real)m_zcInfo.curFrame)/m_zcInfo.numFrames);
		m_zoom = WWMath::Lerp(m_zcInfo.startZoom, m_zcInfo.endZoom, factor);
	}

	if (m_zcInfo.curFrame >= m_zcInfo.numFrames) {
		m_doingZoomCamera = false;
		m_zoom = m_zcInfo.endZoom;
	}

	//DEBUG_LOG(("W3DView::zoomCameraOneFrame() - m_zoom = %g\n", m_zoom));
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::pitchCameraOneFrame(void)
{
	m_pcInfo.curFrame++;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_pcInfo.curFrame >= m_pcInfo.numFrames) {
			m_doingPitchCamera = false;
		}
		return;
	}
	if (m_pcInfo.curFrame <= m_pcInfo.numFrames)
	{
		// not just holding; do the camera adjustment
		Real factor = m_pcInfo.ease(((Real)m_pcInfo.curFrame)/m_pcInfo.numFrames);
		m_FXPitch = WWMath::Lerp(m_pcInfo.startPitch, m_pcInfo.endPitch, factor);
	}

	if (m_pcInfo.curFrame >= m_pcInfo.numFrames) {
		m_doingPitchCamera = false;
		m_FXPitch = m_pcInfo.endPitch;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::moveAlongWaypointPath(Int milliseconds)
{
	m_mcwpInfo.elapsedTimeMilliseconds += milliseconds;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_mcwpInfo.elapsedTimeMilliseconds>m_mcwpInfo.totalTimeMilliseconds) {
			m_doingMoveCameraOnWaypointPath = false;
			m_freezeTimeForCameraMovement = false;
		}
		return;
	}
	if (m_mcwpInfo.elapsedTimeMilliseconds>m_mcwpInfo.totalTimeMilliseconds) {
		m_doingMoveCameraOnWaypointPath = false;
		m_CameraArrivedAtWaypointOnPathFlag = false;

		m_freezeTimeForCameraMovement = false;
		m_angle = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints];

		m_groundLevel = m_mcwpInfo.groundHeight[m_mcwpInfo.numWaypoints];
		/////////////////////m_cameraOffset.z = m_groundLevel+TheGlobalData->m_cameraHeight;
		m_cameraOffset.y = -(m_cameraOffset.z / tan(TheGlobalData->m_cameraPitch * (PI / 180.0)));
		m_cameraOffset.x = -(m_cameraOffset.y * tan(TheGlobalData->m_cameraYaw * (PI / 180.0)));

		Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		pos.z = 0;
		setPosition(&pos);
		// Note - assuming that the scripter knows what he is doing, we adjust the constraints so that
		// the scripted action can occur.
		widenCameraConstraintForScript(pos);
		return;
	}

	const Real totalTime = m_mcwpInfo.totalTimeMilliseconds;
	const Real deltaTime = m_mcwpInfo.ease(m_mcwpInfo.elapsedTimeMilliseconds/totalTime) -
		m_mcwpInfo.ease((m_mcwpInfo.elapsedTimeMilliseconds - milliseconds)/totalTime);
	m_mcwpInfo.curSegDistance += deltaTime*m_mcwpInfo.totalDistance;
	while (m_mcwpInfo.curSegDistance >= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment]) {

		if ( m_doingMoveCameraOnWaypointPath )
		{
			//WWDEBUG_SAY(( "MBL TEST: Camera waypoint along path reached!\n" ));
			m_CameraArrivedAtWaypointOnPathFlag = true;
		}

		m_mcwpInfo.curSegDistance -= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
		m_mcwpInfo.curSegment++;
		if (m_mcwpInfo.curSegment >= m_mcwpInfo.numWaypoints) { 
			m_mcwpInfo.totalTimeMilliseconds = 0; // Will end following next frame.
			return;
		}
	}
	Real avgFactor = 1.0/m_mcwpInfo.rollingAverageFrames;
	m_mcwpInfo.curShutter--;
	if (m_mcwpInfo.curShutter>0) {
		return;
	}
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;
	Real factor = m_mcwpInfo.curSegDistance / m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
	if (m_mcwpInfo.curSegment == m_mcwpInfo.numWaypoints-1) {
		avgFactor = avgFactor + (1.0-avgFactor)*factor;
	}
	Real factor1;
	Real factor2;
	factor1 = 1.0-factor;
	//factor1 = makeQuadraticS(factor1);
	factor2 = 1.0-factor1;
	Real angle1 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment];
	Real angle2 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment+1];
	if (angle2-angle1 > PI) angle1 += 2*PI;
	if (angle2-angle1 < -PI) angle1 -= 2*PI;
	Real angle = angle1 * (factor1) + angle2 * (factor2); 

	normAngle(angle);
	Real deltaAngle = angle-m_angle;
	normAngle(deltaAngle);
	if (fabs(deltaAngle) > PI/10) {
		DEBUG_LOG(("Huh.\n"));
	}
	m_angle += avgFactor*(deltaAngle);
	normAngle(m_angle);

	Real timeMultiplier = m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment]*factor1 + 
			m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment+1]*factor2;
	m_timeMultiplier = REAL_TO_INT_FLOOR(0.5 + timeMultiplier);

	m_groundLevel = m_mcwpInfo.groundHeight[m_mcwpInfo.curSegment]*factor1 + 
			m_mcwpInfo.groundHeight[m_mcwpInfo.curSegment+1]*factor2;
	//////////////m_cameraOffset.z = m_groundLevel+TheGlobalData->m_cameraHeight;
	m_cameraOffset.y = -(m_cameraOffset.z / tan(TheGlobalData->m_cameraPitch * (PI / 180.0)));
	m_cameraOffset.x = -(m_cameraOffset.y * tan(TheGlobalData->m_cameraYaw * (PI / 180.0)));

	Coord3D start, mid, end;
	if (factor<0.5) {
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment-1];
		start.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].x;
		start.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].y;
		start.x /= 2;
		start.y /= 2;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].x;
		end.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].y;
		end.x /= 2;
		end.y /= 2;
		factor += 0.5;
	} else {
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		start.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].x;
		start.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].y;
		start.x /= 2;
		start.y /= 2;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1];
		end.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+2].x;
		end.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+2].y;
		end.x /= 2;
		end.y /= 2;
		factor -= 0.5;
	}

	Coord3D result = start;
	result.x += factor*(end.x-start.x);
	result.y += factor*(end.y-start.y);
	result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
	result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
	result.z = 0;
/*
	static Real prevGround = 0;
	DEBUG_LOG(("Dx %.2f, dy %.2f, DeltaANgle = %.2f, %.2f DeltaGround %.2f\n", m_pos.x-result.x, m_pos.y-result.y, deltaAngle, m_groundLevel, m_groundLevel-prevGround));
	prevGround = m_groundLevel;
*/
	setPosition(&result);
	// Note - assuming that the scripter knows what he is doing, we adjust the constraints so that
	// the scripted action can occur.
	widenCameraConstraintForScript(result);

}

// ------------------------------------------------------------------------------------------------
/** Retail's widening, remembered apart so a rebuild retail never made (the bar coming or going) keeps it;
	* the rebuilds retail did make, on a zoom or a new map, still drop it. */
// ------------------------------------------------------------------------------------------------
void W3DView::widenCameraConstraintForScript( const Coord3D &pos )
{
	Region2D at;
	at.lo.x = at.hi.x = pos.x;
	at.lo.y = at.hi.y = pos.y;
	if (m_scriptedConstraintValid)
		widenRegion( m_scriptedConstraint, at );
	else
		m_scriptedConstraint = at;
	m_scriptedConstraintValid = true;
	widenRegion( m_cameraConstraint, at );
}


// ------------------------------------------------------------------------------------------------
/** Add an impulse force to shake the camera.
 * The camera shake is a simple simulation of an oscillating spring/damper.
 * The idea is that some sort of shock has "pushed" the camera once, as an
 * impluse, after which the camera vibrates back to its rest position.
 * @todo This should be part of "View", not "W3DView". */
// ------------------------------------------------------------------------------------------------
void W3DView::shake( const Coord3D *epicenter, CameraShakeType shakeType )
{
	LOGIC_CENSUS( CENSUS_TACTICALVIEW );
	if (!TheGlobalData->m_cameraShake)
		return;

	Real angle = GameClientRandomValueReal( 0, 2*PI );

	m_shakeAngleCos = (Real)cos( angle );
	m_shakeAngleSin = (Real)sin( angle );

	Real intensity = 0.0f;
	switch( shakeType )
	{
		case SHAKE_SUBTLE:
			intensity = TheGlobalData->m_shakeSubtleIntensity;
			break;

		case SHAKE_NORMAL:
			intensity = TheGlobalData->m_shakeNormalIntensity;
			break;

		case SHAKE_STRONG:
			intensity = TheGlobalData->m_shakeStrongIntensity;
			break;

		case SHAKE_SEVERE:
			intensity = TheGlobalData->m_shakeSevereIntensity;
			break;
		
		case SHAKE_CINE_EXTREME:
			intensity = TheGlobalData->m_shakeCineExtremeIntensity;
			break;

		case SHAKE_CINE_INSANE:
			intensity = TheGlobalData->m_shakeCineInsaneIntensity;
			break;
	}

	// intensity falls off with distance
	const Coord3D *viewPos = getPosition();
	Coord3D d;
	d.x = epicenter->x - viewPos->x;
	d.y = epicenter->y - viewPos->y;
	/// @todo make this 3D once we have the real "lookat" spot
	//d.z = epicenter->z - viewPos->z;

	Real dist = (Real)sqrt( d.x*d.x + d.y*d.y );

	// Every SEVERE shake (a nuke, a Scud warhead, a bomb truck) is a kick: three times the range, since
	// at 150 units a nuke in plain view moved nothing at all, a third harder at the epicentre, up to
	// MaxShakeIntensity, and no rumble after it.  Not under Classic or Direct3D 9.
	const Bool kick = shakeType == SHAKE_SEVERE && !TheGlobalData->m_classicGraphics && Direct3D11_Present_Is_Enabled();
	const Real range = TheGlobalData->m_maxShakeRange * (kick ? 3.0f : 1.0f);
	if (dist > range)
		return;

	// A square of the remaining distance rather than a straight line, and half as much again at the
	// epicentre: a shell landing under the camera kicks it hard, one at the edge of the range barely
	// moves it.  The two meet the old line at about a third of the range.
	const Real SHAKE_NEAR_BOOST = 1.5f;
	const Real nearness = 1.0f - (dist/range);
	intensity *= SHAKE_NEAR_BOOST * nearness * nearness * (kick ? 1.33f : 1.0f);

	// add intensity and clamp
	m_shakeIntensity += intensity;
	m_shakeKick = kick;

	// Held at the ceiling.  EA's line put it back to 3.0 once the sum passed MaxShakeIntensity, so
	// the hit that took a barrage over the top shook the camera less than the one before it.
	if (m_shakeIntensity > TheGlobalData->m_maxShakeIntensity)
		m_shakeIntensity = TheGlobalData->m_maxShakeIntensity;
}

//-------------------------------------------------------------------------------------------------
/** A blast's pressure wave.  Only the post chain draws it: under Direct3D 9 the warps are handed over
	* all the same and no pass reads them.  The big blasts are the ones worth seeing: a wave on a full
	* list takes the smallest one's place, or is left out when it is the smallest itself. */
//-------------------------------------------------------------------------------------------------
void W3DView::addScreenDistortion( const Coord3D *epicenter, const ScreenDistortionInfo &info )
{
	// A Scud Storm missile plays its detonation FX twice, once from the missile and once from the
	// damage weapon it fires, the Chemical general's adds a Scud launcher's on top, and one list may
	// name several systems with a BlastWaveRadius.  One blast in one place on one frame sends one
	// wave, the widest it was asked for.
	const UnsignedInt now = TheGameClient->getFrame();
	Int smallest = 0;
	for (Int i = 0; i < m_distortionCount; ++i)
	{
		ScreenDistortion &other = m_distortions[i];
		const Real dx = other.m_epicenter.x - epicenter->x;
		const Real dy = other.m_epicenter.y - epicenter->y;
		const Real sameSpot = 0.25f * max(other.m_info.m_radius, info.m_radius);
		if (now - other.m_startFrame <= LOGICFRAMES_PER_RETAIL_FRAME && dx * dx + dy * dy < sameSpot * sameSpot)
		{
			if (info.m_radius > other.m_info.m_radius)
				other.m_info = info;
			return;
		}
		if (other.m_info.m_radius < m_distortions[smallest].m_info.m_radius)
			smallest = i;
	}

	if (m_distortionCount == MAX_BLASTS_KEPT)
	{
		if (info.m_radius < m_distortions[smallest].m_info.m_radius)
			return;
		m_distortions[smallest] = m_distortions[--m_distortionCount];
	}
	ScreenDistortion &added = m_distortions[m_distortionCount++];
	added.m_epicenter = *epicenter;
	added.m_startFrame = now;
	added.m_info = info;
}

/** How far past the radius the front runs.  Stopping at the radius it spent most of its strength
	* under the fireball, where nothing behind it shows; carried half as far again it rolls out over
	* open ground while it still has the strength to be seen. */
static const Real WAVE_TRAVEL = 1.5f;
static const Real WAVE_SLOWING = 0.45f;					///< the front's distance goes with this power of its age, near a real blast's 0.4
static const Real WAVE_RISE = 0.04f;						///< share of its life over which it comes up to full
static const Real WAVE_FULL_STRENGTH = 0.11f;		///< a WaveStrength this large or larger is a wave at its strongest
static const Real WAVE_YOUNG_WIDTH = 0.45f;			///< the front's width at birth, over its WaveWidth
static const Real WAVE_SPREAD = 0.75f;					///< and how much of it the front gains by its end

/** A blast this wide in world units (a fuel air bomb's is 180, a Scud's 80) sends a thin bright shock
	* ahead of its front.  Under a barrage of small ones the lines would only flicker. */
static const Real SHOCK_SMALLEST_RADIUS = 100.0f;
static const Real SHOCK_LIFE = 0.45f;						///< how much of the wave's life it lasts
static const Real SHOCK_TRAVEL = 2.4f;					///< how far it runs in that time, over the blast's radius
static const Real SHOCK_SLOWING = 0.75f;				///< its WAVE_SLOWING: it hardly slows before it is gone

/// Where the front is ragged: the blast's own spot, so the wave keeps its shape from frame to frame.
static Real waveSeed( const Coord3D &epicenter )
{
	return fmodf( fabsf( epicenter.x ) * 0.37f + fabsf( epicenter.y ) * 0.61f, 2.0f * PI );
}

//-------------------------------------------------------------------------------------------------
/** Ages the blasts on client frames, so a paused game holds the wave where it is, and blends into
	* the next frame the way smooth motion blends the units, so at 120 fps the front moves every frame
	* rather than in thirtieths of a second.  It leaves at once and fast, slows as it runs out past the
	* radius, widens, and dies with the square of the time left to it.  The PullTime and PullStrength of
	* the FX list, which drew the picture in toward the blast before the ring set off, are not used:
	* no air does that, and the wait took the wave off the flash.
	* The world radius becomes a screen one by projecting the blast and a point a radius away along
	* the camera's right vector, which is square to the line of sight and so gives the same size
	* whichever way the camera is turned.  The pass takes four waves, and gets the four largest that
	* reach into the picture: a bombardment elsewhere on the map takes no wave from the fight on screen. */
//-------------------------------------------------------------------------------------------------
void W3DView::updateScreenDistortions( void )
{
#if defined(_WIN32)
	DX11PostWarp warps[MAX_SCREEN_DISTORTIONS];
#else
	RenderPost::Warp warps[MAX_SCREEN_DISTORTIONS];
#endif
	Int warpCount = 0;
	const Real displayWidth = (Real)TheDisplay->getWidth();
	const Real displayHeight = (Real)TheDisplay->getHeight();
	const UnsignedInt frame = TheGameClient->getFrame();

	Int kept = 0;
	for (Int i = 0; i < m_distortionCount; ++i)
	{
		const ScreenDistortion &blast = m_distortions[i];
		const ScreenDistortionInfo &info = blast.m_info;
		const Real waveFrames = (Real)info.m_waveFrames;
		Real age = (Real)(frame - blast.m_startFrame) + TheSmoothMotionAlpha - 1.0f;
		if (age < 0.0f)
			age = 0.0f;
		if (age >= waveFrames)
			continue;		// spent, or from a game before this one
		m_distortions[kept++] = blast;

		const Real passed = age / waveFrames;
		const Real left = 1.0f - passed;

		ICoord2D centre;
		if (worldToScreenTriReturn(&blast.m_epicenter, &centre) == WTS_INVALID)
			continue;
		const Vector3 right = m_3DCamera->Get_Transform().Get_X_Vector();
		Coord3D edge = blast.m_epicenter;
		edge.x += right.X * info.m_radius;
		edge.y += right.Y * info.m_radius;
		edge.z += right.Z * info.m_radius;
		ICoord2D edgeScreen;
		if (worldToScreenTriReturn(&edge, &edgeScreen) == WTS_INVALID)
			continue;
		const Real dx = (Real)(edgeScreen.x - centre.x);
		const Real dy = (Real)(edgeScreen.y - centre.y);
		const Real screenRadius = sqrtf(dx * dx + dy * dy);
		if (screenRadius < 1.0f)
			continue;
		const Bool shocks = info.m_radius >= SHOCK_SMALLEST_RADIUS;
		const Real reach = screenRadius * (shocks ? SHOCK_TRAVEL : WAVE_TRAVEL);
		if (centre.x + reach < 0.0f || centre.x - reach > displayWidth || centre.y + reach < 0.0f || centre.y - reach > displayHeight)
			continue;

		Int slot = warpCount;
		if (warpCount == MAX_SCREEN_DISTORTIONS)
		{
			slot = 0;
			for (Int j = 1; j < MAX_SCREEN_DISTORTIONS; ++j)
				if (warps[j].Radius < warps[slot].Radius)
					slot = j;
			if (warps[slot].Radius * displayHeight >= screenRadius)
				continue;
		}
		else
			++warpCount;

		// The front lies on the ground: a radius along the camera's backward direction laid flat, which
		// the pitch shortens on screen.  Looking straight down there is no such direction and the
		// wave is as deep as it is wide.
		Real squash = 1.0f;
		const Vector3 back = m_3DCamera->Get_Transform().Get_Z_Vector();
		const Real flatLength = sqrtf(back.X * back.X + back.Y * back.Y);
		if (flatLength > 0.01f)
		{
			Coord3D front = blast.m_epicenter;
			front.x += back.X / flatLength * info.m_radius;
			front.y += back.Y / flatLength * info.m_radius;
			ICoord2D frontScreen;
			if (worldToScreenTriReturn(&front, &frontScreen) != WTS_INVALID)
			{
				const Real fx = (Real)(frontScreen.x - centre.x);
				const Real fy = (Real)(frontScreen.y - centre.y);
				squash = sqrtf(fx * fx + fy * fy) / screenRadius;
				if (squash > 1.0f)
					squash = 1.0f;
			}
		}

		auto &warp = warps[slot];
		warp.CentreX = (Real)centre.x / displayWidth;
		warp.CentreY = (Real)centre.y / displayHeight;
		warp.Radius = screenRadius / displayHeight;
		warp.Seed = waveSeed(blast.m_epicenter);
		warp.RingRadius = warp.Radius * WAVE_TRAVEL * powf(passed, WAVE_SLOWING);
		warp.RingWidth = warp.Radius * info.m_waveWidth * (WAVE_YOUNG_WIDTH + WAVE_SPREAD * passed);
		warp.RingStrength = left * left * min(1.0f, passed / WAVE_RISE) * min(1.0f, info.m_waveStrength / WAVE_FULL_STRENGTH);
		warp.RingSquash = squash;
		const Real shockPassed = min(1.0f, passed / SHOCK_LIFE);
		warp.ShockRadius = warp.Radius * SHOCK_TRAVEL * powf(shockPassed, SHOCK_SLOWING);
		warp.ShockStrength = shocks ? 1.0f - shockPassed : 0.0f;
	}
	m_distortionCount = kept;
#if defined(_WIN32)
	DX11Post_Set_Warps(warps, (unsigned)warpCount);
#else
	RenderPost::SetWarps(warps, (unsigned)warpCount);
#endif
}

//-------------------------------------------------------------------------------------------------
/** Transformt he screen pixel coord passed in, to a world coordinate at the specified
	* z value */
//-------------------------------------------------------------------------------------------------
void W3DView::screenToWorldAtZ( const ICoord2D *s, Coord3D *w, Real z )
{
	Vector3 rayStart, rayEnd;
	
	getPickRay( s, &rayStart, &rayEnd );
	w->x = Vector3::Find_X_At_Z( z, rayStart, rayEnd );
	w->y = Vector3::Find_Y_At_Z( z, rayStart, rayEnd );
	w->z = z;

}  // end screenToWorldAtZ

void W3DView::cameraEnableSlaveMode(const AsciiString & objectName, const AsciiString & boneName)
{
	invalidateCinematicCameraPose();
	m_isCameraSlaved = true;
	m_cameraSlaveObjectName = objectName;
	m_cameraSlaveObjectBoneName = boneName;
}

void W3DView::cameraDisableSlaveMode(void)	
{
	invalidateCinematicCameraPose();
	m_isCameraSlaved = false;
}

void W3DView::cameraEnableRealZoomMode(void) //WST added 10/18/2002
{
	invalidateCinematicCameraPose();
	m_useRealZoomCam = true;
	m_FXPitch = 1.0f;	//Reset to default
	//m_zoom = 1.0f;
	updateView();
}

void W3DView::cameraDisableRealZoomMode(void) //WST added 10/18/2002
{
	invalidateCinematicCameraPose();
	m_useRealZoomCam = false;
	m_FXPitch = 1.0f;	//Reset to default
	//m_zoom = 1.0f;
	m_FOV = 50.0f * PI/180.0f;
	m_recalcCamera = true;
	updateView();
}

void W3DView::Add_Camera_Shake (const Coord3D & position,float radius,float duration,float power) //WST added 11/13/02
{
	if (!TheGlobalData->m_cameraShake)
		return;

	Vector3 vpos;

	vpos.X = position.x;
	vpos.Y = position.y;
	vpos.Z = position.z;


	CameraShakerSystem.Add_Camera_Shake(vpos,radius,duration,power);
}

