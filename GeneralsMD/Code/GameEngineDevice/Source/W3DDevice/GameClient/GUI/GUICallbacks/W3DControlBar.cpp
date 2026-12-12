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

// FILE: W3DControlBar.cpp ////////////////////////////////////////////////////////////////////////
// Author: Colin Day
// Desc: Control bar callbacks
///////////////////////////////////////////////////////////////////////////////////////////////////
#include "Common/GlobalData.h"
#include "Common/OptionsCatalog.h"
#include "Common/Radar.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/GameWindow.h"
#include "W3DDevice/GameClient/W3DGameWindow.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/ControlBarSidebar.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameClient/VideoPlayer.h"
#include "GameLogic/GameLogic.h"
#include "Common/LogicThread.h"
#include "Lib/Clock.h"
#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//-------------------------------------------------------------------------------------------------
/** LOGIC-THREAD.md phase 3, step 3b.  The window repaint inside the overlap window asks the players
	* what to paint: the radar, the power bar, the general's rank bar, whether the player is still in.
	* The tick changes all of it beside the render, so the sync point takes it here and the painters
	* read this from inside the window. */
//-------------------------------------------------------------------------------------------------
namespace
{
	struct HudReads
	{
		Bool hasRadar;				///< the local player's
		Bool active;					///< the local player's
		Int rankProgress;			///< the local player's
		Int production;				///< the power shown: the observed player's, or the local one's
		Int consumption;
	};
	HudReads s_hudReads;

	Player *powerPlayer( void )
	{
		if( TheControlBar->isObserverControlBarOn() )
			return TheControlBar->getObserverLookAtPlayer();
		return ThePlayerList->getLocalPlayer();
	}
}

void W3DControlBar_takeReadsForRender( void )
{
	// no tick runs beside a render outside a match, and before the first one there is no local player
	if( !TheGameLogic->isInGame() )
		return;
	Player *local = ThePlayerList->getLocalPlayer();
	s_hudReads.hasRadar = local->hasRadar();
	s_hudReads.active = local->isPlayerActive();
	s_hudReads.rankProgress = local->getRankProgressPercent();
	const Player *shown = powerPlayer();
	s_hudReads.production = shown ? shown->getEnergy()->getProduction() : 0;
	s_hudReads.consumption = shown ? shown->getEnergy()->getConsumption() : 0;
}

static Bool hasRadarForDraw( const Player *player )
{
	return LogicThread::isInsideWindow() ? s_hudReads.hasRadar : player->hasRadar();
}

static Bool isActiveForDraw( const Player *player )
{
	return LogicThread::isInsideWindow() ? s_hudReads.active : player->isPlayerActive();
}

/// the local player still in, for the radar's view box, which W3DLeftHUDDraw draws inside the window
Bool W3DControlBar_isLocalPlayerActiveForDraw( void )
{
	const Player *local = ThePlayerList->getLocalPlayer();
	return local != NULL && isActiveForDraw( local );
}

static void readPowerForDraw( const Player *player, Int &production, Int &consumption )
{
	if( LogicThread::isInsideWindow() )
	{
		production = s_hudReads.production;
		consumption = s_hudReads.consumption;
		return;
	}
	production = player->getEnergy()->getProduction();
	consumption = player->getEnergy()->getConsumption();
}

/// the Red Alert style layout is on screen (docs/plans/HUD-SIDEBAR-LAYOUT.md); observers, replays and a
/// defeated player keep Classic, which isSidebarLayout says
static Bool sidebarLayoutOn( void )
{
	return TheGlobalData && TheGlobalData->m_hudLayout == HUD_LAYOUT_SIDEBAR && TheControlBar && TheControlBar->isSidebarLayout();
}

//-------------------------------------------------------------------------------------------------
void W3DCameoMovieDraw( GameWindow *window, WinInstanceData *instData )
{
	// draw video buffer
	VideoBuffer *video = TheInGameUI->cameoVideoBuffer();
	if ( video )
	{
		ICoord2D pos, size;
		window->winGetScreenPosition( &pos.x, &pos.y );
		window->winGetSize( &size.x, &size.y );

		TheDisplay->drawVideoBuffer( video, pos.x, pos.y, pos.x + size.x, pos.y + size.y );
	}
}  // end W3DLeftHUDDraw


//-------------------------------------------------------------------------------------------------
void W3DLeftHUDDraw( GameWindow *window, WinInstanceData *instData )
{
	// draw the default stuff
//
	Player *player = ThePlayerList->getLocalPlayer();
	// draw video buffer
	VideoBuffer *video = TheInGameUI->videoBuffer();
	if ( video )
	{
		ICoord2D pos, size;
		window->winGetScreenPosition( &pos.x, &pos.y );
		window->winGetSize( &size.x, &size.y );

		// the window takes the map's shape (ControlBar::fitRadarToMap) and the movie keeps its own,
		// centred, with the frame's glass in the bands
		const Real scale = MIN( (Real)size.x / video->width(), (Real)size.y / video->height() );
		const Int movieWidth = REAL_TO_INT( video->width() * scale );
		const Int movieHeight = REAL_TO_INT( video->height() * scale );
		const Int movieX = pos.x + ( size.x - movieWidth ) / 2;
		const Int movieY = pos.y + ( size.y - movieHeight ) / 2;
		TheDisplay->drawVideoBuffer( video, movieX, movieY, movieX + movieWidth, movieY + movieHeight );
	}
	else if( TheRadar->isRadarForced() || ( TheRadar->isRadarHidden() == false && hasRadarForDraw( player ) ) )
	{
		ICoord2D pos, size;
		//W3DGameWinDefaultDraw( window, instData );
		// window position and size on the display
		window->winGetScreenPosition( &pos.x, &pos.y );
		window->winGetSize( &size.x, &size.y );
		//TheDisplay->drawOpenRect(pos.x, pos.y, size.x,size.y, 1,GameMakeColor(100,100,255,255));
		// draw the radar on the screen now
		TheRadar->draw( pos.x + 1, pos.y + 1, size.x - 2, size.y - 2 );

	}  // end else if


}  // end W3DLeftHUDDraw

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRightHUDDraw( GameWindow *window, WinInstanceData *instData )
{

	// draw the default stuff
	if( BitTest(window->winGetStatus(), WIN_STATUS_IMAGE ))
		W3DGameWinDefaultDraw( window, instData );
	
}  // end W3DRightHUDDraw

Real logN(Real value, Real logBase)
{
	return (Real)log10(value)/ log10(logBase);
}

//-------------------------------------------------------------------------------------------------
/** Temporary power meter drawing ... there are some problems with this meter, that is
	* what to do when the player doesn't have power, builds a building before a power plant
	* etc, but I don't want to spend time on this since it's not a task right now and I'm
	* sure it will be in the future.  This is just down and dirty to see SOMETHING  (CD) */
//-------------------------------------------------------------------------------------------------
void W3DPowerDraw( GameWindow *window, WinInstanceData *instData )
{
	//static const Image *endBarYellow = TheMappedImageCollection->findImageByName("PowerBarYellowEndR");
	//static const Image *beginBarYellow = TheMappedImageCollection->findImageByName("PowerBarYellowEndL");
	static const Image *centerBarYellow = TheMappedImageCollection->findImageByName("PowerPointY");
	//static const Image *endBarRed = TheMappedImageCollection->findImageByName("PowerBarRedEndR");
	//static const Image *beginBarRed = TheMappedImageCollection->findImageByName("PowerBarRedEndL");
	static const Image *centerBarRed = TheMappedImageCollection->findImageByName("PowerPointR");
	//static const Image *endBarGreen = TheMappedImageCollection->findImageByName("PowerBarGreenEndR");
	//static const Image *beginBarGreen = TheMappedImageCollection->findImageByName("PowerBarGreenEndL");
	static const Image *centerBarGreen = TheMappedImageCollection->findImageByName("PowerPointG");
	//const Image *endBar = NULL;
	//const Image *beginBar = NULL;
	const Image *centerBar = NULL;
	static const Image *slider = TheMappedImageCollection->findImageByName("PowerBarSlider");
	Player *player = NULL;
	if(TheControlBar->isObserverControlBarOn())
	{
		player = TheControlBar->getObserverLookAtPlayer();
	}
	else
		player = ThePlayerList->getLocalPlayer();
	


	if(!player || !TheGlobalData)
		return;
	Int consumption, production;
	readPowerForDraw( player, production, consumption );

	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );

	// per call: a static kept the first window's width, wrong after a resize or a layout change
	const Real pixelsPerInterval = size.x / TheGlobalData->m_powerBarIntervals;
	Int delta = TheGlobalData->m_powerBarYellowRange;

	if((consumption > production - delta) && (consumption <= production))
	{
		// 6 and 1 is Green, 6 and 2 is yellow, 6 and 6 is yellow
		//endBar = endBarYellow;
		//beginBar = beginBarYellow;
		centerBar = centerBarYellow;
	}
	else if( consumption > production)
	{
	//	endBar = endBarRed;
//		beginBar = beginBarRed;
		centerBar = centerBarRed;
	}
	else
	{
	//	endBar = endBarGreen;
//		beginBar = beginBarGreen;
		centerBar = centerBarGreen;
	}
	//slider = TheMappedImageCollection->findImageByName("PowerBarSlider");
	if( !slider || !centerBar)
		return;

	Int range;
	range = logN(production, TheGlobalData->m_powerBarBase) * pixelsPerInterval;
	if(range >= size.x)
		range = size.x;
