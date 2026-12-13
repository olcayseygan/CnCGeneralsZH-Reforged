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

// FILE: Display.cpp //////////////////////////////////////////////////////////
// The implementation of the Display class
// Author: Michael S. Booth, March 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine
#include "Lib/Clock.h"
#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"

#include "GameClient/Display.h"
#include "GameClient/Mouse.h"
#include "GameClient/VideoPlayer.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameText.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/TouchUI.h"
//#include "GameLogic/ScriptEngine.h"
//#include "GameLogic/GameLogic.h"

/// The Display singleton instance.
Display *TheDisplay = NULL;

UIRect TheUIRect( void )
{
	if( TheDisplay == NULL )
	{
		UIRect none = { 0, 0, 800, 600 };
		return none;
	}
	return UIRectForScreen( TheDisplay->getWidth(), TheDisplay->getHeight() );
}

//-------------------------------------------------------------------------------------------------
static void setRegion( IRegion2D *r, Int x0, Int y0, Int x1, Int y1 )
{
	r->lo.x = x0;
	r->lo.y = y0;
	r->hi.x = x1;
	r->hi.y = y1;
}

//-------------------------------------------------------------------------------------------------
IRegion2D HudAreaForScreen( Int screenWidth, Int screenHeight, Int hudWidth )
{
	IRegion2D r;
	setRegion( &r, 0, 0, screenWidth > 0 ? screenWidth : 0, screenHeight > 0 ? screenHeight : 0 );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return r;

	Int width = screenWidth;
	if( hudWidth == HUD_WIDTH_16_9 )
		width = ( screenHeight * 16 + 4 ) / 9;
	else if( hudWidth == HUD_WIDTH_21_9 )
		width = ( screenHeight * 43 + 9 ) / 18;
	if( width >= screenWidth )
		return r;

	r.lo.x = ( screenWidth - width ) / 2;
	r.hi.x = r.lo.x + width;
	return r;
}

//-------------------------------------------------------------------------------------------------
IRegion2D HudFitAspect( const IRegion2D &cell, Int w, Int h )
{
	const Int cw = cell.width(), ch = cell.height();
	if( cw <= 0 || ch <= 0 || w <= 0 || h <= 0 )
		return cell;
	Int fw = cw, fh = ( cw * h + w / 2 ) / w;
	if( fh > ch )
	{
		fh = ch;
		fw = MIN( cw, ( ch * w + h / 2 ) / h );
	}
	const Int x = cell.lo.x + ( cw - fw ) / 2, y = cell.lo.y + ( ch - fh ) / 2;
	IRegion2D r;
	setRegion( &r, x, y, x + fw, y + fh );
	return r;
}

//-------------------------------------------------------------------------------------------------
void HudLayoutForScreen( Int screenWidth, Int screenHeight, Int hudWidth, HudLayoutRects *out )
{
	if( out == NULL )
		return;
	memset( out, 0, sizeof( *out ) );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return;

	setRegion( &out->screen, 0, 0, screenWidth, screenHeight );
	out->world = out->screen;
	out->area = HudAreaForScreen( screenWidth, screenHeight, hudWidth );
	out->play = out->area;

	// the design is 1920x1080, scaled by H/1080 and no more than an area 1328 design pixels wide allows
	enum { DESIGN_H = 1080, DESIGN_MIN_AREA_W = 1328 };
	Real k = (Real)screenHeight / DESIGN_H;
	if( (Real)out->area.width() / DESIGN_MIN_AREA_W < k )
		k = (Real)out->area.width() / DESIGN_MIN_AREA_W;
	out->scale = k;
}

//-------------------------------------------------------------------------------------------------
/** The phone bar's measures in dp, the owner's second draft of 2026-12-12 (experiments/phone-pc-hud/
	* layout-v2.html, B): a key TOUCH_TARGET_DP square, a command cell 50 wide so the 5:4 art stretches
	* little, the low bar one key high, the towers two, the card a 56 dp portrait beside its name, health
	* and upgrade strip, the top keys and the money each on their own. */
