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

// FILE: Display.h ////////////////////////////////////////////////////////////
// The graphics display singleton
// Author: Michael S. Booth, March 2001

#pragma once

#ifndef _GAME_DISPLAY_H_
#define _GAME_DISPLAY_H_

#include <stdio.h>
#include <functional>
#include <vector>
#include "Common/SubsystemInterface.h"
#include "View.h"
#include "GameClient/Color.h"
#include "GameClient/GameFont.h"

class View;

struct ShroudLevel
{
	Short m_currentShroud;		///< A Value of 1 means shrouded.  0 is not.  Negative is the count of people looking.
	Short m_activeShroudLevel;///< A Value of 0 means passive shroud.  Positive is the count of people shrouding.
};

class VideoBuffer;
class VideoStreamInterface;
class DebugDisplayInterface;
class Radar;
class Image;
class DisplayString;
enum StaticGameLODLevel : Int;
/**
 * The Display class implements the Display interface
 */
class Display : public SubsystemInterface
{

public:
	enum DrawImageMode
	{
		DRAW_IMAGE_SOLID,
		DRAW_IMAGE_GRAYSCALE,		//draw image without blending and ignoring alpha
		DRAW_IMAGE_ALPHA,		//alpha blend the image into frame buffer
		DRAW_IMAGE_ADDITIVE	//additive blend the image into frame buffer
	};

	// No default argument here: a function *type* cannot carry one, and nothing
	// ever calls through this pointer with fewer than three arguments.
	typedef void (DebugDisplayCallback)( DebugDisplayInterface *debugDisplay, void *userData, FILE *fp );

	Display();
	virtual ~Display();

	virtual void init( void ) { };																///< Initialize
	virtual void reset( void );																		///< Reset system
	virtual void update( void );																	///< Update system

	//---------------------------------------------------------------------------------------
	// Display attribute methods
	virtual void setWidth( UnsignedInt width );										///< Sets the width of the display		
	virtual void setHeight( UnsignedInt height );									///< Sets the height of the display
	virtual UnsignedInt getWidth( void ) { return m_width; }			///< Returns the width of the display
	virtual UnsignedInt getHeight( void ) { return m_height; }		///< Returns the height of the display
	virtual void setBitDepth( UnsignedInt bitDepth ) { m_bitDepth = bitDepth; }
	virtual UnsignedInt getBitDepth( void ) { return m_bitDepth; }
	virtual void setWindowed( Bool windowed ) { m_windowed = windowed; }  ///< set windowd/fullscreen flag
	virtual Bool getWindowed( void ) { return m_windowed; }				///< return widowed/fullscreen flag
	virtual Bool setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed );	///<sets screen resolution/mode
 	virtual void setGamma(Real gamma, Real bright, Real contrast, Bool calibrate) {};
	virtual Bool testMinSpecRequirements(Bool *videoPassed, Bool *cpuPassed, Bool *memPassed,StaticGameLODLevel *idealVideoLevel=NULL, Real *cpuTime=NULL) {*videoPassed=*cpuPassed=*memPassed=true; return true;}
	virtual void doSmartAssetPurgeAndPreload(const char* usageFileName) = 0;
#if defined(_DEBUG) || defined(_INTERNAL)
	virtual void dumpAssetUsage(const char* mapname) = 0;