//	if(range < endBar->getImageWidth() + beginBar->getImageWidth())
//		range = endBar->getImageWidth() + beginBar->getImageWidth();



//	// get image sizes for the ends
//	ICoord2D leftSize, rightSize, start, end;
//	leftSize.x = beginBar->getImageWidth();
//	leftSize.y = beginBar->getImageHeight();
//	rightSize.x = endBar->getImageWidth();
//	rightSize.y = endBar->getImageHeight();
//
//	// get two key points used in the end drawing
//	ICoord2D leftEnd, rightStart;
//	leftEnd.x = pos.x + leftSize.x;
//	leftEnd.y = pos.y + size.y;
//	rightStart.x = pos.x + range - rightSize.x;
//	rightStart.y = pos.y;

	// draw the center repeating bar
	Int centerWidth, pieces;

	// get width we have to draw our repeating center in
	centerWidth = range; //rightStart.x - leftEnd.x;
	
	if( centerWidth > 0)
	{
		
		// how many whole repeating pieces will fit in that width
		pieces = centerWidth / centerBar->getImageWidth();
		ICoord2D start, end;
		// draw the pieces
		start.x = pos.x;
		start.y = pos.y;
		end.y = start.y + size.y;// + yOffset;
		for( Int i = 0; i < pieces; i++ )
		{

			end.x = start.x + centerBar->getImageWidth();
			TheWindowManager->winDrawImage( centerBar, 
																			start.x, start.y,
																			end.x, end.y );
			start.x += centerBar->getImageWidth();

		}  // end for i

		// we will draw the image but clip the parts we don't want to show
		IRegion2D reg;
		reg.lo.x = start.x;
		reg.lo.y = start.y;
		reg.hi.x = pos.x + size.x;//rightStart.x;
		reg.hi.y = pos.y + size.y;
		centerWidth = pos.x +size.x  - start.x;
		if( centerWidth > 0)
		{
			TheDisplay->setClipRegion(&reg);
			end.x = start.x + centerBar->getImageWidth();
			TheWindowManager->winDrawImage( centerBar,
																			start.x, start.y,
																			end.x, end.y );
			TheDisplay->enableClipping(FALSE);
		}

//		// draw left end
//		start.x = pos.x;
//		start.y = pos.y;
//		end = leftEnd;
//		TheWindowManager->winDrawImage(beginBar, start.x, start.y, end.x, end.y);
//
//		// draw right end
//		start = rightStart;
//		end.x = start.x + rightSize.x;
//		end.y = start.y + size.y;
//		TheWindowManager->winDrawImage(endBar, start.x, start.y, end.x, end.y);
	}
	Int posXstart;
	Int posXend;
	Real consumptionForNeedle = (consumption == 1) ? 1.5f : INT_TO_REAL(consumption);//Log(1) == 0, but we need to show something for 1 power used.
	range = logN(consumptionForNeedle, TheGlobalData->m_powerBarBase) * pixelsPerInterval;
	if(centerWidth <= 0 && range <= 0)
		return;
	if(range >= size.x)
	{
		posXstart = pos.x + size.x - slider->getImageWidth();
		posXend = pos.x + size.x;
	}
	else
	{
		posXstart = pos.x + range - slider->getImageWidth()/2;
		posXend = pos.x + range + slider->getImageWidth()/2;
	}
	if(posXstart <=pos.x)
	{
		posXstart	 = pos.x;
		posXend	= pos.x + slider->getImageWidth();
	}
	TheWindowManager->winDrawImage(slider, posXstart, pos.y + size.y - slider->getImageHeight(), posXend, pos.y + size.y);
}

void W3DPowerDrawA( GameWindow *window, WinInstanceData *instData )
{
	static const Image *endBarYellow = TheMappedImageCollection->findImageByName("PowerBarYellowEndR");
	static const Image *beginBarYellow = TheMappedImageCollection->findImageByName("PowerBarYellowEndL");
	static const Image *centerBarYellow = TheMappedImageCollection->findImageByName("PowerBarYellow");
	static const Image *endBarRed = TheMappedImageCollection->findImageByName("PowerBarRedEndR");
	static const Image *beginBarRed = TheMappedImageCollection->findImageByName("PowerBarRedEndL");
	static const Image *centerBarRed = TheMappedImageCollection->findImageByName("PowerBarRed");
	static const Image *endBarGreen = TheMappedImageCollection->findImageByName("PowerBarGreenEndR");
	static const Image *beginBarGreen = TheMappedImageCollection->findImageByName("PowerBarGreenEndL");
	static const Image *centerBarGreen = TheMappedImageCollection->findImageByName("PowerBarGreen");
	const Image *endBar = NULL;
	const Image *beginBar = NULL;
	const Image *centerBar = NULL;
	static const Image *slider = TheMappedImageCollection->findImageByName("PowerBarSlider");
	Player *player = NULL;
	if(TheControlBar->isObserverControlBarOn())
	{
		player = TheControlBar->getObserverLookAtPlayer();
	}
	else
		player = ThePlayerList->getLocalPlayer();
	


	if(!player || !TheGlobalData)
		return;
	Int consumption, production;
	readPowerForDraw( player, production, consumption );

	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );

	Int delta = TheGlobalData->m_powerBarYellowRange;
	
	if((consumption > production - delta) && (consumption <= production))
	{
		// 6 and 1 is Green, 6 and 2 is yellow, 6 and 6 is yellow
		endBar = endBarYellow;
		beginBar = beginBarYellow;
		centerBar = centerBarYellow;
	}
	else if( consumption > production)
	{
		endBar = endBarRed;
		beginBar = beginBarRed;
		centerBar = centerBarRed;
	}
	else
	{
		endBar = endBarGreen;
		beginBar = beginBarGreen;
		centerBar = centerBarGreen;
	}
	//slider = TheMappedImageCollection->findImageByName("PowerBarSlider");
	if( !slider || !endBar || !beginBar || !centerBar)
		return;

	Int range;
	range = logN(production, TheGlobalData->m_powerBarBase) * (size.x / TheGlobalData->m_powerBarIntervals);
	if(range >= size.x)
		range = size.x;
	if(range < endBar->getImageWidth() + beginBar->getImageWidth())
		range = endBar->getImageWidth() + beginBar->getImageWidth();



	// get image sizes for the ends
	ICoord2D leftSize, rightSize, start, end;
	leftSize.x = beginBar->getImageWidth();
	leftSize.y = beginBar->getImageHeight();
	rightSize.x = endBar->getImageWidth();
	rightSize.y = endBar->getImageHeight();

	// get two key points used in the end drawing
	ICoord2D leftEnd, rightStart;
	leftEnd.x = pos.x + leftSize.x;
	leftEnd.y = pos.y + size.y;
	rightStart.x = pos.x + range - rightSize.x;
	rightStart.y = pos.y;

	// draw the center repeating bar
	Int centerWidth, pieces;

	// get width we have to draw our repeating center in
	centerWidth = rightStart.x - leftEnd.x;
	
	if( centerWidth <= 0)
	{
		// draw left end
		start.x = pos.x;
		start.y = pos.y;
		end.y = leftEnd.y;
		end.x = pos.x + range/2;
		TheWindowManager->winDrawImage(beginBar, start.x, start.y, end.x, end.y);

		// draw right end
		start.y = rightStart.y;
		start.x = end.x;
		end.x = pos.x + range;
		end.y = start.y + size.y;
		TheWindowManager->winDrawImage(endBar, start.x, start.y, end.x, end.y);
	}
	else
	{
		
		// how many whole repeating pieces will fit in that width
		pieces = centerWidth / centerBar->getImageWidth();

		// draw the pieces
		start.x = leftEnd.x;
		start.y = pos.y;
		end.y = start.y + size.y; //centerImage->getImageHeight() + yOffset;
		for( Int i = 0; i < pieces; i++ )
		{

			end.x = start.x + centerBar->getImageWidth();
			TheWindowManager->winDrawImage( centerBar, 
																			start.x, start.y,
																			end.x, end.y );
			start.x += centerBar->getImageWidth();

		}  // end for i

		// we will draw the image but clip the parts we don't want to show
		IRegion2D reg;
		reg.lo.x = start.x;
		reg.lo.y = start.y;
		reg.hi.x = rightStart.x;
		reg.hi.y = end.y;
		centerWidth = rightStart.x - start.x;
		if( centerWidth > 0)
		{
			TheDisplay->setClipRegion(&reg);
			end.x = start.x + centerBar->getImageWidth();
			TheWindowManager->winDrawImage( centerBar,
																			start.x, start.y,
																			end.x, end.y );
			TheDisplay->enableClipping(FALSE);
		}

		// draw left end
		start.x = pos.x;
		start.y = pos.y;
		end = leftEnd;
		TheWindowManager->winDrawImage(beginBar, start.x, start.y, end.x, end.y);

		// draw right end
		start = rightStart;
		end.x = start.x + rightSize.x;
		end.y = start.y + size.y;
		TheWindowManager->winDrawImage(endBar, start.x, start.y, end.x, end.y);
	}
	Int posXstart;
	Int posXend;
	Real consumptionForNeedle = (consumption == 1) ? 1.5f : INT_TO_REAL(consumption);//Log(1) == 0, but we need to show something for 1 power used.
	range = logN(consumptionForNeedle, TheGlobalData->m_powerBarBase) * (size.x / TheGlobalData->m_powerBarIntervals);
	if(range >= size.x)
	{
		posXstart = pos.x + size.x - slider->getImageWidth();
		posXend = pos.x + size.x;
	}
	else
	{
		posXstart = pos.x + range - slider->getImageWidth()/2;
		posXend = pos.x + range + slider->getImageWidth()/2;
	}
	if(posXstart <=pos.x)
	{
		posXstart	 = pos.x;
		posXend	= pos.x + slider->getImageWidth();
	}
	TheWindowManager->winDrawImage(slider, posXstart, pos.y + size.y - slider->getImageHeight(), posXend, pos.y + size.y);
}