//-------------------------------------------------------------------------------------------------
namespace
{
	const Real PHONE_FOOT_DP = 4.0f;				///< the least room under the bar where the OS keeps none
	const Real PHONE_PAD_DP = 6.0f;					///< round the bar's row and the towers' contents
	const Real PHONE_CELL_W_DP = 60.0f;				///< a command cell: the cameo's own 5:4 at the key's height
	const Real PHONE_CELL_LEAST_W_DP = 50.0f;	///< narrowed to this at most where the card needs the room
	const Real PHONE_CELL_GAP_DP = 4.0f;
	const Real PHONE_ROW_GAP_DP = 6.0f;			///< between the grid's two rows
	const Real PHONE_TOWER_PAD_DP = 10.0f;		///< a tower's steel past its contents' inner edge
	const Real PHONE_PANEL_GAP_DP = 12.0f;
	const Real PHONE_KEY_GAP_DP = 6.0f;			///< between the selection keys, and the tray's cells
	const Int PHONE_TRAY_LEAST_CELLS = 4;			///< the tray over the card keeps room for this many keys
	const Real PHONE_PORTRAIT_W_DP = 56.0f;
	const Real PHONE_LABEL_W_DP = 146.0f;
	const Real PHONE_LABEL_GAP_DP = 8.0f;
	const Real PHONE_NAME_H_DP = 16.0f;
	const Real PHONE_RANK_W_DP = 36.0f;
	const Real PHONE_HEALTH_GAP_DP = 2.0f;
	const Real PHONE_HEALTH_H_DP = 4.0f;
	const Real PHONE_ICON_W_DP = 26.0f;				///< an upgrade's cameo, 5:4 as near as whole dp go
	const Real PHONE_ICON_H_DP = 21.0f;
	const Real PHONE_ICON_GAP_DP = 3.0f;
	const Real PHONE_STEP_GAP_DP = 4.0f;			///< the select row's keys over the grid tower's top
	const Real PHONE_TOP_PAD_DP = 8.0f;
	const Real PHONE_TOP_GAP_DP = 10.0f;			///< between the top keys
	const Real PHONE_MONEY_W_DP = 150.0f;
	const Real PHONE_MONEY_H_DP = 26.0f;
	const Real PHONE_RAIL_INSET_DP = 8.0f;
	const Real PHONE_RAIL_H_DP = 6.0f;
	const Real PHONE_GLASS_H_DP = 40.0f;			///< the money's glass with the rail in its foot
	/// the card draws its name at 11 times the scale, which this makes 13 dp, the touch text floor
	const Real PHONE_TEXT_SCALE = 13.0f / 11.0f;
}

