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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

#pragma once

// OptionsCatalog.h
//
// One table describing every scalar setting the player can change.
//
// EA spread a setting over five files: a GlobalData field, a default in GlobalData's constructor,
// a hand-written OptionPreferences::getXxx that parses one Options.ini key, a copy line in
// GameLODManager::setOptionPreferences, a widget in OptionsMenu.wnd, and three more places in
// OptionsMenu.cpp - the NameKey, the code that fills the widget on the way in and the code that
// reads it back on the way out.  Ten edits for one checkbox, and every one of them a chance to
// forget the fourth.  The FPSLimit key is what forgetting looks like: OptionsMenu.cpp still
// carries the commented-out write, so the checkbox exists and nothing persists.
//
// So the description of a setting lives here instead, one row per setting, and the four passes
// that used to be hand-written per setting are loops over this table: read Options.ini, write
// Options.ini, fill the menu, read the menu back.  Adding a setting is a row, a GlobalData field
// and whatever code actually reads that field.
//
// What is deliberately NOT here: resolution, the detail preset, the LAN and online IP combo boxes
// and the firewall entries.  None of them is a scalar with a range - picking a resolution rebuilds
// the shell, the detail preset writes eleven other settings - and forcing them through a generic
// table would mean a table row carrying a function that does something entirely unlike the others.
// They keep their bespoke code in OptionsMenu.cpp.

#ifndef __OPTIONSCATALOG_H_
#define __OPTIONSCATALOG_H_

#include "Lib/BaseType.h"

// UserPreferences, not OptionPreferences: the catalog only ever does map lookups, and taking the
// base class keeps it clear of OptionsMenu.cpp - which is where OptionPreferences' constructor
// lives, and which drags in the shell, the audio manager and GameSpy behind it.
class UserPreferences;
class AsciiString;

//-----------------------------------------------------------------------------
/** How a setting is stored in Options.ini and what kind of control shows it. */
enum OptionKind
{
	OPTION_BOOL,		///< "yes" / "no" in Options.ini, a check box in the menu
	OPTION_INT,			///< a decimal clamped to [lo,hi], a slider in the menu
	OPTION_ENUM,		///< a decimal in [0,hi], a combo box whose entries are labelKey with 0..hi appended
};

//-----------------------------------------------------------------------------
/** When a changed value actually reaches the player.
	*
	* The menu shows this: a setting the device has to be rebuilt for cannot pretend it took effect
	* the moment Accept was pressed, and one that is only read while the process starts up has to say
	* so or the player changes it, sees nothing happen and changes it back. */
enum OptionApply
{
	APPLY_LIVE,					///< whoever reads the GlobalData field reads it every frame; nothing else to do
	APPLY_DEVICE_RESET,	///< the D3D device has to be recreated before it shows
	APPLY_RESTART,			///< only read once, before the engine exists - see EarlyOptions.h
	APPLY_SHELL_REBUILD,	///< read as the menus are laid out: Accept builds the shell again, as a resolution change does
	APPLY_NEXT_MAP,			///< read when a drawable is made, so what already stands keeps the old value until the next map
};

//-----------------------------------------------------------------------------
/** One setting.
	*
	* `get` and `set` are the whole coupling to GlobalData.  A member pointer would be tidier but the
	* fields are a mix of Bool, Int and enum, and two one-line functions cost less than the cast that
	* would take. */
struct OptionDef
{
	const char*	iniKey;			///< the Options.ini key, and the name the tests match on
	const char*	widgetName;	///< "OptionsMenu.wnd:CheckXxx", or "" while the setting has no control
	const char*	labelKey;		///< CSF label; OPTION_ENUM appends "0".."N" to it for the combo entries
	OptionKind	kind;
	OptionApply	apply;
	Int					lo;					///< inclusive low bound; 0 for BOOL and ENUM
	Int					hi;					///< inclusive high bound; 1 for BOOL, the last index for ENUM
	Int					(*get)( void );				///< the live value out of TheGlobalData
	void				(*set)( Int value );	///< write it back into TheWritableGlobalData
};

//-----------------------------------------------------------------------------
// The table itself, and its length.  Terminated by a row whose iniKey is NULL as well, so a walk
// can use either.
extern const OptionDef TheOptionCatalog[];
extern const Int TheOptionCatalogCount;