//-------------------------------------------------------------------------------------------------
/** The Red Alert style layout's power rail down the sidebar's left edge (HudLayoutRects::powerRail),
	* Red Alert's power bar: blocks from the foot on one linear scale whose top is a quarter over the
	* larger of production and consumption, so the two always stand at a readable height against each
	* other.  The rail is lit up to the production; the part of it in use, up to the consumption, in
	* the state's colour (green, yellow within PowerBarYellowRange of the limit, red past it), the part
	* spare a dim green; past the limit the shortfall between production and consumption blinks red.
	* A bright cap marks the production and a white needle with a dark edge the consumption.  It reads
	* the copy taken at the sync point (readPowerForDraw), nothing else of the logic. */
//-------------------------------------------------------------------------------------------------
void W3DPowerDrawV( GameWindow *window, WinInstanceData *instData )
{
	Player *player = powerPlayer();
	if( !player || !TheGlobalData )
		return;
	Int consumption, production;
	readPowerForDraw( player, production, consumption );
	production = MAX( production, 0 );
	consumption = MAX( consumption, 0 );

	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );
	if( size.x <= 2 || size.y <= 2 )
		return;

	const Int state = PowerRail_state( production, consumption, TheGlobalData->m_powerBarYellowRange );
	static const Color USED[ POWER_RAIL_STATES ] =
	{
		GameMakeColor( 40, 200, 70, 255 ), GameMakeColor( 232, 190, 40, 255 ), GameMakeColor( 220, 44, 30, 255 )
	};
	const Color spare = GameMakeColor( 22, 82, 40, 255 );
	const Color dark = GameMakeColor( 22, 26, 30, 255 );
	// the shortfall blinks on the wall clock, two a second, as the low power warning does
	const Bool blinkOn = ( Clock_Milliseconds() / 250 ) % 2 == 0;
	const Color shortfall = blinkOn ? GameMakeColor( 255, 70, 50, 255 ) : GameMakeColor( 90, 20, 16, 255 );

	// the side's sidebar plate has the rail's channel sunk in it; without the plate the rail gets a
	// dark well of its own
	const Int bottom = pos.y + size.y;
	const Bool channel = Sidebar_image( "Plate" ) != NULL;
	if( !channel )
		TheDisplay->drawFillRect( pos.x, pos.y, size.x, size.y, GameMakeColor( 6, 8, 10, 220 ) );
	const Int inset = channel ? 0 : 1;

	// in blocks as Red Alert's is, 4 high with a 1 gap at 1080, from the foot
	const Real k = TheDisplay->getHeight() / 1080.0f;
	const Int blockH = MAX( 2, REAL_TO_INT( 4.0f * k + 0.5f ) );
	const Int gapH = MAX( 1, REAL_TO_INT( 1.0f * k + 0.5f ) );
	const Int pitch = blockH + gapH;
	const Int blocks = ( size.y + gapH ) / pitch;
	const Int made = PowerRail_blocks( production, production, consumption, blocks );
	const Int used = PowerRail_blocks( consumption, production, consumption, blocks );
	TheDisplay->beginBatch2D();
	for( Int each = 0; each < blocks; each++ )
	{
		Color c = dark;
		if( each < used && each < made )
			c = USED[ state ];
		else if( each < made )
			c = spare;
		else if( each < used )
			c = shortfall;
		TheDisplay->drawFillRect( pos.x + inset, bottom - each * pitch - blockH, size.x - 2 * inset, blockH, c );
	}

	// the production's cap: a light bar, 2 high at 1080, over its top block
	const Int edge = MAX( 1, REAL_TO_INT( k + 0.5f ) );
	const Int lineH = MAX( 1, REAL_TO_INT( 2.0f * k + 0.5f ) );
	if( made > 0 )
	{
		const Int y = bottom - made * pitch + gapH - lineH;
		TheDisplay->drawFillRect( pos.x, MAX( pos.y, y ), size.x, lineH, GameMakeColor( 190, 255, 200, 255 ) );
	}
	// the consumption's needle, over everything and 2 proud of the rail's edges at 1080, on a dark edge
	if( consumption > 0 )
	{
		const Int y = MAX( pos.y + edge, MIN( bottom - lineH - edge, bottom - used * pitch + gapH - lineH ) );
		const Int proud = lineH;
		TheDisplay->drawFillRect( pos.x - proud - edge, y - edge, size.x + 2 * ( proud + edge ), lineH + 2 * edge, GameMakeColor( 10, 12, 14, 255 ) );
		TheDisplay->drawFillRect( pos.x - proud, y, size.x + 2 * proud, lineH, GameMakeColor( 245, 248, 250, 255 ) );
	}
	TheDisplay->endBatch2D();
}

void W3DCommandBarGridDraw( GameWindow *window, WinInstanceData *instData )
{
	if( BitTest(window->winGetStatus(), WIN_STATUS_IMAGE ))
	{
		W3DGameWinDefaultDraw( window, instData );
		return;
	}

	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );
		
	Color color = TheControlBar->getBorderColor();
	window->winSetEnabledBorderColor(0, color);
	W3DGameWinDefaultDraw( window, instData );

	TheDisplay->drawLine(pos.x, pos.y + size.y * .33, pos.x + size.x, pos.y+ size.y*.33, 1,color);
	TheDisplay->drawLine(pos.x, pos.y + size.y * .66, pos.x + size.x, pos.y+ size.y*.66, 1,color);
	TheDisplay->drawLine(pos.x + size.x * .33, pos.y, pos.x + size.x *.33, pos.y +size.y, 1,color);
	TheDisplay->drawLine(pos.x + size.x  * .66, pos.y, pos.x + size.x *.66, pos.y + size.y, 1,color);

	


}

void W3DCommandBarGenExpDraw( GameWindow *window, WinInstanceData *instData )
{
	Player *player = ThePlayerList->getLocalPlayer();
	if(!isActiveForDraw( player ))
		return;
	static const Image *endBar = TheMappedImageCollection->findImageByName("GenExpBarTop1");
	static const Image *beginBar = TheMappedImageCollection->findImageByName("GenExpBarBottom1");
	static const Image *centerBar = TheMappedImageCollection->findImageByName("GenExpBar1");
	const Int progress = LogicThread::isInsideWindow() ? s_hudReads.rankProgress : player->getRankProgressPercent();

	if(progress <= 0)
		return;

	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );



	if( !endBar || !beginBar || !centerBar)
		return;

	Int range;
	range = size.y * progress / 100;


	// get image sizes for the ends
	ICoord2D topSize, bottomSize, start, end;
	bottomSize.x = beginBar->getImageWidth();
	bottomSize.y = beginBar->getImageHeight();
	topSize.x = endBar->getImageWidth();
	topSize.y = endBar->getImageHeight();

	// get two key points used in the end drawing
	ICoord2D bottomEnd, topStart;
	bottomEnd.x = pos.x + size.x;
	bottomEnd.y = pos.y + size.y - bottomSize.y;
	topStart.x = pos.x;
	topStart.y = pos.y +size.y - range - topSize.y;

	// draw the center repeating bar
	Int centerWidth, pieces;

	// get width we have to draw our repeating center in
	centerWidth = bottomEnd.y - topStart.y;
	
	if( centerWidth <= 0)
	{
		// draw left end
		start.x = pos.x;
		start.y = pos.y + size.y - bottomSize.y;
		end.y = pos.y + size.y;
		end.x = pos.x + size.x;
		TheWindowManager->winDrawImage(beginBar, start.x, start.y, end.x, end.y);

		// draw right end
		start.y = pos.y + size.y - bottomSize.y - topSize.y;
		start.x = pos.x;
		end.x = pos.x + size.x;
		end.y = start.y + topSize.y;
		TheWindowManager->winDrawImage(endBar, start.x, start.y, end.x, end.y);
	}
	else
	{
		
		// how many whole repeating pieces will fit in that width
		pieces = centerWidth / centerBar->getImageHeight();

		// draw the pieces
		start.x = pos.x;
		start.y = topStart.y;
		end.x = start.x + size.x; //centerImage->getImageHeight() + yOffset;
		for( Int i = 0; i < pieces; i++ )
		{

			end.y = start.y + centerBar->getImageHeight();
			TheWindowManager->winDrawImage( centerBar, 
																			start.x, start.y,
																			end.x, end.y );
			start.y += centerBar->getImageHeight();

		}  // end for i

		// we will draw the image but clip the parts we don't want to show
		IRegion2D reg;
		reg.lo.x = start.x;
		reg.lo.y = start.y;
		reg.hi.x = bottomEnd.x;
		reg.hi.y = bottomEnd.y;
		centerWidth = bottomEnd.y - start.y;
		if( centerWidth > 0)
		{
			TheDisplay->setClipRegion(&reg);
			end.y = start.y + centerBar->getImageHeight();
			TheWindowManager->winDrawImage( centerBar,
																			start.x, start.y,
																			end.x, end.y );
			TheDisplay->enableClipping(FALSE);
		}

		// draw left end
		end.x = pos.x + size.x;
		end.y = pos.y + size.y;
		start.x = pos.x;
		start.y = bottomEnd.y;
		TheWindowManager->winDrawImage(beginBar, start.x, start.y, end.x, end.y);

		// draw right end
		start.x = pos.x;
		start.y = pos.y +size.y - range;
		end.x = pos.x + size.x;
		end.y = pos.y +size.y - range - topSize.y;
		TheWindowManager->winDrawImage(endBar, start.x, start.y, end.x, end.y);
	}

}

