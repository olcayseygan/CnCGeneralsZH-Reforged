// The player's photo mode (PhotoMode.h).  The panel is one list of controls, laid out afresh for the draw and
// for each click, so what is drawn and what answers the mouse cannot part.  Numbers are pixels at 1080.
//
// Time: a pause is GameLogic's own, and slow motion is the engine's tick rate, wall pacing only, so the logic
// and its CRC are the same as at any speed.  A network game and a rated match against the computer keep their
// clock, and there the TIME section has the time of day alone: that is the picture's (DayNight_holdPhotoLight).
//
// The picture's values reach the renderer through W3DShaderManager, which asks for them every frame in place
// of the player's options; the options themselves are never written.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/PhotoMode.h"

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/UIStyle.h"
#include "GameClient/View.h"
#include "GameLogic/DayNightCycle.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "Lib/Clock.h"

#include <math.h>
#include <vector>

namespace
{

//-------------------------------------------------------------------------------------------------
// What the panel offers
//-------------------------------------------------------------------------------------------------
struct Slider
{
	const char *label;
	Int lowest;
	Int highest;
	Bool centred;		///< nought is the middle, and the track fills from there
};

/// in PhotoSetting's order
const Slider SLIDERS[ PHOTO_SETTING_COUNT ] =
{
	{ "GUI:PhotoModeTimeOfDay",		0,		96,		FALSE },
	{ "GUI:PhotoModeFieldOfView",	10,		120,	FALSE },
	{ "GUI:PhotoModeRoll",				-90,	90,		TRUE },
	{ "GUI:PhotoModeFlightSpeed",	-100,	100,	TRUE },
	{ "GUI:PhotoModeBlur",				0,		100,	FALSE },
	{ "GUI:PhotoModeDistance",		0,		100,	FALSE },
	{ "GUI:PhotoModeExposure",		-100,	100,	TRUE },
	{ "GUI:PhotoModeContrast",		-100,	100,	TRUE },
	{ "GUI:PhotoModeColour",			-100,	100,	TRUE },
	{ "GUI:PhotoModeWarmth",			-100,	100,	TRUE },
	{ "GUI:PhotoModeGlow",				0,		100,	FALSE },
	{ "GUI:PhotoModeDetail",			0,		100,	FALSE },
	{ "GUI:PhotoModeSharpness",		0,		100,	FALSE },
	{ "GUI:PhotoModeSunShafts",		0,		200,	FALSE },
	{ "GUI:PhotoModeVignette",		0,		100,	FALSE },
	{ "GUI:PhotoModeGrain",				0,		100,	FALSE },
};

/// a style is a set of slider values and a sepia tone; swatch is its dark, middle and light on the button
struct Style
{
	const char *label;
	Int exposure, contrast, colour, warmth, vignette, grain;
	Real sepia;
	Color swatch[ 3 ];
};

const Style STYLES[] =
{
	{ "GUI:PhotoModeStyleNone", 0, 0, 0, 0, 0, 0, 0.0f,
		{ GameMakeColor( 90, 74, 48, 255 ), GameMakeColor( 138, 154, 90, 255 ), GameMakeColor( 200, 208, 216, 255 ) } },
	{ "GUI:PhotoModeStyleWarFilm", 0, 18, -35, 12, 45, 25, 0.0f,
		{ GameMakeColor( 42, 38, 32, 255 ), GameMakeColor( 138, 122, 85, 255 ), GameMakeColor( 232, 220, 192, 255 ) } },
	{ "GUI:PhotoModeStyleCold", 0, 12, -20, -45, 25, 0, 0.0f,
		{ GameMakeColor( 20, 29, 46, 255 ), GameMakeColor( 90, 120, 144, 255 ), GameMakeColor( 219, 232, 242, 255 ) } },
	{ "GUI:PhotoModeStyleDusk", -12, 15, 15, 60, 30, 0, 0.0f,
		{ GameMakeColor( 44, 20, 40, 255 ), GameMakeColor( 200, 84, 44, 255 ), GameMakeColor( 255, 208, 130, 255 ) } },
	{ "GUI:PhotoModeStyleBlackWhite", 0, 30, -100, 0, 35, 20, 0.0f,
		{ GameMakeColor( 18, 18, 18, 255 ), GameMakeColor( 128, 128, 128, 255 ), GameMakeColor( 238, 238, 238, 255 ) } },
	{ "GUI:PhotoModeStyleOldPhoto", 8, -10, -40, 0, 55, 40, 0.85f,
		{ GameMakeColor( 48, 30, 16, 255 ), GameMakeColor( 150, 110, 64, 255 ), GameMakeColor( 236, 216, 172, 255 ) } },
};
const Int STYLE_COUNT = (Int)ARRAY_SIZE( STYLES );

/// the paces the 1 to 4 keys and the panel's last four time buttons choose
const Real PACES[] = { 1.0f, 0.5f, 0.25f, 0.125f };
const WideChar *const PACE_LABELS[] = { u"1x", u"1/2", u"1/4", u"1/8" };
const Int PACE_COUNT = (Int)ARRAY_SIZE( PACES );
enum { TIME_PAUSE, TIME_STEP, TIME_FIRST_PACE, TIME_BUTTON_COUNT = TIME_FIRST_PACE + PACE_COUNT };

/// the key bar, left to right; what does not fit beside the panel is left off the end.  A "GUI:" name is
/// the string table's, anything else is the key's own name in every language.
struct KeyHint
{
	const char *key;
	const char *action;
};

const KeyHint LOOK_HINT = { "GUI:PhotoModeMouse", "GUI:PhotoModeLook" };
const KeyHint HELD_LOOK_HINT = { "GUI:PhotoModeRightMouse", "GUI:PhotoModeLook" };
const KeyHint TIME_HINTS[] =
{
	{ "Space", "GUI:PhotoModePause" },
	{ "1 2 3 4", "GUI:PhotoModeSpeed" },
};
const KeyHint HINTS[] =
{
	{ "F9", "GUI:PhotoModeBack" },
	{ "F12", "GUI:PhotoModePhoto" },
	{ "Tab", "GUI:PhotoModePanel" },
	{ "H", "GUI:PhotoModeHide" },
	{ "GUI:PhotoModeArrows", "GUI:PhotoModeFly" },
	{ "GUI:PhotoModeWheel", "GUI:PhotoModeLens" },
	{ "R F", "GUI:PhotoModeHeight" },
	{ "Q E", "GUI:PhotoModeRoll" },
	{ "Shift", "GUI:PhotoModeFaster" },
};

//-------------------------------------------------------------------------------------------------
// Sizes, at 1080
//-------------------------------------------------------------------------------------------------
enum
{
	EDGE_X = 32, PANEL_TOP = 28, BAR_FOOT = 28,
	PANEL_WIDTH = 404, PANEL_PAD = 24, PANEL_FOOT = 24, HEAD_HEIGHT = 66, TITLE_MIDDLE = 36,
	HEADING_HEIGHT = 42, HEADING_MIDDLE = 26,
	BUTTON_HEIGHT = 36, BUTTON_GAP = 8, FOOT_GAP = 14,
	ROW_HEIGHT = 29, TRACK_LEFT = 128, TRACK_RIGHT = 292, TRACK_HEIGHT = 4, HANDLE_WIDTH = 6, HANDLE_HEIGHT = 16,
	STYLES_ACROSS = 3, STYLE_HEIGHT = 56, SWATCH_INSET = 4, SWATCH_HEIGHT = 28, STYLE_LABEL_MIDDLE = 43,
	TEXT_SIZE = 16,
	BAR_HEIGHT = 44, BAR_PAD = 14, HINT_GAP = 20, CAP_PAD = 8, CAP_HEIGHT = 26, CAP_GAP = 7,
	ICON_HEIGHT = 12, ICON_BAR = 4,
	MARK_HALF = 32, MARK_ARM = 16
};
const Int GLASS_ALPHA = 189;
const UnsignedInt MARK_MILLISECONDS = 1200;

const Real NEAREST_FOCUS = 20.0f;					///< world units at the distance slider's first step
const Real FOCUS_SPAN = 150.0f;						///< the farthest over the nearest
const Real FLIGHT_SPEED_SPAN = 8.0f;
const Int OPTION_BLUR = 50;								///< the slider where the blur is the Depth of Field option's own
const Int REFORGED_DETAIL = 75;						///< the Reforged lighting style's clarity, W3DShaderManager's REFORGED_CLARITY
const Int FULL_SUN_SHAFTS = 100;

//-------------------------------------------------------------------------------------------------
// The state
//-------------------------------------------------------------------------------------------------
Bool s_on = FALSE;
Bool s_panelOpen = TRUE;
Bool s_hidden = FALSE;
Int s_values[ PHOTO_SETTING_COUNT ] = { 0 };		///< the lens's and the roll's live in the view
Int s_style = 0;
Int s_dragged = PHOTO_SETTING_COUNT;						///< the slider the button holds, PHOTO_SETTING_COUNT for none
Int s_startingFieldOfView = 0;

Bool s_ownsTime = FALSE;												///< this match may be paused and slowed
Bool s_wasPaused = FALSE;
Int s_pace = 0;
Int s_matchFramesPerSecond = 0;
Int s_setFramesPerSecond = 0;
Bool s_stepping = FALSE;												///< the match runs until it has left s_steppedFrom
UnsignedInt s_steppedFrom = 0;

Bool s_focused = FALSE;													///< a click chose what is in focus
DrawableID s_focusDrawable = INVALID_DRAWABLE_ID;
Coord3D s_focusPoint;
UnsignedInt s_focusedAt = 0;

std::vector< DisplayString * > s_strings;				///< kept from picture to picture, freed on landing
size_t s_stringsUsed = 0;

//-------------------------------------------------------------------------------------------------
Int px( Int at1080 ) { return UIStyle::px( (Real)at1080 ); }
Int rounded( Real value ) { return (Int)floorf( value + 0.5f ); }
Bool contains( const IRegion2D &box, const ICoord2D &at )
{
	return at.x >= box.lo.x && at.x < box.hi.x && at.y >= box.lo.y && at.y < box.hi.y;
}

//-------------------------------------------------------------------------------------------------
// The settings
//-------------------------------------------------------------------------------------------------
Int defaultOf( Int setting )
{
	switch( setting )
	{
		case PHOTO_FIELD_OF_VIEW:	return s_startingFieldOfView;
		case PHOTO_BLUR:					return TheGlobalData->m_depthOfField == DEPTH_OF_FIELD_OFF ? 0 : OPTION_BLUR;
		case PHOTO_GLOW:					return TheGlobalData->m_bloomIntensity;
		case PHOTO_DETAIL:				return TheGlobalData->m_lightingStyle == LIGHTING_STYLE_REFORGED ? REFORGED_DETAIL : 0;
		case PHOTO_SHARPNESS:			return TheGlobalData->m_sharpening;
		case PHOTO_SUN_SHAFTS:		return TheGlobalData->m_sunShafts > 0 ? FULL_SUN_SHAFTS : 0;
	}
	return 0;
}

void setValue( Int setting, Int value )
{
	const Int held = max( SLIDERS[ setting ].lowest, min( SLIDERS[ setting ].highest, value ) );
	if( setting == PHOTO_FIELD_OF_VIEW )
		TheTacticalView->setFreeCameraFov( held * PI / 180.0f );
	else if( setting == PHOTO_ROLL )
		TheTacticalView->setFreeCameraRoll( held * PI / 180.0f );
	else
		s_values[ setting ] = held;
	if( setting == PHOTO_DISTANCE )
		s_focused = FALSE;
}

void setStyle( Int style )
{
	const Style &chosen = STYLES[ style ];
	s_style = style;
	setValue( PHOTO_EXPOSURE, chosen.exposure );
	setValue( PHOTO_CONTRAST, chosen.contrast );
	setValue( PHOTO_COLOUR, chosen.colour );
	setValue( PHOTO_WARMTH, chosen.warmth );
	setValue( PHOTO_VIGNETTE, chosen.vignette );
	setValue( PHOTO_GRAIN, chosen.grain );
}

void resetAll( void )
{
	for( Int setting = 0; setting < PHOTO_SETTING_COUNT; ++setting )
		setValue( setting, defaultOf( setting ) );
	setStyle( 0 );
}

//-------------------------------------------------------------------------------------------------
// The time of day
//-------------------------------------------------------------------------------------------------
/// where an hour of the clock falls in the day and night cycle; between two of these the light runs evenly
struct CycleHour
{
	Real hour;
	Real cycleSeconds;
};

const Real HOURS_A_DAY = 24.0f;
const Real SUNRISE_HOUR = 6.0f;
const CycleHour CYCLE_HOURS[] =
{
	{ SUNRISE_HOUR,		0.0f },
	{ 18.0f,					(Real)DAYNIGHT_DAY_SECONDS },
	{ 19.5f,					(Real)( DAYNIGHT_DAY_SECONDS + DAYNIGHT_DUSK_SECONDS ) },
	{ 29.0f,					(Real)( DAYNIGHT_CYCLE_SECONDS - DAYNIGHT_DAWN_SECONDS ) },
	{ 30.0f,					(Real)DAYNIGHT_CYCLE_SECONDS },
};
const Int QUARTERS_AN_HOUR = 4;
const Int MINUTES_A_QUARTER = 15;

void applyTimeOfDay( void )
{
	const Int quarters = s_values[ PHOTO_TIME_OF_DAY ];
	if( quarters == 0 )
	{
		DayNight_releasePhotoLight();
		return;
	}
	Real hour = (Real)quarters / QUARTERS_AN_HOUR;
	if( hour < SUNRISE_HOUR )
		hour += HOURS_A_DAY;
	Int next = 1;
	while( hour > CYCLE_HOURS[ next ].hour )
		++next;
	const CycleHour &from = CYCLE_HOURS[ next - 1 ];
	const CycleHour &to = CYCLE_HOURS[ next ];
	DayNight_holdPhotoLight( from.cycleSeconds
		+ ( to.cycleSeconds - from.cycleSeconds ) * ( hour - from.hour ) / ( to.hour - from.hour ) );
}

UnicodeString valueText( Int setting )
{
	const Int value = PhotoMode_get( (PhotoSetting)setting );
	UnicodeString text;
	if( setting == PHOTO_TIME_OF_DAY && value == 0 )
		text = TheGameText->fetch( "GUI:PhotoModeAuto" );
	else if( setting == PHOTO_TIME_OF_DAY )
		text.format( u"%02d:%02d", value / QUARTERS_AN_HOUR % (Int)HOURS_A_DAY, value % QUARTERS_AN_HOUR * MINUTES_A_QUARTER );
	else if( setting == PHOTO_FIELD_OF_VIEW || setting == PHOTO_ROLL )
		text.format( u"%d\u00B0", value );
	else if( setting == PHOTO_FLIGHT_SPEED )
		text.format( u"%.1fx", PhotoMode_flightSpeed() );
	else if( setting == PHOTO_DISTANCE && !s_focused && value == 0 )
		text = TheGameText->fetch( "GUI:PhotoModeAuto" );
	else if( setting == PHOTO_DISTANCE )
		text.format( u"%d", rounded( PhotoMode_focusDistance() ) );
	else if( SLIDERS[ setting ].centred && value > 0 )
		text.format( u"+%d", value );
	else
		text.format( u"%d", value );
	return text;
}

//-------------------------------------------------------------------------------------------------
// Time
//-------------------------------------------------------------------------------------------------
void setPaused( Bool paused )
{
	TheGameLogic->setGamePaused( paused );
	// as the pause key does: a replay has no orders for the input lock to hold back
	if( paused && TheGameLogic->isInReplayGame() )
		TheInGameUI->setInputEnabled( TRUE );
}

void setPace( Int pace )
{
	s_pace = pace;
	s_setFramesPerSecond = max( 1, rounded( s_matchFramesPerSecond * PACES[ pace ] ) );
	TheGameEngine->setFramesPerSecondLimit( s_setFramesPerSecond );
}

void pressTime( Int button )
{
	if( !s_ownsTime )
		return;
	s_stepping = FALSE;
	if( button >= TIME_FIRST_PACE )
	{
		setPace( button - TIME_FIRST_PACE );
		setPaused( FALSE );
	}
	else if( button == TIME_PAUSE || !TheGameLogic->isGamePaused() )
	{
		setPaused( !TheGameLogic->isGamePaused() );
	}
	else
	{
		s_stepping = TRUE;
		s_steppedFrom = TheGameLogic->getFrame();
		setPaused( FALSE );
	}
}

//-------------------------------------------------------------------------------------------------
// The focus
//-------------------------------------------------------------------------------------------------
/// Classic Graphics runs no post chain, so it has no blur, glow, detail, sharpening or shafts to set
Bool hasPostChain( void )
{
	return TheDisplay->hasPhotoEffects() && !TheGlobalData->m_classicGraphics;
}

void followFocus( void )
{
	const Drawable *drawable = s_focusDrawable == INVALID_DRAWABLE_ID ? NULL : TheGameClient->findDrawableByID( s_focusDrawable );
	if( drawable == NULL )
		return;
	s_focusPoint = *drawable->getPosition();
	s_focusPoint.z += drawable->getDrawableGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
}

void focusAt( const ICoord2D &at )
{
	if( !hasPostChain() )
		return;
	const Drawable *picked = TheTacticalView->pickDrawable( &at, FALSE, (PickType)PICK_TYPE_ALL_DRAWABLES );
	if( picked != NULL )
		s_focusDrawable = picked->getID();
	else if( TheTacticalView->screenToTerrain( &at, &s_focusPoint ) )
		s_focusDrawable = INVALID_DRAWABLE_ID;
	else
		return;

	setValue( PHOTO_DISTANCE, 0 );
	s_focused = TRUE;
	s_focusedAt = Clock_Milliseconds();
	followFocus();
	if( s_values[ PHOTO_BLUR ] == 0 )
		setValue( PHOTO_BLUR, OPTION_BLUR );
}

//-------------------------------------------------------------------------------------------------
// The panel's layout
//-------------------------------------------------------------------------------------------------
enum ControlKind { CONTROL_HEADING, CONTROL_TIME, CONTROL_SLIDER, CONTROL_STYLE, CONTROL_RESET, CONTROL_PHOTO };

struct Control
{
	ControlKind kind;
	Int index;						///< the time button, the PhotoSetting or the style
	const char *label;
	IRegion2D box;
};

class PanelLayout
{
public:
	PanelLayout()
	{
		m_panel.lo.x = (Int)TheDisplay->getWidth() - px( EDGE_X ) - px( PANEL_WIDTH );
		m_panel.lo.y = px( PANEL_TOP );
		m_panel.hi.x = m_panel.lo.x + px( PANEL_WIDTH );
		m_y = HEAD_HEIGHT;

		heading( "GUI:PhotoModeTime" );
		if( s_ownsTime )
		{
			for( Int button = 0; button < TIME_BUTTON_COUNT; ++button )
				cell( CONTROL_TIME, button, NULL, button, TIME_BUTTON_COUNT, BUTTON_HEIGHT );
			m_y += BUTTON_HEIGHT + BUTTON_GAP;
		}
		sliders( PHOTO_TIME_OF_DAY, PHOTO_TIME_OF_DAY );
		heading( "GUI:PhotoModeCamera" );
		sliders( PHOTO_FIELD_OF_VIEW, PHOTO_FLIGHT_SPEED );

		const Bool chain = hasPostChain();
		if( chain )
		{
			heading( "GUI:PhotoModeFocus" );
			sliders( PHOTO_BLUR, PHOTO_DISTANCE );
		}
		if( TheDisplay->hasPhotoEffects() )
		{
			heading( "GUI:PhotoModeStyle" );
			for( Int style = 0; style < STYLE_COUNT; ++style )
			{
				if( style > 0 && style % STYLES_ACROSS == 0 )
					m_y += STYLE_HEIGHT + BUTTON_GAP;
				cell( CONTROL_STYLE, style, STYLES[ style ].label, style % STYLES_ACROSS, STYLES_ACROSS, STYLE_HEIGHT );
			}
			m_y += STYLE_HEIGHT;
			heading( "GUI:PhotoModePicture" );
			sliders( PHOTO_EXPOSURE, PHOTO_WARMTH );
			if( chain )
				sliders( PHOTO_GLOW, PHOTO_SUN_SHAFTS );
			sliders( PHOTO_VIGNETTE, PHOTO_GRAIN );
		}

		m_y += FOOT_GAP;
		cell( CONTROL_RESET, 0, "GUI:PhotoModeReset", 0, 2, BUTTON_HEIGHT );
		cell( CONTROL_PHOTO, 0, "GUI:PhotoModePhoto", 1, 2, BUTTON_HEIGHT );
		m_panel.hi.y = m_panel.lo.y + px( m_y + BUTTON_HEIGHT + PANEL_FOOT );
	}