//-------------------------------------------------------------------------------------------------
void HudLayoutForPhone( Int screenWidth, Int screenHeight, Int insetLeft, Int insetTop, Int insetRight, Int insetBottom,
												HudLayoutRects *out )
{
	if( out == NULL )
		return;
	memset( out, 0, sizeof( *out ) );
	if( screenWidth <= 0 || screenHeight <= 0 )
		return;

	const Real perDp = TouchUI_pixelsPerDpOn( screenWidth, screenHeight );
	auto px = [ perDp ]( Real dp ) { return (Int)( dp * perDp + 0.5f ); };
	const Int key = px( TOUCH_TARGET_DP );
	const Int pad = px( PHONE_PAD_DP );
	const Int cellGap = px( PHONE_CELL_GAP_DP );
	const Int rowGap = px( PHONE_ROW_GAP_DP );
	const Int towerPad = px( PHONE_TOWER_PAD_DP );
	const Int panelGap = px( PHONE_PANEL_GAP_DP );
	const Int keyGap = px( PHONE_KEY_GAP_DP );
	const Int topGap = px( PHONE_TOP_GAP_DP );

	out->phone = TRUE;
	out->scale = perDp * PHONE_TEXT_SCALE;
	setRegion( &out->screen, 0, 0, screenWidth, screenHeight );
	out->world = out->screen;
	out->area = out->screen;

	// the safe area: the keys stay inside it, the steel runs to the screen's edges
	const Int left = MAX( insetLeft, px( TOUCH_SIDE_INSET_DP ) );
	const Int right = screenWidth - MAX( insetRight, px( TOUCH_SIDE_INSET_DP ) );
	const Int top = MAX( insetTop, 0 );
	const Int foot = screenHeight - MAX( insetBottom, px( PHONE_FOOT_DP ) );

	// The bar is one key high from the foot up; the towers stand on its ends two keys high, the radar's
	// square at the left and the 7x2 grid at the right, both on the bar's row's foot
	const Int rowBottom = foot - pad;
	const Int rowTop = rowBottom - key;
	const Int barTop = rowTop - pad;
	const Int gridTop = rowBottom - 2 * key - rowGap;
	const Int towerTop = gridTop - pad;
	const Int radarRight = left + ( rowBottom - gridTop );

	// The command cells at the cameo's own 5:4, narrower only as far as the card between the towers needs,
	// never under PHONE_CELL_LEAST_W_DP; the buttons are fitted to 5:4 inside them (layoutPhone)
	const Int trayLeastW = PHONE_TRAY_LEAST_CELLS * key + ( PHONE_TRAY_LEAST_CELLS - 1 ) * keyGap;
	const Int cardW = MAX( trayLeastW, px( PHONE_PORTRAIT_W_DP ) + px( PHONE_LABEL_GAP_DP ) + px( PHONE_LABEL_W_DP ) );
	const Int gridRoom = right - ( radarRight + towerPad + panelGap + cardW + panelGap + towerPad );
	const Int cellFits = ( gridRoom - ( HUD_GRID_COLUMNS - 1 ) * cellGap ) / HUD_GRID_COLUMNS;
	const Int cellW = MAX( px( PHONE_CELL_LEAST_W_DP ), MIN( px( PHONE_CELL_W_DP ), cellFits ) );
	const Int gridLeft = right - ( HUD_GRID_COLUMNS * cellW + ( HUD_GRID_COLUMNS - 1 ) * cellGap );

	setRegion( &out->phoneBody, 0, barTop, screenWidth, screenHeight );
	setRegion( &out->phoneRadarTower, 0, towerTop, radarRight + towerPad, screenHeight );
	setRegion( &out->phoneGridTower, gridLeft - towerPad, towerTop, screenWidth, screenHeight );

	// The select row on a step of the grid tower, right over the commands where the right thumb rests:
	// the idle worker, infantry, vehicle and aircraft keys, and select army last, nearest the thumb and
	// the screen's edge.  The same place on every aspect, so the hand learns it once
	const Int stepKeys = HUD_PHONE_SELECT_KEYS + 1;
	const Int selectLeft = right - ( stepKeys * key + ( stepKeys - 1 ) * keyGap );
	const Int selectFoot = towerTop - px( PHONE_STEP_GAP_DP );
	const Int selectTop = selectFoot - key;
	setRegion( &out->workerButton, selectLeft, selectTop, selectLeft + key, selectFoot );
	for( Int i = 0; i < HUD_PHONE_SELECT_KEYS; i++ )
	{
		// selectKeys[ 0 ] is select army, at the row's right end; infantry, vehicle, aircraft before it
		const Int slot = i == 0 ? HUD_PHONE_SELECT_KEYS : i;
		const Int x = selectLeft + slot * ( key + keyGap );
		setRegion( &out->selectKeys[ i ], x, selectTop, x + key, selectFoot );
	}
	setRegion( &out->phoneSelectStep, selectLeft - towerPad, selectTop - pad, screenWidth, towerTop + px( PHONE_STEP_GAP_DP ) / 2 );
	// FORCE and ROUTE over the radar's tower at the left edge, level with the select row: the one finger's Ctrl
	// and Alt, drawn by TouchControls and only for a selection they serve
	for( Int i = 0; i < HUD_PHONE_ORDER_KEYS; i++ )
	{
		const Int x = left + i * ( key + keyGap );
		setRegion( &out->phoneOrderKeys[ i ], x, selectTop, x + key, selectFoot );
	}
	setRegion( &out->play, 0, 0, screenWidth, barTop );
	setRegion( &out->radar, left, gridTop, radarRight, rowBottom );
	for( Int i = 0; i < HUD_STRIP_BUTTONS; i++ )
	{
		const Int x = gridLeft + ( i % HUD_GRID_COLUMNS ) * ( cellW + cellGap );
		const Int y = gridTop + ( i / HUD_GRID_COLUMNS ) * ( key + rowGap );
		setRegion( &out->stripButtons[ i ], x, y, x + cellW, y + key );
	}

	// The card on the bar between the towers: the portrait, and beside it the name with the rank at its
	// end, the health groove and the upgrade strip under them
	const Int centreLeft = out->phoneRadarTower.hi.x + panelGap;
	const Int centreRight = out->phoneGridTower.lo.x - panelGap;
	const Int portraitRight = centreLeft + px( PHONE_PORTRAIT_W_DP );
	const Int labelLeft = portraitRight + px( PHONE_LABEL_GAP_DP );
	const Int labelRight = labelLeft + px( PHONE_LABEL_W_DP );
	const Int nameFoot = rowTop + px( PHONE_NAME_H_DP );
	const Int healthTop = nameFoot + px( PHONE_HEALTH_GAP_DP );
	const Int iconW = px( PHONE_ICON_W_DP ), iconH = px( PHONE_ICON_H_DP );
	setRegion( &out->medallion, centreLeft, rowTop, portraitRight, rowBottom );
	out->portrait = out->medallion;
	setRegion( &out->labelPlate, labelLeft, rowTop, labelRight, rowBottom );
	setRegion( &out->nameText, labelLeft, rowTop, labelRight - px( PHONE_RANK_W_DP ), nameFoot );
	setRegion( &out->rankRect, labelRight - px( PHONE_RANK_W_DP ), rowTop, labelRight, nameFoot );
	setRegion( &out->healthBar, labelLeft, healthTop, labelRight, healthTop + px( PHONE_HEALTH_H_DP ) );
	for( Int i = 0; i < HUD_UPGRADE_ICONS; i++ )
	{
		const Int x = labelLeft + i * ( iconW + px( PHONE_ICON_GAP_DP ) );
		setRegion( &out->upgradeIcons[ i ], x, rowBottom - iconH, x + iconW, rowBottom );
	}

	// The tray stands over the card, above the bar, as far as the grid's tower: a group's types or a
	// factory's queue, each a key
	const Int trayBottom = barTop - pad;
	out->trayCellCount = MIN( (Int)HUD_TRAY_CELLS, ( centreRight - centreLeft + keyGap ) / ( key + keyGap ) );
	for( Int i = 0; i < out->trayCellCount; i++ )
	{
		const Int x = centreLeft + i * ( key + keyGap );
		setRegion( &out->trayCells[ i ], x, trayBottom - key, x + key, trayBottom );
	}
	if( out->trayCellCount > 0 )
		setRegion( &out->tray, centreLeft, trayBottom - key, out->trayCells[ out->trayCellCount - 1 ].hi.x, trayBottom );
	setRegion( &out->card, centreLeft, trayBottom - key, MAX( labelRight, out->tray.hi.x ), rowBottom );

	// The top, the keys a match needs least, far from the thumb: menu, chat and beacon on one plate at the
	// left, the general's promotion on its own at the right, and the money's glass between with the power
	// rail in its foot; each plate runs off the screen's edges
	const Int keyTop = top + px( PHONE_TOP_PAD_DP );
	const Int keyFoot = keyTop + key;
	setRegion( &out->menuButton, left, keyTop, left + key, keyFoot );
	setRegion( &out->diplomacyButton, left + key + topGap, keyTop, left + 2 * key + topGap, keyFoot );
	setRegion( &out->beaconButton, left + 2 * ( key + topGap ), keyTop, left + 3 * key + 2 * topGap, keyFoot );
	setRegion( &out->generalButton, right - key, keyTop, right, keyFoot );
	setRegion( &out->phoneMenuPlate, 0, 0, out->beaconButton.hi.x + pad, keyFoot + pad );
	setRegion( &out->phoneGeneralPlate, out->generalButton.lo.x - pad, 0, screenWidth, keyFoot + pad );

	const Int middle = screenWidth / 2;
	const Int moneyHalf = px( PHONE_MONEY_W_DP ) / 2;
	const Int railInset = px( PHONE_RAIL_INSET_DP );
	const Int glassFoot = keyTop + px( PHONE_GLASS_H_DP );
	setRegion( &out->phoneTopMoney, middle - moneyHalf, keyTop, middle + moneyHalf, glassFoot );
	setRegion( &out->money, middle - moneyHalf, keyTop, middle + moneyHalf, keyTop + px( PHONE_MONEY_H_DP ) );
	setRegion( &out->powerRail, middle - moneyHalf + railInset, glassFoot - railInset / 2 - px( PHONE_RAIL_H_DP ),
		middle + moneyHalf - railInset, glassFoot - railInset / 2 );
}


