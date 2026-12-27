// The player's photo mode (PhotoMode.cpp): the freecam taken off F9, with the match paused or slowed under it, a
// panel of sliders for the lens, the focus and the picture, and its key bar.  The console's and -freecam's
// flights are not photo mode and draw nothing, so their pictures stay clean.
// Client only: it paces the wall clock and dresses the picture, and nothing in the logic reads it.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#pragma once

#ifndef PHOTOMODE_H
#define PHOTOMODE_H

#include "Lib/BaseType.h"

/// what the panel's sliders hold
enum PhotoSetting
{
	PHOTO_TIME_OF_DAY,		///< 0 the match's own light, then quarters of an hour from midnight to midnight
	PHOTO_FIELD_OF_VIEW,	///< degrees across, the freecam's own
	PHOTO_ROLL,						///< degrees, the freecam's own
	PHOTO_FLIGHT_SPEED,		///< -100 to 100, an eighth to eight times the plain speed
	PHOTO_BLUR,						///< percent, 50 the Depth of Field option's own
	PHOTO_DISTANCE,				///< 0 finds the focus by itself, then near to far
	PHOTO_EXPOSURE,				///< -100 to 100, as contrast, colour and warmth
	PHOTO_CONTRAST,
	PHOTO_COLOUR,
	PHOTO_WARMTH,
	PHOTO_GLOW,						///< percent, on the Glow option's scale
	PHOTO_DETAIL,					///< percent of the lighting style's local contrast
	PHOTO_SHARPNESS,			///< percent, on the Sharpening option's scale
	PHOTO_SUN_SHAFTS,			///< percent of what the Sun Shafts option draws
	PHOTO_VIGNETTE,				///< percent
	PHOTO_GRAIN,					///< percent
	PHOTO_SETTING_COUNT
};

/// a single-player match or a replay; never a network game or a rated match against the computer
Bool PhotoMode_mayOpen( void );
/// starts the photo mode on a freecam that has just taken off, and stops the match
void PhotoMode_begin( void );
/// gives the match's pace, its pause and the pointer back; the caller lands the freecam
void PhotoMode_end( void );
Bool PhotoMode_isOn( void );

/// a key of the photo mode's own: TRUE when it was one, FALSE for the flight's keys
Bool PhotoMode_handleKey( UnsignedByte key, UnsignedShort keyState );
/// the left button went down there: a control of the panel, or the thing to focus on
void PhotoMode_handleClick( const ICoord2D &at, Bool doubled );

/// once a client pass, outside the draw: the slider being dragged, a frame step that has run
void PhotoMode_update( void );
void PhotoMode_draw( void );

/// whether the mouse turns the camera now, or the pointer is out over the panel
Bool PhotoMode_looksWithMouse( void );
/// what the freecam's speed is multiplied by
Real PhotoMode_flightSpeed( void );

/// a slider's value, for the renderer's options while PhotoMode_isOn
Int PhotoMode_get( PhotoSetting setting );
/// how sepia the chosen style is, 0 to 1
Real PhotoMode_sepia( void );
/// the eye distance in focus, 0 to find the screen's centre's
Real PhotoMode_focusDistance( void );

#endif // PHOTOMODE_H