void W3DCommandBarTopDraw( GameWindow *window, WinInstanceData *instData )
{
	GameWindow *win = TheWindowManager->winGetWindowFromId(NULL, TheNameKeyGenerator->nameToKey("ControlBar.wnd:ButtonGeneral"));
	if(!win || win->winIsHidden() || !isActiveForDraw( ThePlayerList->getLocalPlayer() ))
		return;
	
//	TheControlBar->drawTransitionHandler();

//	ICoord2D pos, size, imageStart, imageEnd;
//	win->winGetScreenPosition(&pos.x, &pos.y);
//	win->winGetSize(&size.x, &size.y);
////	const Image *image =TheControlBar->getStarImage();
//	imageStart.x = pos.x	+ size.x/2 - image->getImageWidth()/2;
//	imageStart.y = pos.y	+ size.y/2 - image->getImageHeight()/2;
//	imageEnd.x = imageStart.x + image->getImageWidth();
//	imageEnd.y = imageStart.y + image->getImageHeight();
//	TheDisplay->drawImage(TheControlBar->getStarImage(), imageStart.x, imageStart.y, imageEnd.x, imageEnd.y);
}


//-------------------------------------------------------------------------------------------------
/** The Image for one plate.  These are not in any MappedImage INI - the whole targa is the image
	* and nothing else uses it - so the first draw builds one and hands it to the mapped image
	* collection, which owns it from then on. */
//-------------------------------------------------------------------------------------------------
static const Image *plateImage( const ControlBarPlate *plate )
{
	if( TheMappedImageCollection == NULL )
		return NULL;

	AsciiString name( plate->filename );
	const Image *found = TheMappedImageCollection->findImageByName( name );
	if( found )
		return found;

	Image *image = newInstance( Image );
	image->setName( name );
	image->setFilename( name );

	//
	// Nothing else uses this targa, so there is no page to look the image up in - but there is
	// padding.  The painting is artW by artH texels in a texture rounded up to the next power of
	// two, because the loader hands D3DXCreateTextureFromFileEx D3DX_DEFAULT for both dimensions and
	// that *stretches* a non-power-of-two image into the bigger texture.  That stretch left the
	// texture's last column holding a vertically mirrored copy of the painting, and the last pixel
	// column of every quad drawn from it sampled that column: a one-pixel wire down the right edge
	// of a plate, and where the mirrored row happened to be opaque, a lit speck standing out in the
	// battlefield.  Padded to a power of two there is no resize and no mirrored column.
	//
	// So the UV is the painting's own corner of the texture, half a texel in at each edge, which is
	// the mapping that puts the quad's first and last pixel centres on the first and last texel
	// centres.
	//
	Real potW = 1.0f, potH = 1.0f;
	while( potW < (Real)plate->artW ) potW *= 2.0f;
	while( potH < (Real)plate->artH ) potH *= 2.0f;

	Region2D uv;
	uv.lo.x = 0.5f / potW;
	uv.lo.y = 0.5f / potH;
	uv.hi.x = ( (Real)plate->artW - 0.5f ) / potW;
	uv.hi.y = ( (Real)plate->artH - 0.5f ) / potH;
	image->setUV( &uv );

	ICoord2D size;
	size.x = plate->design.width();
	size.y = plate->design.height();
	image->setTextureWidth( size.x );
	image->setTextureHeight( size.y );
	image->setImageSize( &size );

	TheMappedImageCollection->addImage( image );
	return image;
}

//-------------------------------------------------------------------------------------------------
/** A steel panel of the Red Alert style layout: a flat face with a 1 px bevel, lit along the top and
	* left and shaded along the bottom and right, or turned the other way for a well sunk into it. */
//-------------------------------------------------------------------------------------------------
static void drawSteelPanel( const IRegion2D &r, Color face, Bool sunk )
{
	const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
	if( w <= 2 || h <= 2 )
		return;
	const Color light = GameMakeColor( 132, 140, 148, 255 );
	const Color shade = GameMakeColor( 14, 16, 18, 255 );
	const Color top = sunk ? shade : light, foot = sunk ? light : shade;
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, w, h, face );
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, w, 1, top );
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, 1, h, top );
	TheDisplay->drawFillRect( r.lo.x, r.hi.y - 1, w, 1, foot );
	TheDisplay->drawFillRect( r.hi.x - 1, r.lo.y, 1, h, foot );
}

//-------------------------------------------------------------------------------------------------
/** A plate designed `designLength` along the run and `designSide` across it, over `r` at the layout's
	* k, so its pixels stay square however long `r` is: the head, design [0, head) along the run, from
	* r's start, the tail, [tail, designLength), to r's end, and the band between them repeated, the
	* last copy cut.  At the design's own length that is the plate drawn once, whole.  Along x for the
	* strip (a 21:9 strip is longer than 1600:64, a 4:3 one shorter), along y for the sidebar (a screen
	* narrower than 1328:1080 shrinks k by its width and leaves the sidebar taller than 1080k).  The
	* slices are in design pixels, so a sheet cut at twice the size slices the same. */
//-------------------------------------------------------------------------------------------------
static void drawPlateRun( const Image *image, const IRegion2D &r, Real k, Bool alongX, Int designLength, Int designSide,
													Int head, Int tail )
{
	if( r.width() <= 0 || r.height() <= 0 )
		return;
	// a plate of another shape than the design the slices were measured on goes on whole, as it used to
	const Int artLength = alongX ? image->getImageWidth() : image->getImageHeight();
	const Int artSide = alongX ? image->getImageHeight() : image->getImageWidth();
	const Int skew = artLength * designSide - artSide * designLength;
	if( k <= 0.0f || artLength <= 0 || artSide <= 0 || skew > designLength || -skew > designLength
			|| head <= 0 || tail - head < 3 || tail >= designLength )
	{
		TheDisplay->drawImage( image, r.lo.x, r.lo.y, r.hi.x, r.hi.y );
		return;
	}
	// along the run in HudLayoutForScreen's own rounding (HudMapper::len), so the painted wells and
	// glass land on the windows it placed; across, the plate fills r
	auto len = [ k ]( Int design ) { return (Int)( design * k + 0.5f ); };
	const Int start = alongX ? r.lo.x : r.lo.y, end = alongX ? r.hi.x : r.hi.y;
	const Int whole = len( designLength );

	// the plate with its start at `at` along the run, drawn only over [lo, hi).  drawImage's clipping
	// turns a quad lying wholly outside the region inside out, so such a slice is not drawn at all
	auto slice = [ & ]( Int at, Int lo, Int hi )
	{
		lo = MAX( lo, at );
		hi = MIN( hi, at + whole );
		if( hi <= lo )
			return;
		IRegion2D clip = r;
		if( alongX )
		{
			clip.lo.x = lo;
			clip.hi.x = hi;
		}
		else
		{
			clip.lo.y = lo;
			clip.hi.y = hi;
		}
		TheDisplay->setClipRegion( &clip );
		TheDisplay->enableClipping( TRUE );
		if( alongX )
			TheDisplay->drawImage( image, at, r.lo.y, at + whole, r.hi.y );
		else
			TheDisplay->drawImage( image, r.lo.x, at, r.hi.x, at + whole );
		TheDisplay->enableClipping( FALSE );
	};

	// a run shorter than head and tail together keeps the tail whole and cuts the head
	const Int tailAt = MAX( start, end - len( designLength - tail ) );
	const Int headEnd = MIN( start + len( head ), tailAt );
	slice( start, start, headEnd );

	// the band: first the plate in its own place, which at the design's length is all of it, then
	// copies of design [head + 1, tail - 1) end to end, the last one cut.  A design pixel in from each
	// end, so at a scale between texels the filter never reaches the head's or the tail's last column
	// (the clock glass's edge was a faint line at every repeat)
	Int at = start + len( tail ) >= tailAt ? tailAt : start + len( tail - 1 );
	slice( start, headEnd, at );
	const Int band = MAX( 1, len( tail - head - 2 ) );
	for( ; at < tailAt; at += band )
		slice( at - len( head + 1 ), at, MIN( at + band, tailAt ) );
	slice( end - whole, tailAt, end );
}