/** The row with this Options.ini key, or NULL. */
extern const OptionDef *findOptionDef( const char *iniKey );

/** Clamp a raw value the way the row says. */
extern Int clampOptionValue( const OptionDef& def, Int value );

/** Typed text -> a value for this row, for the console's "set".  Stricter than reading Options.ini:
	* a bool takes yes/no, true/false, on/off, y/n, t/f or 1/0, a number has to be whole and inside
	* [lo,hi], and anything else is FALSE with `value` untouched rather than clamped or read as "no". */
extern Bool parseOptionText( const OptionDef& def, const char *text, Int *value );

/** A value as Options.ini stores it: "yes"/"no" for a bool, the clamped decimal otherwise. */
extern AsciiString formatOptionValue( const OptionDef& def, Int value );

//-----------------------------------------------------------------------------
// Multisampling is stored as an index rather than a sample count, because that is what a combo box
// hands back and because the counts are not a range: 3x and 5x do not exist.
enum { OPTION_MSAA_LEVEL_COUNT = 5 };

/** Samples per pixel for a stored MSAA level.  0 is off. */
extern unsigned msaaSamplesForLevel( Int level );

/** The level that asks for this many samples, rounding a number in between downwards. */
extern Int msaaLevelForSamples( unsigned samples );

//-----------------------------------------------------------------------------
// Glow (the Bloom key) is a strength in percent the renderer wants, and "Bloom = 60" is not a
// question a player can answer.  So Options.ini stores a level, the menu offers those levels by
// name, and the percentage each level stands for is in OptionsCatalog.cpp.  What glows is not a
// setting: fire, explosions, muzzle flashes and lasers do and the painted world does not, at every
// level (W3DShaderManager.cpp, glowTuning).
enum { BLOOM_LEVEL_COUNT = 5 };						///< off, low, medium, high, ultra

// Texture filtering is a mode too - bilinear, trilinear, anisotropic - and the combo box offers it
// by those names.  The number in Options.ini is the same 0..2 it was when the key had no control.
enum { TEXTURE_FILTER_MODE_COUNT = 3, TEXTURE_FILTER_ANISOTROPIC = 2 };

// The options screen shows the filter and its anisotropy as one list (menu package 8): Bilinear,
// Trilinear, Anisotropic 4x, 8x and 16x.  Options.ini keeps its two rows, TextureFilter and
// Anisotropy, so the list is a view: an entry read off the two, and the two set from an entry.
// Anisotropy 0 is the card's own choice, which a recent card makes 16x, and shows as 16x.
enum { TEXTURE_FILTERING_ENTRY_COUNT = 5 };
extern Int textureFilteringEntry( Int filter, Int anisotropy );
/// Bilinear and Trilinear leave the anisotropy as it is, so a picked anisotropic level survives a look at another filter.
extern void textureFilteringRows( Int entry, Int *filter, Int *anisotropy );

// Smoke is the -smoke switch's thickness offered as original, thick and very thick, and Off as level 3
// (GitHub #278), which the box lists first.  Options.ini stores the level, and a level never moves; the
// thickness each level stands for is in OptionsCatalog.cpp.
enum { SMOKE_LEVEL_COUNT = 4, SMOKE_LEVEL_OFF = 3 };

// Classic is the original surface; Modern is the SDL wave and optical surface.
enum { WATER_STYLE_COUNT = 2 };

// SDL Modern water reflection modes.
enum { WATER_REFLECTION_COUNT = 3 };

// The screen's one Reflections list: Off, then the three modes.  The rows stay two,
// WaterReflectionEnabled and WaterReflection; Off leaves the mode as it is.
enum { WATER_REFLECTIONS_ENTRY_COUNT = WATER_REFLECTION_COUNT + 1 };
extern Int waterReflectionsEntry( Int enabled, Int mode );
extern void waterReflectionsRows( Int entry, Int *enabled, Int *mode );

// SDL Modern water performance choices. Stored indices are independent of reflection mode.
enum { WATER_FFT_RESOLUTION_COUNT = 2 }; // Low (128), High (256)
enum { WATER_REFRACTION_QUALITY_COUNT = 3 }; // Full, Simple, Off
enum { WATER_REFLECTION_DETAIL_COUNT = 2 }; // Low/High planar resolution; SSR unchanged

