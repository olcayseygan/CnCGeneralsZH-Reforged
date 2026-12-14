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
#include "GameClient/GameText.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameClient/TouchControls.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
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
	else if( TheControlBar != NULL && TheControlBar->isPhoneLayout() )
	{
		// the phone's minimap stays in its frame without a radar: the ground's own picture at a third of its
		// light, and the lamp's word saying why there is nothing on it
		ICoord2D pos, size, ul, lr;
		window->winGetScreenPosition( &pos.x, &pos.y );
		window->winGetSize( &size.x, &size.y );
		TheRadar->findDrawPositions( pos.x + 1, pos.y + 1, size.x - 2, size.y - 2, &ul, &lr );
		if( TheRadar->drawTerrain( ul.x, ul.y, lr.x, lr.y, FALSE ) )
			TheDisplay->drawFillRect( pos.x + 1, pos.y + 1, size.x - 2, size.y - 2, GameMakeColor( 4, 8, 10, 166 ) );
		const Real perDp = TouchUI_pixelsPerDpOn( TheDisplay->getWidth(), TheDisplay->getHeight() );
		const Int band = REAL_TO_INT_FLOOR( 18.0f * perDp + 0.5f );
		const IRegion2D lamp = { { pos.x, pos.y + ( size.y - band ) / 2 }, { pos.x + size.x, pos.y + ( size.y + band ) / 2 } };
		TheDisplay->drawFillRect( lamp.lo.x, lamp.lo.y, lamp.width(), lamp.height(), GameMakeColor( 0, 0, 0, 170 ) );
		ControlBar_drawTouchText( PHONE_WORD_SLOTS - 1, UIStyle::capitals( TheGameText->fetch( "GUI:TouchNoRadar" ) ), lamp,
			GameMakeColor( 238, 76, 60, 255 ), 13.0f, FALSE );
	}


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
/** Key Grid's power rail stood on end in its spine, after Red Alert's power bar: blocks from the foot on one linear scale whose top is a quarter over the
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

	// Key Grid's spine has the rail's channel sunk in it
	const Int bottom = pos.y + size.y;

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
		TheDisplay->drawFillRect( pos.x, bottom - each * pitch - blockH, size.x, blockH, c );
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
/** The phone's C look, Tools/hud_touch_pc.py's pieces (TouchP<Piece><Side>), each drawn with its body's
	* top left on its HudLayoutForPhone rect (ControlBar_drawTouchPiece).  The pieces reach past their
	* bodies on the sides facing the world and off the screen, so none needs a clip. */