#endif

	//---------------------------------------------------------------------------------------
	// View management
	virtual void attachView( View *view );												///< Attach the given view to the world
	virtual View *getFirstView( void ) { return m_viewList; }				///< Return the first view of the world
	virtual View *getNextView( View *view )
	{
		if( view )
			return view->getNextView();
		return NULL;
	}

	virtual void drawViews( void );																///< Render all views of the world
	virtual void updateViews ( void );															///< Updates state of world views

	virtual VideoBuffer*	createVideoBuffer( void ) = 0;							///< Create a video buffer that can be used for this display

	//---------------------------------------------------------------------------------------
	// Drawing management
	virtual void setClipRegion( IRegion2D *region ) = 0;	///< Set clip rectangle for 2D draw operations.
	virtual	Bool isClippingEnabled( void ) = 0;
	virtual	void enableClipping( Bool onoff ) = 0;

	virtual void draw( void );																		///< Redraw the entire display
	virtual void setTimeOfDay( TimeOfDay tod ) = 0;								///< Set the time of day for this display
	virtual void createLightPulse( const Coord3D *pos, const RGBColor *color, Real innerRadius,Real attenuationWidth, 
																 UnsignedInt increaseFrameTime, UnsignedInt decayFrameTime//, Bool donut = FALSE
																 ) = 0;
	virtual void stepDynamicLights( void ) { }	///< a pass that skips the draw: fade the light pulses and park the spent ones, as the draw does
	virtual void waitForFrameQueue( void ) { }	///< wait for room in the present queue, before the pass reads the input

	/// draw a line on the display in pixel coordinates with the specified color
	virtual void drawLine( Int startX, Int startY, Int endX, Int endY, 
												 Real lineWidth, UnsignedInt lineColor ) = 0;
	/// draw a line on the display in pixel coordinates with the specified 2 colors
	virtual void drawLine( Int startX, Int startY, Int endX, Int endY, 
												 Real lineWidth, UnsignedInt lineColor1, UnsignedInt lineColor2 ) = 0;
	/// draw a rect border on the display in pixel coordinates with the specified color
	virtual void drawOpenRect( Int startX, Int startY, Int width, Int height,
														 Real lineWidth, UnsignedInt lineColor ) = 0;
	/// draw a filled rect on the display in pixel coords with the specified color
	virtual void drawFillRect( Int startX, Int startY, Int width, Int height,
														 UnsignedInt color ) = 0;
	
	/// Draw a percentage of a rectange, much like a clock
	virtual void drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color) = 0;
	virtual void drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color) = 0;

	/// draw an image fit within the screen coordinates
	virtual void drawImage( const Image *image, Int startX, Int startY, 
													Int endX, Int endY, Color color = 0xFFFFFFFF, DrawImageMode mode=DRAW_IMAGE_ALPHA) = 0;

	/** draw the part of an image fit within the screen coordinates that a wedge from the box's centre
		* covers: from `fromDegrees` clockwise from 12 o'clock through `sweepDegrees` (negative runs
		* anticlockwise), a ring's piece cut by angle.  It ignores the clip region, so do not call it under
		* one.  A display without it draws nothing. */
	virtual void drawImageWedge( const Image *image, Int startX, Int startY, Int endX, Int endY,
															 Real fromDegrees, Real sweepDegrees, Color color = 0xFFFFFFFF ) { }

	/** draw the part of an image fit within the screen coordinates that lies inside a ring's piece round
		* (apexX, apexY), whose centre need not be the box's: `innerRadius` to `outerRadius` pixels out, from
		* `fromRadians` through `sweepRadians` as the screen measures them (0 right, y down).  The piece has to
		* lie inside the box.  The image's alpha, `color` multiplied in; no clip region.  A display without it
		* draws nothing. */
	virtual void drawImageSector( const Image *image, Int startX, Int startY, Int endX, Int endY, Int apexX, Int apexY,
																Real innerRadius, Real outerRadius, Real fromRadians, Real sweepRadians, Color color = 0xFFFFFFFF ) { }

	/** The menu backdrop: what stands behind a menu's glass, blurred (UI-STYLE's radius 14 at 1080),
		* drawn into the box from (startX, startY) to (endX, endY).  A display that can (Direct3D 11,
		* while the interface goes to the screen over a finished world) draws it and returns TRUE; the
		* rest return FALSE and the glass's dim stands alone.  The screen as it stands at the first call
		* in a frame is blurred, and every call after draws that blur until staleBackdrop says the
		* screen under it changed.  An empty box draws nothing and only answers. */
	virtual Bool drawBackdropBlur( Int startX, Int startY, Int endX, Int endY ) { return FALSE; }
	/// a veil or a panel's glass went down: the next drawBackdropBlur blurs the screen again, so a
	/// box over a menu frosts the menu and not the world under it
	virtual void staleBackdrop( void ) { }

	/// draw a video buffer fit within the screen coordinates
	virtual void drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY,
													Int endX, Int endY ) = 0;

	/** Every 2D call above is its own draw call at the device: it sets the renderer up, hands it one
		* quad and draws it.  For a handful of pieces that is nothing; for a strip of cameos with a
		* tray, a scrim and a border each it is hundreds of draw calls a frame, which the driver
		* charges for one at a time.  Between beginBatch2D() and endBatch2D() a run of calls that
		* wants the same state - the same image, or none - is gathered and drawn once.  The order
		* everything is drawn in is untouched: a call that needs different state draws what is waiting
		* first.  Displays that do not batch simply draw as they always did. */
	virtual void beginBatch2D( void ) { }
	virtual void endBatch2D( void ) { }

	/** Draw whatever a batch is holding, now.  Anything that puts pixels on the screen without going
		* through the calls above - text, which draws through its own renderer - has to call this
		* first, or the batch it did not join lands on top of it when it is finally drawn. */
	virtual void flushBatch2D( void ) { }

	/** LOGIC-THREAD.md phase 3.  The overlays drawn over the world read logic as they draw: the health
		* bar asks the object its health, the superweapon clock asks the module its frame.  Those run at
		* the sync point instead, recording what they draw: between beginRecording and endRecording every
		* 2D call above and every DisplayString draw goes into the list with its arguments, and replay
		* draws the list where the overlay used to be drawn, inside the render, in the same order.  A
		* string freed while recording is freed by freeDeferred, at the next sync point, after the replay
		* that draws it or the pass that skipped the render. */
	typedef std::vector< std::function<void()> > DrawCalls;
	void beginRecording( DrawCalls *into ) { into->clear(); m_recording = into; }
	void endRecording( void ) { m_recording = NULL; }
	Bool isRecording( void ) const { return m_recording != NULL; }
	void record( std::function<void()> call ) { m_recording->push_back( std::move( call ) ); }
	/// kept for another replay: LOGIC-THREAD.md phase 4 draws the same pass's picture again; the next recording clears it
	static void replay( DrawCalls &calls ) { for( size_t i = 0; i < calls.size(); ++i ) calls[ i ](); }
	/// replay moved by (dx, dy) pixels, for a list recorded under a camera that has scrolled since
	virtual void replayShifted( DrawCalls &calls, Int dx, Int dy ) { replay( calls ); }
	/// the shift replayShifted is drawing with; a recorded string adds it to where it draws
	const ICoord2D &getReplayShift( void ) const { return m_replayShift; }
	void deferFree( DisplayString *string ) { m_deferredFrees.push_back( string ); }
	void freeDeferred( void );

	/// FullScreen video playback
	virtual void playLogoMovie( AsciiString movieName, Int minMovieLength, Int minCopyrightLength );
	virtual void playMovie( AsciiString movieName );
	virtual void stopMovie( void );
	virtual Bool isMoviePlaying(void);

	/// Register debug display callback
	virtual void setDebugDisplayCallback( DebugDisplayCallback *callback, void *userData = NULL  );
	virtual DebugDisplayCallback *getDebugDisplayCallback();

	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting ) = 0;	  ///< set shroud
	virtual void clearShroud() = 0;														///< empty the entire shroud
	virtual void setBorderShroudLevel(UnsignedByte level) = 0;	///<color that will appear in unused border terrain.