Display::Display()
{
	m_viewList = NULL;
	m_width = 0;
	m_height = 0;
	m_bitDepth = 0;
	m_windowed = FALSE;
	m_videoBuffer = NULL;
	m_videoStream = NULL;
	m_debugDisplayCallback = NULL;
	m_debugDisplayUserData = NULL;
	m_debugDisplay = NULL;
	m_letterBoxFadeLevel = 0;
	m_letterBoxEnabled = FALSE;
	m_letterBoxAspect = 16.0f / 9.0f;
	m_cinematicText = AsciiString::TheEmptyString;
	m_cinematicFont = NULL;
	m_cinematicTextFrames = 0;  
	m_movieHoldTime	= -1;
	m_copyrightHoldTime = -1;
	m_elapsedMovieTime = 0;
	m_elapsedCopywriteTime = 0;
	m_copyrightDisplayString = NULL;

	// Added by Sadullah Nader
	// Initializations missing and needed
	m_currentlyPlayingMovie.clear();
	m_letterBoxFadeStartTime = 0;
	// End Add
}

/**
 * Destructor for the Display.  Destroy all views attached to it.
 */
Display::~Display()
{

	stopMovie();
	// delete all our views if present
	deleteViews();
	// before the string manager goes (GameClient's destructor deletes this first)
	freeDeferred();

}