/** SDL Modern water controls which must retain their preference when the device is unsupported. */
extern Bool isModernWaterOption( const OptionDef& def );

// Classic is the original hazard effect; Volumetric is the Linux toxin/radiation cloud.
enum { CLOUD_STYLE_COUNT = 2 };

// Shadow quality is the size of the sun's depth map, low, medium and high: 1024, 2048 and 4096
// texels a side (W3DVolumetricShadow.cpp, renderShadowMap).  Medium is the size the map always had.
// Ray Traced is the High map with the opaque scene's sun shadows traced one ray a pixel, what
// -rtShadows forces; only Direct3D 11 on Windows traces, so elsewhere the menu leaves it out and a
// stored Ray Traced draws High.
enum { SHADOW_QUALITY_HIGH = 2, SHADOW_QUALITY_RAY_TRACED = 3, SHADOW_QUALITY_COUNT = 4 };

// The sun shafts: off, Low (6 steps a ray) or High (12), half size either way (W3DShaderManager.cpp,
// pushSunShafts).  Strings: GUI:SunShafts, GUI:SunShafts0..2, TOOLTIP:SunShafts.
enum { SUN_SHAFTS_LEVEL_COUNT = 3 };

// Foliage Quality ("FoliageQuality"), five steps, each adding to the one under it: Low the ground's
// tufts, shrubs and stones (GlobalData m_groundFoliage), Medium the 3D grass in the tufts' place
// (m_enhancedGrass), High the lit treetops and leaf light (m_enhancedTrees, m_leafLightingMotion),
// Ultra the lush layer (m_lushFoliage).  Direct3D 11 only.  Strings: GUI:FoliageQuality,
// GUI:FoliageQuality0..4, TOOLTIP:FoliageQuality, OPTIONTIP:FoliageQuality.
enum
{
	FOLIAGE_QUALITY_OFF,
	FOLIAGE_QUALITY_LOW,
	FOLIAGE_QUALITY_MEDIUM,
	FOLIAGE_QUALITY_HIGH,
	FOLIAGE_QUALITY_ULTRA,
	FOLIAGE_QUALITY_COUNT
};

// What colours a health bar: 0 the health, green through red, 1 the owner's player colour.
enum { HEALTH_BAR_COLORS_COUNT = 2 };

// The in-game interface's layout ("HudLayout", GlobalData m_hudLayout): 0 Classic, today's bar along the
// bottom, the default.  1 was the Red Alert style sidebar, removed on 2026-12-12; a stored 1 reads as 0
// (OptionsCatalog.cpp, clampOptionValue) and the number stays free so 2 and 3 keep their meaning.
// HudLayoutForScreen (GameClient/Display.h) places it.  Strings: GUI:HudLayout, GUI:HudLayout0,
// TOOLTIP:HudLayout.
// The owner's two looks of the bottom bar (2026-11-20, TODO "HUD Design and Features" 5): 0, the code's
// HUD_LAYOUT_CLASSIC since it is the Classic bar's geometry, is shown as "Reforged", the bar with
// everything the fork added; 2 HUD_LAYOUT_RETAIL, shown as "Classic", stands on the same rectangles, so
// everything that places windows reads it as 0, and leaves off the command tabs and their socket, the
// production list, the hero cell, the squad list and its build tray,
// writes EA's own superweapon countdowns and stands the general's powers in one column up from the
// bottom.  A third, plain Reforged, came and went the same day; a stored value past the range reads as 0
// (OptionsCatalog.cpp, parseOptionValue).  GUI:HudLayout2.
// 3 HUD_LAYOUT_GRID, shown as "Key Grid" (the owner's of 2026-11-27): the Reforged bar's right half with
// a console of its own on the left, the commands in three staggered keyboard rows of six beside a radar
// box cut to the map's shape (GameClient/ControlBarKeyGrid.h).  Everything that places windows reads it
// as 0 first, then ControlBar::layoutKeyGrid moves the left half.  The plain layout held 3 only on
// 2026-11-20 between v4.2.0 and v4.3.0, never in a release, so a dev machine that picked it that
// afternoon is the only one that opens on Key Grid.  GUI:HudLayout3.
enum { HUD_LAYOUT_CLASSIC = 0, HUD_LAYOUT_REMOVED_SIDEBAR = 1, HUD_LAYOUT_RETAIL = 2, HUD_LAYOUT_GRID = 3, HUD_LAYOUT_COUNT = 4 };
/// A run with mods (GlobalData m_mods) plays HUD_LAYOUT_RETAIL, shown as Classic, whatever the row holds (the
/// owner's, 2026-12-21); the row keeps the player's pick for a run without them.  parseCommandLine calls this
/// once the mods are in, since Options.ini was read before them.
void OptionsCatalog_holdHudLayoutForMods( void );
/// the bottom bar's Buildings, Ground and Aircraft tabs and their painted socket: Reforged's alone
inline Bool hudLayoutHasCommandTabs( Int layout ) { return layout != HUD_LAYOUT_RETAIL && layout != HUD_LAYOUT_GRID; }