	const IRegion2D &panel( void ) const { return m_panel; }
	const std::vector< Control > &controls( void ) const { return m_controls; }

private:
	/// adds a control m_y down the panel, left and right given inside its padding
	void add( ControlKind kind, Int index, const char *label, Real left, Real right, Int height )
	{
		Control control;
		control.kind = kind;
		control.index = index;
		control.label = label;
		control.box.lo.x = m_panel.lo.x + UIStyle::px( PANEL_PAD + left );
		control.box.hi.x = m_panel.lo.x + UIStyle::px( PANEL_PAD + right );
		control.box.lo.y = m_panel.lo.y + px( m_y );
		control.box.hi.y = m_panel.lo.y + px( m_y + height );
		m_controls.push_back( control );
	}

	/// one of count equal boxes across the panel
	void cell( ControlKind kind, Int index, const char *label, Int column, Int count, Int height )
	{
		const Real step = (Real)( INNER_WIDTH + BUTTON_GAP ) / count;
		add( kind, index, label, column * step, ( column + 1 ) * step - BUTTON_GAP, height );
	}

	void heading( const char *label )
	{
		add( CONTROL_HEADING, 0, label, 0.0f, INNER_WIDTH, HEADING_HEIGHT );
		m_y += HEADING_HEIGHT;
	}