//-------------------------------------------------------------------------------------------------
namespace
{
	const Real PHONE_SLOT_GAP_DP = 4.0f;			///< a strip slot past its key (HudPhoneStripLayout)
	const Real PHONE_STRIP_ROW_DP = 6.0f;			///< the strip's plate past its key row
	const Real PHONE_LAMP_X_DP = 120.0f;				///< the keel's amber lamp socket's left (KEEL_LAMPS 126 - 6), red 16 on
	const Real PHONE_LAMP_STEP_DP = 16.0f;
	const Real PHONE_LAMP_Y_DP = 31.0f;
	const Real PHONE_BUILD_BAND_DP = 18.0f;			///< BUILD's word band at its foot
	const Real PHONE_BAND_FOOT_DP = 4.0f;			///< a key's word band over its foot
	const Real PHONE_KEY_FACE_DP = 4.0f;				///< a key's glass inside its frame (hud_touch_pc.py key's fi)
	const Real PHONE_WORD_SIDE_DP = 4.0f;			///< a strip key's word off its frame's sides
	const Real PHONE_RANK_MIDDLE_X_DP = 28.0f, PHONE_RANK_MIDDLE_Y_DP = 13.0f;	///< the general key's ribbon's middle (key's rib)
	const Int PHONE_RANK_STARS_MOST = 5;				///< the general's top rank: five stars fill the ribbon between its tails
	const Real PHONE_MEDALLION_DP = 24.0f;			///< the points medallion, on the general key's lower right
	const Real PHONE_PIP_DP = 20.0f;					///< a count's pip: idle workers, ready powers
	const Real PHONE_KEEL_GLA_W_DP = 136.0f, PHONE_KEEL_GLA_H_DP = 40.0f;	///< the GLA's keel, the money alone
	const Real PHONE_KEEL_GLASS_X_DP = 9.0f, PHONE_KEEL_GLASS_Y_DP = 5.0f, PHONE_KEEL_TEXT_FOOT_DP = 32.0f;
	const Real PHONE_MONEY_DP = 20.0f;				///< the keel's figure
	const Color PHONE_GOLD = GameMakeColor( 242, 194, 48, 255 );
	const Color PHONE_SHORT = GameMakeColor( 238, 76, 60, 255 );
	const Color PHONE_INK = GameMakeColor( 240, 236, 220, 255 );
	const Color PHONE_DARK_INK = GameMakeColor( 28, 20, 6, 255 );
	const Real PHONE_GAUGE_HEADROOM = 1.25f;			///< the gauge's full track past the larger of output and load
	const Real PHONE_NOTCH_HALF_DP = 2.0f;			///< the Notch piece (4 x 6), inside the 6 dp track, clear of the figure
	const Real PHONE_INCOME_DP = 9.0f;				///< the green "+75" at the glass's top right: a 12 dp em
	const Real PHONE_INCOME_W_DP = 44.0f, PHONE_INCOME_H_DP = 14.0f, PHONE_INCOME_GAP_DP = 2.0f;
	const UnsignedInt PHONE_INCOME_SHOWN_SECONDS = 3;	///< how long a rise in the money stays up, wall seconds
	const Color PHONE_INCOME_INK = GameMakeColor( 150, 240, 140, 255 );
	const Real PHONE_RANK_STAR_DP = 7.0f;				///< a rank star on the general's ribbon (RankStar), one a rank
	const Color PHONE_GAUGE_TRACK = GameMakeColor( 14, 46, 22, 255 );
	const Color PHONE_GAUGE_GREEN = GameMakeColor( 96, 220, 92, 255 );
	const Color PHONE_GAUGE_AMBER = GameMakeColor( 255, 160, 0, 255 );
	const Color PHONE_GAUGE_RED = GameMakeColor( 238, 76, 60, 255 );
	enum
	{
		WORD_BUILD, WORD_STAMP, WORD_KEY_FIRST, WORD_STAMP_FIRST = WORD_KEY_FIRST + HUD_PHONE_STRIP_ITEMS,
		WORD_MONEY = WORD_STAMP_FIRST + HUD_PHONE_STRIP_ITEMS, WORD_MONEY_SIGN, WORD_INCOME, WORD_POINTS, WORD_IDLE, WORD_READY,
		WORD_POWER_CLOCK_FIRST, WORD_END = WORD_POWER_CLOCK_FIRST + HUD_PHONE_POWER_CELLS
	};
	static_assert( WORD_END <= PHONE_WORD_BAND_FIRST, "the bar's own words run into the strip's band slots" );
	const Real PHONE_POWER_BAND_Y0_DP = 52.0f, PHONE_POWER_BAND_Y1_DP = 66.0f;	///< a power cell's band under its cameo (POWER_BAND)
	const Real PHONE_POWER_LAMP_DP = 12.0f;			///< the gold ready lamp in that band (hud_touch_pc.py's LAMP)
	const Real PHONE_POWER_CLOCK_DP = 13.0f;
}

/// the piece's name with the 16:9 set's suffix when the layout is compact
static AsciiString compactPiece( const char *piece, Bool compact )
{
	AsciiString name( piece );
	if( compact )
		name.concat( "Compact" );
	return name;
}

//-------------------------------------------------------------------------------------------------
/** The strip: its plate in slices laid from the rounded sum of the dp before each (hud_touch_pc.py's rule,
	* so no ground shows between two), a frame under each slot (a chip for a picture, a key with its glyph
	* struck for an order), the health segments and the count on a chip's band, the word on a key's. */