// How wide the in-game interface may spread ("HudWidth", GlobalData m_hudWidth), for every layout: 0 the
// whole screen, the default; 1 a centred 21:9 area, 2 a centred 16:9 one, so a player on a wider screen
// keeps the bar in front of him while the world still fills the screen.  21:9 is 43:18,
// a 3440x1440 panel's own shape, so no 21:9 screen loses a column to it.  HudAreaForScreen (Display.h).
// Strings: GUI:HudWidth, GUI:HudWidth0..2, TOOLTIP:HudWidth.
enum { HUD_WIDTH_FULL, HUD_WIDTH_21_9, HUD_WIDTH_16_9, HUD_WIDTH_COUNT };

// The phone's match controls ("TouchLayout", GlobalData m_touchLayout; kanban 1147, the owner's of
// 2026-12-11): 0 Android, the twin-thumb touch HUD (TouchControls.h), the default; 1 PC, the desktop's
// Reforged bar (HUD_LAYOUT_CLASSIC, held by forcePhoneOptions) with a finger as the mouse: a tap is a left
// click, a long press a right click, two fingers on the map pan and pinch.  The menus stay the phone's
// either way.  Asked once on a phone's first main menu while Options.ini has no line for it; shown on
// the Interface page under touch only.  Strings: GUI:TouchLayout, GUI:TouchLayout0..1, OPTIONTIP:TouchLayout.
enum { TOUCH_LAYOUT_ANDROID, TOUCH_LAYOUT_PC, TOUCH_LAYOUT_COUNT };

// The income beside the money on the command bar ("IncomeReadout", GlobalData m_incomeReadout): 0 none,
// the default, 1 "+40/s", 2 "+2400/min", over the last half minute (IncomeReadings, ScoreScreenLayout.h).
// Client only: it reads the score keeper's money earned and nothing reads it back.
// Strings: GUI:IncomeReadout, GUI:IncomeReadout0..2, GUI:IncomeReadoutSecond, GUI:IncomeReadoutMinute.
enum { INCOME_READOUT_OFF, INCOME_READOUT_PER_SECOND, INCOME_READOUT_PER_MINUTE, INCOME_READOUT_COUNT };

// The power targeting markers under the Reforged look ("TargetMarkers", GlobalData m_classicTargetMarkers):
// 0 the fork's ground markers, the default, 1 EA's circles with the marker sheet never loaded.
// Strings: GUI:TargetMarkers, GUI:TargetMarkers0..1.
enum { TARGET_MARKERS_REFORGED, TARGET_MARKERS_CLASSIC, TARGET_MARKERS_COUNT };

// The badge over a building that is building something ("ProductionBadge", GlobalData m_productionBadge):
// 0 Reforged, the default, on unless ClassicGraphics or the Classic layout is; 1 always; 2 off. Your own
// buildings, everyone's for an observer (Drawable::drawProductionBadge). Client only.
// Strings: GUI:ProductionBadge, GUI:ProductionBadge0..2.
enum { PRODUCTION_BADGE_REFORGED_BAR, PRODUCTION_BADGE_ALWAYS, PRODUCTION_BADGE_OFF, PRODUCTION_BADGE_COUNT };

// A vehicle transport's Evacuate button and key ("EvacuateOrder", GlobalData m_evacuateOrder): 0 asks for a
// spot and unloads there, the default, 1 unloads where the transport stands.  Alt does the other
// (ControlBar::evacuateSelection).  Client only: it picks which order is sent.
// Strings: GUI:EvacuateOrder, GUI:EvacuateOrder0..1.
enum { EVACUATE_ASKS_WHERE, EVACUATE_ON_THE_SPOT, EVACUATE_ORDER_COUNT };