#if defined(_DEBUG) || defined(_INTERNAL)
	virtual void dumpModelAssets(const char *path) = 0;	///< dump all used models/textures to a file.
#endif
	virtual void preloadModelAssets( AsciiString model ) = 0;	///< preload model asset
	virtual void preloadTextureAssets( AsciiString texture ) = 0;	///< preload texture asset
	/// preload a texture drawImage draws: one level, never reduced, the way drawImage asks for it
	virtual void preloadImageTexture( AsciiString texture ) {}

	virtual void takeScreenShot(void) = 0;										///< saves screenshot to a file
	virtual void toggleMovieCapture(void) = 0;							///< starts saving frames to an avi or frame sequence
	virtual void toggleLetterBox(void) = 0;										///< enabled letter-boxed display
	virtual void enableLetterBox(Bool enable) = 0;						///< forces letter-boxed display on/off
	virtual Bool isLetterBoxFading( void ) { return FALSE; }	///< returns true while letterbox fades in/out
	virtual Bool isLetterBoxed( void ) { return FALSE; }	//WST 10/2/2002. Added query interface
	void setLetterBoxAspect( Real widthOverHeight ) { m_letterBoxAspect = widthOverHeight; }	///< the picture the bars leave; 16:9 is the game's, and draws nothing on a 16:9 screen
	virtual const WideChar *getRendererName( void ) const = 0;	///< the graphics API the picture is presented through, for the HUD corner

	virtual Bool supportsPerPixelLighting(void) const { return FALSE; }
	virtual Bool supportsHemisphericAmbient(void) const { return FALSE; }

	/** One unit model drawn live inside a rectangle of a shell screen, over whatever 2D was drawn
		* before it: the object template's draw module model with the skin (0 the default paint) and the
		* house colour (0 none), standing on a steel plate, turned by turns of a full circle about its
		* up axis (the caller drives it from the wall clock), x, y, w, h in screen pixels, darkened when
		* dim (the model, nothing round it).  Turning, the model is framed by what its body sweeps so it
		* never leaves the rectangle; still, a card's picture at one fixed turn, it has no plate, is seen
		* from a little higher and is framed tight round its body at that turn.  Rotors are left out
		* either way, so the body sets the size.  state names one model condition (CARRYING) the model
		* is shown in, with that state's parts and animation; NULL for its default.  The models stay
		* cached between calls; freeModelPreviews releases them and the scene, for a screen that closes. */
	virtual void drawModelPreview( const AsciiString &templateName, Int skin, Color house, Int x, Int y, Int w, Int h, Real turns, Bool dim, Bool still = FALSE, const char *state = NULL ) {}
	virtual void freeModelPreviews( void ) {}

	/// one player's vehicle on the versus load screen's hillside; the draw writes where it stood
	struct ShowcaseUnit
	{
		AsciiString templateName;		///< his general's signature vehicle
		Color house;
		Bool shown;									///< out: drawn, its feet on the screen
		Int row;										///< out: its row on the hill, 0 the hero's mound
		Real feetX, feetY;					///< out: the middle of its front edge on the ground, screen pixels
		IRegion2D box;							///< out: its visible box on the screen
	};
	/** The versus load screen's 3D hillside (LoadScreenLayout.h's showcase): openShowcase loads the scene
		* and says whether it is there; drawShowcase draws stage (a team, its units the same on every call
		* for that stage) over the whole screen with the camera fitted to the 1920x1080 board at board,
		* drifting by seconds on the wall clock, before the 2D over it; closeShowcase lets all of it go.
		* No GameLogic: nothing of the logic frame or its random streams. */
	virtual Bool openShowcase( void ) { return FALSE; }
	virtual void drawShowcase( Int stage, std::vector< ShowcaseUnit > &units, const IRegion2D &board, Real seconds ) {}
	virtual void closeShowcase( void ) {}

	virtual void setCinematicText( AsciiString string ) { m_cinematicText = string; }
	virtual void setCinematicFont( GameFont *font ) { m_cinematicFont = font; }
	virtual void setCinematicTextFrames( Int frames ) { m_cinematicTextFrames = frames; }

	virtual Real getAverageFPS( void ) = 0;	///< returns the average FPS.
	virtual Int getLastFrameDrawCalls( void ) = 0;  ///< returns the number of draw calls issued in the previous frame