/// The sidebar plate (320x1080) and its slices (drawPlateRun, along y): the top down to the cameo
/// grid's foot (1040) stands on the top, the arrows and the rail's foot from 1044 on the bottom, as
/// HudLayoutForScreen anchors them, and the plain rows between, crossed only by the rail's channel,
/// repeat
enum { SIDEBAR_PLATE_W = 320, SIDEBAR_PLATE_H = 1080, SIDEBAR_PLATE_HEAD = 1040, SIDEBAR_PLATE_TAIL = 1044 };
/// The strip plate (1600x64) and its slices (along x): the fourteen command wells to 904 from the
/// area's left, the clock's glass from 1496 to the sidebar, and the plain 592 between, where the idle
/// row moves about, repeat
enum { STRIP_PLATE_W = 1600, STRIP_PLATE_H = 64, STRIP_PLATE_HEAD = 904, STRIP_PLATE_TAIL = 1496 };

//-------------------------------------------------------------------------------------------------
/** The Red Alert style layout's steel, from HudLayoutForScreen alone: the sidebar and the railed strip
	* as panels, a well under each command slot, the selection card, the power rail and the radar box
	* sunk in rims (the side's radar frame over that where its scheme names one), the cameo grid
	* in the general's powers tray's cells and edges, its open side on the sidebar's right edge as the
	* powers tray's is on the screen's.  That is the stand-in: a side whose sheet has the sidebar's
	* Plate, Strip and Card wears those instead, each on its rect, and the plate brings the radar's
	* glass, the rail's channel and the production floor with it.  The windows on it draw after. */
//-------------------------------------------------------------------------------------------------
static void drawSidebarBackground( void )
{
	HudLayoutRects r;
	HudLayoutForScreen( TheDisplay->getWidth(), TheDisplay->getHeight(), HUD_LAYOUT_SIDEBAR, TheGlobalData->m_hudWidth, &r );
	const Color steel = GameMakeColor( 52, 58, 64, 255 );
	const Color rim = GameMakeColor( 76, 84, 92, 255 );
	const Color well = GameMakeColor( 14, 17, 20, 255 );
	const Color glass = GameMakeColor( 6, 8, 10, 255 );
	const Real k = r.scale;
	auto px = [ k ]( Int design ) { return MAX( 1, REAL_TO_INT_CEIL( design * k ) ); };
	auto grow = []( const IRegion2D &a, Int by )
	{
		IRegion2D g = a;
		g.lo.x -= by;
		g.lo.y -= by;
		g.hi.x += by;
		g.hi.y += by;
		return g;
	};

	// the side's own plates where its sheet has them (hud_command_bar.py --sidebar, lane C's
	// Sidebar_image), each standing on its rect at its own shape; the flat steel below is the stand-in
	// for a missing one
	const Image *plate = Sidebar_image( "Plate" );
	const Image *strip = Sidebar_image( "Strip" );
	const Image *card = Sidebar_image( "Card" );

	TheDisplay->beginBatch2D();
	if( plate != NULL )
		drawPlateRun( plate, r.sidebar, k, FALSE, SIDEBAR_PLATE_H, SIDEBAR_PLATE_W, SIDEBAR_PLATE_HEAD, SIDEBAR_PLATE_TAIL );
	else
		drawSteelPanel( r.sidebar, steel, FALSE );

	// the strip: steel under a rail along its top edge, and a sunk well for each of the fourteen
	// command slots, so a selection's buttons sit in fixed places whichever of them it has.  The
	// strip plate has the wells and the clock's glass in it
	if( strip != NULL )
		drawPlateRun( strip, r.strip, k, TRUE, STRIP_PLATE_W, STRIP_PLATE_H, STRIP_PLATE_HEAD, STRIP_PLATE_TAIL );
	else
	{
		drawSteelPanel( r.strip, steel, FALSE );
		IRegion2D rail = r.strip;
		rail.hi.y = rail.lo.y + px( 4 );
		drawSteelPanel( rail, rim, FALSE );
		TheDisplay->drawFillRect( rail.lo.x, rail.hi.y, rail.hi.x - rail.lo.x, 1, glass );
		for( Int each = 0; each < HUD_STRIP_BUTTONS; each++ )
			drawSteelPanel( grow( r.stripButtons[ each ], px( 2 ) ), well, TRUE );
	}

	// the selection card, standing on the strip at the area's left (the owner's V1): the side's Card
	// plate, or raised steel with the medallion raised on it, the label's plate, the health groove sunk
	// and the tray's floor with a well under each of its tiles
	if( card != NULL )
		TheDisplay->drawImage( card, r.card.lo.x, r.card.lo.y, r.card.hi.x, r.card.hi.y );
	else
	{
		drawSteelPanel( r.card, steel, FALSE );
		drawSteelPanel( r.medallion, rim, FALSE );
		drawSteelPanel( r.labelPlate, rim, FALSE );
		drawSteelPanel( r.healthBar, glass, TRUE );
		drawSteelPanel( r.tray, well, TRUE );
		for( Int each = 0; each < (Int)( sizeof( r.trayCells ) / sizeof( r.trayCells[ 0 ] ) ); each++ )
			drawSteelPanel( r.trayCells[ each ], glass, TRUE );
	}

	// the power rail sunk into the sidebar, the radar in a raised rim round its box, the box a well,
	// so the bands a map narrower than the box leaves are part of the frame: the plate has the rail's
	// channel and the radar's glass and rim in it.  W3DPowerDrawV fills the rail
	if( plate == NULL )
	{
		drawSteelPanel( grow( r.powerRail, px( 2 ) ), well, TRUE );
		drawSteelPanel( grow( r.radar, px( 4 ) ), rim, FALSE );
		drawSteelPanel( r.radar, well, TRUE );
	}

	// the map's own window sunk into it with dark glass under it, which is all that shows while the
	// player has no radar
	static NameKeyType radarID = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:LeftHUD" );
	GameWindow *radar = TheWindowManager->winGetWindowFromId( NULL, radarID );
	if( radar != NULL && !radar->winIsHidden() )
	{
		IRegion2D map;
		radar->winGetScreenPosition( &map.lo.x, &map.lo.y );
		radar->winGetSize( &map.hi.x, &map.hi.y );
		map.hi.x += map.lo.x;
		map.hi.y += map.lo.y;
		drawSteelPanel( grow( map, 1 ), glass, TRUE );
	}

	// the cameos: the plate's production floor holds them, and each cameo window wears its own well
	if( plate != NULL )
	{
		TheDisplay->endBatch2D();
		return;
	}

	// each cameo's cell takes half the gap to its neighbours, so the cells tile the grid
	const Int gapX = r.cameos[ 1 ].lo.x - r.cameos[ 0 ].hi.x;
	const Int gapY = r.cameos[ HUD_SIDEBAR_CAMEO_COLUMNS ].lo.y - r.cameos[ 0 ].hi.y;
	IRegion2D cells[ HUD_SIDEBAR_CAMEOS ];
	IRegion2D grid = r.cameos[ 0 ];
	for( Int each = 0; each < HUD_SIDEBAR_CAMEOS; each++ )
	{
		IRegion2D &c = cells[ each ];
		c = r.cameos[ each ];
		c.lo.x -= gapX / 2;
		c.hi.x += gapX - gapX / 2;
		c.lo.y -= gapY / 2;
		c.hi.y += gapY - gapY / 2;
		if( each % HUD_SIDEBAR_CAMEO_COLUMNS == HUD_SIDEBAR_CAMEO_COLUMNS - 1 )
			c.hi.x = r.sidebar.hi.x - 1;
		grid.lo.x = MIN( grid.lo.x, c.lo.x );
		grid.lo.y = MIN( grid.lo.y, c.lo.y );
		grid.hi.x = MAX( grid.hi.x, c.hi.x );
		grid.hi.y = MAX( grid.hi.y, c.hi.y );
	}
	if( !ControlBarDrawPowerTrayBox( cells, HUD_SIDEBAR_CAMEOS, grid ) )
	{
		drawSteelPanel( grid, well, TRUE );
		for( Int each = 0; each < HUD_SIDEBAR_CAMEOS; each++ )
			drawSteelPanel( r.cameos[ each ], well, TRUE );
	}
	TheDisplay->endBatch2D();

	// round wherever ControlBar::fitRadarToMap stood the map inside its box
	ControlBarDrawRadarFrame();
}

//-------------------------------------------------------------------------------------------------
/** One side's sheet metal on the phone's bar, after the owner's second draft (experiments/phone-pc-hud/
	* layout-v2.html): the plate's face from its top to its foot, its rims, the trim along its top in the
	* side's colour and the rivets. */
//-------------------------------------------------------------------------------------------------
struct PhoneSheet
{
	Color top, foot, rimLight, rimShade, trim, rivet, well;
};