	void sliders( Int first, Int last )
	{
		for( Int setting = first; setting <= last; ++setting )
		{
			add( CONTROL_SLIDER, setting, SLIDERS[ setting ].label, 0.0f, INNER_WIDTH, ROW_HEIGHT );
			m_y += ROW_HEIGHT;
		}
	}

	enum { INNER_WIDTH = PANEL_WIDTH - 2 * PANEL_PAD };
	IRegion2D m_panel;
	std::vector< Control > m_controls;
	Int m_y;
};

Bool panelShows( void ) { return s_panelOpen && !s_hidden; }

/// the setting's value under x, the row's track running from its lowest to its highest
void dragTo( Int setting, Int x )
{
	const Int trackLeft = (Int)TheDisplay->getWidth() - px( EDGE_X ) - px( PANEL_WIDTH ) + px( PANEL_PAD + TRACK_LEFT );
	const Real along = (Real)( x - trackLeft ) / px( TRACK_RIGHT - TRACK_LEFT );
	const Slider &slider = SLIDERS[ setting ];
	setValue( setting, slider.lowest + rounded( along * ( slider.highest - slider.lowest ) ) );
}

//-------------------------------------------------------------------------------------------------
// Drawing
//-------------------------------------------------------------------------------------------------
UnicodeString textOf( const char *name )
{
	if( strncmp( name, "GUI:", 4 ) == 0 )
		return TheGameText->fetch( name );
	UnicodeString text;
	text.translate( AsciiString( name ) );
	return text;
}

DisplayString *kept( const UnicodeString &text, GameFont *font )
{
	if( s_stringsUsed == s_strings.size() )
		s_strings.push_back( TheDisplayStringManager->newDisplayString() );
	DisplayString *string = s_strings[ s_stringsUsed++ ];
	if( string->getFont() != font )
		string->setFont( font );
	if( string->getText().compare( text ) != 0 )
		string->setText( text );
	return string;
}

enum Align { ALIGN_LEFT, ALIGN_CENTRE, ALIGN_RIGHT };

/// as drawn: DisplayString::getWidth leaves out what the drawn letters stand over by
ICoord2D sizeOf( DisplayString *string )
{
	ICoord2D size;
	string->getSize( &size.x, &size.y );
	return size;
}

void drawText( const UnicodeString &text, GameFont *font, Int x, Int middle, Color color, Align align )
{
	DisplayString *string = kept( text, font );
	const ICoord2D size = sizeOf( string );
	const Int left = align == ALIGN_LEFT ? x : align == ALIGN_CENTRE ? x - size.x / 2 : x - size.x;
	string->draw( left, middle - size.y / 2, color, UIStyle::SHADOW );
}

void fillBox( const IRegion2D &box, Color color )
{
	TheDisplay->drawFillRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, color );
}