// The keyboard scheme (GlobalData m_hotkeyScheme): 0 Classic, today's keys, the default.  The table is
// GameClient/HotkeyScheme.h.  It has no Options.ini key or control of its own: the layout picks it, and
// the Hotkeys page follows the HudLayout combo through it.  1 Key Grid, the Key Grid layout's with its
// Grid Keys box ticked ("GridKeys", GlobalData m_gridKeys): the eighteen places on their letters bare and
// the commands Classic had on them moved to U J M I, kept in HotkeysGrid.ini.  Key Grid with the box
// clear plays Classic's keys.  Both setters, HudLayout's and GridKeys', put the pair's scheme in force.
enum { HOTKEY_SCHEME_CLASSIC, HOTKEY_SCHEME_GRID, HOTKEY_SCHEME_COUNT };
inline Int hotkeySchemeFor( Int layout, Bool gridKeys )
{
	return layout == HUD_LAYOUT_GRID && gridKeys ? HOTKEY_SCHEME_GRID : HOTKEY_SCHEME_CLASSIC;
}

// The picture cap: off, 240, 180, 165, 144, 120 or 60 pictures a second, in that order in the combo
// box.  Options.ini stores the level, and a level never moves: 180 and 165 came later as levels 5 and 6.
// 30 is level 7, the phone's alone (docs/plans/ANDROID-TOUCH-MENUS.md): the desktop box lists the first
// seven levels and the phone's box 60 and 30 only.  Off the phone clampOptionValue reads a stored 7 as 60,
// the desktop box's last row, so a file a phone wrote opens on a row there and caps at 60.
enum { FRAME_RATE_LIMIT_60 = 4, FRAME_RATE_LIMIT_30 = 7, FRAME_RATE_LIMIT_COUNT = 8 };

/** Pictures a second for a stored FrameRateLimit level.  0 is no cap. */
extern Int frameRateLimitForLevel( Int level );

/** A catalog combo box's entry for a stored value and back: value minus lo, except FrameRateLimit,
	 whose box lists the rates fastest first while its levels keep the order they were added in,
	 Smoke, whose box lists Off first, and HudLayout, whose box skips the removed 1. */
extern Int optionEntryForValue( const OptionDef& def, Int value );
extern Int optionValueForEntry( const OptionDef& def, Int entry );

// The missions' game speed: 1.0x, 1.25x, 1.5x or 2.0x.  Options.ini stores the level, GlobalData the
// percent (m_missionGameSpeedPercent).
enum { MISSION_GAME_SPEED_COUNT = 4 };

//-----------------------------------------------------------------------------
// The Performance / Quality slider on the Graphics page.  One row per graphics setting the Graphics
// and Effects pages carry, holding what that setting's control shows at each step of the slider:
// step 0 is the fastest picture, the last step the best looking, and a setting that costs little
// frame time turns up at an earlier step than one that costs much.  The four detail presets are
// steps on it (TheGraphicsQualityAnchors), so GameLODManager::init takes the presets' values for the
// GameLOD.ini fields from here too.  A new graphics setting is one more row.
//
// Not in it: the resolution, the window, the monitor, VSync, gamma and ClassicGraphics, which are
// the screen and a choice of art rather than a price paid in frame time, the behind-buildings
// marker, which is there to read the battlefield, and trees, which GameLogic reads as a map loads.
// A setting the simulation reads stays out of the slider.
enum { GRAPHICS_QUALITY_STEPS = 11 };

struct GraphicsQualityRow
{
	const char	*control;		///< the control's name in OptionsMenu.wnd, without "OptionsMenu.wnd:"
	Real				costMs;			///< Direct3D 11 GPU milliseconds a frame the row's last step costs over its first, 0 under the noise
	Int					values[ GRAPHICS_QUALITY_STEPS ];	///< per step: a check box 0 or 1, a combo box its entry, a slider its position
};

extern const GraphicsQualityRow TheGraphicsQualityTable[];
extern const Int TheGraphicsQualityTableCount;

/** The slider's step for each detail preset, indexed by StaticGameLODLevel: Low, Medium, High, Ultra. */
extern const Int TheGraphicsQualityAnchors[];