protected:

	virtual void deleteViews( void );   ///< delete all views
	UnsignedInt m_width, m_height;			///< Dimensions of the display
	UnsignedInt m_bitDepth;							///< bit depth of the display
	Bool m_windowed;										///< TRUE when windowed, FALSE when fullscreen
	View *m_viewList;										///< All of the views into the world

	// Cinematic text data
	AsciiString m_cinematicText;        ///< string of the cinematic text that should be displayed
	GameFont *m_cinematicFont;           ///< font for cinematic text
	Int m_cinematicTextFrames;          ///< count of how long the cinematic text should be displayed

	// Video playback data
	VideoBuffer						*m_videoBuffer;						///< Video playback buffer
	VideoStreamInterface	*m_videoStream;						///< Video stream;
	AsciiString						 m_currentlyPlayingMovie;	///< The currently playing video. Used to notify TheScriptEngine of completed videos.

	// Debug display data
	DebugDisplayInterface *m_debugDisplay;					///< Actual debug display
	DebugDisplayCallback	*m_debugDisplayCallback;	///< Code to update the debug display
	void									*m_debugDisplayUserData;	///< Data for debug display update handler
	Real	m_letterBoxFadeLevel;	///<tracks the current alpha level for fading letter-boxed mode in/out.
	Bool	m_letterBoxEnabled;		///<current state of letterbox
	Real	m_letterBoxAspect;		///< width over height of the picture between the bars
	UnsignedInt	m_letterBoxFadeStartTime;		///< time of letterbox fade start
	Int		m_movieHoldTime;									///< time that we hold on the last frame of the movie
	Int		m_copyrightHoldTime;							///< time that the copyright must be on the screen
	UnsignedInt m_elapsedMovieTime;					///< used to make sure we show the stuff long enough
	UnsignedInt m_elapsedCopywriteTime;			///< Hold on the last frame until both have expired
	DisplayString *m_copyrightDisplayString;///< this'll hold the display string
	DrawCalls *m_recording = NULL;					///< see beginRecording
	ICoord2D m_replayShift = { 0, 0 };				///< see replayShifted
	std::vector< DisplayString * > m_deferredFrees;	///< see beginRecording
};

// the singleton
extern Display *TheDisplay;

//-------------------------------------------------------------------------------------------------
/** How much bigger this screen is than the 800x600 every window layout and every hand-placed HUD
	* pixel in the game was drawn for.  The .wnd rectangles are stretched by exactly this
	* (parseScreenRect), so anything drawn beside them in raw pixels - a production strip cameo, a
	* health bar - has to be multiplied by it too, or it keeps its 2003 size while the screen around
	* it triples.  Never below 1: nothing shrinks under 800 wide.
	*
	* The smaller of the two axes, which is what the layouts themselves are stretched by
	* (ControlBarUniformScaleFor, same number, spelt out again here because Display.h cannot see
	* ControlBar.h).  It used to be the width alone: on a 5120x1440 screen that says 6.4 where the
	* height says 2.4, and a health bar came out two and a half times the width of the tank it was
	* sitting over, because the tank's own size on screen follows the height. */
//-------------------------------------------------------------------------------------------------
inline Real UIScaleForScreen( Int screenWidth, Int screenHeight )
{
	if( screenWidth <= 0 || screenHeight <= 0 )
		return 1.0f;

	Real scale = screenWidth / 800.0f;
	const Real byHeight = screenHeight / 600.0f;
	if( byHeight < scale )
		scale = byHeight;

	return scale < 1.0f ? 1.0f : scale;
}

//-------------------------------------------------------------------------------------------------
/** The Classic interface's box: the 800x600 layouts at one scale, the smaller of the two, centred.
	* On a screen wider than 4:3 it is the full height with the world showing down both sides; at
	* 4:3 it is the screen.  This is the rectangle parseScreenRect fits a layout into, except on a
	* screen taller than 4:3 (1280x1024), where it stands on the bottom edge as the command bar does
	* and the fitted dialogs stay centred. */
//-------------------------------------------------------------------------------------------------
struct UIRect { Int x, y, w, h; };

inline UIRect UIRectForScreen( Int screenWidth, Int screenHeight )
{
	UIRect r = { 0, 0, screenWidth, screenHeight };
	if( screenWidth <= 0 || screenHeight <= 0 )
		return r;
	Real scale = screenWidth / 800.0f;
	if( screenHeight / 600.0f < scale )
		scale = screenHeight / 600.0f;
	r.w = (Int)( 800.0f * scale + 0.5f );
	r.h = (Int)( 600.0f * scale + 0.5f );
	r.x = ( screenWidth - r.w ) / 2;
	r.y = screenHeight - r.h;
	return r;
}