void outlineBox( const IRegion2D &box, Color color )
{
	TheDisplay->drawOpenRect( box.lo.x, box.lo.y, box.hi.x - box.lo.x, box.hi.y - box.lo.y, 1.0f, color );
}

/// a button's edge: lit green while chosen, cyan under the pointer
Color drawChoice( const IRegion2D &box, Bool chosen, Bool hovered )
{
	fillBox( box, UIStyle::CARD );
	if( chosen )
		UIStyle::litEdge( box, UIStyle::ACTIVE );
	else
		outlineBox( box, hovered ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	return chosen ? UIStyle::ACTIVE : UIStyle::INK;
}

void drawTimeButton( const Control &control, Bool hovered )
{
	const Bool stopped = TheGameLogic->isGamePaused() || s_stepping;
	const Bool chosen = control.index == ( stopped ? TIME_PAUSE : TIME_FIRST_PACE + s_pace );
	const Color color = drawChoice( control.box, chosen, hovered );
	const Int centre = ( control.box.lo.x + control.box.hi.x ) / 2;
	const Int middle = ( control.box.lo.y + control.box.hi.y ) / 2;
	if( control.index >= TIME_FIRST_PACE )
	{
		drawText( UnicodeString( PACE_LABELS[ control.index - TIME_FIRST_PACE ] ), UIStyle::menuFont( TEXT_SIZE, TRUE ), centre, middle, color, ALIGN_CENTRE );
		return;
	}

	const Int height = px( ICON_HEIGHT );
	const Int bar = px( ICON_BAR );
	const Int top = middle - height / 2;
	if( control.index == TIME_PAUSE )
	{
		TheDisplay->drawFillRect( centre - bar - bar / 2, top, bar, height, color );
		TheDisplay->drawFillRect( centre + bar - bar / 2, top, bar, height, color );
		return;
	}
	// a play arrow against a bar, a column of pixels at a time
	const Int arrow = height * 3 / 4;
	const Int left = centre - ( arrow + bar ) / 2;
	for( Int column = 0; column < arrow; ++column )
	{
		const Int tall = max( 1, height * ( arrow - column ) / arrow );
		TheDisplay->drawFillRect( left + column, middle - tall / 2, 1, tall, color );
	}
	TheDisplay->drawFillRect( left + arrow, top, bar, height, color );
}

void drawSlider( const Control &control, Bool hovered )
{
	const Slider &slider = SLIDERS[ control.index ];
	const IRegion2D &row = control.box;
	const Int middle = ( row.lo.y + row.hi.y ) / 2;
	const Int left = row.lo.x + px( TRACK_LEFT );
	const Int width = px( TRACK_RIGHT - TRACK_LEFT );
	const Real along = (Real)( PhotoMode_get( (PhotoSetting)control.index ) - slider.lowest ) / ( slider.highest - slider.lowest );
	const Int handle = left + rounded( width * max( 0.0f, min( 1.0f, along ) ) );
	const Int from = slider.centred ? left + width / 2 : left;
	const Int thick = px( TRACK_HEIGHT );
	const Bool lit = hovered || control.index == s_dragged;

	GameFont *font = UIStyle::menuFont( TEXT_SIZE );
	drawText( UIStyle::fitText( TheGameText->fetch( control.label ), font, px( TRACK_LEFT - BUTTON_GAP ) ), font, row.lo.x, middle,
		UIStyle::INK, ALIGN_LEFT );
	TheDisplay->drawFillRect( left, middle - thick / 2, width, thick, UIStyle::GRID );
	TheDisplay->drawFillRect( min( from, handle ), middle - thick / 2, abs( handle - from ), thick, UIStyle::EDGE );
	TheDisplay->drawFillRect( handle - px( HANDLE_WIDTH ) / 2, middle - px( HANDLE_HEIGHT ) / 2, px( HANDLE_WIDTH ), px( HANDLE_HEIGHT ),
		lit ? UIStyle::INK : UIStyle::EDGE_LIT );
	drawText( valueText( control.index ), font, row.hi.x, middle, UIStyle::INK, ALIGN_RIGHT );
}

void drawStyle( const Control &control, Bool hovered )
{
	const Bool chosen = control.index == s_style;
	const IRegion2D &box = control.box;
	drawChoice( box, chosen, hovered );

	const Color *swatch = STYLES[ control.index ].swatch;
	const Int inset = px( SWATCH_INSET );
	const Int centre = ( box.lo.x + box.hi.x ) / 2;
	const Int middle = box.lo.y + inset + px( SWATCH_HEIGHT ) / 2;
	TheDisplay->drawLine( box.lo.x + inset, middle, centre, middle, (Real)px( SWATCH_HEIGHT ), swatch[ 0 ], swatch[ 1 ] );
	TheDisplay->drawLine( centre, middle, box.hi.x - inset, middle, (Real)px( SWATCH_HEIGHT ), swatch[ 1 ], swatch[ 2 ] );

	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL );
	drawText( UIStyle::fitText( TheGameText->fetch( control.label ), font, box.hi.x - box.lo.x - 2 * inset ), font, centre,
		box.lo.y + px( STYLE_LABEL_MIDDLE ), chosen ? UIStyle::ACTIVE : UIStyle::INK, ALIGN_CENTRE );
}