/** The row for this control, or NULL. */
extern const GraphicsQualityRow *findGraphicsQualityRow( const char *control );

/** A row the fork added to the picture, as against one of EA's detail settings.  While Classic
	* Graphics is ticked the slider and the presets move only EA's, and unticking it fills these in. */
extern Bool graphicsQualityRowIsReforged( const GraphicsQualityRow &row );

//-----------------------------------------------------------------------------
// One page of the options screen laid out down its column (menu package 8): group heads and rows one
// under the other, a gap before every head but the first, Audio's faders taking what the rest leave.
// A head whose rows are all gone (not on this machine) goes with them.  When the page is taller than
// the body it scrolls, and an item that would cross the body's top or foot is not drawn.  Pure, so the
// test can hold it.
//-----------------------------------------------------------------------------
enum OptionsFlowKind { OPTIONS_FLOW_HEAD, OPTIONS_FLOW_ROW, OPTIONS_FLOW_FADER };

struct OptionsFlowItem
{
	Int		kind;			///< OptionsFlowKind
	Int		height;		///< a fader's is ignored: the faders share what is left
	Bool	shown;		///< a row on this machine; a head's is worked out
	Bool	beside;		///< a second column's: it stands right of the item before it, as tall as that, and takes no room of its own
	Int		top;			///< out: where it stands, or -1 when it is not drawn
	Int		drawnHeight;	///< out: a fader's height; the item's own otherwise
	Int		offset;		///< out: how far under the page's first item it stands, scrolled or not; scrolled by it, it leads the body
};

struct OptionsFlowMetrics
{
	Int top, bottom;					///< the body
	Int groupGap;
	Int faderMin;
	Bool headWithRow;					///< the phone's: a head whose first row is past the foot goes with it
	/// the phone's: on a page that scrolls, what is drawn stands from the body's top to its foot, the room
	/// the next item did not fit in shared out between the drawn items, so no void sits above the foot
	Bool spreadDrawn;
	OptionsFlowMetrics() : top( 0 ), bottom( 0 ), groupGap( 0 ), faderMin( 0 ), headWithRow( FALSE ), spreadDrawn( FALSE ) {}
};

struct OptionsFlowResult
{
	Int contentHeight;				///< every shown item, unscrolled
	Int maxScroll;						///< 0 when the page fits
	Int end;									///< the foot of what is drawn: the last item's, or the body's when it scrolls
};

extern OptionsFlowResult optionsFlow( OptionsFlowItem *items, Int count, const OptionsFlowMetrics &m, Int scroll );

//-----------------------------------------------------------------------------
// A search's tree in the desktop's rail: pages, their sections, the sections' settings, a line each.
// counts holds how many lines each depth adds.  The tree goes as deep as fits room at least lines tall,
// a depth that does not fit left out whole, and its lines are never taller than most.  Pure, for the test.
//-----------------------------------------------------------------------------
enum OptionsTreeDepth { OPTIONS_TREE_PAGES, OPTIONS_TREE_SECTIONS, OPTIONS_TREE_SETTINGS, OPTIONS_TREE_DEPTHS };

struct OptionsTreeFit
{
	Int depth;								///< OptionsTreeDepth, the deepest shown
	Int pitch;								///< a line's height
};

extern OptionsTreeFit optionsTreeFit( const Int counts[ OPTIONS_TREE_DEPTHS ], Int room, Int least, Int most );

//-----------------------------------------------------------------------------
// The phone's options screen (OptionsMenuClassicTouch.wnd, authored on the 1920 board) across a screen
// wider than that board: what stands left of the stretch keeps to the screen's left inset, what stands
// right of it to the right one, as on a 1920 wide screen with its 36 dp (84 px) insets, and the rows and
// the pane between stretch, so a wide phone shows no empty strip inside the panel.  The board's x to the
// screen's at this board scale; pure, for the test.
//-----------------------------------------------------------------------------
enum
{
	OPTIONS_TOUCH_EDGE_LEFT = 84,				///< a 1920 wide screen's left inset on the board
	OPTIONS_TOUCH_EDGE_RIGHT = 1836,			///< and its right one
	OPTIONS_TOUCH_STRETCH_LEFT = 412,			///< the rail's right and its air
	OPTIONS_TOUCH_STRETCH_RIGHT = 1808,		///< the pane's right
};