static PhoneSheet phoneSheetForLocalSide( void )
{
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	const AsciiString side = local ? local->getBaseSide() : AsciiString::TheEmptyString;
	if( side.compareNoCase( "GLA" ) == 0 )
	{
		const PhoneSheet gla = { GameMakeColor( 107, 90, 66, 255 ), GameMakeColor( 63, 51, 38, 255 ), GameMakeColor( 160, 138, 102, 255 ),
			GameMakeColor( 28, 21, 14, 255 ), GameMakeColor( 95, 174, 60, 255 ), GameMakeColor( 140, 118, 86, 255 ), GameMakeColor( 18, 15, 11, 255 ) };
		return gla;
	}
	if( side.compareNoCase( "China" ) == 0 )
	{
		const PhoneSheet china = { GameMakeColor( 104, 64, 56, 255 ), GameMakeColor( 58, 32, 29, 255 ), GameMakeColor( 166, 112, 96, 255 ),
			GameMakeColor( 26, 12, 10, 255 ), GameMakeColor( 222, 168, 52, 255 ), GameMakeColor( 150, 100, 84, 255 ), GameMakeColor( 18, 10, 9, 255 ) };
		return china;
	}
	if( side.compareNoCase( "USA" ) == 0 || side.compareNoCase( "America" ) == 0 )
	{
		const PhoneSheet usa = { GameMakeColor( 78, 92, 110, 255 ), GameMakeColor( 40, 48, 60, 255 ), GameMakeColor( 140, 160, 184, 255 ),
			GameMakeColor( 12, 16, 22, 255 ), GameMakeColor( 92, 168, 232, 255 ), GameMakeColor( 120, 138, 160, 255 ), GameMakeColor( 10, 13, 18, 255 ) };
		return usa;
	}
	const PhoneSheet steel = { GameMakeColor( 84, 90, 96, 255 ), GameMakeColor( 44, 48, 52, 255 ), GameMakeColor( 140, 148, 156, 255 ),
		GameMakeColor( 14, 16, 18, 255 ), GameMakeColor( 200, 60, 50, 255 ), GameMakeColor( 120, 126, 132, 255 ), GameMakeColor( 12, 14, 16, 255 ) };
	return steel;
}

static Color mixColor( Color from, Color to, Int step, Int steps )
{
	UnsignedByte fromR, fromG, fromB, fromA, toR, toG, toB, toA;
	GameGetColorComponents( from, &fromR, &fromG, &fromB, &fromA );
	GameGetColorComponents( to, &toR, &toG, &toB, &toA );
	return GameMakeColor( fromR + ( toR - fromR ) * step / steps, fromG + ( toG - fromG ) * step / steps,
		fromB + ( toB - fromB ) * step / steps, 255 );
}

/// a plate of the sheet over `r`: no rim, trim or rivets along its foot where it stands on the bar
static void drawPhonePlate( const IRegion2D &r, const PhoneSheet &sheet, Int unit, Bool standsOnBar )
{
	enum { BANDS = 12 };
	const Int w = r.width(), h = r.height();
	if( w <= 4 || h <= 4 )
		return;
	for( Int band = 0; band < BANDS; band++ )
	{
		const Int y0 = r.lo.y + h * band / BANDS, y1 = r.lo.y + h * ( band + 1 ) / BANDS;
		TheDisplay->drawFillRect( r.lo.x, y0, w, y1 - y0, mixColor( sheet.top, sheet.foot, band, BANDS - 1 ) );
	}
	const Int rim = MAX( 1, unit );
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, w, rim, sheet.rimLight );
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, rim, h, sheet.rimLight );
	TheDisplay->drawFillRect( r.hi.x - rim, r.lo.y, rim, h, sheet.rimShade );
	TheDisplay->drawFillRect( r.lo.x + 3 * unit, r.lo.y + 2 * unit, w - 6 * unit, unit, sheet.trim );
	if( standsOnBar )
		return;
	TheDisplay->drawFillRect( r.lo.x, r.hi.y - rim, w, rim, sheet.rimShade );
	const Int rivet = MAX( 2, 2 * unit );
	TheDisplay->drawFillRect( r.lo.x + 3 * unit, r.hi.y - 3 * unit - rivet, rivet, rivet, sheet.rivet );
	TheDisplay->drawFillRect( r.hi.x - 3 * unit - rivet, r.hi.y - 3 * unit - rivet, rivet, rivet, sheet.rivet );
}

/// a well sunk into the sheet round `r`, `by` out from it
static void drawPhoneWell( const IRegion2D &r, const PhoneSheet &sheet, Int by )
{
	const Int x = r.lo.x - by, y = r.lo.y - by, w = r.width() + 2 * by, h = r.height() + 2 * by;
	TheDisplay->drawFillRect( x, y, w, h, sheet.well );
	TheDisplay->drawFillRect( x, y, w, 1, sheet.rimShade );
	TheDisplay->drawFillRect( x, y + h - 1, w, 1, sheet.rimLight );
}

//-------------------------------------------------------------------------------------------------
/** The phone's PC layout's sheet metal, from HudLayoutForPhone through the bar: the low bar across the
	* bottom edge to edge with the radar's and the command grid's towers standing on its ends, a small
	* plate under each top key and the money's glass, a sunk well under each command cell, selection key
	* and the radar, and the tray's plate over the card only while a group's types or a factory's queue
	* stand in it.  The side's colours are drawn, not its art (todo #1180).  The windows draw after. */
//-------------------------------------------------------------------------------------------------
static void drawPhoneBackground( void )
{
	HudLayoutRects r;
	TheControlBar->getHudLayoutRects( &r );
	const PhoneSheet sheet = phoneSheetForLocalSide();
	const Int unit = MAX( 1, REAL_TO_INT( r.scale * 11.0f / 13.0f + 0.5f ) );
	const Int pad = 5 * unit;
	auto grow = []( const IRegion2D &a, Int by )
	{
		IRegion2D g = a;
		g.lo.x -= by;
		g.lo.y -= by;
		g.hi.x += by;
		g.hi.y += by;
		return g;
	};

	TheDisplay->beginBatch2D();
	const IRegion2D *topKeys[] = { &r.menuButton, &r.diplomacyButton, &r.beaconButton, &r.workerButton, &r.generalButton };
	for( Int each = 0; each < (Int)( sizeof( topKeys ) / sizeof( topKeys[ 0 ] ) ); each++ )
		drawPhonePlate( grow( *topKeys[ each ], pad ), sheet, unit, FALSE );
	drawPhonePlate( grow( r.phoneTopMoney, pad ), sheet, unit, FALSE );
	drawPhoneWell( r.money, sheet, unit );
	drawPhoneWell( r.powerRail, sheet, unit );

	// the towers first, so the bar's top rim runs over their feet and the three read as one piece
	drawPhonePlate( r.phoneRadarTower, sheet, unit, TRUE );
	drawPhonePlate( r.phoneGridTower, sheet, unit, TRUE );
	IRegion2D bar = r.phoneBody;
	bar.lo.x = r.phoneRadarTower.hi.x - 2 * unit;
	bar.hi.x = r.phoneGridTower.lo.x + 2 * unit;
	drawPhonePlate( bar, sheet, unit, TRUE );
	IRegion2D under = r.phoneBody;
	under.lo.y = r.phoneBody.lo.y + 4 * unit;
	TheDisplay->drawFillRect( under.lo.x, under.lo.y, under.width(), under.height(), sheet.foot );

	drawPhoneWell( r.radar, sheet, 2 * unit );
	for( Int each = 0; each < HUD_STRIP_BUTTONS; each++ )
		drawPhoneWell( r.stripButtons[ each ], sheet, unit );
	if( r.selectKeys[ 0 ].lo.y < r.phoneBody.lo.y )
	{
		IRegion2D row = r.selectKeys[ 0 ];
		row.hi = r.selectKeys[ HUD_PHONE_SELECT_KEYS - 1 ].hi;
		drawPhonePlate( grow( row, pad ), sheet, unit, FALSE );
	}
	for( Int each = 0; each < HUD_PHONE_SELECT_KEYS; each++ )
		drawPhoneWell( r.selectKeys[ each ], sheet, unit );

	drawPhoneWell( r.medallion, sheet, unit );
	drawPhoneWell( r.healthBar, sheet, 0 );

	static NameKeyType queueID = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ProductionQueueWindow" );
	GameWindow *queue = TheWindowManager->winGetWindowFromId( NULL, queueID );
	const Bool trayInUse = TheControlBar->getCurrentContext() == CB_CONTEXT_MULTI_SELECT || ( queue != NULL && !queue->winIsHidden() );
	if( trayInUse && r.trayCellCount > 0 )
	{
		drawPhonePlate( grow( r.tray, pad ), sheet, unit, FALSE );
		for( Int each = 0; each < r.trayCellCount; each++ )
			drawPhoneWell( r.trayCells[ each ], sheet, unit );
	}
	TheDisplay->endBatch2D();

	ControlBarDrawRadarFrame();
}

//-------------------------------------------------------------------------------------------------
/** Each panel wears a plate of its own now - see ControlBarPlateForSide in ControlBar.cpp for what
	* a plate is and why the scheme's one-piece painting is not drawn at all. */