void drawControl( const Control &control, Bool hovered )
{
	const IRegion2D &box = control.box;
	switch( control.kind )
	{
		case CONTROL_HEADING:
		{
			GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
			UIStyle::drawTracked( UIStyle::capitals( TheGameText->fetch( control.label ) ), font, box.lo.x,
				box.lo.y + px( HEADING_MIDDLE ) - font->height / 2, UIStyle::ACTIVE, UIStyle::MENU_LABEL_TRACKING );
			break;
		}
		case CONTROL_TIME:
			drawTimeButton( control, hovered );
			break;
		case CONTROL_SLIDER:
			drawSlider( control, hovered );
			break;
		case CONTROL_STYLE:
			drawStyle( control, hovered );
			break;
		case CONTROL_RESET:
		case CONTROL_PHOTO:
		{
			GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE );
			const UnicodeString label = UIStyle::fitCapitals( control.label, font, box.hi.x - box.lo.x - 2 * px( CAP_PAD ) );
			UIStyle::menuKey( box, kept( label, font ), hovered ? UIStyle::KEY_HOVER : UIStyle::KEY_NORMAL, control.kind == CONTROL_PHOTO );
			break;
		}
	}
}

void drawPanel( void )
{
	const PanelLayout layout;
	const IRegion2D &panel = layout.panel();
	UIStyle::glass( panel, GLASS_ALPHA );
	UIStyle::litEdge( panel, UIStyle::EDGE );
	drawText( TheGameText->fetch( "GUI:PhotoMode" ), UIStyle::menuFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE ), panel.lo.x + px( PANEL_PAD ),
		panel.lo.y + px( TITLE_MIDDLE ), UIStyle::INK, ALIGN_LEFT );
	UIStyle::litLine( panel.lo.x, panel.lo.y + px( HEAD_HEIGHT ), panel.hi.x - panel.lo.x, 1, UIStyle::FRAME );

	const ICoord2D pointer = TheMouse->getMouseStatus()->pos;
	const Bool pointing = !PhotoMode_looksWithMouse() && s_dragged == PHOTO_SETTING_COUNT;
	for( size_t each = 0; each < layout.controls().size(); ++each )
	{
		const Control &control = layout.controls()[ each ];
		drawControl( control, pointing && contains( control.box, pointer ) );
	}
}