extern Int optionsTouchX( Int boardX, Real scale, Int screenWidth, Int insetLeft, Int insetRight );

/** Words in a line, each [lefts[i], rights[i]) where it wants to stand (centred on its notch), in order:
	* moved apart only as far as needed to keep air between neighbours and every one inside [lo, hi].
	* FALSE, with nothing moved, when they cannot all stand side by side there.  Pure, for the test; the
	* phone's quality track lays its LOW MEDIUM HIGH ULTRA with it. */
extern Bool optionsSpreadSpans( Int *lefts, Int *rights, Int count, Int lo, Int hi, Int air );

/** Options.ini -> TheWritableGlobalData, for every row.  A key that is absent leaves the field at
	* whatever GlobalData's constructor put there, which is off for everything the fork added: a detail
	* preset named in the file, or picked for a first run, sets only the GameLOD fields.  The rest of
	* its column reaches a row through the menu, which saves what it shows. */
extern void loadOptionsFromPreferences( UserPreferences& pref );

/** What this row holds with no line in Options.ini, the value a first run has.  The menu's Defaults. */
extern Int optionDefaultValue( const OptionDef& def );

/** One log line with every row's value as it stands, for a run's log to say which setup it drew. */
extern void logOptionCatalog( void );

/** TheGlobalData -> Options.ini, for every row.  The options menu's Accept writes only the rows the
	* player changed instead, so a value the command line or ClassicGraphics put in GlobalData for one
	* run does not end up on disk. */
extern void saveOptionsToPreferences( UserPreferences& pref );

//-----------------------------------------------------------------------------
// The phone (TheGlobalData->m_touchControls, docs/plans/ANDROID-TOUCH-MENUS.md, "Phone options").  A
// phone never draws the heavy looks and has no use for the desktop's screen, mouse and HUD rows: the
// options screen hides them, Accept leaves their lines in Options.ini alone, and forcePhoneOptions holds
// them off in memory after Options.ini, after every detail preset and after the command line, so a
// copied Options.ini or a switch cannot turn one on.  Nothing here reaches GameLogic: trees, the static
// detail level and the shadow volumes, which decide a campaign map's props, are left as they are.
enum
{
	PHONE_MAX_SHADOW_QUALITY = 1,						///< Medium, the 2048 map; High and Ray Traced are a desktop's
	PHONE_MAX_ANISOTROPY = 4,								///< anisotropic filtering at 4x at most
	PHONE_TEXTURE_FILTERING_ENTRY_COUNT = 3,	///< the filtering list stops at Anisotropic 4x
	PHONE_MAX_PARTICLE_COUNT = 1500,				///< the particle slider's ceiling, the High column's middle
	PHONE_GPU_PARTICLE_CAPACITY = 131072,		///< the GPU particle ring at the Low preset's size
};

// A weak phone (two fast cores or fewer, CpuClusters.h; GitHub #321's Redmi 14C with a Mali-G52) takes
// lower ceilings again, shown as the shorter lists its options screen offers.
enum
{
	WEAK_PHONE_MAX_SHADOW_QUALITY = 0,					///< Low, the 1024 map
	WEAK_PHONE_TEXTURE_FILTERING_ENTRY_COUNT = 2,	///< Bilinear and Trilinear, no anisotropic sampling
	WEAK_PHONE_MAX_PARTICLE_COUNT = 750,				///< half the phone's ceiling
};

/** This phone's ceilings: the weak tier's on a weak phone, the phone's elsewhere. */
extern Int phoneMaxShadowQuality( void );
extern Int phoneTextureFilteringEntryCount( void );
extern Int phoneMaxParticleCount( void );

/** A row the phone does not show and Accept does not write. */
extern Bool optionHiddenOnPhone( const OptionDef& def );

/** The phone's ceilings over TheWritableGlobalData; nothing unless TheGlobalData->m_touchControls. */
extern void forcePhoneOptions( void );

/** A quality slider column's value held to the phone's ceiling (particle cap, shadow quality,
	* anisotropy); every other row's value as it is. */
extern Int phoneGraphicsQualityValue( const GraphicsQualityRow &row, Int value );

#endif // __OPTIONSCATALOG_H_