/// Where the 2D interface lives: the 4:3 box in the Classic interface, the whole screen in Reforged.
UIRect TheUIRect( void );

//-------------------------------------------------------------------------------------------------
/** The in-game interface's area for the "HudWidth" choice (HUD_WIDTH_* in Common/OptionsCatalog.h):
	* centred, the full height, as wide as the screen or the chosen shape at this height, whichever is
	* narrower, so a screen at or under that shape gets the whole screen.  16:9 is 16:9, 21:9 is 43:18
	* (3440x1440).  Every layout puts its panels inside it; the world is still drawn over the whole
	* screen.  An unknown choice is HUD_WIDTH_FULL. */
//-------------------------------------------------------------------------------------------------
IRegion2D HudAreaForScreen( Int screenWidth, Int screenHeight, Int hudWidth );

//-------------------------------------------------------------------------------------------------
/** Counts of the phone bar's cells. */
//-------------------------------------------------------------------------------------------------
enum
{
	HUD_STRIP_BUTTONS = 14,						///< ButtonCommand01..14, the selection's commands
	HUD_TRAY_CELLS = 6,								///< the card's tray: a single unit's upgrades, a multi-selection's types, or a factory's queue (ButtonQueue01..06)
	HUD_PHONE_SELECT_KEYS = 4,				///< the phone bar's selection keys: army, infantry, vehicle, aircraft
	HUD_PHONE_ORDER_KEYS = 2,					///< the phone bar's order keys over the minimap's frame: force fire, route (TouchControls draws them)
	HUD_GRID_COLUMNS = 7,							///< the Classic command grid: ButtonCommand01..07 over 08..14
	HUD_PHONE_SQUAD_TABS = 10,				///< the phone's squad tabs at most, one a hotkey squad
	HUD_PHONE_STRIP_CHIPS = 5,				///< the selection's types the phone's strip shows at most
	HUD_PHONE_STRIP_ITEMS = HUD_PHONE_STRIP_CHIPS + HUD_STRIP_BUTTONS + HUD_PHONE_ORDER_KEYS + 2,	///< chips, commands, FIRE and PATH, RELEASE and the page key
	HUD_PHONE_DRAWER_ROWS = 3,				///< the build drawer's rows: economy, army, defence
	HUD_PHONE_DRAWER_PER_ROW = 4,			///< a drawer row's tiles at most (20:9; 16:9 holds 3)
};

/// The shape of a cameo, a command button and a general's power button: retail draws every one of them
/// 60x48 (the fork's are 120x96), and the stock image button stretches its picture to its window
enum { HUD_CAMEO_ART_W = 60, HUD_CAMEO_ART_H = 48 };

//-------------------------------------------------------------------------------------------------
/** The largest rectangle of the shape w:h centred in `cell`, so a picture drawn over the whole of it
	* keeps its own shape.  A cell of no size, or a shape of none, comes back as it went in. */
//-------------------------------------------------------------------------------------------------
IRegion2D HudFitAspect( const IRegion2D &cell, Int w, Int h );

//-------------------------------------------------------------------------------------------------
/** Every rectangle of the in-game interface for one screen and one HudWidth, in screen pixels, hi
	* exclusive (a cell [lo, hi) as placeWindowAt takes it).  HudLayoutForScreen fills only screen,
	* world, area, play (= area) and scale, every cell zero: the Classic bar places its own panels,
	* anchored to `area`.  HudLayoutForPhone fills the phone's PC bar, cells and all. */
//-------------------------------------------------------------------------------------------------
struct HudLayoutRects
{
	Real scale;												///< k: design pixels to screen pixels
	IRegion2D screen;									///< 0,0 W x H
	IRegion2D world;									///< what the 3D view draws: the whole screen
	IRegion2D area;										///< HudAreaForScreen: the centred part the interface keeps to
	IRegion2D play;										///< the world the interface leaves open inside `area`