void drawKeyBar( void )
{
	std::vector< KeyHint > hints( HINTS, HINTS + ARRAY_SIZE( HINTS ) );
	const size_t WAYS_OUT = 4;		// F9, F12, Tab and H stay in front of everything that may be left off
	hints.insert( hints.begin() + WAYS_OUT, panelShows() ? HELD_LOOK_HINT : LOOK_HINT );
	if( s_ownsTime )
		hints.insert( hints.begin() + WAYS_OUT, TIME_HINTS, TIME_HINTS + ARRAY_SIZE( TIME_HINTS ) );

	const Int left = px( EDGE_X );
	const Int right = (Int)TheDisplay->getWidth() - px( EDGE_X ) - ( panelShows() ? px( PANEL_WIDTH ) + px( EDGE_X ) : 0 );
	GameFont *keyFont = UIStyle::menuFont( TEXT_SIZE, TRUE );
	GameFont *actionFont = UIStyle::menuFont( TEXT_SIZE );
	std::vector< DisplayString * > strings;
	Int width = 2 * px( BAR_PAD ) - px( HINT_GAP );
	for( size_t each = 0; each < hints.size(); ++each )
	{
		DisplayString *key = kept( textOf( hints[ each ].key ), keyFont );
		DisplayString *action = kept( textOf( hints[ each ].action ), actionFont );
		const Int hintWidth = px( HINT_GAP ) + sizeOf( key ).x + 2 * px( CAP_PAD ) + px( CAP_GAP ) + sizeOf( action ).x;
		if( left + width + hintWidth > right )
			break;
		width += hintWidth;
		strings.push_back( key );
		strings.push_back( action );
	}

	IRegion2D bar;
	bar.lo.x = left;
	bar.hi.x = left + width;
	bar.hi.y = (Int)TheDisplay->getHeight() - px( BAR_FOOT );
	bar.lo.y = bar.hi.y - px( BAR_HEIGHT );
	UIStyle::glass( bar, GLASS_ALPHA );
	outlineBox( bar, UIStyle::FRAME );

	const Int middle = ( bar.lo.y + bar.hi.y ) / 2;
	Int x = left + px( BAR_PAD );
	for( size_t each = 0; each < strings.size(); each += 2 )
	{
		DisplayString *key = strings[ each ];
		DisplayString *action = strings[ each + 1 ];
		const ICoord2D keySize = sizeOf( key );
		const Int top = middle - keySize.y / 2;
		const Int capWidth = keySize.x + 2 * px( CAP_PAD );
		TheDisplay->drawOpenRect( x, middle - px( CAP_HEIGHT ) / 2, capWidth, px( CAP_HEIGHT ), 1.0f, UIStyle::EDGE );
		key->draw( x + px( CAP_PAD ), top, UIStyle::INK, UIStyle::SHADOW );
		x += capWidth + px( CAP_GAP );
		action->draw( x, top, UIStyle::INK, UIStyle::SHADOW );
		x += sizeOf( action ).x + px( HINT_GAP );
	}
}