//-------------------------------------------------------------------------------------------------
void W3DCommandBarBackgroundDraw( GameWindow *window, WinInstanceData *instData )
{
	ControlBarSchemeManager *man = TheControlBar ? TheControlBar->getControlBarSchemeManager() : NULL;
	if( man == NULL || TheDisplay == NULL )
		return;

	// the Red Alert style layout wears no plate and no painting: they are cut for the Classic panels
	if( sidebarLayoutOn() )
	{
		drawSidebarBackground();
		return;
	}
	if( TheControlBar->isPhoneLayout() )
	{
		drawPhoneBackground();
		return;
	}

	//
	// The plates are drawn from the design rectangles rather than from a window, so on their own
	// they stand still while the bar moves: minimising it drops the frame a tenth of the screen and
	// the intro slides the frame up from below, and both left the painting hanging where it was.
	// This window is a child of that frame, so the frame's screen position now against where
	// layoutPanels put it is exactly how far the whole bar has travelled.
	//
	ICoord2D offset;
	offset.x = offset.y = 0;
	GameWindow *frame = window ? window->winGetParent() : NULL;
	if( frame )
	{
		ICoord2D now;
		frame->winGetScreenPosition( &now.x, &now.y );
		offset.x = now.x - TheControlBar->getPanelOrigin()->x;
		offset.y = now.y - TheControlBar->getPanelOrigin()->y;
	}

	// the bar is ControlBar Pro's painting, not our plates
	if( man->isCurrentSchemePainted() )
	{
		man->drawPainting( offset, FALSE );
		return;
	}

	for( Int p = 0; p < ControlBar::CB_PANEL_COUNT; p++ )
	{
		const ControlBarPlate *plate = ControlBarPlateForSide( man->getCurrentSide(), p );
		if( plate == NULL )
			plate = ControlBarPlateForSide( man->getCurrentArtTwinSide(), p );
		if( plate == NULL )
			continue;

		IRegion2D rect;
		if( ControlBarPanelDesignToScreen( p, &plate->design, TheDisplay->getWidth(),
																			 TheDisplay->getHeight(), &rect ) == FALSE )
			continue;

		const Image *image = plateImage( plate );
		if( image )
			TheDisplay->drawImage( image, rect.lo.x + offset.x, rect.lo.y + offset.y, rect.hi.x + offset.x, rect.hi.y + offset.y );
	}

	// a radar grown by Minimap Size gets its steel on the plates too, as drawPainting gives it
	ControlBarSchemeManager::drawGrownRadarFrame();
}


void W3DCommandBarForegroundDraw( GameWindow *window, WinInstanceData *instData )
{
	// the scheme's foreground layers, moved with the bar the same way as W3DCommandBarBackgroundDraw's
	ControlBarSchemeManager *man = TheControlBar ? TheControlBar->getControlBarSchemeManager() : NULL;
	if( man == NULL || TheDisplay == NULL || !man->isCurrentSchemePainted() || sidebarLayoutOn() || TheControlBar->isPhoneLayout() )
		return;

	ICoord2D offset;
	offset.x = offset.y = 0;
	GameWindow *frame = window ? window->winGetParent() : NULL;
	if( frame )
	{
		ICoord2D now;
		frame->winGetScreenPosition( &now.x, &now.y );
		offset.x = now.x - TheControlBar->getPanelOrigin()->x;
		offset.y = now.y - TheControlBar->getPanelOrigin()->y;
	}
	man->drawPainting( offset, TRUE );
}

void W3DNoDraw( GameWindow *window, WinInstanceData *instData )
{

	// draw the default stuff
//	W3DGameWinDefaultDraw( window, instData );
	
}  // end W3DRightHUDDraw

void drawSkinnyBorder( Int x, Int y, Int width, Int height);
void W3DDrawMapPreview( GameWindow *window, WinInstanceData *instData)
{
	MapMetaData *mmData = (MapMetaData *)window->winGetUserData();
	Int pixelX, pixelY, width, height;
	// if the local player does not have a radar then we can't draw anything
	window->winGetScreenPosition(&pixelX, &pixelY);
	window->winGetSize(&width, &height);
	if(!mmData)
	{
		W3DGameWinDefaultDraw( window, instData );
		drawSkinnyBorder(pixelX - 1, pixelY - 1, width + 2, height + 2);
		return;
	}
	
	
	
		
	//
	// given a upper left corner at pixelX|Y and a width and height to draw into, figure out
	// where we should start and end the image so that the final drawn image has the
	// same ratio as the map and isn't stretched or distorted
	//
	ICoord2D ul, lr;
	findDrawPositions( pixelX, pixelY, width, height, mmData->m_extent, &ul, &lr );

//	Int scaledWidth = lr.x - ul.x;
//	Int scaledHeight = lr.y - ul.y;

	// draw black border areas where we need map
	Color fillColor = GameMakeColor( 0, 0, 0, 255 );
	Color lineColor = GameMakeColor( 50, 50, 50, 255 );
	
	if( mmData->m_extent.width()/width >= mmData->m_extent.height()/height )
	{
		
		// draw horizontal bars at top and bottom
		TheDisplay->drawFillRect( pixelX, pixelY, width, ul.y - pixelY - 1, fillColor );
		TheDisplay->drawFillRect( pixelX, lr.y + 1, width, pixelY + height - lr.y - 1, fillColor);
		TheDisplay->drawLine(pixelX, ul.y, pixelX + width, ul.y, 1, lineColor);
		TheDisplay->drawLine(pixelX, lr.y + 1, pixelX + width, lr.y + 1, 1, lineColor);

	}  // end if
	else
	{

		// draw vertical bars to the left and right
		TheDisplay->drawFillRect( pixelX, pixelY, ul.x - pixelX - 1, height, fillColor );
		TheDisplay->drawFillRect( lr.x + 1, pixelY, width - (lr.x - pixelX) - 1, height, fillColor );
		TheDisplay->drawLine(ul.x, pixelY, ul.x, pixelY + height, 1, lineColor);
		TheDisplay->drawLine(lr.x + 1, pixelY, lr.x + 1, pixelY + height, 1, lineColor);

	}  // end else

	if(!BitTest(window->winGetStatus(), WIN_STATUS_IMAGE) || !window->winGetEnabledImage(0))
		TheDisplay->drawFillRect(ul.x, ul.y, lr.x -ul.x, lr.y-ul.y, lineColor);
	else
		TheDisplay->drawImage(window->winGetEnabledImage(0) , ul.x, ul.y, lr.x, lr.y );

	const Image *image = TheMappedImageCollection->findImageByName("TecBuilding");
	ICoord2DList::iterator it = TheSupplyAndTechImageLocations.m_techPosList.begin();
	if(image)
		while(it != TheSupplyAndTechImageLocations.m_techPosList.end())
		{
			TheDisplay->drawImage(image, pixelX + it->x, pixelY + it->y, pixelX + it->x + SUPPLY_TECH_SIZE, pixelY + it->y +SUPPLY_TECH_SIZE);
			it++;
		}

	image = TheMappedImageCollection->findImageByName("Cash");
	it = TheSupplyAndTechImageLocations.m_supplyPosList.begin();
	if(image)
		while(it != TheSupplyAndTechImageLocations.m_supplyPosList.end())
		{
			TheDisplay->drawImage(image, pixelX + it->x, pixelY + it->y, pixelX + it->x + SUPPLY_TECH_SIZE, pixelY + it->y +SUPPLY_TECH_SIZE);
			it++;
		}
	drawSkinnyBorder(pixelX - 1, pixelY - 1, width + 2, height + 2);
}

void drawSkinnyBorder( Int x, Int y, Int width, Int height)
{

	enum
	{
		BORDER_CORNER_SIZE	= 5,
		BORDER_LINE_SIZE		= 5,
	};
	Int Offset = 2;
	Int OffsetLower = 5;

	// save original x, y
	Int originalX = x;
	Int originalY = y;
	Int maxX = x + width;
	Int maxY = y + height;
	Int x2, y2;			// used for simultaneous drawing of line pairs
	Int size = 5;
	Int halfSize = size / 2;
	const Image *image1, *image2;
	// Draw Horizontal Lines
	// All border pieces are based on a 10 pixel offset from the centerline
	y = originalY - Offset;
	y2 = maxY - OffsetLower;
	x2 = maxX - (OffsetLower + BORDER_LINE_SIZE);
	image1 = TheMappedImageCollection->findImageByName("FrameT");
	image2 = TheMappedImageCollection->findImageByName("FrameB");
	for( x=(originalX + 3); x <= x2; x += BORDER_LINE_SIZE )
	{

		TheDisplay->drawImage( image1,
													 x, y, x + size, y + size );
		TheDisplay->drawImage( image2,
													 x, y2, x + size, y2 + size );

	}

	x2 = maxX - 5;//BORDER_CORNER_SIZE;

	// x == place to draw remainder if any
	if( (x2 - x) >= (BORDER_LINE_SIZE / 2) )
	{
		
		//Blit Half piece
		TheDisplay->drawImage( image1,
													 x, y, x + halfSize, y + size );
		TheDisplay->drawImage( image2,
													 x, y2, x + halfSize, y2 + size );

		x += (BORDER_LINE_SIZE / 2);

	}

	// x2 - x ... must now be less than a half piece
	// check for equals and if not blit an adjusted half piece border pieces have
	// a two pixel repeat so we will blit one pixel over if necessary to line up
	// the art, but we'll cover-up the overlap with the corners
	if( x < x2 )
	{
		x -= ((BORDER_LINE_SIZE / 2) - (((x2 - x) + 1) & ~1));

		//Blit Half piece
		TheDisplay->drawImage(image1,
													 x, y, x + halfSize, y + size );
		TheDisplay->drawImage( image2,
													 x, y2, x + halfSize, y2 + size );

	}

	// Draw Vertical Lines
	// All border pieces are based on a 10 pixel offset from the centerline
	image1 = TheMappedImageCollection->findImageByName("FrameL");
	image2 = TheMappedImageCollection->findImageByName("FrameR");

	x = originalX - Offset;
	x2 = maxX - OffsetLower;
	y2 = maxY - (OffsetLower + BORDER_LINE_SIZE);

	for( y=(originalY + 3); y <= y2; y += BORDER_LINE_SIZE )
	{

		TheDisplay->drawImage( image1,
													 x, y, x + size, y + size );
		TheDisplay->drawImage( image2,
													 x2, y, x2 + size, y + size );

	}

	y2 = maxY - OffsetLower;//BORDER_CORNER_SIZE;

	// y == place to draw remainder if any
	if( (y2 - y) >= (BORDER_LINE_SIZE / 2) )
	{

		//Blit Half piece
		TheDisplay->drawImage( image1,
													 x, y, x + size, y + halfSize );
		TheDisplay->drawImage( image2,
													 x2, y, x2 + size, y + halfSize );

		y += (BORDER_LINE_SIZE / 2);
	}

	// y2 - y ... must now be less than a half piece
	// check for equals and if not blit an adjusted half piece border pieces have
	// a two pixel repeat so we will blit one pixel over if necessary to line up
	// the art, but we'll cover-up the overlap with the corners
	if( y < y2 )
	{
		y -= ((BORDER_LINE_SIZE / 2) - (((y2 - y) + 1) & ~1));

		//Blit Half piece
		TheDisplay->drawImage( image1,
													 x, y, x + size, y + halfSize );
		TheDisplay->drawImage( image2,
													 x2, y, x2 + size, y + halfSize );

	}

	// Draw Corners
	x = originalX - 2;//BORDER_CORNER_SIZE ;
	y = originalY - 2;//BORDER_CORNER_SIZE;
	image1 = TheMappedImageCollection->findImageByName("FrameCornerUL");
	TheDisplay->drawImage( image1,
												 x, y, x + size, y + size );
	x = maxX - 5;//BORDER_CORNER_SIZE;
	y = originalY - 2;//BORDER_CORNER_SIZE;
	image1 = TheMappedImageCollection->findImageByName("FrameCornerUR");
	TheDisplay->drawImage(image1,
												 x, y, x + size, y + size );
	x = originalX - 2;//BORDER_CORNER_SIZE;
	y = maxY - 5;//BORDER_CORNER_SIZE;
	image1 = TheMappedImageCollection->findImageByName("FrameCornerLL");
	TheDisplay->drawImage( image1,
												 x, y, x + size, y + size );
	x = maxX - 5;//BORDER_CORNER_SIZE;
	y = maxY - 5;//BORDER_CORNER_SIZE;
	image1 = TheMappedImageCollection->findImageByName("FrameCornerLR");
	TheDisplay->drawImage(image1,
												 x, y, x + size, y + size );


}