/**
	* Delete all views in the Display
	*/
void Display::deleteViews( void )
{
	View *v, *next;

	for( v = m_viewList; v; v = next )
	{
		next = v->getNextView();
		delete v;
	}
	m_viewList = NULL;
}

/**
 * Attach the given view to the world
 * @todo Rethink the "attachView" notion...
 */
void Display::attachView( View *view )
{
	// prepend to head of list
	m_viewList = view->prependViewToList( m_viewList );
}

/**
 * The strings a recorded overlay freed (beginRecording), once nothing recorded can draw them
 */
void Display::freeDeferred( void )
{
	for( size_t i = 0; i < m_deferredFrees.size(); ++i )
		TheDisplayStringManager->freeDisplayString( m_deferredFrees[ i ] );
	m_deferredFrees.clear();
}

/**
 * Render all views of the world
 */
void Display::drawViews( void )
{

	for( View *v = m_viewList; v; v = v->getNextView() )
		v->drawView();

}

/**
 * Updates all views of the world.  This forces state variables
   to refresh without actually drawing anything.
 */
void Display::updateViews( void )
{

	for( View *v = m_viewList; v; v = v->getNextView() )
		v->updateView();

}

/// Redraw the entire display
void Display::draw( void )
{
	// redraw all views
	drawViews();
	
	// redraw the in-game user interface
	/// @todo Switch between in-game and shell interfaces

}

/** Sets screen resolution/mode*/
Bool Display::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	//Get old values
	UnsignedInt oldDisplayHeight=getHeight();
	UnsignedInt oldDisplayWidth=getWidth();
	Int oldViewWidth=TheTacticalView->getWidth();
	Int oldViewHeight=TheTacticalView->getHeight();
	Int oldViewOriginX,oldViewOriginY;
	TheTacticalView->getOrigin(&oldViewOriginX,&oldViewOriginY);

	setWidth(xres);
	setHeight(yres);

	//Adjust view to match previous proportions
	TheTacticalView->setWidth((Real)oldViewWidth/(Real)oldDisplayWidth*(Real)xres);
	TheTacticalView->setHeight((Real)oldViewHeight/(Real)oldDisplayHeight*(Real)yres);
	TheTacticalView->setOrigin((Real)oldViewOriginX/(Real)oldDisplayWidth*(Real)xres,
	(Real)oldViewOriginY/(Real)oldDisplayHeight*(Real)yres);
	return TRUE;
}

// Display::setWidth ==========================================================
/** Set the width of the display */
//=============================================================================
void Display::setWidth( UnsignedInt width )
{

	// set the new width
	m_width = width;

	// set the new mouse limits
	if( TheMouse )
		TheMouse->setMouseLimits();

}  // end setWidth

// Display::setHeight =========================================================
/** Set the height of the display */
//=============================================================================
void Display::setHeight( UnsignedInt height )
{

	// se the new height
	m_height = height;

	// set the new mouse limits
	if( TheMouse )
		TheMouse->setMouseLimits();

}  // end setHeight

//============================================================================
// Display::playLogoMovie
// minMovieLength is in milliseconds
// minCopyrightLength
//============================================================================

void Display::playLogoMovie( AsciiString movieName, Int minMovieLength, Int minCopyrightLength )
{
	
	stopMovie();

	m_videoStream = TheVideoPlayer->open( movieName );

	if ( m_videoStream == NULL )
	{
		return;
	}
	
	m_currentlyPlayingMovie = movieName;
	m_movieHoldTime = minMovieLength;
	m_copyrightHoldTime = minCopyrightLength;
	m_elapsedMovieTime = Clock_Milliseconds();  // we're using time get time becuase legal want's actual "Seconds"
	
	m_videoBuffer = createVideoBuffer();
	if (	m_videoBuffer == NULL || 
				!m_videoBuffer->allocate(	m_videoStream->width(), 
													m_videoStream->height())
		)
	{
		stopMovie();
		return;
	}
	
}