/// four corners round what a click has just put in focus
void drawFocusMark( void )
{
	ICoord2D at;
	if( !s_focused || Clock_Milliseconds() - s_focusedAt > MARK_MILLISECONDS || !TheTacticalView->worldToScreen( &s_focusPoint, &at ) )
		return;
	const Int half = px( MARK_HALF );
	const Int arm = px( MARK_ARM );
	for( Int corner = 0; corner < 4; ++corner )
	{
		const Bool atRight = ( corner & 1 ) != 0;
		const Bool atFoot = ( corner & 2 ) != 0;
		const Int x = atRight ? at.x + half : at.x - half;
		const Int y = atFoot ? at.y + half : at.y - half;
		UIStyle::litLine( atRight ? x - arm : x, y, arm, 1, UIStyle::EDGE_LIT );
		UIStyle::litLine( x, atFoot ? y - arm : y, 1, arm, UIStyle::EDGE_LIT );
	}
}

}	// namespace

//-------------------------------------------------------------------------------------------------
Bool PhotoMode_isOn( void )
{
	return s_on && TheTacticalView != NULL && TheTacticalView->isFreeCamera();
}

void PhotoMode_begin( void )
{
	s_on = TRUE;
	s_hidden = FALSE;
	s_focused = FALSE;
	s_focusDrawable = INVALID_DRAWABLE_ID;
	s_dragged = PHOTO_SETTING_COUNT;
	s_startingFieldOfView = rounded( TheTacticalView->getFreeCameraFov() * 180.0f / PI );
	setValue( PHOTO_TIME_OF_DAY, defaultOf( PHOTO_TIME_OF_DAY ) );
	// the style and its values are kept from flight to flight; what an option sets starts from the option
	for( Int setting = PHOTO_BLUR; setting <= PHOTO_DISTANCE; ++setting )
		setValue( setting, defaultOf( setting ) );
	for( Int setting = PHOTO_GLOW; setting <= PHOTO_SUN_SHAFTS; ++setting )
		setValue( setting, defaultOf( setting ) );

	s_ownsTime = TheNetwork == NULL && !TheGameLogic->isInMultiplayerGame()
		&& ( TheGameLogic->isInReplayGame() || !OnlineIsAIMatchLive() );
	s_wasPaused = TheGameLogic->isGamePaused();
	s_stepping = FALSE;
	s_pace = 0;
	s_matchFramesPerSecond = s_setFramesPerSecond = TheGameEngine->getFramesPerSecondLimit();
	if( s_ownsTime && !s_wasPaused )
		setPaused( TRUE );
}