	// The phone's PC layout (HudLayoutForPhone), the drawer look the owner picked on 2026-12-13 (C, the
	// pieces Tools/hud_touch_pc.py paints at these sizes).  At rest: a pod in each top corner (menu, the
	// radar's scope and the alert key at the left; the powers key and the general's at the right), the
	// money's keel hanging from the top's middle, the minimap in its frame at the bottom left, and the
	// tower at the bottom right, the type row on its step over the BUILD key.  The squads hang on a rail
	// down the left edge.  A selection raises the strip (HudPhoneStripLayout) inside phoneStripSpace, a
	// factory's queue stands over it in trayCells.
	IRegion2D menuButton;							///< ButtonOptions, the left pod's first key
	IRegion2D scopeButton;						///< the radar's scope in the left pod: opens the big map
	IRegion2D alertButton;						///< the left pod's last key: the camera to the last alert
	IRegion2D camButton;							///< the right pod's first key: CAM, the camera's spring (zoom, turn, reset)
	IRegion2D powersButton;						///< the right pod's key after CAM: the general's powers
	IRegion2D generalButton;					///< ButtonGeneral, the right pod's last key
	IRegion2D money;									///< MoneyDisplay, the keel's glass over its gauge
	IRegion2D powerRail;							///< the keel's power gauge track (America and China)
	IRegion2D radar;									///< the minimap's glass (the radar is fitted into it)
	IRegion2D buildButton;						///< BUILD, the tower's foot
	IRegion2D tray;										///< the queue's cells together
	IRegion2D trayCells[ HUD_TRAY_CELLS ];	///< a factory's queue over the strip, a chip each
	Bool phone;
	Bool phoneCompact;								///< the 16:9 size set (STRIP_COMPACT, MapFrameCompact)
	Int trayCellCount;								///< how many trayCells hold a cell; the rest are zero
	Int squadTabCount;								///< how many squadTabs the left edge has room for over the minimap's frame
	Int squadTabCountClear;						///< how many of them stand clear of FORCE and ROUTE and their word plates
	IRegion2D phoneBody;							///< the band the strip may cover: the screen's width, the strip's top to the foot
	IRegion2D phoneRadarTower;				///< the minimap's frame, steel and all, from the screen's left and foot
	IRegion2D phoneGridTower;					///< the tower: the type row's step over the BUILD socket, to the right and foot
	IRegion2D phoneTopMoney;					///< the keel's body (the art's 160 x 52 dp)
	IRegion2D phoneSelectStep;				///< the tower's step holding the type row
	IRegion2D phoneMenuPlate;					///< the left pod's body, from the top
	IRegion2D phoneGeneralPlate;			///< the right pod's body, from the top
	IRegion2D phoneStripSpace;				///< where the strip may stand: its widest x, y the plate's top to its foot
	IRegion2D phoneStripSpaceFolded;	///< the same from the left safe line, the minimap folded away (16:9 only, else zero)
	Bool phoneCommKeys;								///< the pods are the wide ones with chat (left) and the beacon (right)
	IRegion2D chatButton;							///< PopupCommunicator, the wide left pod's last key (zero without comm keys)
	IRegion2D beaconButton;						///< ButtonPlaceBeacon, the wide right pod's first key (zero without)
	IRegion2D squadRail;							///< the rail the squad tabs hang on, its body (x the safe line's)
	IRegion2D squadTabs[ HUD_PHONE_SQUAD_TABS ];	///< the squads' tabs down the left edge, top first
	IRegion2D shiftButton;						///< ADD, the desktop's Shift latched: the type row's first key
	IRegion2D workerButton;						///< the type row's key after ADD: the idle builder
	IRegion2D selectKeys[ HUD_PHONE_SELECT_KEYS ];	///< select army (at the row's right end, over BUILD), idle infantry, vehicle, aircraft
	IRegion2D phoneOrderKeys[ HUD_PHONE_ORDER_KEYS ];	///< FORCE then ROUTE over the minimap's frame; shown only for a selection they serve
};

//-------------------------------------------------------------------------------------------------
/** The phone strip's measures in dp for a layout (`compact` the 16:9 set): a chip (a selected type, a
	* cameo command), a key (a glyph command), the key row's height with its word band, the separator
	* between the two groups, the plate's end past the outer slots, the band under a chip's picture, and a
	* key's own word band under its glass (the Cmd piece's, so the word never crosses the glass's foot). */
//-------------------------------------------------------------------------------------------------
struct HudPhoneStripMetrics { Real chip, key, height, sec, padx, band, keyBand; };
HudPhoneStripMetrics HudPhoneStripMetricsFor( Bool compact );

//-------------------------------------------------------------------------------------------------
/** The strip laid for `count` items, `chip[ i ]` TRUE for a chip-wide one, the first `split` of them
	* the selection's chips and the rest its commands (a separator between).  It stands right-aligned in
	* hud.phoneStripSpace (`folded`: hud.phoneStripSpaceFolded, the 16:9 minimap folded away), so the bottom
	* middle left of it stays open; plate is its plate's body and items[ i ] each item's slot.  FALSE when it
	* leaves less than HUD_PHONE_OPEN_MIDDLE_DP of the space open, the caller then folds the minimap or pages
	* the commands. */
//-------------------------------------------------------------------------------------------------
struct HudPhoneStrip
{
	Int count;
	Int split;
	Bool folded;
	IRegion2D plate;
	IRegion2D items[ HUD_PHONE_STRIP_ITEMS ];
};
const Real HUD_PHONE_OPEN_MIDDLE_DP = 80.0f;		///< the world the strip leaves open at the bottom, at the least
Bool HudPhoneStripLayout( const HudLayoutRects &hud, const Bool *chip, Int count, Int split, HudPhoneStrip *out, Bool folded = FALSE );

//-------------------------------------------------------------------------------------------------
/** The build drawer (the C look's sheet from the right, full height): the header's close key, builder plate,
	* title, page key and money plate; a row bed a category with its plaque and up to perRow tile slots (each
	* tile's body, hud_touch_pc.py's TILE).  perRow is what the screen holds, 4 at 20:9 and 3 at 16:9; a
	* category longer than that pages.  Pure: hud and `gla` (its money plate holds no power) alone. */