//============================================================================
// Display::playMovie
//============================================================================

void Display::playMovie( AsciiString movieName)
{
	
	stopMovie();



	m_videoStream = TheVideoPlayer->open( movieName );

	if ( m_videoStream == NULL )
	{
		return;
	}
	
	m_currentlyPlayingMovie = movieName;

	m_videoBuffer = createVideoBuffer();
	if (	m_videoBuffer == NULL || 
				!m_videoBuffer->allocate(	m_videoStream->width(), 
													m_videoStream->height())
		)
	{
		stopMovie();
		return;
	}
	
}

//============================================================================
// Display::stopMovie
//============================================================================

void Display::stopMovie( void )
{
	delete m_videoBuffer;
	m_videoBuffer = NULL;

	if ( m_videoStream )
	{
		m_videoStream->close();
		m_videoStream = NULL;
	}

	if (!m_currentlyPlayingMovie.isEmpty()) {
		//TheScriptEngine->notifyOfCompletedVideo(m_currentlyPlayingMovie); // Removing this sync-error cause MDC
		m_currentlyPlayingMovie = AsciiString::TheEmptyString;
	}
	if(m_copyrightDisplayString)
	{
		TheDisplayStringManager->freeDisplayString(m_copyrightDisplayString);
		m_copyrightDisplayString = NULL;
	}
	m_copyrightHoldTime = -1;
	m_movieHoldTime = -1;
}

//============================================================================
// Display::update
//============================================================================

void Display::update( void )
{
	if ( m_videoStream && m_videoBuffer )
	{
		if ( m_videoStream->isFrameReady())
		{
			m_videoStream->frameDecompress();
			m_videoStream->frameRender( m_videoBuffer );
			if( m_videoStream->frameIndex() != m_videoStream->frameCount() - 1)
				m_videoStream->frameNext();
			else if( m_copyrightHoldTime >= 0 ||m_movieHoldTime >= 0 )
			{
				if( m_elapsedCopywriteTime == 0 && m_elapsedCopywriteTime >= 0)
				{
					//display the copyrighttext;		
					if(m_copyrightDisplayString)
						m_copyrightDisplayString->deleteInstance();
					m_copyrightDisplayString = TheDisplayStringManager->newDisplayString();
					m_copyrightDisplayString->setText(TheGameText->fetch("GUI:EACopyright"));
					if (TheGlobalLanguageData && TheGlobalLanguageData->m_copyrightFont.name.isNotEmpty())
					{	FontDesc	*fontdesc=&TheGlobalLanguageData->m_copyrightFont;
						m_copyrightDisplayString->setFont(TheFontLibrary->getFont(fontdesc->name,
							TheGlobalLanguageData->adjustFontSize(fontdesc->size),
							fontdesc->bold));	
					}
					else
						m_copyrightDisplayString->setFont(TheFontLibrary->getFont("Courier", 
						TheGlobalLanguageData->adjustFontSize(12), TRUE));	
					m_elapsedCopywriteTime = Clock_Milliseconds();
				}
				if(m_movieHoldTime + m_elapsedMovieTime < Clock_Milliseconds() && 
						m_copyrightHoldTime + m_elapsedCopywriteTime < Clock_Milliseconds())
				{
					m_movieHoldTime = -1;
					m_elapsedMovieTime = 0;
					m_elapsedCopywriteTime = 0;
					m_copyrightHoldTime = -1;
				}
			}
			else
			{
				stopMovie();
			}
		}
	}
}

//============================================================================
// Display::reset
//============================================================================

void Display::reset()
{
	//Remove letterbox border that may have been enabled by a script
	m_letterBoxFadeLevel = 0;
	m_letterBoxEnabled = FALSE;
	stopMovie();
	freeDeferred();

	// Reset all views that need resetting
	for( View *v = m_viewList; v; v = v->getNextView() )
		v->reset();
}

//============================================================================
// Display::isMoviePlaying
//============================================================================

Bool Display::isMoviePlaying(void)
{
	return m_videoStream != NULL && m_videoBuffer != NULL;
}

//============================================================================
// Display::setDebugDisplayCallback
//============================================================================

void Display::setDebugDisplayCallback( DebugDisplayCallback *callback, void *userData )
{
	m_debugDisplayCallback = callback;
	m_debugDisplayUserData = userData;
}

//============================================================================
// Display::getDebugDisplayCallback
//============================================================================

Display::DebugDisplayCallback *Display::getDebugDisplayCallback()
{
	return m_debugDisplayCallback;
}