void PhotoMode_end( void )
{
	if( !s_on )
		return;
	s_on = FALSE;
	DayNight_releasePhotoLight();
	if( s_ownsTime )
	{
		// a pace somebody else has set since is theirs
		if( TheGameEngine->getFramesPerSecondLimit() == s_setFramesPerSecond )
			TheGameEngine->setFramesPerSecondLimit( s_matchFramesPerSecond );
		if( !s_wasPaused || TheGameLogic->isInGame() )
			setPaused( s_wasPaused );
	}
	for( size_t each = 0; each < s_strings.size(); ++each )
		TheDisplayStringManager->freeDisplayString( s_strings[ each ] );
	s_strings.clear();
}

//-------------------------------------------------------------------------------------------------
Bool PhotoMode_handleKey( UnsignedByte key, UnsignedShort keyState )
{
	const Bool pressed = BitTest( keyState, KEY_STATE_DOWN ) && !BitTest( keyState, KEY_STATE_AUTOREPEAT );
	switch( key )
	{
		case KEY_TAB:
			if( pressed )
			{
				s_panelOpen = !panelShows();
				s_hidden = FALSE;
			}
			return TRUE;

		case KEY_H:
			if( pressed )
				s_hidden = !s_hidden;
			return TRUE;

		case KEY_SPACE:
			if( pressed )
				pressTime( TIME_PAUSE );
			return TRUE;

		case KEY_N:
			if( pressed )
				pressTime( TIME_STEP );
			return TRUE;

		case KEY_1: case KEY_2: case KEY_3: case KEY_4:
			if( pressed )
				pressTime( TIME_FIRST_PACE + key - KEY_1 );
			return TRUE;

		case KEY_F12:
			if( pressed )
				TheDisplay->takeScreenShot();
			return TRUE;
	}
	return FALSE;
}

void PhotoMode_handleClick( const ICoord2D &at, Bool doubled )
{
	if( PhotoMode_looksWithMouse() )
	{
		ICoord2D centre;
		centre.x = (Int)TheDisplay->getWidth() / 2;
		centre.y = (Int)TheDisplay->getHeight() / 2;
		focusAt( centre );
		return;
	}

	const PanelLayout layout;
	if( !contains( layout.panel(), at ) )
	{
		focusAt( at );
		return;
	}
	for( size_t each = 0; each < layout.controls().size(); ++each )
	{
		const Control &control = layout.controls()[ each ];
		if( !contains( control.box, at ) )
			continue;
		switch( control.kind )
		{
			case CONTROL_HEADING:
				break;
			case CONTROL_TIME:
				pressTime( control.index );
				break;
			case CONTROL_SLIDER:
				if( doubled )
					setValue( control.index, defaultOf( control.index ) );
				else
				{
					dragTo( control.index, at.x );
					s_dragged = control.index;
				}
				break;
			case CONTROL_STYLE:
				setStyle( control.index );
				break;
			case CONTROL_RESET:
				resetAll();
				break;
			case CONTROL_PHOTO:
				TheDisplay->takeScreenShot();
				break;
		}
		return;
	}
}

//-------------------------------------------------------------------------------------------------
void PhotoMode_update( void )
{
	if( !s_on )
		return;
	if( !PhotoMode_isOn() )
	{
		PhotoMode_end();		// the match ended under the flight, and the view landed by itself
		return;
	}
	if( s_stepping && TheGameLogic->getFrame() != s_steppedFrom )
	{
		s_stepping = FALSE;
		setPaused( TRUE );
	}
	if( s_dragged != PHOTO_SETTING_COUNT )
	{
		const MouseIO *mouse = TheMouse->getMouseStatus();
		if( mouse->leftState == MBS_Up || PhotoMode_looksWithMouse() )
			s_dragged = PHOTO_SETTING_COUNT;
		else
			dragTo( s_dragged, mouse->pos.x );
	}
	applyTimeOfDay();
	followFocus();
}

void PhotoMode_draw( void )
{
	s_stringsUsed = 0;
	drawFocusMark();
	if( s_hidden )
		return;
	if( s_panelOpen )
		drawPanel();
	drawKeyBar();
}

//-------------------------------------------------------------------------------------------------
Bool PhotoMode_looksWithMouse( void )
{
	return !panelShows() || TheMouse->getMouseStatus()->rightState != MBS_Up;
}

Real PhotoMode_flightSpeed( void )
{
	return PhotoMode_isOn() ? powf( FLIGHT_SPEED_SPAN, s_values[ PHOTO_FLIGHT_SPEED ] / 100.0f ) : 1.0f;
}

Int PhotoMode_get( PhotoSetting setting )
{
	if( setting == PHOTO_FIELD_OF_VIEW )
		return rounded( TheTacticalView->getFreeCameraFov() * 180.0f / PI );
	if( setting == PHOTO_ROLL )
		return rounded( TheTacticalView->getFreeCameraRoll() * 180.0f / PI );
	return s_values[ setting ];
}

Real PhotoMode_sepia( void )
{
	return STYLES[ s_style ].sepia;
}

Real PhotoMode_focusDistance( void )
{
	if( s_values[ PHOTO_DISTANCE ] > 0 )
		return NEAREST_FOCUS * powf( FOCUS_SPAN, s_values[ PHOTO_DISTANCE ] / 100.0f );
	if( !s_focused )
		return 0.0f;
	Coord3D eye;
	Real heading, tilt;
	TheTacticalView->getFreeCameraPose( &eye, &heading, &tilt );
	const Real ahead = ( s_focusPoint.x - eye.x ) * cosf( tilt ) * cosf( heading )
		+ ( s_focusPoint.y - eye.y ) * cosf( tilt ) * sinf( heading ) + ( s_focusPoint.z - eye.z ) * sinf( tilt );
	return max( ahead, NEAREST_FOCUS );
}