//-------------------------------------------------------------------------------------------------
/** The build card (ControlBarPopupDescription.wnd): the scheme's nine pieces round the window, then
	* what BuildTooltipFigures holds beside the .wnd's texts, laid out as Tools/hud_command_bar.py's
	* TIP_TEXT at 1080: the money icon and price, the clock and build time, right-aligned in x -186..-46 of
	* the header (y 5..27); then the figures, a cell each, icon and value, in x 8..-18, y 31..57. */
//-------------------------------------------------------------------------------------------------
void W3DCommandBarHelpPopupDraw( GameWindow *window, WinInstanceData *instData )
{
	const ControlBarTooltipImages &art = TheControlBar->getControlBarSchemeManager()->getTooltipImages();
	IRegion2D card;
	window->winGetScreenPosition( &card.lo.x, &card.lo.y );
	window->winGetSize( &card.hi.x, &card.hi.y );
	card.hi.x += card.lo.x;
	card.hi.y += card.lo.y;
	// the card is 512 wide at 1080 and the layout fits it (LAYOUT_FIT), so its width is its scale
	const Real k = ( card.hi.x - card.lo.x ) / 512.0f;
	const BuildTooltipFigures &figures = ControlBarBuildTooltipFigures();
	// a card with no figures (a power, a generic window) takes the top row without the figures' well
	const Image *pieces[ ControlBarScheme::FRAME_PIECE_COUNT ];
	for( Int piece = 0; piece < ControlBarScheme::FRAME_PIECE_COUNT; ++piece )
		pieces[ piece ] = art.card[ piece ];
	if( figures.cellCount == 0 && art.head[ 0 ] )
		for( Int piece = ControlBarScheme::FRAME_TL; piece <= ControlBarScheme::FRAME_TR; ++piece )
			pieces[ piece ] = art.head[ piece ];
	ControlBarDrawNinePieceBox( pieces, card, k );

	auto px = [k]( Int at1080 ) { return REAL_TO_INT( at1080 * k ); };
	const Int iconSize = px( 16 );
	const Color white = GameMakeColor( 254, 254, 254, 255 );
	const Color dim = GameMakeColor( 200, 204, 212, 255 );
	const Color shadow = GameMakeColor( 0, 0, 0, 255 );

	static NameKeyType nameID = NAMEKEY( "ControlBarPopupDescription.wnd:StaticTextName" );
	GameFont *font = TheWindowManager->winGetWindowFromId( window, nameID )->winGetFont();
	GameFont *bold = TheFontLibrary->getFont( font->nameString, font->pointSize, TRUE );

	// one string a slot, so each keeps the texture of its text from frame to frame
	enum { SLOT_COST, SLOT_TIME, SLOT_CELL };
	static DisplayString *theStrings[ SLOT_CELL + BuildTooltipFigures::MAX_CELLS ] = { NULL };
	auto text = [&]( Int slot, const UnicodeString &value, GameFont *withFont )
	{
		if( theStrings[ slot ] == NULL )
			theStrings[ slot ] = TheDisplayStringManager->newDisplayString();
		theStrings[ slot ]->setFont( withFont );
		theStrings[ slot ]->setText( value );
		return theStrings[ slot ];
	};
	// an icon (none for NULL) and its text after a gap, centred between top and bottom, the text cut at
	// right: a long armour name stops at its cell's edge
	auto figure = [&]( const Image *icon, DisplayString *value, Int gap, Int x, Int top, Int bottom, Int right, Color color )
	{
		const Int y = ( top + bottom - iconSize ) / 2;
		if( icon )
		{
			TheDisplay->drawImage( icon, x, y, x + iconSize, y + iconSize );
			x += iconSize + gap;
		}
		Int width, height;
		value->getSize( &width, &height );
		IRegion2D clip;
		clip.lo.x = x;
		clip.lo.y = top;
		clip.hi.x = right;
		clip.hi.y = bottom;
		value->setClipRegion( &clip );
		value->draw( x, ( top + bottom - height ) / 2, color, shadow );
	};
	auto widthOf = [&]( const Image *icon, DisplayString *value, Int gap )
	{
		return ( icon ? iconSize + gap : 0 ) + value->getWidth();
	};

	const Int headerTop = card.lo.y + px( 5 ), headerBottom = card.lo.y + px( 27 );
	const Image *money = figures.costIsMoney ? art.icon[ ControlBarTooltipImages::ICON_MONEY ] : NULL;
	const Image *clock = art.icon[ ControlBarTooltipImages::ICON_TIME ];
	DisplayString *cost = figures.cost.isEmpty() ? NULL : text( SLOT_COST, figures.cost, bold );
	DisplayString *time = figures.time.isEmpty() ? NULL : text( SLOT_TIME, figures.time, font );
	Int x = card.hi.x - px( 46 ) - ( cost ? widthOf( money, cost, px( 4 ) ) : 0 ) - ( cost && time ? px( 12 ) : 0 )
					- ( time ? widthOf( clock, time, px( 4 ) ) : 0 );
	if( cost )
	{
		figure( money, cost, px( 4 ), x, headerTop, headerBottom, card.hi.x, white );
		x += widthOf( money, cost, px( 4 ) ) + px( 12 );
	}
	if( time )
		figure( clock, time, px( 4 ), x, headerTop, headerBottom, card.hi.x, dim );

	if( figures.cellCount == 0 )
		return;
	// each cell as wide as its icon and text, the room left over spread as even gaps after them; a row
	// whose cells will not fit at all (a long armour name on a narrow screen) takes even cells, cut
	const Int rowLeft = card.lo.x + px( 10 ), rowRight = card.hi.x - px( 18 );
	const Int rowTop = card.lo.y + px( 31 ), rowBottom = card.lo.y + px( 57 );
	DisplayString *values[ BuildTooltipFigures::MAX_CELLS ];
	Int widths[ BuildTooltipFigures::MAX_CELLS ];
	Int total = 0;
	for( Int cell = 0; cell < figures.cellCount; ++cell )
	{
		values[ cell ] = text( SLOT_CELL + cell, figures.cellValue[ cell ], font );
		widths[ cell ] = widthOf( art.icon[ figures.cellIcon[ cell ] ], values[ cell ], px( 5 ) );
		total += widths[ cell ];
	}
	const Int room = rowRight - rowLeft;
	const Bool fits = total <= room;
	const Int gap = fits ? ( room - total ) / figures.cellCount : 0;
	x = rowLeft;
	for( Int cell = 0; cell < figures.cellCount; ++cell )
	{
		const Int span = fits ? widths[ cell ] + gap : room / figures.cellCount;
		figure( art.icon[ figures.cellIcon[ cell ] ], values[ cell ], px( 5 ), x, rowTop, rowBottom, x + span - ( fits ? 0 : px( 2 ) ), white );
		x += span;
	}
}

