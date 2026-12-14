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

// FILE: TouchUI.cpp //////////////////////////////////////////////////////////////////////////////
//
// The phone's menus: the flag, the dp and the layout name.  See TouchUI.h.
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/TouchUI.h"
#include "Common/AsciiString.h"
#include "Common/DeviceInsets.h"
#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/GameFont.h"

Bool TouchUI_enabled( void )
{
	return TheGlobalData != NULL && TheGlobalData->m_touchControls;
}

Real TouchUI_pixelsPerDpOn( Int screenWidth, Int screenHeight, Real cap )
{
	const Real perDp = min( (Real)screenHeight / TOUCH_DP_PER_HEIGHT, (Real)screenWidth / TOUCH_DP_PER_WIDTH );
	return cap > 0.0f ? min( perDp, cap ) : perDp;
}

Real TouchUI_pixelsPerDpCapFor( Real density, Int gameHeight, Int pixelHeight )
{
	const Real TALLEST_PHONE_ANDROID_DP = 412.0f;		///< a landscape phone's height, Android dp, at most
	if( density <= 0.0f || gameHeight <= 0 || pixelHeight <= 0 )
		return 0.0f;
	return density * ( TALLEST_PHONE_ANDROID_DP / TOUCH_DP_PER_HEIGHT ) * (Real)gameHeight / (Real)pixelHeight;
}

Real TouchUI_pixelsPerDpOn( Int screenWidth, Int screenHeight )
{
	return TouchUI_pixelsPerDpOn( screenWidth, screenHeight, TheDeviceInsets().pixelsPerDpCap );
}

Real TouchUI_pixelsPerDp( void )
{
	if( TheDisplay == NULL )
		return TouchUI_pixelsPerDpOn( 1920, 1080 );
	return TouchUI_pixelsPerDpOn( (Int)TheDisplay->getWidth(), (Int)TheDisplay->getHeight() );
}

Int TouchUI_dpOn( Real dp, Int screenWidth, Int screenHeight )
{
	if( dp == 0.0f )
		return 0;
	const Int pixels = REAL_TO_INT_FLOOR( dp * TouchUI_pixelsPerDpOn( screenWidth, screenHeight ) + 0.5f );
	if( pixels == 0 )
		return dp > 0.0f ? 1 : -1;
	return pixels;
}

Int TouchUI_dp( Real dp )
{
	if( TheDisplay == NULL )
		return TouchUI_dpOn( dp, 1920, 1080 );
	return TouchUI_dpOn( dp, (Int)TheDisplay->getWidth(), (Int)TheDisplay->getHeight() );
}

Int TouchUI_insetLeft( void )
{
	return max( TheDeviceInsets().left, TouchUI_dp( TOUCH_SIDE_INSET_DP ) );
}

Int TouchUI_insetRight( void )
{
	return max( TheDeviceInsets().right, TouchUI_dp( TOUCH_SIDE_INSET_DP ) );
}

Int TouchUI_insetTop( void )
{
	return max( TheDeviceInsets().top, 0 );
}

Int TouchUI_insetBottom( void )
{
	return max( TheDeviceInsets().bottom, 0 );
}

Int TouchUI_keyboardTop( void )
{
	return TheDeviceInsets().keyboardTop;
}

Int TouchUI_pointsForPixels( Int emPixels )
{
	return max( 1, ( emPixels * 3 + 2 ) / 4 );
}

Int TouchUI_pointsForDp( Real dp )
{
	return TouchUI_pointsForPixels( TouchUI_dp( dp ) );
}

Int TouchUI_floorPoints( Int points )
{
	if( !TouchUI_enabled() )
		return points;
	return max( points, TouchUI_pointsForDp( TOUCH_TEXT_SMALL_DP ) );
}

GameFont *TouchUI_font( Real dp, Bool bold )
{
	if( TheFontLibrary == NULL )
		return NULL;
	return TheFontLibrary->getFont( AsciiString( "Arial" ), TouchUI_pointsForDp( max( dp, TOUCH_TEXT_SMALL_DP ) ), bold );
}

AsciiString TouchUI_layoutName( const char *filename )
{
	AsciiString name( filename ? filename : "" );
	const Int length = name.getLength();
	static const char suffix[] = ".wnd";
	static const char touched[] = "touch.wnd";
	const Int suffixLength = (Int)strlen( suffix );
	const Int touchedLength = (Int)strlen( touched );
	if( length <= suffixLength || strcasecmp( name.str() + length - suffixLength, suffix ) != 0 )
		return name;
	if( length >= touchedLength && strcasecmp( name.str() + length - touchedLength, touched ) == 0 )
		return name;
	AsciiString touch;
	for( Int i = 0; i < length - suffixLength; i++ )
		touch.concat( name.getCharAt( i ) );
	touch.concat( "Touch" );
	touch.concat( name.str() + length - suffixLength );
	return touch;
}