//-------------------------------------------------------------------------------------------------
struct HudPhoneDrawer
{
	IRegion2D sheet;			///< the whole sheet from its left edge (DrawerEdge) to the screen's right and foot
	IRegion2D close;
	IRegion2D builder;
	IRegion2D title;
	IRegion2D page;
	IRegion2D money;
	Int perRow;
	IRegion2D bed[ HUD_PHONE_DRAWER_ROWS ];
	IRegion2D plaque[ HUD_PHONE_DRAWER_ROWS ];
	IRegion2D tiles[ HUD_PHONE_DRAWER_ROWS ][ HUD_PHONE_DRAWER_PER_ROW ];
};
void HudPhoneDrawerLayout( const HudLayoutRects &hud, Bool gla, HudPhoneDrawer *out );

//-------------------------------------------------------------------------------------------------
/** The general's powers tray hanging under the right pod (hud_touch_pc.py's PowerTray, 22 + 74 a cell + 8, 90
	* tall a row): `count` powers in rows of as many as stand right of the keel, the row's tray from its left end
	* to the right safe line, and each power key's body (70 square) and its cameo window. */
//-------------------------------------------------------------------------------------------------
enum { HUD_PHONE_POWER_CELLS = 12 };
struct HudPhonePowerTray
{
	Int count;
	Int perRow;
	Int rows;
	IRegion2D row[ HUD_PHONE_POWER_CELLS ];		///< each row's tray body, its left end's left to the safe line
	IRegion2D cells[ HUD_PHONE_POWER_CELLS ];	///< each power key's body
	IRegion2D wells[ HUD_PHONE_POWER_CELLS ];	///< its cameo window
};
void HudPhonePowerTrayLayout( const HudLayoutRects &hud, Int count, HudPhonePowerTray *out );

/** The superweapon clocks on the phone's PC layout: up to HUD_PHONE_CLOCK_CELLS cells hanging from the keel's
	* foot side by side (`gla`: the GLA's shorter keel), centred under it and clear of the middle of the map, each a
	* 52 x 48 dp key (a tap looks at the weapon) with its picture's window and the dark well under it the time goes
	* in.  Answers how many it placed. */
enum { HUD_PHONE_CLOCK_CELLS = 3 };
Int HudPhoneClockLayout( const HudLayoutRects &hud, Bool gla, Int count, IRegion2D *cells, IRegion2D *wells, IRegion2D *labels );

/** Where Apocalypse's day and wave clock hangs on the phone's PC layout (hud_touch_pc.py's MatchClock, its body):
	* from the keel's top in the middle of the ribbon's room between the keel and the right pod, 8 dp clear of both,
	* the 128 x 60 dp plate where that room holds it, else the 80 x 60 dp compact one (*compact set), which leaves 16:9's
	* 91 dp ribbon about 5 dp of air each side to the keel's wing and the pod; where not even that fits (16:9 with chat and
	* the beacon in the pods) the compact one hangs from the left pod's foot right of the squad tabs, short of the focus
	* area.  FALSE when neither can. */
enum { HUD_PHONE_CLOCK_W_DP = 128, HUD_PHONE_CLOCK_COMPACT_W_DP = 80, HUD_PHONE_CLOCK_H_DP = 60 };
Bool HudPhoneRibbonSlot( const HudLayoutRects &hud, IRegion2D *slot, Bool *compact = NULL );

/** Where the phone's card for a held key stands, never over the key: a top pod key's card hangs 6 dp under the
	* pods, a power cell's stands 6 dp left of the powers column, a strip key's left of the type row stands 6 dp over
	* the strip's top, and the rest (the type keys, the strip under the step) 6 dp over the select step; under or
	* over a key its right edge is the key's, kept between the minimap's left and the general key's right. */
void HudPhoneCardAt( const HudLayoutRects &hud, const IRegion2D &key, const ICoord2D &cardSize, ICoord2D *at );

/** What stands in a slot of the phone's strip (ControlBar::layoutPhoneStrip). */
enum PhoneStripItemKind
{
	PHONE_ITEM_PORTRAIT,		///< a single selection's picture, a chip
	PHONE_ITEM_TILE,				///< a multi-selection's type, a chip
	PHONE_ITEM_CAMEO,				///< a command drawn by its cameo (a unit to build, a power), a chip
	PHONE_ITEM_GLYPH,				///< a command the strip strikes a glyph for (attack-move, guard, stop...), a key
	PHONE_ITEM_PAGE,				///< the next page of a selection's commands, a key
	PHONE_ITEM_PANE,				///< a key's room under a Classic pane (the construction timer, the beacon)
	PHONE_ITEM_RELEASE,			///< the strip's end: let the selection go, a key
	PHONE_ITEM_FORCE,				///< FIRE: force fire for the next tap, a key after the three every army has
	PHONE_ITEM_ROUTE,				///< PATH: waypoint mode, a key after FIRE
};