//-------------------------------------------------------------------------------------------------
static void drawPhoneStrip( const HudLayoutRects &r, Real perDp, Bool words )
{
	const PhoneStripState &state = ControlBar_phoneStrip();
	if( !state.shown || state.strip.count <= 0 )
		return;
	const HudPhoneStrip &strip = state.strip;
	const Bool compact = r.phoneCompact;
	const HudPhoneStripMetrics m = HudPhoneStripMetricsFor( compact );
	auto px = [ perDp ]( Real dp ) { return REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	const Int left = strip.plate.lo.x, top = strip.plate.lo.y;
	// the pieces go in the 2D batch, the words after it so they stand on their pieces
	auto piece = [ & ]( const AsciiString &name, Int x, Int y ) { if( !words ) ControlBar_drawTouchPiece( name.str(), x, y ); };
	auto say = [ & ]( Int slot, const UnicodeString &text, const IRegion2D &box, Bool dim ) { if( words ) ControlBar_drawTouchWord( slot, text, box, dim ); };

	piece( compactPiece( "StripL", compact ), left, top );
	Real at = m.padx;
	const Bool separated = strip.split > 0 && strip.split < strip.count;
	for( Int i = 0; i < strip.count; i++ )
	{
		if( separated && i == strip.split )
		{
			piece( compactPiece( "StripSep", compact ), left + px( at ), top );
			at += m.sec;
		}
		const Bool chip = state.items[ i ].kind == PHONE_ITEM_PORTRAIT || state.items[ i ].kind == PHONE_ITEM_TILE
			|| state.items[ i ].kind == PHONE_ITEM_CAMEO;
		piece( compactPiece( chip ? "StripChip" : "StripKey", compact ), left + px( at ), top );
		at += ( chip ? m.chip : m.key ) + PHONE_SLOT_GAP_DP;
	}
	piece( compactPiece( "StripR", compact ), left + px( at ), top );

	for( Int i = 0; i < strip.count; i++ )
	{
		const PhoneStripItem &item = state.items[ i ];
		const IRegion2D &slot = strip.items[ i ];
		if( item.kind == PHONE_ITEM_PANE )
			continue;
		const IRegion2D band = { { slot.lo.x, slot.hi.y - px( m.keyBand + PHONE_BAND_FOOT_DP ) }, { slot.hi.x, slot.hi.y - px( PHONE_BAND_FOOT_DP ) } };
		if( item.kind == PHONE_ITEM_GLYPH || item.kind == PHONE_ITEM_PAGE || item.kind == PHONE_ITEM_RELEASE
				|| item.kind == PHONE_ITEM_FORCE || item.kind == PHONE_ITEM_ROUTE )
		{
			AsciiString name( "Cmd" );
			name.concat( item.glyph != NULL ? item.glyph : "" );
			name.concat( item.dim ? "I" : item.lit ? "L" : "" );
			piece( compactPiece( name.str(), compact ), slot.lo.x, slot.lo.y );
			const IRegion2D wordBand = { { band.lo.x + px( PHONE_WORD_SIDE_DP ), band.lo.y }, { band.hi.x - px( PHONE_WORD_SIDE_DP ), band.hi.y } };
			say( WORD_KEY_FIRST + i, item.word, wordBand, item.dim );
			continue;
		}
		piece( compactPiece( item.lit && item.kind != PHONE_ITEM_CAMEO ? "ChipL" : "Chip", compact ), slot.lo.x, slot.lo.y );
		// a type tile's picture is the strip's, in its own colours whichever type is the focus; the rim, the
		// health, the count and a cameo's price go over it after the windows (ControlBar_drawPhoneStripRims)
		if( !words && item.kind == PHONE_ITEM_TILE && item.picture != NULL )
		{
			const IRegion2D well = ControlBar_phoneChipCameo( r, slot );
			TheDisplay->drawImage( item.picture, well.lo.x, well.lo.y, well.hi.x, well.hi.y );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** The phone's PC layout in the C look, back to front from HudLayoutForPhone: the pods with their keys'
	* frames, the keel with its power lamps, the minimap's frame, the tower with the type keys and BUILD,
	* the strip while something is selected and a chip under each queue entry over it.  The windows on
	* them (menu, general, the type keys, the commands) draw only what a C piece cannot: a cameo, a clock,
	* a count. */
//-------------------------------------------------------------------------------------------------
static void drawPhoneBackground( void )
{
	HudLayoutRects r;
	TheControlBar->getHudLayoutRects( &r );
	const Real perDp = TouchUI_pixelsPerDpOn( TheDisplay->getWidth(), TheDisplay->getHeight() );
	auto px = [ perDp ]( Real dp ) { return REAL_TO_INT_FLOOR( dp * perDp + 0.5f ); };
	auto window = []( const char *name ) { return TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( AsciiString( name ) ) ); };
	auto shownAndEnabled = [ & ]( const char *name ) { GameWindow *w = window( name ); return w != NULL && !w->winIsHidden() && w->winGetEnabled(); };
	Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : NULL;
	const Bool gla = player != NULL && player->getBaseSide().compareNoCase( "GLA" ) == 0;

	const PhoneStripState &strip = ControlBar_phoneStrip();
	TheDisplay->beginBatch2D();
	ControlBar_drawTouchPiece( r.phoneCommKeys ? "PodLeftWide" : "PodLeft", r.phoneMenuPlate.lo.x, r.phoneMenuPlate.lo.y );
	ControlBar_drawTouchPiece( r.phoneCommKeys ? "PodRightWide" : "PodRight", r.phoneGeneralPlate.lo.x, r.phoneGeneralPlate.lo.y );
	ControlBar_drawTouchPiece( "KeyMenu", r.menuButton.lo.x, r.menuButton.lo.y );
	ControlBar_drawTouchPiece( hasRadarForDraw( player ) ? "Scope" : "ScopeI", r.scopeButton.lo.x, r.scopeButton.lo.y );
	// ALERT grey at rest, lit while the last radar event is fresh, the red rim for an alarm
	{
		RadarEventType type = RADAR_EVENT_INVALID;
		UnsignedInt made = 0;
		const Bool event = TheRadar != NULL && TheRadar->getLastEvent( &type, &made );
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool fresh = event && frame >= made && frame - made < 10 * LOGICFRAMES_PER_SECOND;
		const Bool alarm = fresh && ( type == RADAR_EVENT_UNDER_ATTACK || type == RADAR_EVENT_INFILTRATION || type == RADAR_EVENT_STRUCTURE_LOST );
		ControlBar_drawTouchPiece( alarm ? "KeyAlertR" : fresh ? "KeyAlertL" : "KeyAlertI", r.alertButton.lo.x, r.alertButton.lo.y );
	}
	if( r.phoneCommKeys )
	{
		ControlBar_drawTouchPiece( "KeyChat", r.chatButton.lo.x, r.chatButton.lo.y );
		ControlBar_drawTouchPiece( "KeyBeacon", r.beaconButton.lo.x, r.beaconButton.lo.y );
	}
	// CAM lit while a finger holds it (its dial is TouchControls', over the windows)
	{
		Real camPush = 0.0f;
		Int camAxis = 0;
		ControlBar_drawTouchPiece( TouchControls_camPush( &camPush, &camAxis ) ? "KeyCamL" : "KeyCam", r.camButton.lo.x, r.camButton.lo.y );
	}
	// the powers key: none bought dark, the tray open lit; a pip with how many are ready
	const Bool powers = TheControlBar->phonePowersShown();
	ControlBar_drawTouchPiece( strip.powersOwned == 0 ? "KeyPowersI" : powers ? "KeyPowersL" : "KeyPowers", r.powersButton.lo.x, r.powersButton.lo.y );
	const Int points = player != NULL ? player->getSciencePurchasePoints() : 0;
	ControlBar_drawTouchPiece( points > 0 ? "KeyGeneralG" : "KeyGeneral", r.generalButton.lo.x, r.generalButton.lo.y );
	const IRegion2D medallion = { { r.generalButton.hi.x - px( PHONE_MEDALLION_DP ), r.generalButton.hi.y - px( PHONE_MEDALLION_DP ) }, r.generalButton.hi };
	if( points > 0 )
		ControlBar_drawTouchPiece( "Medallion", medallion.lo.x, medallion.lo.y );
	const IRegion2D readyPip = { { r.powersButton.hi.x - px( PHONE_PIP_DP ), r.powersButton.hi.y - px( PHONE_PIP_DP ) }, r.powersButton.hi };
	if( strip.powersReady > 0 )
		ControlBar_drawTouchPiece( "Pip", readyPip.lo.x, readyPip.lo.y );

	// the powers tray under the right pod: its left end, a cell a power, its end at the safe line; a power key
	// under each power's cameo, lit when it is ready
	if( strip.powersShown > 0 )
	{
		HudPhonePowerTray tray;
		HudPhonePowerTrayLayout( r, strip.powersShown, &tray );
		for( Int row = 0; row < tray.rows; row++ )
		{
			const Int inRow = MIN( tray.perRow, tray.count - row * tray.perRow );
			ControlBar_drawTouchPiece( "PowerTrayL", tray.row[ row ].lo.x, tray.row[ row ].lo.y );
			for( Int c = 0; c < inRow; c++ )
				ControlBar_drawTouchPiece( "PowerTrayCell", tray.row[ row ].lo.x + px( 22.0f + c * 74.0f ), tray.row[ row ].lo.y );
			ControlBar_drawTouchPiece( "PowerTrayR", tray.row[ row ].lo.x + px( 22.0f + inRow * 74.0f ), tray.row[ row ].lo.y );
		}
		// under each cameo, in the cell's band: the money plate's round lamp lit gold when it is ready, its m:ss
		// while it charges
		for( Int i = 0; i < tray.count; i++ )
		{
			const IRegion2D &cell = tray.cells[ i ];
			ControlBar_drawTouchPiece( strip.powerReady[ i ] ? "PowerCellL" : "PowerCell", cell.lo.x, cell.lo.y );
			const IRegion2D band = { { cell.lo.x, cell.lo.y + px( PHONE_POWER_BAND_Y0_DP ) }, { cell.hi.x, cell.lo.y + px( PHONE_POWER_BAND_Y1_DP ) } };
			if( strip.powerReady[ i ] )
			{
				const Int lamp = px( PHONE_POWER_LAMP_DP );
				ControlBar_drawTouchPiece( "LampGold", ( band.lo.x + band.hi.x - lamp ) / 2, ( band.lo.y + band.hi.y - lamp ) / 2 );
			}
			else if( strip.powerSeconds[ i ] >= 0 )
			{
				UnicodeString clock;
				clock.format( u"%d:%02d", strip.powerSeconds[ i ] / 60, strip.powerSeconds[ i ] % 60 );
				ControlBar_drawTouchText( WORD_POWER_CLOCK_FIRST + i, clock, band, PHONE_INK, PHONE_POWER_CLOCK_DP, FALSE );
			}
		}
	}

	// the keel, its amber lamp lit near the limit and its red past it (the GLA has no power and no lamps: its
	// narrower keel hangs from the same middle, its glass the money's alone)
	const Int keelX = r.phoneTopMoney.lo.x + ( gla ? ( r.phoneTopMoney.width() - px( PHONE_KEEL_GLA_W_DP ) ) / 2 : 0 );
	ControlBar_drawTouchPiece( "Keel", keelX, r.phoneTopMoney.lo.y );
	IRegion2D moneyGlass = r.money;
	if( gla )
	{
		moneyGlass.lo.x = keelX + px( PHONE_KEEL_GLASS_X_DP );
		moneyGlass.hi.x = keelX + px( PHONE_KEEL_GLA_W_DP - PHONE_KEEL_GLASS_X_DP );
		moneyGlass.lo.y = r.phoneTopMoney.lo.y + px( PHONE_KEEL_GLASS_Y_DP );
		moneyGlass.hi.y = r.phoneTopMoney.lo.y + px( PHONE_KEEL_GLA_H_DP - PHONE_KEEL_GLASS_Y_DP );
	}
	else
	{
		moneyGlass.lo.x = r.phoneTopMoney.lo.x + px( PHONE_KEEL_GLASS_X_DP );
		moneyGlass.hi.x = r.phoneTopMoney.hi.x - px( PHONE_KEEL_GLASS_X_DP );
		moneyGlass.lo.y = r.phoneTopMoney.lo.y + px( PHONE_KEEL_GLASS_Y_DP );
		moneyGlass.hi.y = r.phoneTopMoney.lo.y + px( PHONE_KEEL_TEXT_FOOT_DP );
	}
	if( !gla && player != NULL && TheGlobalData != NULL )
	{
		Int production, consumption;
		readPowerForDraw( player, production, consumption );
		const Int state = PowerRail_state( MAX( production, 0 ), MAX( consumption, 0 ), TheGlobalData->m_powerBarYellowRange );
		// an unlit lamp is the keel's own socket, painted into it: only a lit one is drawn over
		const Int lampY = r.phoneTopMoney.lo.y + px( PHONE_LAMP_Y_DP );
		if( state == POWER_RAIL_YELLOW )
			ControlBar_drawTouchPiece( "LampAmber", r.phoneTopMoney.lo.x + px( PHONE_LAMP_X_DP ), lampY );
		if( state == POWER_RAIL_RED )
			ControlBar_drawTouchPiece( "LampRed", r.phoneTopMoney.lo.x + px( PHONE_LAMP_X_DP + PHONE_LAMP_STEP_DP ), lampY );

		// the gauge: a dark green track, the load lit in the state's colour, a notch where the output stands.
		// Scaled to the larger of the two and a quarter more, so neither end sits on the track's end
		const Int trackW = r.powerRail.hi.x - r.powerRail.lo.x;
		const Int trackH = r.powerRail.hi.y - r.powerRail.lo.y;
		const Real scale = MAX( 1.0f, (Real)MAX( production, consumption ) * PHONE_GAUGE_HEADROOM );
		const Int loadW = MIN( trackW, REAL_TO_INT_FLOOR( trackW * MAX( consumption, 0 ) / scale + 0.5f ) );
		const Int notchX = r.powerRail.lo.x + MIN( trackW, REAL_TO_INT_FLOOR( trackW * MAX( production, 0 ) / scale + 0.5f ) );
		const Color loadInk = state == POWER_RAIL_RED ? PHONE_GAUGE_RED : state == POWER_RAIL_YELLOW ? PHONE_GAUGE_AMBER : PHONE_GAUGE_GREEN;
		TheDisplay->drawFillRect( r.powerRail.lo.x, r.powerRail.lo.y, trackW, trackH, PHONE_GAUGE_TRACK );
		if( loadW > 0 )
			TheDisplay->drawFillRect( r.powerRail.lo.x, r.powerRail.lo.y, loadW, trackH, loadInk );
		ControlBar_drawTouchPiece( "Notch", notchX - px( PHONE_NOTCH_HALF_DP ), r.powerRail.lo.y );
	}

	// the minimap's frame, folded away with it under a long 16:9 selection
	const Bool mapFolded = strip.shown && strip.strip.folded;
	if( !mapFolded )
		ControlBar_drawTouchPiece( r.phoneCompact ? "MapFrameCompact" : "MapFrame", r.radar.lo.x, r.radar.lo.y );

	// the tower: a type key dark while it has nobody idle to pick, BUILD with its word; the worker key's pip
	// with how many builders stand idle, at its lower right, its centre on the key's foot edge
	ControlBar_drawTouchPiece( "Tower", r.phoneGridTower.lo.x, r.phoneGridTower.lo.y );
	// ADD, the desktop's Shift latched: dark with nothing selected, lit while armed, held down while locked
	{
		const Int latch = TouchControls_shiftLatch();
		const Bool selection = TheInGameUI->getSelectCount() > 0;
		ControlBar_drawTouchPiece( !selection ? "TypeAddI" : latch == TOUCH_SHIFT_LOCKED ? "TypeAddK" : latch == TOUCH_SHIFT_ARMED ? "TypeAddL" : "TypeAdd",
			r.shiftButton.lo.x, r.shiftButton.lo.y );
	}
	ControlBar_drawTouchPiece( shownAndEnabled( "ControlBar.wnd:ButtonIdleWorker" ) ? "TypeWorker" : "TypeWorkerI", r.workerButton.lo.x, r.workerButton.lo.y );
	const Int idleWorkers = InGameUI::idleWorkerCount();
	const IRegion2D idlePip = { { r.workerButton.hi.x - px( PHONE_PIP_DP ), r.workerButton.hi.y - px( PHONE_PIP_DP / 2 ) },
		{ r.workerButton.hi.x, r.workerButton.hi.y + px( PHONE_PIP_DP / 2 ) } };
	if( idleWorkers > 0 )
		ControlBar_drawTouchPiece( "Pip", idlePip.lo.x, idlePip.lo.y );
	ControlBar_drawTouchPiece( "TypeArmy", r.selectKeys[ 0 ].lo.x, r.selectKeys[ 0 ].lo.y );
	static const char *const typeNames[ HUD_PHONE_SELECT_KEYS ] = { NULL, "Infantry", "Vehicle", "Aircraft" };
	static const char *const typeWindows[ HUD_PHONE_SELECT_KEYS ] =
	{
		NULL, "ControlBar.wnd:ButtonIdleInfantry", "ControlBar.wnd:ButtonIdleVehicle", "ControlBar.wnd:ButtonIdleAircraft"
	};
	for( Int i = 1; i < HUD_PHONE_SELECT_KEYS; i++ )
	{
		AsciiString piece( "Type" );
		piece.concat( typeNames[ i ] );
		if( !shownAndEnabled( typeWindows[ i ] ) )
			piece.concat( "I" );
		ControlBar_drawTouchPiece( piece.str(), r.selectKeys[ i ].lo.x, r.selectKeys[ i ].lo.y );
	}
	ControlBar_drawTouchPiece( "Build", r.buildButton.lo.x, r.buildButton.lo.y );

	drawPhoneStrip( r, perDp, FALSE );

	// the queue's tray, a step standing on the strip's room with a slot an entry, and a chip under each entry
	static NameKeyType queueID = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:ProductionQueueWindow" );
	GameWindow *queue = TheWindowManager->winGetWindowFromId( NULL, queueID );
	Bool entered[ HUD_TRAY_CELLS ] = { FALSE };
	Int entries = 0;
	for( Int each = 0; queue != NULL && !queue->winIsHidden() && each < r.trayCellCount; each++ )
	{
		AsciiString name;
		name.format( "ControlBar.wnd:ButtonQueue%02d", each + 1 );
		GameWindow *entry = TheWindowManager->winGetWindowFromId( queue, TheNameKeyGenerator->nameToKey( name ) );
		entered[ each ] = entry != NULL && entry->winGetEnabled();
		if( entered[ each ] )
			entries = each + 1;
	}
	if( entries > 0 )
	{
		const HudPhoneStripMetrics m = HudPhoneStripMetricsFor( r.phoneCompact );
		const Int plateTop = r.tray.lo.y - px( PHONE_STRIP_ROW_DP );
		const Int plateLeft = r.tray.lo.x - px( m.padx );
		ControlBar_drawTouchPiece( compactPiece( "QueueL", r.phoneCompact ).str(), plateLeft, plateTop );
		for( Int each = 0; each < entries; each++ )
			ControlBar_drawTouchPiece( compactPiece( "QueueCell", r.phoneCompact ).str(), plateLeft + px( m.padx + each * ( m.chip + PHONE_SLOT_GAP_DP ) ), plateTop );
		ControlBar_drawTouchPiece( compactPiece( "QueueR", r.phoneCompact ).str(), plateLeft + px( m.padx + entries * ( m.chip + PHONE_SLOT_GAP_DP ) ), plateTop );
	}
	for( Int each = 0; each < entries; each++ )
		if( entered[ each ] )
			ControlBar_drawTouchPiece( r.phoneCompact ? "ChipCompact" : "Chip", r.trayCells[ each ].lo.x, r.trayCells[ each ].lo.y );
	TheDisplay->endBatch2D();

	// BUILD's word inside its key's lane: the band between the frame's sides, over the frame's foot
	const IRegion2D buildBand = { { r.buildButton.lo.x + px( PHONE_KEY_FACE_DP ), r.buildButton.hi.y - px( PHONE_BUILD_BAND_DP + PHONE_KEY_FACE_DP ) },
		{ r.buildButton.hi.x - px( PHONE_KEY_FACE_DP ), r.buildButton.hi.y - px( PHONE_KEY_FACE_DP ) } };
	ControlBar_drawTouchWord( WORD_BUILD, UIStyle::capitals( TheGameText->fetch( "GUI:TouchBuild" ) ), buildBand, FALSE );
	drawPhoneStrip( r, perDp, TRUE );

	// the money: a gold $ and the white figure, centred together in the keel's glass
	if( player != NULL )
	{
		const UnicodeString figure = UIStyle::grouped( (Int)player->getMoney()->countMoney() );
		const Int signW = px( PHONE_MONEY_DP * 0.55f );
		const Int figureW = px( PHONE_MONEY_DP * 0.5f ) * figure.getLength();
		const Int startX = ( moneyGlass.lo.x + moneyGlass.hi.x - signW - figureW ) / 2;
		const IRegion2D sign = { { startX, moneyGlass.lo.y }, { startX + signW, moneyGlass.hi.y } };
		const IRegion2D digits = { { startX + signW, moneyGlass.lo.y }, { moneyGlass.hi.x, moneyGlass.hi.y } };
		ControlBar_drawTouchText( WORD_MONEY_SIGN, UnicodeString( u"$" ), sign, PHONE_GOLD, PHONE_MONEY_DP, FALSE );
		ControlBar_drawTouchText( WORD_MONEY, figure, IRegion2D{ digits.lo, { digits.lo.x + figureW + px( 4.0f ), digits.hi.y } }, PHONE_INK,
			PHONE_MONEY_DP, FALSE );

		// cash flowing in: what the money rose by lately, green at the glass's top right, up for a few seconds after
		// the last rise (spending shows nothing)
		static Int s_lastMoney = -1;
		static UnsignedInt s_lastFrame = 0;
		static Int s_income = 0;
		static UnsignedInt s_incomeUntil = 0;
		const Int money = (Int)player->getMoney()->countMoney();
		const UnsignedInt frame = TheGameLogic->getFrame();
		if( frame < s_lastFrame || frame == 0 )
		{
			s_lastMoney = -1;		// a new match: its starting money is no income
			s_incomeUntil = 0;
		}
		if( s_lastMoney >= 0 && money > s_lastMoney )
		{
			s_income = frame < s_incomeUntil ? s_income + money - s_lastMoney : money - s_lastMoney;
			s_incomeUntil = frame + PHONE_INCOME_SHOWN_SECONDS * LOGICFRAMES_PER_SECOND;
		}
		s_lastMoney = money;
		s_lastFrame = frame;
		if( frame < s_incomeUntil && s_income > 0 )
		{
			UnicodeString income( u"+" );
			income.concat( UIStyle::grouped( s_income ) );
			// never over the figure: the GLA's narrow glass leaves it the room past the figure's end alone
			const Int figureEnd = startX + signW + figureW + px( PHONE_INCOME_GAP_DP );
			const IRegion2D at = { { MAX( figureEnd, moneyGlass.hi.x - px( PHONE_INCOME_W_DP ) ), moneyGlass.lo.y },
				{ moneyGlass.hi.x, moneyGlass.lo.y + px( PHONE_INCOME_H_DP ) } };
			ControlBar_drawTouchText( WORD_INCOME, income, at, PHONE_INCOME_INK, PHONE_INCOME_DP, TRUE );
		}
	}

	// the general's rank as stars along the ribbon, the points waiting as the medallion's figure (the one number on
	// the key); the ready powers and the idle workers on their pips
	if( player != NULL )
	{
		const Int stars = MIN( player->getRankLevel(), PHONE_RANK_STARS_MOST );
		const Real firstX = PHONE_RANK_MIDDLE_X_DP - stars * PHONE_RANK_STAR_DP / 2.0f;
		for( Int star = 0; star < stars; star++ )
			ControlBar_drawTouchPiece( "RankStar", r.generalButton.lo.x + px( firstX + star * PHONE_RANK_STAR_DP ),
				r.generalButton.lo.y + px( PHONE_RANK_MIDDLE_Y_DP - PHONE_RANK_STAR_DP / 2.0f ) );
	}
	UnicodeString count;
	if( points > 0 )
	{
		count.format( u"%d", points );
		ControlBar_drawTouchText( WORD_POINTS, count, medallion, PHONE_DARK_INK, 13.0f, FALSE );
	}
	if( strip.powersReady > 0 )
	{
		count.format( u"%d", strip.powersReady );
		ControlBar_drawTouchText( WORD_READY, count, readyPip, PHONE_INK, 13.0f, FALSE );
	}
	if( idleWorkers > 0 )
	{
		count.format( u"%d", idleWorkers );
		ControlBar_drawTouchText( WORD_IDLE, count, idlePip, PHONE_INK, 13.0f, FALSE );
	}

	if( !mapFolded )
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
	if( man == NULL || TheDisplay == NULL || !man->isCurrentSchemePainted() || TheControlBar->isPhoneLayout() )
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
	// the phone's bar: its side's own card plate, cut for its place by hud_touch_pc.py
	if( !( TheControlBar->isPhoneLayout() && ControlBar_drawTouchNine( "Card", card ) ) )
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