struct PhoneStripItem
{
	Int kind;								///< PhoneStripItemKind
	const char *glyph;			///< the Cmd piece's glyph for a glyph key ("Attack"), NULL for the rest
	UnicodeString word;			///< the command's word for the key's band, empty for a chip
	Bool lit;								///< the focused type, a key under the finger
	Bool dim;								///< a command that cannot be used now
	Real health;						///< a chip's health 0..1, below 0 for none
	Int count;							///< a chip's count, 0 for one alone; the page key's page count
	const Image *picture;		///< a chip's cameo, drawn in its window under the rim (NULL for a key)
	Int price;							///< a cameo command's price, 0 for none: its band says the word instead
	Bool short_;						///< the price is more than the money
	Bool building;					///< a cameo command whose unit or upgrade is the one being made
	Int progress;						///< how far that making is, 0..100 percent
	Int queued;							///< how many of a cameo's unit the producer has queued, 0 for none
};

/** The phone's strip as the bar last laid it: what W3DControlBar draws under the windows. */
struct PhoneStripState
{
	Bool shown;
	HudPhoneStrip strip;
	PhoneStripItem items[ HUD_PHONE_STRIP_ITEMS ];
	Int page;								///< the page shown, 0 first
	Int pageCount;					///< 1 while the commands fit
	Int powersOwned;				///< the general's powers bought, shown or not
	Int powersReady;				///< of them, ready to fire
	Int powersShown;				///< in the tray now (0 while it is folded)
	Bool powerReady[ HUD_PHONE_POWER_CELLS ];	///< each tray cell's power ready
	Int powerSeconds[ HUD_PHONE_POWER_CELLS ];	///< each tray cell's seconds still to run, -1 for none
};

/** A tile of the build drawer as the bar last read it (ControlBar::layoutPhoneStrip, the client pass). */
struct PhoneDrawerTile
{
	Bool shown;
	Bool order;							///< an order in the row's last place (clear mines), drawn as the order key
	const Image *picture;
	const Image *needs;			///< a locked tile's first missing building's cameo, NULL when it is not locked
	UnicodeString name;
	Int price;
	Int power;							///< what it makes (above 0) or takes (below)
	Bool short_;						///< more than the money
	Bool dim;								///< cannot be built now
	Int command;						///< the bar's command window it stands for, -1 for none
};

/** The build drawer as the bar last read it: open, its builder, its tiles a row. */
struct PhoneDrawerState
{
	Bool open;
	const Image *builder;		///< the builder's portrait
	UnicodeString builderName;
	Real builderHealth;			///< 0..1
	Int money;
	Int production, consumption;	///< the power made and used
	Bool gla;								///< no power
	Int page, pageCount;
	Int rowCount[ HUD_PHONE_DRAWER_ROWS ];	///< each category's buildings (all pages)
	PhoneDrawerTile tiles[ HUD_PHONE_DRAWER_ROWS ][ HUD_PHONE_DRAWER_PER_ROW ];	///< this page's
};

//-------------------------------------------------------------------------------------------------
/** Fill `out` for a screen and a HudWidth (HUD_WIDTH_*): the area and the scale, every cell zero.
	* Pure: it reads nothing but its arguments.  A screen of no size leaves `out` zero. */
//-------------------------------------------------------------------------------------------------
void HudLayoutForScreen( Int screenWidth, Int screenHeight, Int hudWidth, HudLayoutRects *out );

//-------------------------------------------------------------------------------------------------
/** Fill `out` for the phone's PC layout on a screen with the OS's safe area margins (TheDeviceInsets),
	* all in pixels.  Laid out in dp (TouchUI.h): every key at least TOUCH_TARGET_DP both ways, the sides
	* at least TOUCH_SIDE_INSET_DP in and the foot inside the safe area, the steel to the screen's edges.
	* The C look: the ribbon's pods and keel at the top, the minimap at the bottom left, the tower with the
	* type row and BUILD at the bottom right, the squads down the left edge, and the strip's room between
	* the minimap and BUILD with a factory's queue over it.  `commKeys` (a match with other players) widens
	* the pods by a key each: chat at the left, the beacon at the right.  Pure: it reads nothing but its
	* arguments.  A screen of no size leaves `out` zero. */
//-------------------------------------------------------------------------------------------------
void HudLayoutForPhone( Int screenWidth, Int screenHeight, Int insetLeft, Int insetTop, Int insetRight, Int insetBottom,
												HudLayoutRects *out, Bool commKeys = FALSE );

//-------------------------------------------------------------------------------------------------
inline Real TheUIScale( void )
{
	if( TheDisplay == NULL )
		return 1.0f;
	return UIScaleForScreen( TheDisplay->getWidth(), TheDisplay->getHeight() );
}

extern void StatDebugDisplay( DebugDisplayInterface *dd, void *, FILE *fp = NULL );

//Added By Saad
//Necessary for display resolution confirmation dialog box
//Holds the previous and current display settings

typedef struct _DisplaySettings
{
	Int xRes;  //Resolution width
	Int yRes;  //Resolution height
	Int bitDepth; //Color Depth
	Bool windowed; //Window mode TRUE: we're windowed, FALSE: we're not windowed
} DisplaySettings;


#endif // _GAME_DISPLAY_H_
