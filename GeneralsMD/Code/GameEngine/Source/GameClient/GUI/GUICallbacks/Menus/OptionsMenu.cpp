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

// FILE: OptionsMenu.cpp //////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: options menu window callbacks
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "gamespy/ghttp/ghttp.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/UserPreferences.h"
#include "Common/GameLOD.h"
#include "Common/Monitors.h"
#include "Common/EarlyOptions.h"
#include "Common/OptionsCatalog.h"
#include "Platform/RenderEffects.h"
#include "Platform/RenderPost.h"
#include "Platform/RenderTeamGlow.h"
#include "Platform/RenderWaterFoam.h"
#include "Common/Registry.h"
#include "Common/version.h"

#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarKeyGrid.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/IMEManager.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/OptionsHotkeys.h"
#include "GameClient/TouchUI.h"
#include "GameClient/UIStyle.h"
#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "WWDownload/Registry.h"
#include "Platform/HazardCloud.h"
#include "Platform/ModernWaterBuild.h"
#include "Platform/WaterScreenReflection.h"
//added by saad
//used to access a messagebox that does "ok" and "cancel"
#include "GameClient/MessageBox.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <vector>

// This is for non-RC builds only!!!
#define VERBOSE_VERSION u"Release"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif


static NameKeyType		comboBoxOnlineIPID	= NAMEKEY_INVALID;
static GameWindow *		comboBoxOnlineIP		= NULL;

static NameKeyType		comboBoxLANIPID	= NAMEKEY_INVALID;
static GameWindow *		comboBoxLANIP		= NULL;

static NameKeyType    comboBoxAntiAliasingID   = NAMEKEY_INVALID;
static GameWindow *   comboBoxAntiAliasing     = NULL;

static NameKeyType    comboBoxResolutionID      = NAMEKEY_INVALID;
static GameWindow *   comboBoxResolution       = NULL;

static NameKeyType    comboBoxMonitorID         = NAMEKEY_INVALID;
static GameWindow *   comboBoxMonitor          = NULL;

// What the two display lists hold, entry for entry: the monitors on the desktop, and the sizes the
// monitor picked in the first list offers.  Filled when the menu opens and, for the sizes, again
// whenever another monitor is picked.
static MonitorEntry			menuMonitors[MAX_MONITOR_ENTRIES];
static Int							menuMonitorCount = 0;
static DisplayModeEntry	menuModes[MAX_DISPLAY_MODE_ENTRIES];
static Int							menuModeCount = 0;

static NameKeyType    comboBoxDetailID      = NAMEKEY_INVALID;
static GameWindow *   comboBoxDetail        = NULL; 

static NameKeyType		checkAlternateMouseID	= NAMEKEY_INVALID;
static GameWindow *		checkAlternateMouse		= NULL;

static NameKeyType		checkRetaliationID	= NAMEKEY_INVALID;
static GameWindow *		checkRetaliation		= NULL;

static NameKeyType		checkDoubleClickAttackMoveID	= NAMEKEY_INVALID;
static GameWindow *		checkDoubleClickAttackMove		= NULL;

static NameKeyType		sliderScrollSpeedID	= NAMEKEY_INVALID;
static GameWindow *		sliderScrollSpeed		= NULL;

static NameKeyType    checkLanguageFilterID = NAMEKEY_INVALID;
static GameWindow *   checkLanguageFilter   = NULL;

static NameKeyType		checkUseCameraID		= NAMEKEY_INVALID;
static GameWindow *		checkUseCamera			= NULL;

static NameKeyType		checkSaveCameraID		= NAMEKEY_INVALID;
static GameWindow *		checkSaveCamera			= NULL;

static NameKeyType		checkSendDelayID		= NAMEKEY_INVALID;
static GameWindow *		checkSendDelay			= NULL;

static NameKeyType		checkDrawAnchorID		= NAMEKEY_INVALID;
static GameWindow *		checkDrawAnchor			= NULL;

static NameKeyType		checkMoveAnchorID		= NAMEKEY_INVALID;
static GameWindow *		checkMoveAnchor			= NULL;

static NameKeyType		buttonFirewallRefreshID	= NAMEKEY_INVALID;
static GameWindow *		buttonFirewallRefresh		= NULL;
//
//static NameKeyType    checkAudioHardwareID = NAMEKEY_INVALID;
//static GameWindow *   checkAudioHardware   = NULL;
//
//static NameKeyType    checkAudioSurroundID = NAMEKEY_INVALID;
//static GameWindow *   checkAudioSurround   = NULL;
////volume controls
//
static NameKeyType    sliderMusicVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderMusicVolume   = NULL;

static NameKeyType    sliderSFXVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderSFXVolume   = NULL;

static NameKeyType    sliderVoiceVolumeID = NAMEKEY_INVALID;
static GameWindow *   sliderVoiceVolume   = NULL;

static NameKeyType    sliderGammaID = NAMEKEY_INVALID;
static GameWindow *   sliderGamma = NULL;

// The Graphics page's detail controls, which used to be EA's advanced display popup
static NameKeyType    sliderTextureResolutionID = NAMEKEY_INVALID;
static GameWindow *   sliderTextureResolution = NULL;

static NameKeyType    sliderParticleCapID = NAMEKEY_INVALID;
static GameWindow *   sliderParticleCap = NULL;

static NameKeyType    check3DShadowsID = NAMEKEY_INVALID;
static GameWindow *   check3DShadows   = NULL;

static NameKeyType    check2DShadowsID = NAMEKEY_INVALID;
static GameWindow *   check2DShadows   = NULL;

static NameKeyType    checkCloudShadowsID = NAMEKEY_INVALID;
static GameWindow *   checkCloudShadows   = NULL;

static NameKeyType    checkGroundLightingID = NAMEKEY_INVALID;
static GameWindow *   checkGroundLighting   = NULL;

static NameKeyType    checkSmoothWaterID = NAMEKEY_INVALID;
static GameWindow *   checkSmoothWater   = NULL;

static NameKeyType    checkBuildingOcclusionID = NAMEKEY_INVALID;
static GameWindow *   checkBuildingOcclusion   = NULL;

static NameKeyType    checkPropsID = NAMEKEY_INVALID;
static GameWindow *   checkProps   = NULL;

static NameKeyType    checkExtraAnimationsID = NAMEKEY_INVALID;
static GameWindow *   checkExtraAnimations   = NULL;

static NameKeyType    checkNoDynamicLodID = NAMEKEY_INVALID;
static GameWindow *   checkNoDynamicLod   = NULL;

static NameKeyType    checkUnlockFpsID = NAMEKEY_INVALID;
static GameWindow *   checkUnlockFps   = NULL;

static NameKeyType    checkHeatEffectsID = NAMEKEY_INVALID;
static GameWindow *   checkHeatEffects   = NULL;

static NameKeyType    checkTreeSwayID = NAMEKEY_INVALID;
static GameWindow *   checkTreeSway   = NULL;

/*

static NameKeyType    radioHighID = NAMEKEY_INVALID;
static GameWindow *   radioHigh   = NULL;
static NameKeyType    radioMediumID = NAMEKEY_INVALID;
static GameWindow *   radioMedium   = NULL;
static NameKeyType    radioLowID = NAMEKEY_INVALID;
static GameWindow *   radioLow   = NULL;

*/

//Added By Saad for the resolution confirmation dialog box
DisplaySettings oldDispSettings, newDispSettings;
Bool dispChanged = FALSE;
extern Int timer;
extern void DoResolutionDialog();
extern void MainMenuKeepOnlineThroughRebuild();

//
// Set by saveOptions when the resolution really changed, acted on by applyPendingShellRebuild once
// the options layout has been taken down and nothing is reading a window out of it any more.
//
static Bool pendingShellRebuild = FALSE;
static Bool defaultsPressed = FALSE;
//

static Bool ignoreSelected = FALSE;
WindowLayout *OptionsLayout = NULL;

//-------------------------------------------------------------------------------------------------
// The pages, and the buttons that show them.
//
// EA's screen was one panel with every control on it, and it was already out of room when it
// shipped - the language filter, the keyboard button and the four camera check boxes are all still
// in the layout, parked off the right edge with HIDDEN set because there was nowhere to put them.
// The layout sorts the same controls into pages behind a rail of tabs, in the menu language
// since menu package 8 (Tools/optionsmenu_layout.py); this is the two arrays that name them and the
// one function that decides which one you are looking at.  Shell::optionsLayoutFile names the
// file, OptionsMenuClassic.wnd.  Network is System's last group and the Linux water rows are
// in World's water group, so there is no page a machine cannot use.
//-------------------------------------------------------------------------------------------------
enum
{
	OPTIONS_PAGE_NEW,				///< what came since the last release, in the rail while it has a card left
	OPTIONS_PAGE_SYSTEM,
	OPTIONS_PAGE_GRAPHICS,
	OPTIONS_PAGE_AUDIO,
	OPTIONS_PAGE_CONTROLS,
	OPTIONS_PAGE_INTERFACE,
	OPTIONS_PAGE_HOTKEYS,
	OPTIONS_PAGE_COUNT
};

static const char *TheOptionsPageNames[ OPTIONS_PAGE_COUNT ] =
{
	"OptionsMenu.wnd:PageNew",
	"OptionsMenu.wnd:PageSystem",
	"OptionsMenu.wnd:PageGraphics",
	"OptionsMenu.wnd:PageAudio",
	"OptionsMenu.wnd:PageControls",
	"OptionsMenu.wnd:PageInterface",
	"OptionsMenu.wnd:PageCommands",		// the rest of the page is PageHotkeys, behind it (OptionsHotkeys.h)
};

static const char *TheOptionsTabNames[ OPTIONS_PAGE_COUNT ] =
{
	"OptionsMenu.wnd:TabNew",
	"OptionsMenu.wnd:TabSystem",
	"OptionsMenu.wnd:TabGraphics",
	"OptionsMenu.wnd:TabAudio",
	"OptionsMenu.wnd:TabControls",
	"OptionsMenu.wnd:TabInterface",
	"OptionsMenu.wnd:TabHotkeys",
};

static GameWindow *		optionsPage[ OPTIONS_PAGE_COUNT ]	= { NULL };
static GameWindow *		optionsTab[ OPTIONS_PAGE_COUNT ]	= { NULL };
static NameKeyType		optionsTabID[ OPTIONS_PAGE_COUNT ] = { NAMEKEY_INVALID };

// the screen's look, further down (menu package 8)
static Bool lookLocked( GameWindow *control );
static Bool lookMergedModel( GameWindow *control );
static void lookShowViews( void );
static void lookRefreshRows( void );
static void lookShowPage( Int page );
static void lookForget( void );
static void lookSyncSearch( void );
static Bool lookHandleEscape( void );
static void lookClearSearch( void );

// The Water page's rows drive the SDL Modern water, which only Linux draws.
static Bool modernWaterSettingsSupported( void )
{
	return WaterScreenReflection::Supported();
}

// Ray Traced, ShadowQuality's last entry, is traced by Direct3D 11 on Windows only.  Elsewhere the combo
// ends at High, which is what a stored Ray Traced draws there, and Accept leaves that line alone.
static Bool rayTracedShadowsHidden( const OptionDef& def )
{
#ifdef _WIN32
	const Bool traced = TheGlobalData->m_direct3D11;
#else
	const Bool traced = FALSE;
#endif
	return !traced && strcmp( def.iniKey, "ShadowQuality" ) == 0;
}

//-------------------------------------------------------------------------------------------------
/** Show one page and hide the rest.  The open tab is drawn green (lookTabDraw); the pane stands
	* beside every page but Hotkeys, whose keyboard and bar take its place. */
//-------------------------------------------------------------------------------------------------
static void showOptionsPage( Int which )
{
	if( which < 0 || which >= OPTIONS_PAGE_COUNT )
		which = OPTIONS_PAGE_SYSTEM;
	for( Int i = 0; i < OPTIONS_PAGE_COUNT; ++i )
		if( optionsPage[ i ] )
			optionsPage[ i ]->winHide( i != which );
	lookShowPage( which );
}

//-------------------------------------------------------------------------------------------------
// The main menu's button columns under the options panel.
//
// The panel is the layouts' see-through black, so over the main menu its buttons showed through as
// ghosts on every page.  While options is up over a main menu on screen, the columns are hidden, and
// shown again on the way out.  The panel's draw hides them each frame rather than once: a main menu
// transition still running when options opens (-optionsmenu opens it over the menu's first frames)
// shows its column again when it ends.  The main menu's logo and frame stay; they are the screen's
// mark and its edge.
//-------------------------------------------------------------------------------------------------
// The last three are the phone's: its leaving keys stand on the menu's parent at the top left, out of
// the columns (MainMenu.cpp, dressMenu), and showed beside the options panel on a wide phone.
enum { MAIN_MENU_COLUMN_COUNT = 10, MAIN_MENU_DESKTOP_COLUMNS = 7 };

static const char *TheMainMenuColumnNames[ MAIN_MENU_COLUMN_COUNT ] =
{
	"MainMenu.wnd:MapBorder",
	"MainMenu.wnd:MapBorder1",
	"MainMenu.wnd:MapBorder2",
	"MainMenu.wnd:MapBorder3",
	"MainMenu.wnd:MapBorder4",
	"MainMenu.wnd:MapBorder5",
	"MainMenu.wnd:MapBorder6",
	"MainMenu.wnd:ButtonExit",
	"MainMenu.wnd:ButtonSingleBack",
	"MainMenu.wnd:ButtonLoadReplayBack",
};

static Bool mainMenuColumnHidden[ MAIN_MENU_COLUMN_COUNT ] = { FALSE };
static GameWindow *mainMenuHidden = NULL;		///< the phone's main menu, hidden whole under options
static GameWinDrawFunc optionsPanelDraw = NULL;

/** The main menu's parent window when the main menu is what options opened over, else NULL. */
static GameWindow *mainMenuOnScreen( void )
{
	GameWindow *mainMenu = TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MainMenuParent" ) );
	if( mainMenu == NULL || mainMenu->winIsHidden() )
		return NULL;
	return mainMenu;
}

static void hideMainMenuColumns( void )
{
	GameWindow *mainMenu = mainMenuOnScreen();
	if( mainMenu == NULL )
		return;
	const Int count = TouchUI_enabled() ? (Int)MAIN_MENU_COLUMN_COUNT : (Int)MAIN_MENU_DESKTOP_COLUMNS;
	for( Int i = 0; i < count; ++i )
	{
		GameWindow *column = TheWindowManager->winGetWindowFromId( mainMenu, TheNameKeyGenerator->nameToKey( TheMainMenuColumnNames[ i ] ) );
		// a mod's MainMenu.wnd is retail's: no MapBorder5 or MapBorder6
		if( !column || column->winIsHidden() )
			continue;
		column->winHide( TRUE );
		mainMenuColumnHidden[ i ] = TRUE;
	}
	// the phone's options are a full sheet: the rail and its wordmark go too, since without the desktop's
	// blur they read through the glass (the parent draws them, no column does)
	if( TouchUI_enabled() )
	{
		mainMenu->winHide( TRUE );
		mainMenuHidden = mainMenu;
	}
}

static void showMainMenuColumns( void )
{
	if( mainMenuHidden != NULL )
	{
		// still the main menu's parent only if the window manager still knows it by that name
		if( TheWindowManager->winGetWindowFromId( NULL, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MainMenuParent" ) ) == mainMenuHidden )
			mainMenuHidden->winHide( FALSE );
		mainMenuHidden = NULL;
	}
	GameWindow *mainMenu = mainMenuOnScreen();
	for( Int i = 0; i < MAIN_MENU_COLUMN_COUNT; ++i )
	{
		if( mainMenu != NULL && mainMenuColumnHidden[ i ] )
		{
			GameWindow *column = TheWindowManager->winGetWindowFromId( mainMenu, TheNameKeyGenerator->nameToKey( TheMainMenuColumnNames[ i ] ) );
			if( column )
				column->winHide( FALSE );
		}
		mainMenuColumnHidden[ i ] = FALSE;
	}
}

// The backdrop draws nothing of its own since menu package 8: the panel's glass and frame A
// (lookFrameDraw) darken the world, inside the panel and round it.
static void drawOptionsPanel( GameWindow *window, WinInstanceData *instData )
{
	hideMainMenuColumns();
}

enum Detail
{
	ULTRADETAIL = 0,
	HIGHDETAIL,
	MEDIUMDETAIL,
	LOWDETAIL,
	CUSTOMDETAIL,

	DETAIL,
};


OptionPreferences::OptionPreferences( void )
{
	// note, the superclass will put this in the right dir automatically, this is just a leaf name
	load("Options.ini");
}

OptionPreferences::~OptionPreferences()
{
}


Int OptionPreferences::getCampaignDifficulty(void)
{
	OptionPreferences::const_iterator it = find("CampaignDifficulty");
	if (it == end())
		return TheScriptEngine->getGlobalDifficulty();

	Int factor = atoi(it->second.str());
	if (factor < DIFFICULTY_EASY)
		factor = DIFFICULTY_EASY;
	if (factor > DIFFICULTY_HARD)
		factor = DIFFICULTY_HARD;
	
	return factor;
}

void OptionPreferences::setCampaignDifficulty( Int diff )
{
	AsciiString prefString;
	prefString.format("%d", diff );
	(*this)["CampaignDifficulty"] = prefString;
}

UnsignedInt OptionPreferences::getLANIPAddress(void)
{
	AsciiString selectedIP = (*this)["IPAddress"];
	IPEnumeration IPs;
	EnumeratedIP *IPlist = IPs.getAddresses();
	while (IPlist)
	{
		if (selectedIP.compareNoCase(IPlist->getIPstring()) == 0)
		{
			return IPlist->getIP();
		}
		IPlist = IPlist->getNext();
	}
	return TheGlobalData->m_defaultIP;
}

void OptionPreferences::setLANIPAddress( AsciiString IP )
{
	(*this)["IPAddress"] = IP;
}

void OptionPreferences::setLANIPAddress( UnsignedInt IP )
{
	AsciiString tmp;
	tmp.format("%d.%d.%d.%d", ((IP & 0xff000000) >> 24), ((IP & 0xff0000) >> 16), ((IP & 0xff00) >> 8), (IP & 0xff));
	(*this)["IPAddress"] = tmp;
}

UnsignedInt OptionPreferences::getOnlineIPAddress(void)
{
	AsciiString selectedIP = (*this)["GameSpyIPAddress"];
	IPEnumeration IPs;
	EnumeratedIP *IPlist = IPs.getAddresses();
	while (IPlist)
	{
		if (selectedIP.compareNoCase(IPlist->getIPstring()) == 0)
		{
			return IPlist->getIP();
		}
		IPlist = IPlist->getNext();
	}
	return TheGlobalData->m_defaultIP;
}

void OptionPreferences::setOnlineIPAddress( AsciiString IP )
{
	(*this)["GameSpyIPAddress"] = IP;
}

void OptionPreferences::setOnlineIPAddress( UnsignedInt IP )
{
	AsciiString tmp;
	tmp.format("%d.%d.%d.%d", ((IP & 0xff000000) >> 24), ((IP & 0xff0000) >> 16), ((IP & 0xff00) >> 8), (IP & 0xff));
	(*this)["GameSpyIPAddress"] = tmp;
}

/// Each mouse keeps its own Alternate Mouse Setup line: every file already holds Classic's
/// UseAlternateMouse = no, which must not take the Reforged mouse's right-button orders away
static const char *alternateMouseKey( Bool reforged )
{
	return reforged ? "UseAlternateMouseReforged" : "UseAlternateMouse";
}

Bool OptionPreferences::getAlternateMouseModeEnabled(Bool reforged)
{
	OptionPreferences::const_iterator it = find( alternateMouseKey( reforged ) );
	if (it == end())
		return reforged ? TheGlobalData->m_useAlternateMouseReforged : TheGlobalData->m_useAlternateMouse;

	return strcasecmp(it->second.str(), "yes") == 0;
}

Bool OptionPreferences::getRetaliationModeEnabled(void)
{
	OptionPreferences::const_iterator it = find("Retaliation");
	if (it == end())
		return TheGlobalData->m_clientRetaliationModeEnabled;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getDoubleClickAttackMoveEnabled(void)
{
	OptionPreferences::const_iterator it = find("UseDoubleClickAttackMove");
	if( it == end() )
		return TheGlobalData->m_doubleClickAttackMove;

	if( strcasecmp( it->second.str(), "yes" ) == 0 )
		return TRUE;

	return FALSE;
}

Real OptionPreferences::getScrollFactor(void)
{
	OptionPreferences::const_iterator it = find("ScrollFactor");
	if (it == end())
		return TheGlobalData->m_keyboardDefaultScrollFactor;

	Int factor = atoi(it->second.str());
	if (factor < 0)
		factor = 0;
	if (factor > 100)
		factor = 100;
	
	return factor/100.0f;
}

Bool OptionPreferences::usesSystemMapDir(void)
{
	OptionPreferences::const_iterator it = find("UseSystemMapDir");
	if (it == end())
		return TRUE;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::saveCameraInReplays(void)
{
	OptionPreferences::const_iterator it = find("SaveCameraInReplays");
	if (it == end())
		return TRUE;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::useCameraInReplays(void)
{
	OptionPreferences::const_iterator it = find("UseCameraInReplays");
	if (it == end())
		return TRUE;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Int OptionPreferences::getIdealStaticGameDetail(void)
{
	OptionPreferences::const_iterator it = find("IdealStaticGameLOD");
	if (it == end())
		return STATIC_GAME_LOD_UNKNOWN;

	return TheGameLODManager->getStaticGameLODIndex(it->second);
}

Int OptionPreferences::getStaticGameDetail(void)
{
	OptionPreferences::const_iterator it = find("StaticGameLOD");
	if (it == end())
		return TheGameLODManager->getStaticLODLevel();

	return TheGameLODManager->getStaticGameLODIndex(it->second);
}

Bool OptionPreferences::getSendDelay(void)
{
	OptionPreferences::const_iterator it = find("SendDelay");
	if (it == end())
		return TheGlobalData->m_firewallSendDelay;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Int OptionPreferences::getFirewallBehavior()
{
	OptionPreferences::const_iterator it = find("FirewallBehavior");
	if (it == end())
		return TheGlobalData->m_firewallBehavior;

	Int behavior = atoi(it->second.str());
	if (behavior < 0)
	{
		behavior = 0;
	}
	return behavior;
}

Short OptionPreferences::getFirewallPortAllocationDelta()
{
	OptionPreferences::const_iterator it = find("FirewallPortAllocationDelta");
	if (it == end()) {
		return TheGlobalData->m_firewallPortAllocationDelta;
	}

	Short delta = atoi(it->second.str());
	return delta;
}

UnsignedShort OptionPreferences::getFirewallPortOverride()
{
	OptionPreferences::const_iterator it = find("FirewallPortOverride");
	if (it == end()) {
		return TheGlobalData->m_firewallPortOverride;
	}

	Int override = atoi(it->second.str());
	if (override < 0 || override > 65535)
		override = 0;
	return override;
}

Bool OptionPreferences::getFirewallNeedToRefresh()
{
	OptionPreferences::const_iterator it = find("FirewallNeedToRefresh");
	if (it == end()) {
		return FALSE;
	}

	Bool retval = FALSE;
	AsciiString str = it->second;
	if (str.compareNoCase("TRUE") == 0) {
		retval = TRUE;
	}
	return retval;
}

AsciiString OptionPreferences::getPreferred3DProvider(void)
{
	OptionPreferences::const_iterator it = find("3DAudioProvider");
	if (it == end())
		return TheAudio->getAudioSettings()->m_preferred3DProvider[MAX_HW_PROVIDERS];
	return it->second;
}

AsciiString OptionPreferences::getSpeakerType(void)
{
	OptionPreferences::const_iterator it = find("SpeakerType");
	if (it == end())
		return TheAudio->translateUnsignedIntToSpeakerType(TheAudio->getAudioSettings()->m_defaultSpeakerType2D);
	return it->second;
}

Real OptionPreferences::getSoundVolume(void)
{
	OptionPreferences::const_iterator it = find("SFXVolume");
	if (it == end())
	{
		Real relative = TheAudio->getAudioSettings()->m_relative2DVolume;
		if( relative < 0 )
		{
			Real scale = 1.0f + relative;
			return TheAudio->getAudioSettings()->m_defaultSoundVolume * 100.0f * scale;
		}
		return TheAudio->getAudioSettings()->m_defaultSoundVolume * 100.0f;
	}

	Real volume = (Real) atof(it->second.str());
	if (volume < 0.0f)
	{
		volume = 0.0f;
	}
	return volume;
}

Real OptionPreferences::get3DSoundVolume(void)
{
	OptionPreferences::const_iterator it = find("SFX3DVolume");
	if (it == end())
	{
		Real relative = TheAudio->getAudioSettings()->m_relative2DVolume;
		if( relative > 0 )
		{
			Real scale = 1.0f - relative;
			return TheAudio->getAudioSettings()->m_default3DSoundVolume * 100.0f * scale;
		}
		return TheAudio->getAudioSettings()->m_default3DSoundVolume * 100.0f;
	}

	Real volume = (Real) atof(it->second.str());
	if (volume < 0.0f)
	{
		volume = 0.0f;
	}
	return volume;
}

Real OptionPreferences::getSpeechVolume(void)
{
	OptionPreferences::const_iterator it = find("VoiceVolume");
	if (it == end())
		return TheAudio->getAudioSettings()->m_defaultSpeechVolume * 100.0f;

	Real volume = (Real) atof(it->second.str());
	if (volume < 0.0f)
	{
		volume = 0.0f;
	}
	return volume;
}

Bool OptionPreferences::getCloudShadowsEnabled(void)
{
	OptionPreferences::const_iterator it = find("UseCloudMap");
	if (it == end())
		return TheGlobalData->m_useCloudMap;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getLightmapEnabled(void)
{
	OptionPreferences::const_iterator it = find("UseLightMap");
	if (it == end())
		return TheGlobalData->m_useLightMap;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getSmoothWaterEnabled(void)
{
	OptionPreferences::const_iterator it = find("ShowSoftWaterEdge");
	if (it == end())
		return TheGlobalData->m_showSoftWaterEdge;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getTreesEnabled(void)
{
	OptionPreferences::const_iterator it = find("ShowTrees");
	if (it == end())
		return TheGlobalData->m_useTrees;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getExtraAnimationsDisabled(void)
{
	OptionPreferences::const_iterator it = find("ExtraAnimations");
	if (it == end())
		return TheGlobalData->m_useDrawModuleLOD;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return FALSE;	//we are enabling extra animations, so disabled LOD
	}
	return TRUE;
}

/** Swaying trees used to ride on ExtraAnimations, so an Options.ini written before they had a box of
	* their own keeps doing what that setting did. */
Bool OptionPreferences::getTreeSwayEnabled(void)
{
	OptionPreferences::const_iterator it = find("TreeSway");
	if (it == end())
		return !getExtraAnimationsDisabled();

	return strcasecmp(it->second.str(), "yes") == 0;
}

Bool OptionPreferences::getUseHeatEffects(void)
{
	OptionPreferences::const_iterator it = find("HeatEffects");
	if (it == end())
		return TheGlobalData->m_useHeatEffects;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getDynamicLODEnabled(void)
{
	OptionPreferences::const_iterator it = find("DynamicLOD");
	if (it == end())
		return TheGlobalData->m_enableDynamicLOD;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getFPSLimitEnabled(void)
{
	OptionPreferences::const_iterator it = find("FPSLimit");
	if (it == end())
		return TheGlobalData->m_useFpsLimit;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::get3DShadowsEnabled(void)
{
	OptionPreferences::const_iterator it = find("UseShadowVolumes");
	if (it == end())
		return TheGlobalData->m_useShadowVolumes;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::get2DShadowsEnabled(void)
{
	OptionPreferences::const_iterator it = find("UseShadowDecals");
	if (it == end())
		return TheGlobalData->m_useShadowDecals;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Bool OptionPreferences::getBuildingOcclusionEnabled(void)
{
	OptionPreferences::const_iterator it = find("BuildingOcclusion");
	if (it == end())
		return TheGlobalData->m_enableBehindBuildingMarkers;

	if (strcasecmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

Int OptionPreferences::getParticleCap(void)
{
	OptionPreferences::const_iterator it = find("MaxParticleCount");
	if (it == end())
		return TheGlobalData->m_maxParticleCount;

	Int factor = (Int) atoi(it->second.str());
	if (factor < 100)	//clamp to at least 100 particles.
		factor = 100;

	return factor;
}

/* There is deliberately no MaxCameraHeight here.  The zoom ceiling is how much of the battlefield
	 you can see at once, so a local Options.ini key would hand one player a permanent advantage over
	 everyone else in the game - and unlike GameData.ini, Options.ini is not covered by the file
	 mismatch check that refuses to start a LAN game between machines whose data differs.  The
	 ceiling is fixed for everyone at ZOOM_OUT_LIMIT_FACTOR times the GameData.ini value. */

/* The fourteen getters that used to sit here - EdgeScrollInWindowedMode through BloomThreshold -
	 were fourteen copies of the same six lines, and the copy is what made adding a setting cost ten
	 edits.  They are rows in TheOptionCatalog now (Common/OptionsCatalog.cpp), which also gives them
	 the half they never had: the menu can write them back. */

Int OptionPreferences::getTextureReduction(void)
{
	OptionPreferences::const_iterator it = find("TextureReduction");
	if (it == end())
		return -1;	//unknown texture reduction

	Int factor = (Int) atoi(it->second.str());
	if (factor > 2)	//clamp it.
		factor=2;
	return factor;
}

Real OptionPreferences::getGammaValue(void)
{
	OptionPreferences::const_iterator it = find("Gamma");
 	if (it == end())
 		return 50.0f;
 
 	Real gamma = (Real) atoi(it->second.str());
 	return gamma;
}

void OptionPreferences::getResolution(Int *xres, Int *yres)
{
	*xres = TheGlobalData->m_xResolution;
	*yres = TheGlobalData->m_yResolution;

	OptionPreferences::const_iterator it = find("Resolution");
	if (it == end())
		return;

	Int selectedXRes,selectedYRes;
	if (sscanf(it->second.str(),"%d%d", &selectedXRes, &selectedYRes) != 2)
		return;

	*xres=selectedXRes;
	*yres=selectedYRes;
}

Real OptionPreferences::getMusicVolume(void)
{
	OptionPreferences::const_iterator it = find("MusicVolume");
	if (it == end())
		return TheAudio->getAudioSettings()->m_defaultMusicVolume * 100.0f;

	Real volume = (Real) atof(it->second.str());
	if (volume < 0.0f)
	{
		volume = 0.0f;
	}
	return volume;
}

static OptionPreferences *pref = NULL;

static void setDefaults( void )
{
	//-------------------------------------------------------------------------------------------------
	// provider type
//	GadgetCheckBoxSetChecked(checkAudioHardware, FALSE);

	//-------------------------------------------------------------------------------------------------
	// speaker type
//	GadgetCheckBoxSetChecked(checkAudioSurround, FALSE);

	//-------------------------------------------------------------------------------------------------
	// language filter
	GadgetCheckBoxSetChecked( checkLanguageFilter, TRUE );

	//-------------------------------------------------------------------------------------------------
	// send Delay
	GadgetCheckBoxSetChecked(checkSendDelay, FALSE);
	
	// Default puts the *game* options back to their defaults.  It used to reach into the display
	// settings too - re-running the machine benchmark and dropping the resolution to 800x600 - so
	// one click on a menu full of audio and control settings threw away a monitor's worth of
	// picture and there was no undo.
	const Bool modifyDisplaySettings = FALSE;

	//-------------------------------------------------------------------------------------------------
	// LOD
	if (modifyDisplaySettings && ((TheGameLogic->isInGame() == FALSE) || (TheGameLogic->isInShellGame() == TRUE))) {
		StaticGameLODLevel level=TheGameLODManager->findStaticLODLevel();
		switch (level)
		{
		case STATIC_GAME_LOD_LOW:
			GadgetComboBoxSetSelectedPos(comboBoxDetail, LOWDETAIL);
			break;
		case STATIC_GAME_LOD_MEDIUM:
			GadgetComboBoxSetSelectedPos(comboBoxDetail, MEDIUMDETAIL);
			break;
		case STATIC_GAME_LOD_HIGH:
			GadgetComboBoxSetSelectedPos(comboBoxDetail, HIGHDETAIL);
			break;
		case STATIC_GAME_LOD_ULTRA:
			GadgetComboBoxSetSelectedPos(comboBoxDetail, ULTRADETAIL);
			break;
		case STATIC_GAME_LOD_CUSTOM:
			GadgetComboBoxSetSelectedPos(comboBoxDetail, CUSTOMDETAIL);
			break;
		default:
			DEBUG_ASSERTCRASH(FALSE,("Tried to set comboBoxDetail to a value of %d ", TheGameLODManager->getStaticLODLevel()) );
		};
	}
	
	//-------------------------------------------------------------------------------------------------
	// Mouse Mode
	// the box's default is the mouse's: off for Classic, on for Reforged
	GadgetCheckBoxSetChecked(checkAlternateMouse, !TheGlobalData->isClassicMouse());
	GadgetCheckBoxSetChecked(checkRetaliation, TRUE );
	GadgetCheckBoxSetChecked( checkDoubleClickAttackMove, FALSE );

	//-------------------------------------------------------------------------------------------------
//	// scroll speed val
	Int valMin, valMax;
//	GadgetSliderGetMinMax(sliderScrollSpeed,&valMin, &valMax);
//	GadgetSliderSetPosition(sliderScrollSpeed, ((valMax - valMin) / 2 + valMin));
	Int scrollPos = (Int)(TheGlobalData->m_keyboardDefaultScrollFactor*100.0f);
	GadgetSliderSetPosition( sliderScrollSpeed, scrollPos );


	//-------------------------------------------------------------------------------------------------
	// slider music volume
	GadgetSliderGetMinMax(sliderMusicVolume,&valMin, &valMax);
	GadgetSliderSetPosition(sliderMusicVolume,REAL_TO_INT(TheAudio->getAudioSettings()->m_defaultMusicVolume * 100.0f));

	//-------------------------------------------------------------------------------------------------
	// slider SFX volume
	GadgetSliderGetMinMax(sliderSFXVolume,&valMin, &valMax);
	Real maxVolume = MAX( TheAudio->getAudioSettings()->m_defaultSoundVolume, TheAudio->getAudioSettings()->m_default3DSoundVolume );
	GadgetSliderSetPosition( sliderSFXVolume, REAL_TO_INT( maxVolume * 100.0f ) );

	//-------------------------------------------------------------------------------------------------
	// slider Voice volume
	GadgetSliderGetMinMax(sliderVoiceVolume,&valMin, &valMax);
	GadgetSliderSetPosition(sliderVoiceVolume, REAL_TO_INT(TheAudio->getAudioSettings()->m_defaultSpeechVolume * 100.0f));

	//-------------------------------------------------------------------------------------------------
 	// slider Gamma
 	GadgetSliderGetMinMax(sliderGamma,&valMin, &valMax);
 	GadgetSliderSetPosition(sliderGamma, ((valMax - valMin) / 2 + valMin));

	//-------------------------------------------------------------------------------------------------
 	// Texture resolution slider
	//

	if ((TheGameLogic->isInGame() == FALSE) || (TheGameLogic->isInShellGame() == TRUE))
	{	
		Int	txtFact=TheGameLODManager->getRecommendedTextureReduction();

		GadgetSliderSetPosition( sliderTextureResolution, 2-txtFact);

		//-------------------------------------------------------------------------------------------------
 		// 3D Shadows checkbox
		//
		GadgetCheckBoxSetChecked( check3DShadows, TheGlobalData->m_useShadowVolumes);

		//-------------------------------------------------------------------------------------------------
 		// 2D Shadows checkbox
		//
		GadgetCheckBoxSetChecked( check2DShadows, TheGlobalData->m_useShadowDecals);

		//-------------------------------------------------------------------------------------------------
 		// Cloud Shadows checkbox
		//
		GadgetCheckBoxSetChecked( checkCloudShadows, TheGlobalData->m_useCloudMap);

		//-------------------------------------------------------------------------------------------------
 		// Ground Lighting (lightmap) checkbox
		//
		GadgetCheckBoxSetChecked( checkGroundLighting, TheGlobalData->m_useLightMap);

		//-------------------------------------------------------------------------------------------------
 		// Smooth Water Border checkbox
		//
		GadgetCheckBoxSetChecked( checkSmoothWater, TheGlobalData->m_showSoftWaterEdge);

		//-------------------------------------------------------------------------------------------------
 		// Extra Animations (buildups) and Swaying Trees checkboxes
		//
		GadgetCheckBoxSetChecked( checkExtraAnimations, !TheGlobalData->m_useDrawModuleLOD);
		// the fork's box: a stock or modded OptionsMenu.wnd that wins over Run/Window has none
		if( checkTreeSway )
			GadgetCheckBoxSetChecked( checkTreeSway, TheGlobalData->m_useTreeSway);

		//-------------------------------------------------------------------------------------------------
 		// DisableDynamicLOD
		//
		GadgetCheckBoxSetChecked( checkNoDynamicLod, !TheGlobalData->m_enableDynamicLOD);

		//-------------------------------------------------------------------------------------------------
 		// Disable FPS Limit
		//
		GadgetCheckBoxSetChecked( checkUnlockFps, !TheGlobalData->m_useFpsLimit);

		//-------------------------------------------------------------------------------------------------
 		// Heat Effects
		//
		GadgetCheckBoxSetChecked( checkHeatEffects, TheGlobalData->m_useHeatEffects);

		//-------------------------------------------------------------------------------------------------
 		// Building Occlusion checkbox
		//
		GadgetCheckBoxSetChecked( checkBuildingOcclusion, TheGlobalData->m_enableBehindBuildingMarkers);

		//-------------------------------------------------------------------------------------------------
 		// Particle Cap slider
		//
		GadgetSliderSetPosition( sliderParticleCap, TheGlobalData->m_maxParticleCount);

		//-------------------------------------------------------------------------------------------------
 		// Trees and Shrubs
		//
		GadgetCheckBoxSetChecked( checkProps, TheGlobalData->m_useTrees);
	}
}

//-------------------------------------------------------------------------------------------------
/** The control this catalog row is shown by, or NULL while the row has no control yet. */
//-------------------------------------------------------------------------------------------------
static GameWindow *findOptionWidget( const OptionDef& def )
{
	if( def.widgetName == NULL || def.widgetName[ 0 ] == 0 )
		return NULL;

	return TheWindowManager->winGetWindowFromId(
		NULL, TheNameKeyGenerator->nameToKey( AsciiString( def.widgetName ) ) );
}

//-------------------------------------------------------------------------------------------------
/** GlobalData -> the controls, for every catalog row that has one.
	*
	* This is the pass EA wrote by hand once per setting, in three places each.  A combo box builds
	* its entries here too: an OPTION_ENUM's labelKey with the value appended is the CSF key, so
	* HealthBars with hi = 3 reads GUI:HealthBars0 through GUI:HealthBars3 and a fifth mode is a
	* bigger hi and one more string. */
//-------------------------------------------------------------------------------------------------
static void fillCatalogWidgets( void )
{
	const Color entryColor = GameMakeColor( 255, 255, 255, 255 );

	const Bool waterSettingsSupported = modernWaterSettingsSupported();

	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		const OptionDef& def = TheOptionCatalog[ i ];
		GameWindow *widget = findOptionWidget( def );
		if( widget == NULL )
			continue;

		if (isModernWaterOption(def))
		{
			// Hidden as well as unfilled, so the quality slider leaves them with their page.
			if (!lookMergedModel(widget))
				widget->winHide(!waterSettingsSupported);
			if (!waterSettingsSupported) continue;
		}

#if !defined(_WIN32)
		// only Windows has a Direct3D 9 to start with; the SDL3 device is the one there is
		if (strcmp(def.iniKey, "GraphicsApi") == 0)
		{
			widget->winHide(TRUE);
			GameWindow *label = TheWindowManager->winGetWindowFromId(
				NULL, NAMEKEY("OptionsMenu.wnd:LabelGraphicsApi"));
			if (label) label->winHide(TRUE);
			continue;
		}
#endif
		if (strcmp(def.iniKey, "WaterStyle") == 0)
		{
			// The Linux renderer and Direct3D 11 draw the Modern water; -d3d9, -headless and macOS do not.
			const Bool supported = ModernWater::Supported();
			widget->winHide(!supported);
			GameWindow *label = TheWindowManager->winGetWindowFromId(
				NULL, NAMEKEY("OptionsMenu.wnd:LabelWaterStyle"));
			if (label) label->winHide(!supported);
			if (!supported) continue;
		}
		if (strcmp(def.iniKey, "CloudStyle") == 0)
		{
			// greyed where the renderer cannot roll the clouds
			const Bool supported = HazardCloud::Supported();
			widget->winEnable(supported);
			if (!supported) continue;
		}

		const Int value = clampOptionValue( def, def.get() );

		switch( def.kind )
		{
			case OPTION_BOOL:
				GadgetCheckBoxSetChecked( widget, value != 0 );
				break;

			case OPTION_ENUM:
			{
				GadgetComboBoxReset( widget );
				// the entries the box offers: a shadow level no device here draws, the phone's Medium
				// ceiling, the desktop's seven frame rates or the phone's 60 and 30
				Int shownHi = rayTracedShadowsHidden( def ) ? (Int)SHADOW_QUALITY_HIGH : def.hi;
				Int entries = shownHi - def.lo + 1;
				if( strcmp( def.iniKey, "ShadowQuality" ) == 0 && TouchUI_enabled() )
				{
					shownHi = min( shownHi, phoneMaxShadowQuality() );
					entries = shownHi - def.lo + 1;
				}
				if( strcmp( def.iniKey, "FrameRateLimit" ) == 0 )
					entries = TouchUI_enabled() ? 2 : (Int)FRAME_RATE_LIMIT_30;
				// 1, the removed sidebar, is no entry
				if( strcmp( def.iniKey, "HudLayout" ) == 0 )
					entries = HUD_LAYOUT_COUNT - 1;
				for( Int entry = 0; entry < entries; ++entry )
				{
					AsciiString key;
					key.format( "%s%d", def.labelKey, optionValueForEntry( def, entry ) );
					GadgetComboBoxAddEntry( widget, TheGameText->fetch( key ), entryColor );
				}
				GadgetComboBoxSetSelectedPos( widget, optionEntryForValue( def, min( value, shownHi ) ) );
				// a run with mods plays Classic alone (set_m_hudLayout): shown, greyed, and never read back
				if( strcmp( def.iniKey, "HudLayout" ) == 0 && !TheGlobalData->m_mods.empty() )
				{
					GadgetComboBoxSetSelectedPos( widget, optionEntryForValue( def, HUD_LAYOUT_RETAIL ) );
					widget->winEnable( FALSE );
				}
				break;
			}

			case OPTION_INT:
				GadgetSliderSetPosition( widget, value );
				break;
		}
	}

	// the choice for the next start, which is the file's: GlobalData holds what this run started with
	const Bool classicNextStart = getEarlyOptionBool( "ClassicGraphics", true );
	GadgetCheckBoxSetChecked( findOptionWidget( *findOptionDef( "ClassicGraphics" ) ), classicNextStart );
	GadgetCheckBoxSetChecked( findOptionWidget( *findOptionDef( "DetailedModels" ) ), getEarlyOptionBool( "DetailedModels", true ) );
	GadgetCheckBoxSetChecked( findOptionWidget( *findOptionDef( "HDTextures" ) ), getEarlyOptionBool( "HDTextures", true ) );

	// A Classic run holds these two forced in memory, and a Reforged next start reads them from the
	// file.  Shown as forced they read Custom beside the High the player just saved, and Accept saves that.
	if( TheGlobalData->m_classicGraphics && !classicNextStart )
	{
		GadgetComboBoxSetSelectedPos( findOptionWidget( *findOptionDef( "LightingStyle" ) ),
			getEarlyOptionInt( "LightingStyle", LIGHTING_STYLE_CLASSIC, LIGHTING_STYLE_CLASSIC, LIGHTING_STYLE_REFORGED ) );
		GadgetCheckBoxSetChecked( findOptionWidget( *findOptionDef( "VolumetricSmokeShadows" ) ), getEarlyOptionBool( "VolumetricSmokeShadows", false ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** The phone's page (docs/plans/ANDROID-TOUCH-MENUS.md, "Phone options"): every row a phone never draws
	* and the desktop's screen, mouse, HUD and Hotkeys go, the particle cap stops at the phone's ceiling.
	* Run before the look builds its pages, so the rail counts what is left and the slider and Defaults
	* take the hidden controls as locked.  Nothing with the flag off. */
//-------------------------------------------------------------------------------------------------
static void hidePhoneRows( void )
{
	// and the other way: the touch rows do nothing with a mouse
	if( !TouchUI_enabled() )
	{
		static const char *const touchOnly[] = { "TouchDragSpeed", "TouchLayout" };
		for( Int i = 0; i < ARRAY_SIZE( touchOnly ); ++i )
			if( const OptionDef *def = findOptionDef( touchOnly[ i ] ) )
				if( GameWindow *widget = findOptionWidget( *def ) )
					widget->winHide( TRUE );
		return;
	}
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
		if( optionHiddenOnPhone( TheOptionCatalog[ i ] ) )
			if( GameWindow *widget = findOptionWidget( TheOptionCatalog[ i ] ) )
				widget->winHide( TRUE );
	GameWindow *desktopOnly[] = { comboBoxResolution, comboBoxMonitor, checkAlternateMouse, checkDoubleClickAttackMove,
		optionsTab[ OPTIONS_PAGE_HOTKEYS ] };
	for( Int i = 0; i < ARRAY_SIZE( desktopOnly ); ++i )
		if( desktopOnly[ i ] )
			desktopOnly[ i ]->winHide( TRUE );
	if( sliderParticleCap )
	{
		Int lo = 0, hi = 0;
		GadgetSliderGetMinMax( sliderParticleCap, &lo, &hi );
		TheWindowManager->winSendSystemMsg( sliderParticleCap, GSM_SET_MIN_MAX, lo, min( hi, phoneMaxParticleCount() ) );
		GadgetSliderSetPosition( sliderParticleCap, TheGlobalData->m_maxParticleCount );
	}
}

//-------------------------------------------------------------------------------------------------
/** The controls -> GlobalData and Options.ini, for every catalog row whose control the player moved.
	*
	* A control shows the value GlobalData held as the menu opened, and that can be something
	* Options.ini does not say: the launcher's -language, a -lighting switch, or ClassicGraphics
	* forcing the light to Classic.  So only a row whose control now says something else is written;
	* every other key stays as the launcher or the last Accept left it on disk. */
//-------------------------------------------------------------------------------------------------
static void readCatalogWidgets( OptionPreferences &out )
{
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		const OptionDef& def = TheOptionCatalog[ i ];
		GameWindow *widget = findOptionWidget( def );
		if( widget == NULL )
		{
			// no control for Defaults to have moved, and the file is all that remembers the row
			if( defaultsPressed && def.get() != optionDefaultValue( def ) )
			{
				def.set( optionDefaultValue( def ) );
				out[ AsciiString( def.iniKey ) ] = formatOptionValue( def, optionDefaultValue( def ) );
			}
			continue;
		}

		// the Classic a run with mods shows is that run's, not the player's pick
		if( strcmp( def.iniKey, "HudLayout" ) == 0 && !TheGlobalData->m_mods.empty() )
			continue;
		// A hidden, unfilled combo must not overwrite the player's opt-in.
		if (strcmp(def.iniKey, "CloudStyle") == 0 && !HazardCloud::Supported())
			continue;
		if (strcmp(def.iniKey, "WaterStyle") == 0 && !ModernWater::Supported())
			continue;
#if !defined(_WIN32)
		if (strcmp(def.iniKey, "GraphicsApi") == 0)
			continue;
#endif
		if (isModernWaterOption(def) && !modernWaterSettingsSupported())
			continue;
		// a row the phone hides keeps its line: memory holds it off (forcePhoneOptions), the file stays the player's
		if( TouchUI_enabled() && optionHiddenOnPhone( def ) )
			continue;

		Int value;
		switch( def.kind )
		{
			case OPTION_BOOL:
				value = GadgetCheckBoxIsChecked( widget ) ? 1 : 0;
				break;

			case OPTION_ENUM:
			{
				Int selected = -1;
				GadgetComboBoxGetSelectedPos( widget, &selected );
				// -1 is a combo box with nothing picked, which is not a value to write anywhere
				if( selected < 0 )
					continue;
				value = clampOptionValue( def, optionValueForEntry( def, selected ) );
				// a stored Ray Traced shown as High where nothing traces stays the player's choice
				if( rayTracedShadowsHidden( def ) && value == SHADOW_QUALITY_HIGH && def.get() > value )
					continue;
				break;
			}

			default:
				value = clampOptionValue( def, GadgetSliderGetPosition( widget ) );
				break;
		}

		// Only the file moves.  This run keeps the archives, the tile and the shadow pass it started with,
		// and everything that asks GlobalData has to go on agreeing with them until the next start.
		if( strcmp( def.iniKey, "ClassicGraphics" ) == 0 || strcmp( def.iniKey, "DetailedModels" ) == 0
			|| strcmp( def.iniKey, "HDTextures" ) == 0 )
		{
			if( ( value != 0 ) != getEarlyOptionBool( def.iniKey, true ) )
				out[ AsciiString( def.iniKey ) ] = formatOptionValue( def, value );
			continue;
		}

		if( value == def.get() )
			continue;

		// a layout read as the menus were built shows only once they are built again
		if( def.apply == APPLY_SHELL_REBUILD )
			pendingShellRebuild = TRUE;
		def.set( value );
		out[ AsciiString( def.iniKey ) ] = formatOptionValue( def, value );
	}

	// saved for the next start, and still forced in this Classic run (GlobalData::parseGameDataDefinition)
	if( TheGlobalData->m_classicGraphics )
	{
		TheWritableGlobalData->m_lightingStyle = LIGHTING_STYLE_CLASSIC;
		TheWritableGlobalData->m_volumetricSmokeShadows = FALSE;
	}
}

static const Color MENU_ENTRY_COLOR = GameMakeColor( 255, 255, 255, 255 );

//-------------------------------------------------------------------------------------------------
/** The monitor picked in the monitor list. */
//-------------------------------------------------------------------------------------------------
static MonitorEntry selectedMonitor( void )
{
	Int index = -1;
	GadgetComboBoxGetSelectedPos( comboBoxMonitor, &index );
	if( index >= 0 && index < menuMonitorCount )
		return menuMonitors[ index ];
	return findMonitor( TheGlobalData->m_monitor.str() );
}

//-------------------------------------------------------------------------------------------------
/** Fill the resolution list with the sizes this monitor offers, and pick the one asked for.  A
	* monitor that does not have it gets its own desktop size instead, which is the one size every
	* monitor is sure to show well. */
//-------------------------------------------------------------------------------------------------
static void fillResolutionList( const MonitorEntry &monitor, Int wantedWidth, Int wantedHeight )
{
	const Int desktopWidth = monitor.rect.right - monitor.rect.left;
	const Int desktopHeight = monitor.rect.bottom - monitor.rect.top;

	menuModeCount = listDisplayModes( monitor.device, menuModes, MAX_DISPLAY_MODE_ENTRIES );
	GadgetComboBoxReset( comboBoxResolution );

	Int wanted = -1;
	Int desktop = 0;
	for( Int index = 0; index < menuModeCount; ++index )
	{
		const DisplayModeEntry &mode = menuModes[ index ];
		UnicodeString text;
		text.format( u"%d x %d", mode.width, mode.height );
		GadgetComboBoxAddEntry( comboBoxResolution, text, MENU_ENTRY_COLOR );

		if( mode.width == wantedWidth && mode.height == wantedHeight )
			wanted = index;
		if( mode.width == desktopWidth && mode.height == desktopHeight )
			desktop = index;
	}
	GadgetComboBoxSetSelectedPos( comboBoxResolution, wanted >= 0 ? wanted : desktop );
}

//-------------------------------------------------------------------------------------------------
/** Every monitor on the desktop, by its number and the name it gives itself, with the one the game
	* is on picked. */
//-------------------------------------------------------------------------------------------------
static void fillMonitorList( void )
{
	const MonitorEntry current = findMonitor( TheGlobalData->m_monitor.str() );

	menuMonitorCount = listMonitors( menuMonitors, MAX_MONITOR_ENTRIES );
	GadgetComboBoxReset( comboBoxMonitor );

	Int selected = 0;
	for( Int index = 0; index < menuMonitorCount; ++index )
	{
		const MonitorEntry &monitor = menuMonitors[ index ];
		UnicodeString text;
		if( monitor.name[ 0 ] )
			text.format( u"%d: %hs", monitor.number, monitor.name );
		else
			text.format( u"%d", monitor.number );
		GadgetComboBoxAddEntry( comboBoxMonitor, text, MENU_ENTRY_COLOR );

		if( ::strcasecmp( monitor.device, current.device ) == 0 )
			selected = index;
	}
	GadgetComboBoxSetSelectedPos( comboBoxMonitor, selected );
}

//-------------------------------------------------------------------------------------------------
/** Borderless fullscreen takes the desktop's resolution and nothing else, so while it is the
	* selected mode the resolution list has no say and says so by going grey.  Fullscreen and
	* windowed both hand it back.  Read off the control rather than off GlobalData, so it follows the
	* dropdown while the screen is open instead of waiting for Accept. */
//-------------------------------------------------------------------------------------------------
static void updateResolutionEnabled( void )
{
	if( comboBoxResolution == NULL )
		return;

	const OptionDef *mode = findOptionDef( "WindowMode" );
	GameWindow *modeWidget = mode ? findOptionWidget( *mode ) : NULL;

	Int selected = -1;
	if( modeWidget )
		GadgetComboBoxGetSelectedPos( modeWidget, &selected );

	const Int value = ( selected >= 0 && mode ) ? mode->lo + selected : TheGlobalData->m_windowMode;
	comboBoxResolution->winEnable( value != WINDOW_MODE_BORDERLESS );
}

//-------------------------------------------------------------------------------------------------
/** The line under the resolution list: "the monitor supports this mode" when the picked size is one
	* of the modes Windows lists for the picked monitor, nothing when it is not.  Asked of the monitor
	* again rather than of the list, so the line stays honest whatever the list comes to hold. */
//-------------------------------------------------------------------------------------------------
static void updateResolutionNote( void )
{
	GameWindow *note = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:ResolutionNote" ) );
	if( note == NULL || comboBoxResolution == NULL )
		return;

	Int index = -1;
	GadgetComboBoxGetSelectedPos( comboBoxResolution, &index );
	Bool supported = FALSE;
	if( index >= 0 && index < menuModeCount )
	{
		DisplayModeEntry modes[ MAX_DISPLAY_MODE_ENTRIES ];
		const Int count = listDisplayModes( selectedMonitor().device, modes, MAX_DISPLAY_MODE_ENTRIES );
		for( Int i = 0; i < count && !supported; ++i )
			supported = ( modes[ i ].width == menuModes[ index ].width && modes[ i ].height == menuModes[ index ].height );
	}
	GadgetStaticTextSetText( note, supported ? TheGameText->fetch( "GUI:ResolutionNote0" ) : UnicodeString::TheEmptyString );
}

//-------------------------------------------------------------------------------------------------
/** Music, effects and voice: from their sliders into GlobalData, the audio manager and out. */
//-------------------------------------------------------------------------------------------------
static void saveVolumeOptions( OptionPreferences &out )
{
	Int val;

	//-------------------------------------------------------------------------------------------------
	// slider music volume
	val = GadgetSliderGetPosition(sliderMusicVolume);
	if(val != -1)
	{
	  TheWritableGlobalData->m_musicVolumeFactor = val;
    AsciiString prefString;
    prefString.format("%d", val);
    out["MusicVolume"] = prefString;
    TheAudio->setVolume(val / 100.0f, (AudioAffect) (AudioAffect_Music | AudioAffect_SystemSetting));
	}

	//-------------------------------------------------------------------------------------------------
	// slider SFX volume
	val = GadgetSliderGetPosition(sliderSFXVolume);
	if(val != -1)
	{
		//Both 2D and 3D sound effects are sharing the same slider. However, there is a
		//relative slider that gets applied to one of these values to lower that sound volume.
		Real sound2DVolume = val / 100.0f;
		Real sound3DVolume = val / 100.0f;
		Real relative2DVolume = TheAudio->getAudioSettings()->m_relative2DVolume;
		relative2DVolume = MIN( 1.0f, MAX( -1.0, relative2DVolume ) );
		if( relative2DVolume < 0.0f )
		{
			//Lower the 2D volume
			sound2DVolume *= 1.0f + relative2DVolume;
		}
		else
		{
			//Lower the 3D volume
			sound3DVolume *= 1.0f - relative2DVolume;
		}

		//Apply the sound volumes in the audio system now.
    TheAudio->setVolume( sound2DVolume, (AudioAffect) (AudioAffect_Sound | AudioAffect_SystemSetting) );
		TheAudio->setVolume( sound3DVolume, (AudioAffect) (AudioAffect_Sound3D | AudioAffect_SystemSetting) );

		//Save the settings in the options.ini.
    TheWritableGlobalData->m_SFXVolumeFactor = val;
    AsciiString prefString;
    prefString.format("%d", REAL_TO_INT( sound2DVolume * 100.0f ) );
    out["SFXVolume"] = prefString;
    prefString.format("%d", REAL_TO_INT( sound3DVolume * 100.0f ) );
		out["SFX3DVolume"] = prefString;
	}

	//-------------------------------------------------------------------------------------------------
	// slider Voice volume
	val = GadgetSliderGetPosition(sliderVoiceVolume);
	if(val != -1)
	{
    TheWritableGlobalData->m_voiceVolumeFactor = val;
    AsciiString prefString;
    prefString.format("%d", val);
    out["VoiceVolume"] = prefString;
    TheAudio->setVolume(val / 100.0f, (AudioAffect) (AudioAffect_Speech | AudioAffect_SystemSetting));
	}
}

//-------------------------------------------------------------------------------------------------
/** The audio output: the endpoint and the speaker setup.  Neither is a catalog row.  The speaker
	* setup is EA's SpeakerType string, which MilesAudioManager reads out of Options.ini itself and
	* hands the backend; the menu offers four of EA's six (GameAudio.cpp's TheSpeakerTypes, numbered as
	* MSS.h's AIL_3D_*), and a file holding Surround Sound or 4 Speaker shows the stereo entry until the
	* player picks one.  The endpoint is the backend's own id, "" for the default, and one that has gone
	* shows Default while the saved id stays for when it comes back. */
//-------------------------------------------------------------------------------------------------
static const UnsignedInt TheMenuSpeakerTypes[] = { 0 /* 2 Speakers */, 1 /* Headphones */, 4 /* 5.1 Surround */, 5 /* 7.1 Surround */ };
enum { MENU_SPEAKER_TYPE_COUNT = sizeof( TheMenuSpeakerTypes ) / sizeof( TheMenuSpeakerTypes[ 0 ] ) };
enum { MAX_AUDIO_DEVICE_ENTRIES = 32 };
static AsciiString menuAudioDevices[ MAX_AUDIO_DEVICE_ENTRIES ];	///< entry 0 is "", the default
static Int menuAudioDeviceCount = 0;
static Int speakerTypeShown = 0;	///< the entries the menu opened on, so Accept writes only a change
static Int audioDeviceShown = 0;

static GameWindow *audioOutputWidget( const char *name )
{
	return TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( name ) );
}

static void fillAudioOutputLists( void )
{
	GameWindow *speakers = audioOutputWidget( "OptionsMenu.wnd:ComboBoxSpeakerType" );
	const UnsignedInt speakerType = TheAudio->translateSpeakerTypeToUnsignedInt( pref->getSpeakerType() );
	GadgetComboBoxReset( speakers );
	speakerTypeShown = 0;
	for( Int entry = 0; entry < MENU_SPEAKER_TYPE_COUNT; ++entry )
	{
		AsciiString label;
		label.format( "GUI:SpeakerType%d", entry );
		GadgetComboBoxAddEntry( speakers, TheGameText->fetch( label ), MENU_ENTRY_COLOR );
		if( TheMenuSpeakerTypes[ entry ] == speakerType )
			speakerTypeShown = entry;
	}
	GadgetComboBoxSetSelectedPos( speakers, speakerTypeShown );

	GameWindow *devices = audioOutputWidget( "OptionsMenu.wnd:ComboBoxAudioDevice" );
	OptionPreferences::const_iterator saved = pref->find( "AudioDevice" );
	const AsciiString savedDevice = saved != pref->end() ? saved->second : AsciiString();
	GadgetComboBoxReset( devices );
	GadgetComboBoxAddEntry( devices, TheGameText->fetch( "GUI:AudioDeviceDefault" ), MENU_ENTRY_COLOR );
	menuAudioDevices[ 0 ].clear();
	menuAudioDeviceCount = 1;
	audioDeviceShown = 0;
	UnicodeString name;
	while( menuAudioDeviceCount < MAX_AUDIO_DEVICE_ENTRIES
		&& TheGameEngine->getAudioOutputDevice( menuAudioDeviceCount - 1, menuAudioDevices[ menuAudioDeviceCount ], name ) )
	{
		GadgetComboBoxAddEntry( devices, name, MENU_ENTRY_COLOR );
		if( menuAudioDevices[ menuAudioDeviceCount ] == savedDevice )
			audioDeviceShown = menuAudioDeviceCount;
		++menuAudioDeviceCount;
	}
	GadgetComboBoxSetSelectedPos( devices, audioDeviceShown );
}

static void saveAudioOutputOptions( OptionPreferences &out )
{
	Int index = -1;
	GadgetComboBoxGetSelectedPos( audioOutputWidget( "OptionsMenu.wnd:ComboBoxSpeakerType" ), &index );
	if( index >= 0 && index < MENU_SPEAKER_TYPE_COUNT && index != speakerTypeShown )
	{
		const AsciiString speakerType = TheAudio->translateUnsignedIntToSpeakerType( TheMenuSpeakerTypes[ index ] );
		out[ "SpeakerType" ] = speakerType;
		TheAudio->setPreferredSpeaker( speakerType );
		TheAudio->setSpeakerType( TheMenuSpeakerTypes[ index ] );
		speakerTypeShown = index;
	}

	index = -1;
	GadgetComboBoxGetSelectedPos( audioOutputWidget( "OptionsMenu.wnd:ComboBoxAudioDevice" ), &index );
	if( index >= 0 && index < menuAudioDeviceCount && index != audioDeviceShown )
	{
		out[ "AudioDevice" ] = menuAudioDevices[ index ];
		TheGameEngine->setAudioOutputDevice( menuAudioDevices[ index ] );
		audioDeviceShown = index;
	}
}

//-------------------------------------------------------------------------------------------------
/** The menus' map, outside the catalog for the endpoint's reason: Options.ini keeps a name ("" for
	* Zero Hour's, "Generals", a mod's folder), and the list is whatever this run can load. */
//-------------------------------------------------------------------------------------------------
static const char *const MENU_BACKGROUND_KEY = "MenuBackground";
static std::vector< MenuBackground > menuBackgrounds;
static Int menuBackgroundShown = 0;

static void fillMenuBackgroundList( void )
{
	GameWindow *combo = audioOutputWidget( "OptionsMenu.wnd:ComboBoxMenuBackground" );
	OptionPreferences::const_iterator saved = pref->find( MENU_BACKGROUND_KEY );
	const AsciiString savedKey = saved != pref->end() ? saved->second : AsciiString();
	Shell_menuBackgrounds( menuBackgrounds );
	GadgetComboBoxReset( combo );
	menuBackgroundShown = 0;
	for( size_t entry = 0; entry < menuBackgrounds.size(); ++entry )
	{
		GadgetComboBoxAddEntry( combo, menuBackgrounds[ entry ].name, MENU_ENTRY_COLOR );
		if( menuBackgrounds[ entry ].key.compareNoCase( savedKey.str() ) == 0 )
			menuBackgroundShown = (Int)entry;
	}
	GadgetComboBoxSetSelectedPos( combo, menuBackgroundShown );
}

static void saveMenuBackground( OptionPreferences &out )
{
	Int index = -1;
	GadgetComboBoxGetSelectedPos( audioOutputWidget( "OptionsMenu.wnd:ComboBoxMenuBackground" ), &index );
	if( index < 0 || index >= (Int)menuBackgrounds.size() || index == menuBackgroundShown )
		return;
	out[ MENU_BACKGROUND_KEY ] = menuBackgrounds[ index ].key;
	Shell_useMenuBackground( menuBackgrounds[ index ].key );
	menuBackgroundShown = index;
	// the map behind the menus changes now; a match's options leave it for the next menu
	if( TheGameLogic->isInGame() && TheGameLogic->getGameMode() == GAME_SHELL )
	{
		TheMessageStream->appendMessage( GameMessage::MSG_CLEAR_GAME_DATA );
		TheWritableGlobalData->m_pendingFile = TheGlobalData->m_shellMapName;
		InitRandom( 0 );
		GameMessage *newGame = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
		newGame->appendIntegerArgument( GAME_SHELL );
	}
}

static void saveOptions( void )
{
	Int index;
	Int val;

	// which of the three the window is wearing right now, before the controls overwrite it
	const Int oldWindowMode = TheGlobalData->m_windowMode;
	const Bool oldVSync = TheGlobalData->m_vsync;
	const Int oldScaling = TheGlobalData->m_fullscreenScaling;
	const MonitorEntry oldMonitor = findMonitor( TheGlobalData->m_monitor.str() );

	//-------------------------------------------------------------------------------------------------
	// The catalog's controls, read back into GlobalData and onto Options.ini where the player changed
	// them.  The monitor goes in with them, because a borderless window takes its size from it.
	readCatalogWidgets( *pref );
	// the phone hides the monitor and the resolution: the platform layer owns its one screen
	const MonitorEntry monitor = TouchUI_enabled() ? oldMonitor : selectedMonitor();
	TheWritableGlobalData->m_monitor = monitor.device;

	//
	// A catalog row writes its own GlobalData field and nothing else, so the window mode is a raw
	// number until this runs: applyWindowMode is what turns it into the windowed flag the device
	// layer reads, and into the desktop resolution and edge scrolling that borderless means.  The
	// resolution block further down then hands all of it to the display in one change.
	//
	applyWindowMode();

	//-------------------------------------------------------------------------------------------------
//	// provider type
//	Bool isChecked = GadgetCheckBoxIsChecked(checkAudioHardware);
//	TheAudio->setHardwareAccelerated(isChecked);
//	(*pref)["3DAudioProvider"] = TheAudio->getProviderName(TheAudio->getSelectedProvider());
//
	//-------------------------------------------------------------------------------------------------
	// speaker setup and endpoint, in place of EA's surround check box
	saveAudioOutputOptions( *pref );
	saveMenuBackground( *pref );

	//-------------------------------------------------------------------------------------------------
	// language filter
	if( GadgetCheckBoxIsChecked( checkLanguageFilter ) )
	{
			//GadgetCheckBoxSetChecked( checkLanguageFilter, true);
			TheWritableGlobalData->m_languageFilterPref = true;
			(*pref)["LanguageFilter"] = "true";
	}
	else
	{
			//GadgetCheckBoxSetChecked( checkLanguageFilter, false);
			TheWritableGlobalData->m_languageFilterPref = false;
			(*pref)["LanguageFilter"] = "false";
	}
	
	//-------------------------------------------------------------------------------------------------
	// send Delay
	TheWritableGlobalData->m_firewallSendDelay = GadgetCheckBoxIsChecked(checkSendDelay);
	if (TheGlobalData->m_firewallSendDelay) {
		(*pref)["SendDelay"] = AsciiString("yes");
	} else {
		(*pref)["SendDelay"] = AsciiString("no");
	}

	//-------------------------------------------------------------------------------------------------
	// Cloud shadows are no preset's (GameLODManager::applyStaticLODLevel leaves them), and a preset
	// picked here still shows its step's value in the box, so the box is saved whatever the preset.
	TheWritableGlobalData->m_useCloudMap = GadgetCheckBoxIsChecked( checkCloudShadows );
	(*pref)["UseCloudMap"] = TheGlobalData->m_useCloudMap ? AsciiString("yes") : AsciiString("no");

	// no preset has an opinion on the behind-buildings marker, so neither does the detail box
	TheWritableGlobalData->m_enableBehindBuildingMarkers = GadgetCheckBoxIsChecked( checkBuildingOcclusion );
	(*pref)["BuildingOcclusion"] = TheWritableGlobalData->m_enableBehindBuildingMarkers ? AsciiString("yes") : AsciiString("no");

	//-------------------------------------------------------------------------------------------------
	// Custom game detail settings.
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
	if (index == CUSTOMDETAIL)
	{
 		//-------------------------------------------------------------------------------------------------
 		// Texture resolution slider
		{
				AsciiString prefString;

		 		val = GadgetSliderGetPosition(sliderTextureResolution);
				val = 2-val;

				prefString.format("%d",val);
				(*pref)["TextureReduction"] = prefString;

				if (TheGlobalData->m_textureReductionFactor != val)
				{
					TheGameClient->adjustLOD(val-TheGlobalData->m_textureReductionFactor);	//apply the new setting
				}
		}

		TheWritableGlobalData->m_useShadowVolumes = GadgetCheckBoxIsChecked( check3DShadows );
		(*pref)["UseShadowVolumes"] = TheWritableGlobalData->m_useShadowVolumes ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_useShadowDecals = GadgetCheckBoxIsChecked( check2DShadows );
		(*pref)["UseShadowDecals"] = TheWritableGlobalData->m_useShadowDecals ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_useLightMap = GadgetCheckBoxIsChecked( checkGroundLighting );
		(*pref)["UseLightMap"] = TheGlobalData->m_useLightMap ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_showSoftWaterEdge = GadgetCheckBoxIsChecked( checkSmoothWater );
		(*pref)["ShowSoftWaterEdge"] = TheGlobalData->m_showSoftWaterEdge ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_useDrawModuleLOD = !GadgetCheckBoxIsChecked( checkExtraAnimations );
		(*pref)["ExtraAnimations"] = TheGlobalData->m_useDrawModuleLOD ? AsciiString("no") : AsciiString("yes");

		// without the fork's box the trees sway with the extra animations, as retail decided it
		TheWritableGlobalData->m_useTreeSway = checkTreeSway ? GadgetCheckBoxIsChecked( checkTreeSway ) : !TheGlobalData->m_useDrawModuleLOD;
		(*pref)["TreeSway"] = TheGlobalData->m_useTreeSway ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_enableDynamicLOD = !GadgetCheckBoxIsChecked( checkNoDynamicLod );
		(*pref)["DynamicLOD"] = TheGlobalData->m_enableDynamicLOD ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_useHeatEffects = GadgetCheckBoxIsChecked( checkHeatEffects );
		(*pref)["HeatEffects"] = TheGlobalData->m_useHeatEffects ? AsciiString("yes") : AsciiString("no");

		// Never write this out
		//TheWritableGlobalData->m_useFpsLimit = !GadgetCheckBoxIsChecked( checkUnlockFps );
		//(*pref)["FPSLimit"] = TheGlobalData->m_useFpsLimit ? AsciiString("yes") : AsciiString("no");

		TheWritableGlobalData->m_useTrees = GadgetCheckBoxIsChecked( checkProps);
		(*pref)["ShowTrees"] = TheWritableGlobalData->m_useTrees ? AsciiString("yes") : AsciiString("no");

 		//-------------------------------------------------------------------------------------------------
		// Particle Cap slider
		{
				AsciiString prefString;

		 		val = GadgetSliderGetPosition(sliderParticleCap);

				prefString.format("%d",val);
				(*pref)["MaxParticleCount"] = prefString;

				TheWritableGlobalData->m_maxParticleCount = val;
		}
	}

	//-------------------------------------------------------------------------------------------------
	// LOD
	Bool levelChanged=FALSE;
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
	//The levels stored by the LOD Manager are inverted compared to GUI so find correct one:
	switch (index) {
	case ULTRADETAIL:
		levelChanged=TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_ULTRA);
		break;
	case HIGHDETAIL:
		levelChanged=TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_HIGH);
		break;
	case MEDIUMDETAIL:
		levelChanged=TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_MEDIUM);
		break;
	case LOWDETAIL:
		levelChanged=TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_LOW);
		break;
	case CUSTOMDETAIL:
		levelChanged=TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_CUSTOM);
		break;
	default:
		DEBUG_ASSERTCRASH(FALSE,("LOD passed in was %d, %d is not a supported LOD",index,index));
		break;
	}

	if (levelChanged)
	        (*pref)["StaticGameLOD"] = TheGameLODManager->getStaticGameLODLevelName(TheGameLODManager->getStaticLODLevel());

	//-------------------------------------------------------------------------------------------------
	// Resolution and window mode.
	//
	// One device change rather than two: the mode decides whether the device is windowed, and
	// borderless decides the resolution as well - applyWindowMode above has already put the desktop
	// size in GlobalData, and the dropdown has no say over a window that covers the display.
	//
	GadgetComboBoxGetSelectedPos( comboBoxResolution, &index );
	Int xres, yres, bitDepth;

	oldDispSettings.xRes = TheDisplay->getWidth();
	oldDispSettings.yRes = TheDisplay->getHeight();
	oldDispSettings.bitDepth = TheDisplay->getBitDepth();
	oldDispSettings.windowed = TheDisplay->getWindowed();

	xres = TheGlobalData->m_xResolution;
	yres = TheGlobalData->m_yResolution;
	bitDepth = TheDisplay->getBitDepth();
	if( TheGlobalData->m_windowMode != WINDOW_MODE_BORDERLESS && index >= 0 && index < menuModeCount && !TouchUI_enabled() )
	{
		xres = menuModes[ index ].width;
		yres = menuModes[ index ].height;
	}

	//
	// Not the windowed flag: borderless and windowed are both windowed devices, and a switch between
	// those two is a change of frame with the same flag on both sides of it.
	//
	const Bool sizeChanged = ( oldDispSettings.xRes != xres || oldDispSettings.yRes != yres );
	const Bool modeChanged = ( oldWindowMode != TheGlobalData->m_windowMode );
	const Bool vsyncChanged = ( oldVSync != TheGlobalData->m_vsync );
	const Bool monitorChanged = ( ::strcasecmp( oldMonitor.device, monitor.device ) != 0 );
	const Bool scalingChanged = ( oldScaling != TheGlobalData->m_fullscreenScaling );

	if( sizeChanged || modeChanged || vsyncChanged || monitorChanged || scalingChanged )
	{
		if( !TheDisplay->setDisplayMode( xres, yres, bitDepth, TheGlobalData->m_windowed ) )
		{
			// the game is still where it was, so the window's next move must not go anywhere else
			TheWritableGlobalData->m_monitor = oldMonitor.device;
			applyWindowMode();
		}
		else
		{
			TheWritableGlobalData->m_xResolution = xres;
			TheWritableGlobalData->m_yResolution = yres;
			(*pref)["Monitor"] = monitor.device;

			TheHeaderTemplateManager->headerNotifyResolutionChange();
			TheMouse->mouseNotifyResolutionChange();

			AsciiString prefString;
			prefString.format("%d %d", xres, yres );
			(*pref)["Resolution"] = prefString;

			//
			// Every window on screen was laid out against the old size, so the shell is rebuilt from
			// the layouts.  A mode change that keeps the resolution - fullscreen to borderless on a
			// screen the game was already filling - changes no rectangle, so it does not pay for a
			// trip back to the main menu.
			//
			if( sizeChanged )
			{
				// only a resolution change gets the "keep these settings?" dialog; the frame round a
				// window is not something a player needs talking out of
				dispChanged = TRUE;

				//Save new settings for a dialog box confirmation after options are accepted
				newDispSettings.xRes = xres;
				newDispSettings.yRes = yres;
				newDispSettings.bitDepth = bitDepth;
				newDispSettings.windowed = TheDisplay->getWindowed();

				//
				// The shell and the command bar are rebuilt after this function returns, not here.
				// Every static GameWindow * in this file points into the options layout, the options
				// layout belongs to the shell, and the rest of saveOptions goes on reading those
				// pointers - the volume sliders and the gamma slider are all below this block.
				// Deleting the shell in the middle of it read four windows back out of freed pool
				// blocks.
				//
				pendingShellRebuild = TRUE;
			}
		}
	}

	//-------------------------------------------------------------------------------------------------
	// IP address
	UnsignedInt ip;
	GadgetComboBoxGetSelectedPos(comboBoxLANIP, &index);
	if (index>=0 && TheGlobalData)
	{
		ip = (UnsignedInt)(uintptr_t)GadgetComboBoxGetItemData(comboBoxLANIP, index);
		TheWritableGlobalData->m_defaultIP = ip;
		pref->setLANIPAddress(ip);
	}
	GadgetComboBoxGetSelectedPos(comboBoxOnlineIP, &index);
	if (index>=0)
	{
		ip = (UnsignedInt)(uintptr_t)GadgetComboBoxGetItemData(comboBoxOnlineIP, index);
		pref->setOnlineIPAddress(ip);
	}

	//-------------------------------------------------------------------------------------------------
	// HTTP Proxy
	GameWindow *textEntryHTTPProxy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("OptionsMenu.wnd:TextEntryHTTPProxy"));
	if (textEntryHTTPProxy)
	{
		UnicodeString uStr = GadgetTextEntryGetText(textEntryHTTPProxy);
		AsciiString aStr;
		aStr.translate(uStr);
		SetStringInRegistry("", "Proxy", aStr.str());
		ghttpSetProxy(aStr.str());
	}

	//-------------------------------------------------------------------------------------------------
	// Firewall Port Override
	GameWindow *textEntryFirewallPortOverride = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("OptionsMenu.wnd:TextEntryFirewallPortOverride"));
	if (textEntryFirewallPortOverride)
	{
		UnicodeString uStr = GadgetTextEntryGetText(textEntryFirewallPortOverride);
		AsciiString aStr;
		aStr.translate(uStr);
		Int override = atoi(aStr.str());
		if (override < 0 || override > 65535)
			override = 0;
		if (TheGlobalData->m_firewallPortOverride != override)
		{	TheWritableGlobalData->m_firewallPortOverride = override;
		    aStr.format("%d", override);
			(*pref)["FirewallPortOverride"] = aStr;
		}
	}

	//-------------------------------------------------------------------------------------------------
	// antialiasing
  GadgetComboBoxGetSelectedPos(comboBoxAntiAliasing, &index);
  if( index >= 0 && TheGlobalData->m_antiAliasBoxValue != index )
  {
    TheWritableGlobalData->m_antiAliasBoxValue = index;
    AsciiString prefString;
		prefString.format("%d", index);
		(*pref)["AntiAliasing"] = prefString;
  }


	//-------------------------------------------------------------------------------------------------
	// mouse mode
	// the box is the running mouse's, and only that mouse's line is written; the phone hides both boxes
	if( !TouchUI_enabled() )
	{
		const Bool reforged = !TheGlobalData->isClassicMouse();
		const Bool alternate = GadgetCheckBoxIsChecked(checkAlternateMouse);
		if( reforged )
			TheWritableGlobalData->m_useAlternateMouseReforged = alternate;
		else
			TheWritableGlobalData->m_useAlternateMouse = alternate;
		(*pref)[ alternateMouseKey( reforged ) ] = alternate ? AsciiString("yes") : AsciiString("no");
	}

	TheWritableGlobalData->m_clientRetaliationModeEnabled = GadgetCheckBoxIsChecked(checkRetaliation);
	(*pref)["Retaliation"] = TheWritableGlobalData->m_clientRetaliationModeEnabled? AsciiString("yes") : AsciiString("no");

	if( !TouchUI_enabled() )
	{
		TheWritableGlobalData->m_doubleClickAttackMove = GadgetCheckBoxIsChecked( checkDoubleClickAttackMove );
		(*pref)["UseDoubleClickAttackMove"] = TheWritableGlobalData->m_doubleClickAttackMove ? AsciiString("yes") : AsciiString("no");
	}

	//-------------------------------------------------------------------------------------------------
	// scroll speed val
	val = GadgetSliderGetPosition(sliderScrollSpeed);
	if(val != -1)
	{
		TheWritableGlobalData->m_keyboardScrollFactor = val/100.0f;
		DEBUG_LOG(("Scroll Spped val %d, keyboard scroll factor %f\n", val, TheGlobalData->m_keyboardScrollFactor));
		AsciiString prefString;
		prefString.format("%d", val);
		(*pref)["ScrollFactor"] = prefString;
	}
	
	saveVolumeOptions( *pref );

 	//-------------------------------------------------------------------------------------------------
 	// slider Gamma
 	val = GadgetSliderGetPosition(sliderGamma);
 	if(val != -1)
 	{
		Real gammaval=1.0f;
		//generate a value between 0.6 and 2.0.
		if (val < 50)
		{	//darker gamma
			if (val <= 0)
				gammaval = 0.6f;
			else
				gammaval=1.0f-(0.4f) * (Real)(50-val)/50.0f;
		}
		else
		if (val > 50)
			gammaval=1.0f+(1.0f) * (Real)(val-50)/50.0f;

 		AsciiString prefString;
 		prefString.format("%d", val);
 		(*pref)["Gamma"] = prefString;

		if (TheGlobalData->m_displayGamma != gammaval)
		{	TheWritableGlobalData->m_displayGamma = gammaval;
			TheDisplay->setGamma(TheGlobalData->m_displayGamma,0.0f, 1.0f, FALSE);
		}
 	}

	// whatever the page wrote, a phone keeps its ceilings (the merged models the slider set included)
	forcePhoneOptions();
}

static void DestroyOptionsLayout() {

	SignalUIInteraction(SHELL_SCRIPT_HOOK_OPTIONS_CLOSED);

	showMainMenuColumns();
	lookForget();
	TheShell->destroyOptionsLayout();
	OptionsLayout = NULL;
}

//
// Every window on screen was laid out against the old size, so the shell is rebuilt from the
// layouts.  This runs after the options layout is gone: it deletes the shell those windows belong
// to, so nothing that still holds one of them may run afterwards.  A mode change that keeps the
// resolution - fullscreen to borderless on a screen the game was already filling - changes no
// rectangle and never gets here.
//
static void applyPendingShellRebuild( void )
{
	if( !pendingShellRebuild )
		return;
	pendingShellRebuild = FALSE;

	const Bool inMatch = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if( inMatch )
		MainMenuKeepOnlineThroughRebuild();	// the main menu's destroy would end an online match

	delete TheShell;
	TheShell = NULL;

	TheShell = MSGNEW("GameClientSubsystem") Shell;
	TheShell->init();

	TheInGameUI->notifyResolutionChange();

	//
	// Out of a match the shell is what you are looking at, so it opens on the main menu.  In one,
	// the menus were rebuilt for the next time you want them and the thing on screen is the
	// battlefield: pushing the main menu over a running game is why the resolution list used to be
	// greyed out in-game at all.  The command bar has just been built from its layouts and comes up
	// hidden, so it is put back.
	//
	if( inMatch )
	{
		//
		// A Shell is born active - the constructor says so, because a shell that is being built is
		// normally a shell somebody is about to look at.  In a match nobody is, and an active shell
		// is not a cosmetic detail: WindowXlat hands every mouse and key message to the window
		// system and then marks it used whenever the shell is active, so nothing reaches the
		// command translator, the selection translator or the camera.  The menus went on answering
		// clicks while production, unit orders, the camera keys and the whole keyboard did nothing.
		//
		TheShell->hideShell();

		ShowControlBar( TRUE );
	}
	else
		TheShell->push( AsciiString("Menus/MainMenu.wnd") );
}

//
// What the money box on the command bar actually says.  The bar is thrown away and built again by
// every one of these mode changes, and the new gadget carries the "GUI:$$$" its .wnd ships with
// until something writes a number over it - so this line reading dollar signs a full second after a
// rebuild is the readout that never got written.
//
static void resDrillLogMoney( const char *tag )
{
	GameWindow *moneyWindow = TheWindowManager->winGetWindowFromId(
		NULL, TheNameKeyGenerator->nameToKey( AsciiString( "ControlBar.wnd:MoneyDisplay" ) ) );

	if( moneyWindow == NULL )
	{
		DEBUG_LOG(("RESDRILL: %s, no money readout on the bar\n", tag));
		return;
	}

	AsciiString text;
	text.translate( GadgetStaticTextGetText( moneyWindow ) );
	DEBUG_LOG(("RESDRILL: %s, money readout reads \"%s\"\n", tag, text.str()));
}

//
// Every top-level window the manager is holding.  A rebuild that leaves the old copy on the list
// shows up here as the same name twice, which on screen is one panel painted over another.
//
static void resDrillLogWindowRoots( const char *tag )
{
	Int count = 0;

	for( GameWindow *window = TheWindowManager->winGetWindowList(); window;
			 window = window->winGetNext() )
	{
		ICoord2D position, size;
		window->winGetScreenPosition( &position.x, &position.y );
		window->winGetSize( &size.x, &size.y );

		DEBUG_LOG(("RESDRILL: %s, root \"%s\" (%d,%d %dx%d)%s\n",
			tag, window->winGetInstanceData()->m_decoratedNameString.str(),
			position.x, position.y, size.x, size.y,
			window->winIsHidden() ? " hidden" : ""));
		count++;
	}

	DEBUG_LOG(("RESDRILL: %s, %d top level windows\n", tag, count));
}

//
// -resdrill: the resolution change a player makes in the middle of a match, made from a script.
//
// It lives here rather than in the drill's own file because the sequence is the thing under test -
// reset the device, throw the shell away, build the command bar again while the match that owns it
// keeps running - and a copy of that sequence somewhere else would be a copy that can go right
// while the real one goes wrong.  Everything below the mode change is applyPendingShellRebuild,
// which is what the options menu itself reaches on its way out.
//
void ResolutionDrillApply( Int xres, Int yres )
{
	if( TheDisplay == NULL )
		return;

	const Int wasX = TheDisplay->getWidth();
	const Int wasY = TheDisplay->getHeight();
	const Int bitDepth = TheDisplay->getBitDepth();

	// The list the options menu is about to show, which is the monitor the game is on.
	DisplayModeEntry modes[ MAX_DISPLAY_MODE_ENTRIES ];
	const Int modeCount = listDisplayModes( findMonitor( TheGlobalData->m_monitor.str() ).device,
																					modes, MAX_DISPLAY_MODE_ENTRIES );

	// With no size asked for, take the first mode the monitor offers that is not the one on screen.
	// A drill that had to be told the monitor's modes would be a drill nobody runs on a new machine.
	if( xres <= 0 || yres <= 0 )
	{
		xres = yres = 0;
		for( Int i = 0; i < modeCount; i++ )
		{
			if( modes[ i ].width != wasX || modes[ i ].height != wasY )
			{
				xres = modes[ i ].width;
				yres = modes[ i ].height;
				break;
			}
		}
	}

	if( xres <= 0 || yres <= 0 || ( xres == wasX && yres == wasY ) )
	{
		DEBUG_LOG(("RESDRILL: no second mode to switch to, still %dx%d\n", wasX, wasY));
		return;
	}

	// which entry of the dropdown that is: the combo is filled straight off the same list, so the
	// entry index and the mode index are the same number
	Int modeIndex = -1;
	for( Int m = 0; m < modeCount; m++ )
	{
		if( modes[ m ].width == xres && modes[ m ].height == yres )
		{
			modeIndex = m;
			break;
		}
	}
	if( modeIndex < 0 )
	{
		DEBUG_LOG(("RESDRILL: %dx%d is not a mode this monitor offers\n", xres, yres));
		return;
	}

	DEBUG_LOG(("RESDRILL: %dx%d -> %dx%d (mode %d, bit depth %d)\n",
		wasX, wasY, xres, yres, modeIndex, bitDepth));

	//
	// From here it is the player's own route and nothing else: open the quit menu, open the options
	// menu the way that menu's Options button does, put the dropdown on the mode we want, and press
	// Accept.  Doing the device change directly instead - which this used to - skips the part that
	// broke, which is the shell being torn down and rebuilt from inside a shell window's own message
	// handler while the options layout is still on the stack.  QuitMenu.cpp's buttonOptions branch
	// is the three lines below.
	//
	// The quit menu is not decoration here.  It pauses the game and takes input off the player until
	// Return is pressed, and it is stretched to the screen it was built on, so a resolution change
	// under it puts Return somewhere other than where the button now is - off the edge entirely on a
	// smaller screen, which is a paused match with no way out.
	//
	if( !TheInGameUI->isQuitMenuVisible() )
		ToggleQuitMenu();

	WindowLayout *optLayout = TheShell->getOptionsLayout( TRUE );
	if( optLayout == NULL )
	{
		DEBUG_LOG(("RESDRILL: no options layout to open\n"));
		return;
	}
	optLayout->runInit();
	optLayout->hide( FALSE );
	optLayout->bringForward();

	if( comboBoxResolution == NULL )
	{
		DEBUG_LOG(("RESDRILL: the options menu came up without its resolution dropdown\n"));
		return;
	}
	//
	// Drop the list open first, by pressing the dropdown's own button.  Setting the selection
	// straight skips the one thing a player cannot skip: opening a combo box makes it the window
	// manager's lone window, and the lone window is the one pointer processDestroyList does not
	// clear when the window it names is destroyed.
	//
	GameWindow *dropDownButton = GadgetComboBoxGetDropDownButton( comboBoxResolution );
	if( dropDownButton != NULL )
		TheWindowManager->winSendSystemMsg( comboBoxResolution, GBM_SELECTED,
																				(WindowMsgData)dropDownButton,
																				dropDownButton->winGetWindowId() );

	GadgetComboBoxSetSelectedPos( comboBoxResolution, modeIndex );

	GameWindow *parent = TheWindowManager->winGetWindowFromId(
		NULL, TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:OptionsMenuParent" ) ) );
	NameKeyType acceptID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ButtonAccept" ) );
	GameWindow *accept = TheWindowManager->winGetWindowFromId( parent, acceptID );
	if( parent == NULL || accept == NULL )
	{
		DEBUG_LOG(("RESDRILL: no Accept button on the options menu (parent %p, button %p)\n",
			parent, accept));
		return;
	}

	QuitMenuLogPlacement( "before the mode change" );
	resDrillLogMoney( "before the mode change" );
	resDrillLogWindowRoots( "before the mode change" );
	TheWindowManager->logInputOwners( "before the mode change" );

	DEBUG_LOG(("RESDRILL: pressing Accept\n"));
	TheWindowManager->winSendSystemMsg( parent, GBM_SELECTED, (WindowMsgData)accept, acceptID );

	DEBUG_LOG(("RESDRILL: shell and command bar rebuilt at %dx%d\n",
		TheDisplay->getWidth(), TheDisplay->getHeight()));

	QuitMenuLogPlacement( "after the mode change" );
}

//
// Accept leaves the "keep this resolution?" box on screen, and a player answers it - so the drill
// has to as well.  Cancel is the longer of the two answers: DeclineResolution changes the mode back
// and rebuilds the shell and the command bar a *second* time, from inside the message box's own
// GBM_SELECTED handler, over windows the first rebuild already replaced.  Answering it on a later
// frame rather than in the same breath as Accept is the point; the box a player sees has been on
// screen for a second or two by the time it is clicked.
//
void ResolutionDrillDismiss( Bool accept )
{
	extern GameWindow *resAcceptMenu;		// MainMenu.cpp owns it, DoResolutionDialog fills it in

	if( resAcceptMenu == NULL )
	{
		DEBUG_LOG(("RESDRILL: no resolution dialog to answer\n"));
		return;
	}

	resDrillLogMoney( "after the mode change" );
	resDrillLogWindowRoots( "after the mode change" );
	TheWindowManager->logInputOwners( "after the mode change" );

	NameKeyType buttonID = TheNameKeyGenerator->nameToKey(
		AsciiString( accept ? "MessageBox.wnd:ButtonOk" : "MessageBox.wnd:ButtonCancel" ) );
	GameWindow *button = TheWindowManager->winGetWindowFromId( resAcceptMenu, buttonID );
	if( button == NULL )
	{
		DEBUG_LOG(("RESDRILL: the resolution dialog has no %s button\n", accept ? "Ok" : "Cancel"));
		return;
	}

	DEBUG_LOG(("RESDRILL: answering the resolution dialog with %s\n", accept ? "Ok" : "Cancel"));
	TheWindowManager->winSendSystemMsg( resAcceptMenu, GBM_SELECTED, (WindowMsgData)button, buttonID );

	DEBUG_LOG(("RESDRILL: after the dialog the display is %dx%d\n",
		TheDisplay->getWidth(), TheDisplay->getHeight()));

	QuitMenuLogPlacement( "after the dialog" );
	TheWindowManager->logInputOwners( "after the dialog" );

	//
	// Press Return the way a player does, then say whether the game came back.  Input enabled 0 or
	// paused 1 on this line is the resolution change having stranded the menu that holds the pause.
	//
	if( TheInGameUI->isQuitMenuVisible() )
		ToggleQuitMenu();

	DEBUG_LOG(("RESDRILL: quit menu closed, input enabled %d, game paused %d\n",
		TheInGameUI->getInputEnabled() ? 1 : 0, TheGameLogic->isGamePaused() ? 1 : 0));

	resDrillLogWindowRoots( "after the quit menu closed" );
	TheWindowManager->logInputOwners( "after the quit menu closed" );
}

//-------------------------------------------------------------------------------------------------
// The Graphics page.
//
// These controls were EA's advanced display popup, which opened only when Custom was picked in the
// detail box, so choosing High never showed what High turns on.  They stand on the page now.
// Picking a preset shows its values in them without applying anything - Accept does that through
// setStaticLODLevel, as it always has - and touching any of them makes the detail box read Custom,
// which is the level saveOptions reads them back under.
//-------------------------------------------------------------------------------------------------
static GameWindow **const TheGraphicsDetailControls[] =
{
	&sliderTextureResolution, &sliderParticleCap,
	&check3DShadows, &check2DShadows, &checkCloudShadows, &checkGroundLighting, &checkSmoothWater,
	&checkProps, &checkExtraAnimations, &checkTreeSway, &checkHeatEffects, &checkNoDynamicLod,
};
enum { GRAPHICS_DETAIL_CONTROL_COUNT = sizeof( TheGraphicsDetailControls ) / sizeof( TheGraphicsDetailControls[ 0 ] ) };

static Bool isGraphicsDetailControl( const GameWindow *control )
{
	for( Int i = 0; i < GRAPHICS_DETAIL_CONTROL_COUNT; ++i )
		if( control != NULL && *TheGraphicsDetailControls[ i ] == control )
			return TRUE;

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// The Performance / Quality slider.  TheGraphicsQualityTable (OptionsCatalog.cpp) says what every
// graphics control on the Graphics and Effects pages shows at each of its steps, and the four
// presets in the detail box are four of those steps.  Moving the slider fills in the controls and
// puts the detail box on the preset the step is, or on Custom between them; Accept then applies
// whatever the controls show, as it does for a preset or for boxes ticked by hand.
//-------------------------------------------------------------------------------------------------
static const char *const TheDetailCaptions[ DETAIL ] = { "GUI:Ultra", "GUI:High", "GUI:Medium", "GUI:Low", "GUI:Custom" };

/** The GameLOD level behind a preset entry of the detail box, which lists them Ultra first. */
static StaticGameLODLevel detailLevel( Int index )
{
	return (StaticGameLODLevel)( STATIC_GAME_LOD_ULTRA - index );
}

/** The detail box's entry for a step of the slider: the preset on that step, otherwise Custom. */
static Int detailIndexAtStep( Int step )
{
	for( Int index = ULTRADETAIL; index < CUSTOMDETAIL; ++index )
		if( TheGraphicsQualityAnchors[ detailLevel( index ) ] == step )
			return index;

	return CUSTOMDETAIL;
}

static GameWindow *graphicsQualitySlider( void )
{
	return findOptionWidget( *findOptionDef( "GraphicsQuality" ) );
}

static GameWindow *graphicsQualityWidget( const GraphicsQualityRow &row )
{
	AsciiString name;
	name.format( "OptionsMenu.wnd:%s", row.control );
	return TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( name ) );
}

static Bool isGraphicsQualityControl( const GameWindow *control )
{
	for( Int row = 0; row < TheGraphicsQualityTableCount; ++row )
		if( graphicsQualityWidget( TheGraphicsQualityTable[ row ] ) == control )
			return TRUE;

	return FALSE;
}

static GameWindow *classicGraphicsCheckBox( void )
{
	return findOptionWidget( *findOptionDef( "ClassicGraphics" ) );
}

/** The sun shafts read the sun's map, which Classic Graphics and Direct3D 9 never draw, so their box is
	* greyed while the Classic box is ticked as well as under -d3d9, and follows the box when it is clicked. */
static void showSunShaftsAvailable( void )
{
	GameWindow *control = findOptionWidget( *findOptionDef( "SunShafts" ) );
	if( control != NULL )
		control->winEnable( TheGlobalData->m_direct3D11 && !GadgetCheckBoxIsChecked( classicGraphicsCheckBox() ) );
}

/** The row's control when the quality slider sets it, otherwise NULL.  It leaves a control the player
	* cannot change - greyed in a match or under Direct3D 9, hidden where the device lacks it - and,
	* while Classic Graphics is ticked, every row the fork added: under it a preset is EA's detail
	* settings alone, so the box can read High with the Reforged boxes off, which is what a first run is. */
static GameWindow *graphicsQualityDrivenWidget( const GraphicsQualityRow &row )
{
	GameWindow *control = graphicsQualityWidget( row );
	if( control == NULL || lookLocked( control ) )
		return NULL;

	if( GadgetCheckBoxIsChecked( classicGraphicsCheckBox() ) && graphicsQualityRowIsReforged( row ) )
		return NULL;

	return control;
}

/** What a row's control shows, in the table's terms: a check box 0 or 1, a combo box its entry, a slider its position. */
static Int graphicsQualityShownValue( GameWindow *control )
{
	if( BitTest( control->winGetStyle(), GWS_CHECK_BOX ) )
		return GadgetCheckBoxIsChecked( control ) ? 1 : 0;

	if( BitTest( control->winGetStyle(), GWS_COMBO_BOX ) )
	{
		Int entry = -1;
		GadgetComboBoxGetSelectedPos( control, &entry );
		return entry;
	}

	return GadgetSliderGetPosition( control );
}

/** A row's value at a step, held to the phone's ceilings on a phone: there a preset is its column capped. */
static Int graphicsQualityStepValue( Int row, Int step )
{
	const Int value = TheGraphicsQualityTable[ row ].values[ step ];
	return TouchUI_enabled() ? phoneGraphicsQualityValue( TheGraphicsQualityTable[ row ], value ) : value;
}

/** Whether every control the slider sets shows this step's value. */
static Bool graphicsQualityStepShown( Int step )
{
	for( Int row = 0; row < TheGraphicsQualityTableCount; ++row )
	{
		GameWindow *control = graphicsQualityDrivenWidget( TheGraphicsQualityTable[ row ] );
		if( control && graphicsQualityShownValue( control ) != graphicsQualityStepValue( row, step ) )
			return FALSE;
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// Every slider has a readout beside it.  The shipped screen had none, so a gamma slider, a scroll
// speed slider and three volume sliders gave no way to tell 40 from 60.
//-------------------------------------------------------------------------------------------------
enum SliderReadoutKind
{
	READOUT_NUMBER,			///< the slider's own position
	READOUT_PERCENT,		///< a 0..100 position with a percent sign
	READOUT_TEXTURE,		///< 0..2, low to high texture resolution
	READOUT_ANISOTROPY,	///< samples, where 0 is whatever the card offers
	READOUT_QUALITY,		///< the quality slider: the preset on its step, or how far along it is in percent
	READOUT_TENTHS_DEGREE,	///< tenths of a degree, shown as degrees with one decimal
	READOUT_HUNDREDTHS,		///< hundredths, shown as a number with two decimals
};

struct SliderReadout
{
	const char				*sliderName;
	const char				*readoutName;
	SliderReadoutKind	kind;
};

static const SliderReadout TheSliderReadouts[] =
{
	{ "OptionsMenu.wnd:SliderGamma",				"OptionsMenu.wnd:ValueGamma",							READOUT_NUMBER },
	{ "OptionsMenu.wnd:SliderGraphicsQuality",	"OptionsMenu.wnd:ValueGraphicsQuality",	READOUT_QUALITY },
	{ "OptionsMenu.wnd:LowResSlider",				"OptionsMenu.wnd:ValueTextureResolution",	READOUT_TEXTURE },
	{ "OptionsMenu.wnd:ParticleCapSlider",	"OptionsMenu.wnd:ValueParticleCap",				READOUT_NUMBER },
	{ "OptionsMenu.wnd:SliderAnisotropy",		"OptionsMenu.wnd:ValueAnisotropy",				READOUT_ANISOTROPY },
	{ "OptionsMenu.wnd:SliderMusicVolume",	"OptionsMenu.wnd:ValueMusicVolume",				READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderSFXVolume",		"OptionsMenu.wnd:ValueSFXVolume",					READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderVoiceVolume",	"OptionsMenu.wnd:ValueVoiceVolume",				READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderAmbientVolume",	"OptionsMenu.wnd:ValueAmbientVolume",		READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderAnnouncerVolume",	"OptionsMenu.wnd:ValueAnnouncerVolume",	READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderMasterVolume",	"OptionsMenu.wnd:ValueMasterVolume",			READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderScrollSpeed",	"OptionsMenu.wnd:ValueScrollSpeed",				READOUT_NUMBER },
	{ "OptionsMenu.wnd:SliderZoomSpeed",		"OptionsMenu.wnd:ValueZoomSpeed",					READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderTouchDragSpeed",	"OptionsMenu.wnd:ValueTouchDragSpeed",		READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderDragTolerance",	"OptionsMenu.wnd:ValueDragTolerance",			READOUT_NUMBER },
	{ "OptionsMenu.wnd:SliderMenuTransitionSpeed",	"OptionsMenu.wnd:ValueMenuTransitionSpeed",	READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderMinimapSize",	"OptionsMenu.wnd:ValueMinimapSize",				READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderRenderScale",	"OptionsMenu.wnd:ValueRenderScale",				READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderSharpening",	"OptionsMenu.wnd:ValueSharpening",				READOUT_PERCENT },
	{ "OptionsMenu.wnd:SliderSunSize",		"OptionsMenu.wnd:ValueSunSize",						READOUT_TENTHS_DEGREE },
	{ "OptionsMenu.wnd:SliderTracedLightResolution",	"OptionsMenu.wnd:ValueTracedLightResolution",	READOUT_HUNDREDTHS },
	{ "OptionsMenu.wnd:SliderLightBounces",	"OptionsMenu.wnd:ValueLightBounces",				READOUT_NUMBER },
};

static const char *const TheTextureResolutionCaptions[] = { "GUI:Low", "GUI:Medium", "GUI:High" };
enum { TEXTURE_RESOLUTION_STEPS = sizeof( TheTextureResolutionCaptions ) / sizeof( TheTextureResolutionCaptions[ 0 ] ) };

static void updateSliderReadouts( void )
{
	for( Int i = 0; i < (Int)( sizeof( TheSliderReadouts ) / sizeof( TheSliderReadouts[ 0 ] ) ); ++i )
	{
		const SliderReadout &readout = TheSliderReadouts[ i ];
		GameWindow *slider = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( readout.sliderName ) );
		GameWindow *value = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( readout.readoutName ) );
		// a stale Run/Window layout without the readouts still opens; it just says nothing
		if( slider == NULL || value == NULL )
			continue;

		const Int position = GadgetSliderGetPosition( slider );
		UnicodeString text;
		switch( readout.kind )
		{
			case READOUT_PERCENT:
				text.format( u"%d%%", position );
				break;

			case READOUT_TEXTURE:
				text = TheGameText->fetch( TheTextureResolutionCaptions[ max( 0, min( TEXTURE_RESOLUTION_STEPS - 1, position ) ) ] );
				break;

			case READOUT_TENTHS_DEGREE:
				text.format( u"%d.%d\u00b0", position / 10, position % 10 );
				break;

			case READOUT_HUNDREDTHS:
				text.format( u"%d.%02d", position / 100, position % 100 );
				break;

			case READOUT_ANISOTROPY:
				if( position == 0 )
					text = TheGameText->fetch( "GUI:AnisotropyCardMaximum" );
				else
					text.format( u"%dx", position );
				break;

			case READOUT_QUALITY:
			{
				// the box's word, not the step's: a box changed by hand leaves the slider on a preset's step
				Int detailIndex = CUSTOMDETAIL;
				GadgetComboBoxGetSelectedPos( comboBoxDetail, &detailIndex );
				if( detailIndex == CUSTOMDETAIL )
					text.format( u"%d%%", position * 100 / ( GRAPHICS_QUALITY_STEPS - 1 ) );
				else
					text = TheGameText->fetch( TheDetailCaptions[ detailIndex ] );
				break;
			}

			default:
				text.format( u"%d", position );
				break;
		}
		GadgetStaticTextSetText( value, text );
	}
}

static void updateDetailNote( void );

/** One quality table value in its control. */
static void setGraphicsQualityControl( GameWindow *control, Int value )
{
	if( BitTest( control->winGetStyle(), GWS_CHECK_BOX ) )
		GadgetCheckBoxSetChecked( control, value != 0 );
	else if( BitTest( control->winGetStyle(), GWS_COMBO_BOX ) )
		GadgetComboBoxSetSelectedPos( control, value );
	else
		GadgetSliderSetPosition( control, value );
}

/** Put one step of the quality slider in every control TheGraphicsQualityTable names, and the detail
	* box on the preset that step is, or on Custom between two of them.  A control the slider leaves
	* (graphicsQualityDrivenWidget) keeps what it shows, and so Accept leaves its setting alone. */
static void showGraphicsQualityStep( Int step )
{
	ignoreSelected = TRUE;
	for( Int row = 0; row < TheGraphicsQualityTableCount; ++row )
	{
		GameWindow *control = graphicsQualityDrivenWidget( TheGraphicsQualityTable[ row ] );
		if( control != NULL )
			setGraphicsQualityControl( control, graphicsQualityStepValue( row, step ) );
	}
	// trees are no step's: a preset gives them whenever the memory test passed, as applyStaticLODLevel does
	if( detailIndexAtStep( step ) != CUSTOMDETAIL && checkProps->winGetEnabled() )
		GadgetCheckBoxSetChecked( checkProps, TheGameLODManager->didMemPass() );
	GadgetComboBoxSetSelectedPos( comboBoxDetail, detailIndexAtStep( step ) );
	ignoreSelected = FALSE;

	updateSliderReadouts();
	updateDetailNote();
	lookShowViews();
	lookRefreshRows();
}

/** A preset picked in the detail box: the quality slider moves to its step and the controls show
	* that step.  Custom leaves both where they are. */
static void showDetailPreset( Int index )
{
	if( index == CUSTOMDETAIL )
		return;

	const Int step = TheGraphicsQualityAnchors[ detailLevel( index ) ];
	ignoreSelected = TRUE;
	GadgetSliderSetPosition( graphicsQualitySlider(), step );
	ignoreSelected = FALSE;
	showGraphicsQualityStep( step );
}

/** The Classic Graphics box clicked, outside a match.  Unticked, the page shows the High preset, which
	* is the Reforged picture in one click, and Accept saves it.  Ticked, the fork's rows go back to the
	* slider's first step, where every one of them is off, so no glow or filter stays behind under Classic. */
static void showClassicGraphicsChoice( void )
{
	if( !comboBoxDetail->winGetEnabled() )
		return;

	if( !GadgetCheckBoxIsChecked( classicGraphicsCheckBox() ) )
	{
		showSunShaftsAvailable();
		showDetailPreset( HIGHDETAIL );
		return;
	}

	ignoreSelected = TRUE;
	for( Int row = 0; row < TheGraphicsQualityTableCount; ++row )
	{
		GameWindow *control = graphicsQualityWidget( TheGraphicsQualityTable[ row ] );
		if( graphicsQualityRowIsReforged( TheGraphicsQualityTable[ row ] ) && !lookLocked( control ) )
			setGraphicsQualityControl( control, graphicsQualityStepValue( row, 0 ) );
	}
	ignoreSelected = FALSE;
	showSunShaftsAvailable();
	updateSliderReadouts();
	lookShowViews();
	lookRefreshRows();
}

/** The row Defaults leaves: the words and how the window sits on this monitor are the player's, for
	* the reason setDefaults leaves the resolution.  The slider's row follows the preset. */
static Bool defaultsKeepsRow( const OptionDef& def )
{
	static const char *const kept[] = { "TextLanguage", "WindowMode", "FullscreenScaling", "VSync", "GraphicsQuality" };
	for( Int i = 0; i < ARRAY_SIZE( kept ); ++i )
		if( strcmp( def.iniKey, kept[ i ] ) == 0 )
			return TRUE;

	return FALSE;
}

/** Defaults is the Classic game, as a first run has it: the box ticked and every catalog row on its
	* default, the preset the machine was rated for.  Accept saves what moved, so a Reforged player is one
	* untick away from High again.  A control hidden or greyed here (-d3d9, a match) keeps what it shows. */
static void showClassicDefaults( void )
{
	if( comboBoxDetail->winGetEnabled() )
	{
		GadgetCheckBoxSetChecked( classicGraphicsCheckBox(), TRUE );
		showDetailPreset( STATIC_GAME_LOD_ULTRA - TheGameLODManager->findStaticLODLevel() );
	}

	ignoreSelected = TRUE;
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		const OptionDef& def = TheOptionCatalog[ i ];
		GameWindow *control = findOptionWidget( def );
		if( control != NULL && !defaultsKeepsRow( def ) && !lookLocked( control ) )
			setGraphicsQualityControl( control, optionDefaultValue( def ) );
	}
	GadgetCheckBoxSetChecked( checkCloudShadows, optionDefaultValue( *findOptionDef( "UseCloudMap" ) ) != 0 );
	ignoreSelected = FALSE;
	showSunShaftsAvailable();

	defaultsPressed = TRUE;
	updateSliderReadouts();
	lookShowViews();
	lookRefreshRows();
}

/** The grey line under the detail box: what the picked preset turns on, and that picking one only
	* fills in the boxes until Accept.  GUI:DetailNote0..4 follow the box's own order, Ultra to Custom. */
static void updateDetailNote( void )
{
	GameWindow *note = TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( "OptionsMenu.wnd:DetailNote" ) );
	// a stale Run/Window layout without the line still opens; it just says nothing
	if( note == NULL )
		return;

	Int index = CUSTOMDETAIL;
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
	if( index < ULTRADETAIL || index > CUSTOMDETAIL )
		index = CUSTOMDETAIL;

	AsciiString key;
	key.format( "GUI:DetailNote%d", index );
	GadgetStaticTextSetText( note, TheGameText->fetch( key ) );
}

/** A detail control was touched, so what the page shows is nobody's preset any more.  In a match the
	* box is greyed and keeps its preset: what can still change there (glow, the live effects) is the
	* catalog's to save, and Custom would be saved over the preset for it. */
static void markDetailCustom( void )
{
	Int index = CUSTOMDETAIL;
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
	if( index == CUSTOMDETAIL || !comboBoxDetail->winGetEnabled() )
		return;

	ignoreSelected = TRUE;
	GadgetComboBoxSetSelectedPos( comboBoxDetail, CUSTOMDETAIL );
	ignoreSelected = FALSE;
	updateSliderReadouts();
	updateDetailNote();
}
//-------------------------------------------------------------------------------------------------
// The screen in the menu language (docs/plans/MENU-REDESIGN.md, package 8; the design is
// experiments/proofs/2026-11-24/screens/settings/README-settings.md in the wrapper).  The layout
// (Tools/optionsmenu_layout.py) holds the windows at 1920x1080: a rail of tabs with Look and
// Quality under them, one column of rows, each row a container Row<Stem> round its label and control,
// Audio's volumes as Fader<Stem>, and the pane.  Hotkeys' rows are made here, one Command<ID> for every
// command the game has (lookMakeCommands).  Every row of a page stands in the column, no fold; a
// page taller than the body scrolls under the wheel with a thin track at the column's right edge while
// the pane stays put.  The code lays each page down its column again whenever a row goes or the page
// scrolls (optionsFlow), and draws every line, frame, state and figure.  The pane explains the row under the
// pointer or the focus, with what it needs, what needs it, its choices and the page as it stands.
//-------------------------------------------------------------------------------------------------
namespace
{
	// the design's rects at 1080.  The phone's layout (OptionsMenuClassicTouch.wnd, TOUCH in
	// Tools/optionsmenu_layout.py) moves the ones lookUseTouchGeometry sets, so those are not const.
	Int LOOK_BODY_TOP = 132;
	Int LOOK_BODY_BOTTOM = 954;
	Int LOOK_ROWS_TOP = 186;
	Int LOOK_GROUP_GAP = 16;
	// the desktop's rail: the search, then the tree of pages down to Look
	const Int LOOK_RAIL_LEFT = 60;
	const Int LOOK_RAIL_RIGHT = 360;
	const Int LOOK_RAIL_TOP = 188;
	const Int LOOK_RAIL_BOTTOM = 762;
	const Int LOOK_TAB_HEIGHT = 46;
	const Int LOOK_TAB_GAP = 6;
	const Int LOOK_SECTION_PITCH = 30;
	const Int LOOK_SECTIONS_FOOT = 8;			///< the open tab's air under its last section
	const Int LOOK_TREE_PITCH = 28;				///< a line of a search's tree, and the least one reads at
	const Int LOOK_TREE_PITCH_LEAST = 22;
	const Int LOOK_HEADING_MIDDLE = 152;	///< the page's name over its rows
	const Int LOOK_COUNT_RIGHT = 1012;		///< "5 of 11", left of the keys that walk a search
	const Int LOOK_ROWS_LEFT = 388;
	Int LOOK_ROWS_RIGHT = 1340;
	// a long page's scroll bar: the desktop's 4 px line at the column's edge, the phone's a thumb's width
	// (24 dp) between the rows and the pane, inside the page window (Tools/optionsmenu_layout.py, TOUCH)
	Int LOOK_TRACK_LEFT = 1336;
	Int LOOK_TRACK_RIGHT = 1340;
	const Int LOOK_LABEL_INSET = 16;			///< the label's left inside a row
	Int LOOK_CONTROL_INSET = 552;					///< the control column's left inside a row (940; the phone's 768)
	Int LOOK_PANE_LEFT = 1364;
	Int LOOK_PANE_RIGHT = 1860;
	Int LOOK_PANE_INNER_LEFT = 1380;
	Int LOOK_PANE_INNER_RIGHT = 1844;
	Int LOOK_FOOT_RULE = 966;
	Int LOOK_KEYS_MIDDLE = 1006;
	Int LOOK_WHEEL_STEP = 3 * 40;					///< a wheel notch's scroll, three rows; the phone's drag sends one a list row
	// Hotkeys' commands, two columns under the drawn keyboard (HOTKEY_COMMANDS_PAGE in the script)
	const Int LOOK_COMMANDS_TOP = 564;
	const Int LOOK_COMMANDS_BOTTOM = 906;
	const Int LOOK_COMMAND_LEFTS[] = { 388, 866 };
	const Int LOOK_COMMAND_WIDTH = 466;
	const Int LOOK_COMMAND_PITCH = 33;
	const Int LOOK_COMMAND_GAP = 3;				///< between two rows, under each
	const Int LOOK_COMMAND_HEAD = 36;

	// The phone's screen (docs/plans/ANDROID-TOUCH-MENUS.md): the BACK key at the top left beside the
	// title and Defaults at the top right, the rail of tabs 48 dp tall down to the foot, rows 56 dp, Look
	// and Quality in the foot between the rail and Accept, every window inside a 1920 wide screen's 36 dp
	// side insets.  Its own rects at 1080, the script's TOUCH; the panel itself is the whole safe area
	// (lookFrameDraw).  A wider screen stretches the board's x between the rail and the pane's right
	// (optionsTouchX, lookX), and Accept and Defaults keep their widths at the right with Quality's track
	// running up to Accept.
	const Int TOUCH_TITLE_LEFT = 400, TOUCH_TITLE_MIDDLE = 72, TOUCH_HEADER_RULE = 140;
	const Int TOUCH_DEFAULTS_LEFT = 1520;
	const Int TOUCH_LOOK_LEFT = 424, TOUCH_LOOK_RIGHT = 840;
	const Int TOUCH_QUALITY_LEFT = 872, TOUCH_QUALITY_RIGHT = 1307;
	const Int TOUCH_ACCEPT_LEFT = 1339, TOUCH_RIGHT = 1808;
	/// Look's and Quality's captions over their controls: halfway from the foot's rule (886) to Look's
	/// boxes (940), so the RESTART badge's box touches neither
	const Int TOUCH_FOOT_CAPTION = 913;
	const Int TOUCH_KEYS_TOP = 906, TOUCH_KEYS_BOTTOM = 1056;
	const Int TOUCH_CUE = 44;							///< the band under a long page's rows: how many more, and which way
	const Int TOUCH_FADER_MIN = 400;			///< the phone's faders: the script's TOUCH FADER_MIN, room for a 48 dp cap to travel

	enum LookItemKind { LOOK_HEAD, LOOK_ROW, LOOK_FADER, LOOK_COMMAND };

	/// a row's facts the plan gives it: its badges and what greys it
	enum
	{
		ROW_RESTART = 1 << 0,		///< takes effect after a restart: the RESTART badge
		ROW_NEXT_MAP = 1 << 1,	///< from the next map: the NEXT MAP badge
		ROW_REFORGED = 1 << 2,	///< greyed while Look is Classic
		ROW_ADVANCED = 1 << 3,	///< hidden until the Advanced toggle is on (always searchable)
	};

	const char *const TheAdvancedStems[] =
	{
		"DisableAIContent", "SaveCamera", "UseCamera",
		"FullscreenScaling", "SmoothMotion",
		"LANIP", "FirewallPortOverride", "OnlineIP", "SendDelay", "HTTPProxy", "ConnectionTest",
		"TextureFiltering", "CloudShadows",
		"SunShafts", "AmbientOcclusion", "MapLight", "Atmosphere", "ShowProps",
		"TerrainRelief", "SmoothWater",
		"Firelight", "HeatHaze",
		"GroundMarks",
		"WaterFftResolution", "WaterRefractionQuality", "MapAwareWaveHeading",
		"UnderwaterClarity", "Reflections", "WaterReflectionDetail",
		"SpeakerType", "IncomeSound", "LegacySound", "DynamicMusic",
		"StartAtMaxZoom", "IdleWorkerCamera", "EdgeScrollWindowed", "IsometricCamera",
		"DrawAnchor", "MoveAnchor", "DoubleClickAttackMove", "DragTolerance",
		"GridBuild", "SnapBuildNeighbour", "NudgeBuild", "ChromaLighting",
		"IncomeReadout", "HudWidth", "MenuTransitionSpeed", "TargetMarkers", "HitFlash",
		"BehindBuilding", "HealthBarColors", "AircraftAltitudeLine", "EmptyBuildingPips",
	};

	struct LookRowFlags
	{
		const char *stem;
		Int flags;
	};

	// SETTINGS-PLAN.md's badge column
	const LookRowFlags TheLookRowFlags[] =
	{
		{ "ShadowQuality", ROW_REFORGED },
		{ "InfantryShadows", ROW_NEXT_MAP },
		{ "ProjectileShadows", ROW_NEXT_MAP },
		{ "PropShadows", ROW_NEXT_MAP },
		{ "VolumetricSmoke", ROW_REFORGED },
		{ "MSAA", ROW_RESTART },
		{ "DepthOfField", ROW_REFORGED },
		{ "GraphicsApi", ROW_RESTART },
		{ "HDTextures", ROW_RESTART | ROW_REFORGED },
		{ "DetailedModels", ROW_RESTART | ROW_REFORGED },
		{ "FullDetailAtDistance", ROW_REFORGED },
		{ "TargetMarkers", ROW_REFORGED },
		{ "LightingStyle", ROW_NEXT_MAP | ROW_REFORGED },
		{ "UnitContrast", ROW_REFORGED },
		{ "MapLight", ROW_NEXT_MAP },
		{ "SunShafts", ROW_REFORGED },
		{ "AmbientOcclusion", ROW_REFORGED },
		{ "HemiAmbient", ROW_REFORGED },
		{ "InternalHdr", ROW_REFORGED },
		{ "TeamGlow", ROW_NEXT_MAP },
		{ "Atmosphere", ROW_REFORGED },
		{ "Weather", ROW_REFORGED },
		{ "ShowProps", ROW_NEXT_MAP },
		{ "FoliageQuality", ROW_REFORGED },
		{ "TerrainRelief", ROW_REFORGED },
		{ "SnowCover", ROW_REFORGED },
		{ "TreeSway", ROW_NEXT_MAP },
		{ "SmoothWater", ROW_NEXT_MAP },
		{ "WaterFoam", ROW_REFORGED },
		{ "WaterSplashes", ROW_REFORGED },
		{ "Smoke", ROW_RESTART },
		{ "ParticleBounce", ROW_RESTART },
		{ "Firelight", ROW_REFORGED },
		{ "GroundMarks", ROW_REFORGED },
		{ "Ragdoll", ROW_REFORGED },
		{ "KeepWrecks", ROW_REFORGED },
		{ "ExtraAnimations", ROW_NEXT_MAP },
		{ "Language", ROW_RESTART },
		{ "Look", ROW_RESTART },
	};

	/// a row another row greys (or hides) unless that one shows a value
	struct LookRowNeed
	{
		const char *stem;			///< the row greyed
		const char *needs;		///< the row it waits on
		Int value;						///< the value that row has to show: a check 0 or 1, a combo its entry
		Bool hideWhenEqual;		///< the other way round: the row goes while that row shows value
		const char *reason;		///< what stands in place of the control
	};

	const LookRowNeed TheLookRowNeeds[] =
	{
		{ "InfantryShadows", "CastShadows", 1, FALSE, "GUI:OptionsReasonCastShadows" },
		{ "WaterFoam", "WaterStyle", 0, FALSE, "GUI:OptionsReasonClassicWater" },
		{ "WaterSplashes", "WaterStyle", 0, FALSE, "GUI:OptionsReasonClassicWater" },
		{ "DynamicMusic", "LegacySound", 0, FALSE, "GUI:OptionsReasonLegacySound" },
		{ "FullscreenScaling", "WindowMode", WINDOW_MODE_FULLSCREEN, FALSE, "GUI:OptionsReasonFullscreen" },
		{ "EdgeScrollWindowed", "WindowMode", WINDOW_MODE_BORDERLESS, TRUE, NULL },
		{ "SunSize", "ShadowQuality", SHADOW_QUALITY_RAY_TRACED, FALSE, "GUI:OptionsReasonRayTraced" },
		{ "TracedLightResolution", "ShadowQuality", SHADOW_QUALITY_RAY_TRACED, FALSE, "GUI:OptionsReasonRayTraced" },
		{ "LightBounces", "ShadowQuality", SHADOW_QUALITY_RAY_TRACED, FALSE, "GUI:OptionsReasonRayTraced" },
		{ "RayDenoiser", "ShadowQuality", SHADOW_QUALITY_RAY_TRACED, FALSE, "GUI:OptionsReasonRayTraced" },
	};

	// the rows -d3d9 greys (OptionsMenuInit); Heat Haze is not one, EA's half of its box still draws there
	const char *const TheDirect3D11OnlyRows[] = { "MapLight", "TeamGlow", "WaterFoam", "GroundMarks", "Firelight", "HemiAmbient",
		"AmbientOcclusion", "InternalHdr", "Weather", "WaterSplashes", "Atmosphere", "KeepWrecks", "FoliageQuality",
		"SunShafts", "TerrainRelief", "SnowCover", "RenderScale", "Upscaler", "Sharpening", "SunSize",
		"LowLatency", "TracedLightResolution", "FrameGeneration", "LightBounces", "RayDenoiser", "DepthOfField",
		"UnitContrast" };

	// the merged lists' views and the models behind them, and the preset-driven models the slider still drives
	const char *const TheMergedModels[] =
	{
		"ComboBoxTextureFilter", "SliderAnisotropy", "CheckHeatEffects",
		"CheckWaterReflectionEnabled", "ComboBoxWaterReflection",
		"ParticleCapSlider",
		"Check2DShadows", "CheckInfantryShadows", "CheckProjectileShadows",
		"CheckPropShadows", "CheckParticleShadows", "CheckVolumetricSmoke",
		"CheckHemiAmbient", "CheckInternalHdr", "CheckTeamGlow",
		"CheckGroundLighting", "CheckTreeSway", "CheckNoDynamicLOD",
		"CheckFullDetailAtDistance", "CheckDebrisTrails", "CheckParticleBounce",
		"CheckSmokeFireLighting", "CheckExtraAnimations",
		"CheckWaterFoam", "CheckWaterSplashes",
	};

	struct LookItem
	{
		GameWindow *window;
		Int kind;							///< LookItemKind
		Int left, top, right, bottom;		///< as authored, at 1080
		AsciiString stem;
		UnicodeString fullName;	///< its label spelt out (OPTIONNAME), empty where the label is whole
		GameWindow *control;	///< the row's gadget; a fader's hidden slider
		GameWindow *readout;	///< a slider's value
		Int flags;						///< ROW_*
		Int group;						///< its head's index in the page
		Int offset;						///< how far down the column it stands, scrolled or not (optionsFlow)
		Int initialValue;			///< value when OptionsMenu opened (for dirty indicator)
		UnicodeString initialText;	///< text entry value when OptionsMenu opened
	};

	struct LookPage
	{
		std::vector< LookItem > items;
		Int scroll;
		OptionsFlowResult flow;
		Int settings;						///< the rail's count
	};

	/// an item by its page and its place there; -1, -1 for none
	struct LookRef
	{
		Int page;
		Int index;
	};

	/// a line of the desktop's rail: a page's name, a section under it or, while a search runs, a setting found
	struct LookRailLine
	{
		Int depth;						///< OptionsTreeDepth
		Int page;
		Int index;						///< its item on the page; -1 for the page's own line
		Int top, bottom;			///< on the board
	};

	/** New's cards, newest first: what a player of the last release has not met.  A release takes the old ones
		* out.  A card's line is OPTIONNEWS:<stem>; Tools/optionsmenu_layout.py's selfcheck reads this table. */
	struct LookNews
	{
		const char *stem;				///< the setting a click opens
		const char *section;		///< the head it tells of whole, its GUI:OptionsHead and OPTIONTIP name; NULL for the setting alone
		Int year, month, day;
		Bool isUpdate;					///< it was there and changed
	};
	const LookNews TheLookNews[] =
	{
		{ "FeedDefeated", "Notifications", 2026, 12, 22, FALSE },
		{ "StructureCollapse", NULL, 2026, 12, 22, TRUE },
		{ "SnowCover", NULL, 2026, 12, 22, FALSE },
		{ "KeepWrecks", NULL, 2026, 12, 22, FALSE },
		{ "UnitContrast", NULL, 2026, 12, 22, FALSE },
		{ "ProductionBadge", NULL, 2026, 12, 21, FALSE },
		{ "DepthOfField", NULL, 2026, 12, 21, FALSE },
		{ "FoliageQuality", NULL, 2026, 12, 19, TRUE },
	};
	enum { LOOK_NEWS_CARDS = 8 };		///< the layout's, NEWS_CARDS in the script
	const char LOOK_NEWS_CLOSED_KEY[] = "SettingsNewsClosed";
	AsciiString s_lookNewsClosed;		///< the cards closed for good, lookNewsId's with blanks between, as Options.ini has them
	std::vector< const LookNews * > s_lookNews;		///< what the cards tell, top down
	GameWindow *s_lookNewsCard[ LOOK_NEWS_CARDS ];
	GameWindow *s_lookNewsClose[ LOOK_NEWS_CARDS ];
	GameWindow *s_lookNewsCloseAll = NULL;
	Int s_lookNewsAt = 0;						///< the card the pane explains, the last hovered

	LookPage s_lookPage[ OPTIONS_PAGE_COUNT ];
	Int s_lookShown = OPTIONS_PAGE_SYSTEM;	///< the page on screen
	Int s_lookHoverPage = -1;			///< which page s_lookHover belongs to (differs from s_lookShown in search)
	Int s_lookHover = -1;					///< the item under the pointer, or the match a search stands on
	LookRef s_lookExplained = { -1, -1 };	///< what the desktop's pane explains: the last hovered, else the page's first
	std::vector< LookRailLine > s_lookRailLines;
	Int s_lookSection = -1;				///< the head last picked in the rail, until the page is scrolled by hand
	Int s_lookRail = 0;						///< or 1 Look, 2 Quality, which then win
	Bool s_lookBuilt = FALSE;
	Bool s_lookLockedBuilt = FALSE;
	Bool s_lookTested = FALSE;		///< the connection test was asked for since the game started
	Bool s_lookAdvanced = FALSE;	///< Advanced settings toggle (off by default)
	Bool s_lookSearching = FALSE;	///< non-empty live search query active
	UnicodeString s_lookSearchText;
	Int s_lookSearchScroll = 0;
	OptionsFlowResult s_lookSearchFlow;
	std::basic_string< WideChar > s_lookSearchNeedle;		///< the query as lookFoldChar reads it
	std::vector< LookRef > s_lookSearchRows;						///< the column: every section with a match, whole, its head first
	std::vector< LookRef > s_lookSearchMatches;					///< the settings found, a head where its own name was
	Int s_lookSearchAt = 0;															///< the match the keys stand on
	ICoord2D s_lookSearchMouse = { -1, -1 };						///< where the mouse lay when they moved there; it wins once it moves
	std::set< GameWindow * > s_lookLocked;
	std::map< GameWindow *, GameWinDrawFunc > s_lookControlDraws;
	std::map< GameWindow *, Int > s_lookItemOf;	///< a row's or fader's window -> its item on its page
	typedef std::pair< GameFont *, std::basic_string< WideChar > > LookTextKey;
	std::map< LookTextKey, DisplayString * > s_lookTexts;
	DisplayString *s_lookTipWords = NULL;	///< the desktop pane's words, wrapped to it
	GameWindow *s_lookTitle = NULL;
	GameWindow *s_lookVersion = NULL;
	GameWindow *s_lookPane = NULL;
	GameWindow *s_lookQuality = NULL;
	GameWindow *s_lookClassic = NULL;
	GameWindow *s_lookReforged = NULL;
	GameWindow *s_lookFiltering = NULL;
	GameWindow *s_lookReflections = NULL;
	GameWindow *s_lookParticleCap = NULL;
	GameWindow *s_lookSearchBox = NULL;
	GameWindow *s_lookAdvancedBtn = NULL;
	GameWindow *s_lookSearchPrevious = NULL;		///< the desktop's keys that walk a search
	GameWindow *s_lookSearchNext = NULL;
	GameWinInputFunc s_lookSearchOrigInput = NULL;
	Bool s_lookInMatch = FALSE;
	Bool s_lookInitialReady = FALSE;
	Bool s_lookInitialClassic = FALSE;
	Int s_lookInitialAudio[ 6 ] = { 100, 100, 100, 100, 80, 100 };	///< Master, Music, SFX, Voice, Ambient, Announcer
	Bool s_lookAudioPreviewed = FALSE;
}

static Bool lookLocked( GameWindow *control );
static void lookShowViews( void );
static void lookRefreshRows( void );
static void lookLayoutRail( void );
static void lookShowKeys( void );
static void lookRefreshCounts( void );
static void lookSnapshotInitial( void );
static Bool lookItemDirty( const LookItem &item );
static Bool lookAnyDirty( void );
static Bool lookAnyRestartDirty( void );
static void lookRestoreAudioPreview( void );

/// the rects the phone's layout moves: its own while the flag is on, the desktop's otherwise
static void lookUseTouchGeometry( void )
{
	const Bool touch = TouchUI_enabled();
	LOOK_BODY_TOP = touch ? 152 : 132;
	LOOK_BODY_BOTTOM = touch ? 882 : 954;
	LOOK_ROWS_TOP = touch ? 280 : 186;
	LOOK_GROUP_GAP = touch ? 19 : 16;
	LOOK_ROWS_RIGHT = touch ? 1096 : 1340;
	LOOK_TRACK_LEFT = touch ? 1112 : 1336;
	LOOK_TRACK_RIGHT = touch ? 1168 : 1340;
	LOOK_PANE_LEFT = touch ? 1184 : 1364;
	LOOK_PANE_RIGHT = touch ? 1808 : 1860;
	LOOK_CONTROL_INSET = touch ? 768 - 424 : 552;
	LOOK_PANE_INNER_LEFT = LOOK_PANE_LEFT + 16;
	LOOK_PANE_INNER_RIGHT = LOOK_PANE_RIGHT - 16;
	LOOK_FOOT_RULE = touch ? 886 : 966;
	LOOK_KEYS_MIDDLE = touch ? ( TOUCH_KEYS_TOP + TOUCH_KEYS_BOTTOM ) / 2 : 1006;
	LOOK_WHEEL_STEP = touch ? 131 : 3 * 40;
}

/// a board x on the screen: the board's own on the desktop, the phone's stretched across a wide screen
static Int lookX( Int x )
{
	if( TouchUI_enabled() )
	{
		const Int w = TheDisplay->getWidth();
		return optionsTouchX( x, UIStyle::boardFit( w, TheDisplay->getHeight() ).scale, w, TouchUI_insetLeft(), TouchUI_insetRight() );
	}
	return UIStyle::boardRect( x, 0, x, 0 ).lo.x;
}
static IRegion2D lookRect( Int l, Int t, Int r, Int b )
{
	IRegion2D box = UIStyle::boardRect( l, t, r, b );
	if( TouchUI_enabled() )
	{
		box.lo.x = lookX( l );
		box.hi.x = lookX( r );
	}
	return box;
}
static Int lookY( Int y ) { return UIStyle::boardRect( 0, y, 0, y ).lo.y; }
static Int lookPx( Real length ) { return UIStyle::pxOn( length, TheDisplay->getWidth(), TheDisplay->getHeight() ); }
/// the screen width between two board x: the desktop's a length at its scale, as it always was
static Int lookSpan( Int l, Int r ) { return TouchUI_enabled() ? lookX( r ) - lookX( l ) : lookPx( (Real)( r - l ) ); }
/// a screen length back on the board, the scale undone
static Int lookBoardLength( Int screen )
{
	const Real scale = UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() ).scale;
	return REAL_TO_INT_FLOOR( (Real)screen / ( scale > 0.0f ? scale : 1.0f ) + 0.5f );
}
/// the phone's Accept, 200 dp at the right whatever the stretch, and the quality track's right 32 short of it
static Int lookTouchAcceptLeft( void ) { return lookX( TOUCH_RIGHT ) - lookPx( (Real)( TOUCH_RIGHT - TOUCH_ACCEPT_LEFT ) ); }
static Int lookTouchQualityRight( void ) { return lookTouchAcceptLeft() - lookPx( (Real)( TOUCH_ACCEPT_LEFT - TOUCH_QUALITY_RIGHT ) ); }
/// the phone's Defaults at the top right, its width kept whatever the stretch
static Int lookTouchDefaultsLeft( void ) { return lookX( TOUCH_RIGHT ) - lookPx( (Real)( TOUCH_RIGHT - TOUCH_DEFAULTS_LEFT ) ); }
/// a check box, a thumb or a mark grows this much on a phone, where a finger has to see it
static Real lookMarkScale( void ) { return TouchUI_enabled() ? 2.2f : 1.0f; }

static IRegion2D lookWindowRect( GameWindow *window )
{
	IRegion2D r;
	Int w, h;
	window->winGetScreenPosition( &r.lo.x, &r.lo.y );
	window->winGetSize( &w, &h );
	r.hi.x = r.lo.x + w;
	r.hi.y = r.lo.y + h;
	return r;
}

/// a screen length back on the board
static Int lookBoardOf( Int screen, Bool vertical )
{
	const UIStyle::BoardFit fit = UIStyle::boardFit( TheDisplay->getWidth(), TheDisplay->getHeight() );
	const Real v = ( (Real)screen - (Real)( vertical ? fit.y : fit.x ) ) / ( fit.scale > 0.0f ? fit.scale : 1.0f );
	return REAL_TO_INT_FLOOR( v + 0.5f );
}

static void lookFill( const IRegion2D &r, Color color )
{
	TheDisplay->drawFillRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, color );
}

static void lookOutline( const IRegion2D &r, Color color )
{
	TheDisplay->drawOpenRect( r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, color );
}

static DisplayString *lookText( const UnicodeString &text, GameFont *font )
{
	const LookTextKey key( font, std::basic_string< WideChar >( text.str() ) );
	std::map< LookTextKey, DisplayString * >::iterator it = s_lookTexts.find( key );
	if( it != s_lookTexts.end() )
		return it->second;
	DisplayString *s = TheDisplayStringManager->newDisplayString();
	s->setFont( font );
	s->setText( text );
	s_lookTexts[ key ] = s;
	return s;
}

static void lookFreeTexts( void )
{
	for( std::map< LookTextKey, DisplayString * >::iterator it = s_lookTexts.begin(); it != s_lookTexts.end(); ++it )
		TheDisplayStringManager->freeDisplayString( it->second );
	s_lookTexts.clear();
	if( s_lookTipWords )
		TheDisplayStringManager->freeDisplayString( s_lookTipWords );
	s_lookTipWords = NULL;
}

static Int lookWidth( const UnicodeString &text, GameFont *font )
{
	if( text.isEmpty() || font == NULL )
		return 0;
	return lookText( text, font )->getWidth( -1 );
}

/// a string of a row's own, <prefix>:<stem>, empty where the row has none
static UnicodeString lookStemText( const char *prefix, const AsciiString &stem )
{
	AsciiString key;
	key.format( "%s:%s", prefix, stem.str() );
	return UIStyle::hasText( key.str() ) ? TheGameText->fetch( key ) : UnicodeString::TheEmptyString;
}

/// a row's name: a label cut to the old column's 15 letters ("Sel. Outlines") is spelt out
/// (OPTIONNAME:<stem>) where `room` holds it in `font`
static UnicodeString lookRowName( const LookItem &item, GameFont *font, Int room )
{
	return !item.fullName.isEmpty() && lookWidth( item.fullName, font ) <= room ? item.fullName : item.window->winGetText();
}

/// words at screen x (left, centre or right by align 0, 1, 2), centred on screen y; their width
static Int lookDraw( const UnicodeString &text, GameFont *font, Int x, Int middle, Color color, Int align = 0 )
{
	if( text.isEmpty() || font == NULL )
		return 0;
	DisplayString *s = lookText( text, font );
	Int w, h;
	s->getSize( &w, &h );
	if( align == 1 )
		x -= w / 2;
	else if( align == 2 )
		x -= w;
	s->draw( x, middle - h / 2, color, GameMakeColor( 0, 0, 0, 160 ) );
	return w;
}

/// 14 px capitals, tracked, centred on middle; their width
static Int lookCaps( const UnicodeString &text, Int x, Int middle, Color color, Int align = 0 )
{
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const UnicodeString caps = UIStyle::capitals( text );
	const Int w = UIStyle::trackedWidth( caps, font, UIStyle::MENU_LABEL_TRACKING );
	if( align == 1 )
		x -= w / 2;
	else if( align == 2 )
		x -= w;
	const Int h = font ? font->height : 0;
	UIStyle::drawTracked( caps, font, x, middle - h / 2, color, UIStyle::MENU_LABEL_TRACKING );
	return w;
}

static Int lookCapsWidth( const UnicodeString &text )
{
	return UIStyle::trackedWidth( UIStyle::capitals( text ), UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ), UIStyle::MENU_LABEL_TRACKING );
}

/// a badge: its word in 14 px capitals in a 1 px box, 20 tall, from x; its width
static Int lookBadge( const char *key, Int x, Int middle )
{
	const UnicodeString word = TheGameText->fetch( key );
	const Int pad = lookPx( 6.0f );
	const Int w = lookCapsWidth( word ) + 2 * pad;
	// the phone's capitals are taller than the desktop's 20 px box: the box takes them with air
	GameFont *caps = TouchUI_enabled() ? UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ) : NULL;
	const Int h = caps ? max( lookPx( 20.0f ), caps->height + pad ) : lookPx( 20.0f );
	IRegion2D box;
	box.lo.x = x;
	box.lo.y = middle - h / 2;
	box.hi.x = x + w;
	box.hi.y = box.lo.y + h;
	lookOutline( box, UIStyle::FRAME );
	lookCaps( word, x + pad, middle, UIStyle::MUTED );
	return w;
}

/// what a row's badges take, the air after each included, without drawing them
static Int lookBadgesWidth( Int flags )
{
	Int w = 0;
	if( flags & ROW_RESTART )
		w += lookCapsWidth( TheGameText->fetch( "GUI:OptionsBadgeRestart" ) ) + 2 * lookPx( 6.0f ) + lookPx( 6.0f );
	if( flags & ROW_NEXT_MAP )
		w += lookCapsWidth( TheGameText->fetch( "GUI:OptionsBadgeNextMap" ) ) + 2 * lookPx( 6.0f ) + lookPx( 6.0f );
	return w;
}

/// a row's badges from x; their width
static Int lookBadges( Int flags, Int x, Int middle )
{
	Int w = 0;
	if( flags & ROW_RESTART )
		w += lookBadge( "GUI:OptionsBadgeRestart", x + w, middle ) + lookPx( 6.0f );
	if( flags & ROW_NEXT_MAP )
		w += lookBadge( "GUI:OptionsBadgeNextMap", x + w, middle ) + lookPx( 6.0f );
	return w;
}

static AsciiString lookShortName( GameWindow *window )
{
	AsciiString name = window->winGetInstanceData()->m_decoratedNameString;
	const char *colon = strchr( name.str(), ':' );
	return AsciiString( colon ? colon + 1 : name.str() );
}

static Int lookFlagsOf( const AsciiString &stem )
{
	Int flags = 0;
	for( Int i = 0; i < ARRAY_SIZE( TheLookRowFlags ); ++i )
		if( stem == TheLookRowFlags[ i ].stem )
		{
			flags = TheLookRowFlags[ i ].flags;
			break;
		}
	for( Int i = 0; i < ARRAY_SIZE( TheAdvancedStems ); ++i )
		if( stem == TheAdvancedStems[ i ] )
		{
			flags |= ROW_ADVANCED;
			break;
		}
	return flags;
}

static Bool lookDirect3D11Only( const AsciiString &stem )
{
	for( Int i = 0; i < ARRAY_SIZE( TheDirect3D11OnlyRows ); ++i )
		if( stem == TheDirect3D11OnlyRows[ i ] )
			return TRUE;
	return FALSE;
}

/// a merged or preset-driven hidden model the slider and Defaults still set
static Bool lookMergedModel( GameWindow *control )
{
	const AsciiString name = lookShortName( control );
	if( name == "CheckWaterReflectionEnabled" || name == "ComboBoxWaterReflection" )
		return modernWaterSettingsSupported();
	for( Int i = 0; i < ARRAY_SIZE( TheMergedModels ); ++i )
		if( name == TheMergedModels[ i ] )
			return TRUE;
	return FALSE;
}

static GameWindow *lookFind( const char *name )
{
	AsciiString full;
	full.format( "OptionsMenu.wnd:%s", name );
	return TheWindowManager->winGetWindowFromId( NULL, NAMEKEY( full ) );
}

//-------------------------------------------------------------------------------------------------
// what a control shows
//-------------------------------------------------------------------------------------------------
static Int lookValueOf( GameWindow *control )
{
	if( control == NULL )
		return -1;
	if( BitTest( control->winGetStyle(), GWS_CHECK_BOX ) )
		return GadgetCheckBoxIsChecked( control ) ? 1 : 0;
	if( BitTest( control->winGetStyle(), GWS_COMBO_BOX ) )
	{
		Int entry = -1;
		GadgetComboBoxGetSelectedPos( control, &entry );
		return entry;
	}
	if( BitTest( control->winGetStyle(), GWS_HORZ_SLIDER | GWS_VERT_SLIDER ) )
		return GadgetSliderGetPosition( control );
	return -1;
}

/// whether the row is a list hanging open
static Bool lookListOpen( const LookItem &item )
{
	if( item.control == NULL || !BitTest( item.control->winGetStyle(), GWS_COMBO_BOX ) )
		return FALSE;
	GameWindow *list = GadgetComboBoxGetListBox( item.control );
	return list != NULL && !list->winIsHidden();
}

/// a combo's entry in words
static UnicodeString lookEntryText( GameWindow *combo, Int entry )
{
	GameWindow *list = combo ? GadgetComboBoxGetListBox( combo ) : NULL;
	if( list == NULL || entry < 0 || entry >= GadgetListBoxGetNumEntries( list ) )
		return UnicodeString::TheEmptyString;
	return GadgetListBoxGetText( list, entry, 0 );
}

//-------------------------------------------------------------------------------------------------
// the pages as items
//-------------------------------------------------------------------------------------------------
static LookItem *lookItem( Int page, Int index )
{
	if( page < 0 || page >= OPTIONS_PAGE_COUNT || index < 0 || index >= (Int)s_lookPage[ page ].items.size() )
		return NULL;
	return &s_lookPage[ page ].items[ index ];
}

static LookItem *lookItemOfWindow( GameWindow *window, Int *pageOut = NULL )
{
	for( GameWindow *w = window; w; w = w->winGetParent() )
	{
		std::map< GameWindow *, Int >::iterator it = s_lookItemOf.find( w );
		if( it == s_lookItemOf.end() )
			continue;
		const Int page = it->second >> 16;
		if( pageOut )
			*pageOut = page;
		return lookItem( page, it->second & 0xFFFF );
	}
	return NULL;
}

static Int lookShownLayout( void );

/// the match feed stands on the Reforged bars alone (MatchMessages_on), so its boxes do as well
static Bool lookFeedHere( void )
{
	return !TouchUI_enabled() && lookShownLayout() != HUD_LAYOUT_RETAIL;
}

/// a row of two columns: Notifications' check boxes, their words right of them, and Hotkeys' commands
static Bool lookIsHalf( const LookItem &item )
{
	return ( item.kind == LOOK_ROW || item.kind == LOOK_COMMAND ) && item.right - item.left < LOOK_CONTROL_INSET;
}

static Int lookCommandOf( const LookItem &item )
{
	return (Int)(intptr_t)item.window->winGetUserData();
}

/// a row that is on this machine at all: its control was not taken away (water the device lacks, one monitor)
static Bool lookRowHere( const LookItem &item )
{
	if( item.kind == LOOK_FADER )
		return TRUE;
	if( item.kind == LOOK_COMMAND )
		return OptionsHotkeysHas( lookCommandOf( item ) );
	if( item.stem.startsWith( "Feed" ) && !lookFeedHere() )
		return FALSE;
	return item.control != NULL && !item.control->winIsHidden();
}

static Bool lookClassicPicked( void );

static Bool lookClassicHidesRow( Int page, const LookItem &item )
{
	if( !lookClassicPicked() || page != OPTIONS_PAGE_GRAPHICS || item.kind != LOOK_ROW )
		return FALSE;
	static const char *const classicGraphicsStems[] =
	{
		"TextureResolution", "CastShadows", "ParticleCap", "StructureCollapse",
		"CloudShadows", "ShowProps", "SmoothWater",
	};
	for( Int i = 0; i < ARRAY_SIZE( classicGraphicsStems ); ++i )
		if( item.stem == classicGraphicsStems[ i ] )
			return FALSE;
	return TRUE;
}

static Bool lookRowVisible( Int page, const LookItem &item )
{
	return lookRowHere( item ) && !lookClassicHidesRow( page, item ) && ( s_lookAdvanced || !( item.flags & ROW_ADVANCED ) );
}

static void lookRefreshCounts( void )
{
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		Int count = 0;
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			const LookItem &item = s_lookPage[ page ].items[ i ];
			if( ( item.kind == LOOK_ROW || item.kind == LOOK_FADER ) && lookRowVisible( page, item ) )
				++count;
		}
		s_lookPage[ page ].settings = count;
	}
}

static WideChar lookFoldChar( WideChar c )
{
	if( c >= u'A' && c <= u'Z' )
		return (WideChar)( c + ( u'a' - u'A' ) );
	switch( c )
	{
		case 0x0130: case 0x0131: return u'i';
		case 0x011E: case 0x011F: return u'g';
		case 0x00DC: case 0x00FC: return u'u';
		case 0x015E: case 0x015F: return u's';
		case 0x00D6: case 0x00F6: return u'o';
		case 0x00C7: case 0x00E7: return u'c';
		default: return c;
	}
}

static std::basic_string< WideChar > lookFolded( const UnicodeString &text )
{
	std::basic_string< WideChar > folded( text.str() );
	std::transform( folded.begin(), folded.end(), folded.begin(), lookFoldChar );
	return folded;
}

/// where the search stands in the text, whatever its case and accents, or -1
static Int lookFoundAt( const UnicodeString &text )
{
	const size_t at = s_lookSearchNeedle.empty() ? std::string::npos : lookFolded( text ).find( s_lookSearchNeedle );
	return at == std::string::npos ? -1 : (Int)at;
}

/// the plate behind the letters a search found in words drawn from x, centred on middle; FALSE with none there
static Bool lookMark( const UnicodeString &words, GameFont *font, Int x, Int middle, Real tracking )
{
	const Int at = s_lookSearching && font ? lookFoundAt( words ) : -1;
	if( at < 0 )
		return FALSE;
	const std::basic_string< WideChar > letters( words.str() );
	const Int length = (Int)s_lookSearchNeedle.size();
	const UnicodeString found( letters.substr( at, length ).c_str() );
	const Int right = x + UIStyle::trackedWidth( UnicodeString( letters.substr( 0, at + length ).c_str() ), font, tracking );
	const Int left = right - UIStyle::trackedWidth( found, font, tracking );
	const Int top = middle - font->height / 2, foot = max( 1, lookPx( 2.0f ) );
	const IRegion2D plate = { left - 1, top, right + 1, top + font->height };
	lookFill( plate, UIStyle::withAlpha( UIStyle::EDGE, 200 ) );
	TheDisplay->drawFillRect( plate.lo.x, plate.hi.y - foot, plate.hi.x - plate.lo.x, foot, UIStyle::EDGE_LIT );
	return TRUE;
}

/// lookDraw with what the search found marked; the words are lit where any was
static Int lookDrawFound( const UnicodeString &words, GameFont *font, Int x, Int middle, Color color )
{
	return lookDraw( words, font, x, middle, lookMark( words, font, x, middle, 0.0f ) ? UIStyle::INK : color );
}

static Int lookCapsFound( const UnicodeString &text, Int x, Int middle, Color color )
{
	const Bool found = lookMark( UIStyle::capitals( text ), UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ), x, middle, UIStyle::MENU_LABEL_TRACKING );
	return lookCaps( text, x, middle, found ? UIStyle::INK : color );
}

static UnicodeString lookPageName( Int page )
{
	return optionsTab[ page ] ? optionsTab[ page ]->winGetText() : UnicodeString::TheEmptyString;
}

/// whether a section, by its head's index, has a row on this machine to show
static Bool lookSectionShown( Int page, Int head )
{
	const std::vector< LookItem > &items = s_lookPage[ page ].items;
	for( Int i = head + 1; i < (Int)items.size() && items[ i ].kind != LOOK_HEAD; ++i )
		if( lookRowVisible( page, items[ i ] ) )
			return TRUE;
	return FALSE;
}

/// the head a row stands under, itself for a head, -1 for none
static Int lookHeadOf( Int page, Int index )
{
	while( index >= 0 && s_lookPage[ page ].items[ index ].kind != LOOK_HEAD )
		--index;
	return index;
}

/// a window to a screen rectangle, its parent's offset taken off
static void lookPlaceOnScreen( GameWindow *window, const IRegion2D &box )
{
	Int parentX = 0, parentY = 0;
	if( GameWindow *parent = window->winGetParent() )
		parent->winGetScreenPosition( &parentX, &parentY );
	window->winSetPosition( box.lo.x - parentX, box.lo.y - parentY );
	Int w, h;
	window->winGetSize( &w, &h );
	if( w != box.hi.x - box.lo.x || h != box.hi.y - box.lo.y )
		window->winSetSize( box.hi.x - box.lo.x, box.hi.y - box.lo.y );
}

/// a window to a board rectangle
static void lookPlace( GameWindow *window, Int l, Int t, Int r, Int b )
{
	lookPlaceOnScreen( window, lookRect( l, t, r, b ) );
}

static const char LOOK_COMMAND_NAME[] = "Command";	///< a command's row is this and its CommandMap.ini name

/// Hotkeys' page as the others are authored: a row for every command under its section's head, the left column first
static void lookMakeCommands( void )
{
	const std::vector< HotkeyLine > lines = OptionsHotkeysLines();
	Int top = LOOK_COMMANDS_TOP;
	for( size_t start = 0, end; start < lines.size(); start = end )
	{
		for( end = start; end < lines.size() && lines[ end ].section == lines[ start ].section; )
			++end;
		AsciiString name;
		name.format( "Head%s", lines[ start ].section );
		lookPlace( lookFind( name.str() ), LOOK_COMMAND_LEFTS[ 0 ], top, LOOK_COMMAND_LEFTS[ 1 ] + LOOK_COMMAND_WIDTH, top + LOOK_COMMAND_HEAD );
		top += LOOK_COMMAND_HEAD;
		const Int down = (Int)( end - start + 1 ) / 2;
		for( Int at = 0; at < (Int)( end - start ); ++at )
		{
			const HotkeyLine &line = lines[ start + at ];
			name.format( "%s%s", LOOK_COMMAND_NAME, line.id.str() );
			GameWindow *row = lookFind( name.str() );
			if( row == NULL )
			{
				WinInstanceData inst;
				inst.init();
				inst.m_decoratedNameString.format( "OptionsMenu.wnd:%s", name.str() );
				inst.m_id = (Int)NAMEKEY( inst.m_decoratedNameString );
				row = TheWindowManager->winCreate( optionsPage[ OPTIONS_PAGE_HOTKEYS ], WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 1, 1, GameWinDefaultSystem, &inst );
			}
			row->winSetText( line.name );
			row->winSetUserData( (void *)(intptr_t)line.command );
			const Int left = LOOK_COMMAND_LEFTS[ at / down ], rowTop = top + at % down * LOOK_COMMAND_PITCH;
			lookPlace( row, left, rowTop, left + LOOK_COMMAND_WIDTH, rowTop + LOOK_COMMAND_PITCH );
		}
		top += down * LOOK_COMMAND_PITCH;
	}
}

static Bool lookLess( const LookItem &a, const LookItem &b )
{
	if( a.top != b.top )
		return a.top < b.top;
	return a.left < b.left;
}

static void lookBuildPages( void )
{
	s_lookItemOf.clear();
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		LookPage &p = s_lookPage[ page ];
		p.items.clear();
		p.scroll = 0;
		p.settings = 0;
		if( optionsPage[ page ] == NULL )
			continue;
		for( GameWindow *child = optionsPage[ page ]->winGetChild(); child; child = child->winGetNext() )
		{
			const AsciiString name = lookShortName( child );
			LookItem item;
			item.window = child;
			item.control = NULL;
			item.readout = NULL;
			item.flags = 0;
			item.offset = 0;
			item.group = -1;
			if( name.startsWith( "Row" ) )
			{
				item.kind = LOOK_ROW;
				item.stem = name.str() + 3;
				// EA's network labels end in a colon ("LAN IP:", "HTTP Proxy:"), which no other row has; the
				// row, the pane's title and its list all read the row's own text
				UnicodeString words = child->winGetText();
				words.trim();
				if( words.getLength() > 1 && words.getCharAt( words.getLength() - 1 ) == u':' )
				{
					words.removeLastChar();
					words.trim();
					child->winSetText( words );
				}
			}
			else if( name.startsWith( "Fader" ) )
			{
				item.kind = LOOK_FADER;
				item.stem = name.str() + 5;
			}
			else if( name.startsWith( LOOK_COMMAND_NAME ) )
				item.kind = LOOK_COMMAND;
			else if( name.startsWith( "Head" ) )
				item.kind = LOOK_HEAD;
			else
				continue;
			const IRegion2D r = lookWindowRect( child );
			item.left = lookBoardOf( r.lo.x, FALSE );
			item.top = lookBoardOf( r.lo.y, TRUE );
			item.right = lookBoardOf( r.hi.x, FALSE );
			item.bottom = lookBoardOf( r.hi.y, TRUE );
			item.flags = lookFlagsOf( item.stem );
			item.fullName = lookStemText( "OPTIONNAME", item.stem );
			// the gadget and the readout among the row's windows; a label is drawn by the row, so it goes
			for( GameWindow *part = child->winGetChild(); part; part = part->winGetNext() )
			{
				const UnsignedInt style = part->winGetStyle();
				if( BitTest( style, GWS_STATIC_TEXT ) )
				{
					if( lookShortName( part ).startsWith( "Value" ) && item.kind == LOOK_ROW )
						item.readout = part;
					else if( item.kind == LOOK_ROW )
						part->winHide( TRUE );
				}
				else if( BitTest( style, GWS_CHECK_BOX | GWS_COMBO_BOX | GWS_HORZ_SLIDER | GWS_VERT_SLIDER | GWS_ENTRY_FIELD | GWS_PUSH_BUTTON ) )
					item.control = part;
			}
			// a fader's readout is its hidden static named Value...
			if( item.kind == LOOK_FADER )
				for( GameWindow *part = child->winGetChild(); part; part = part->winGetNext() )
					if( lookShortName( part ).startsWith( "Value" ) )
						item.readout = part;
			p.items.push_back( item );
		}
		std::stable_sort( p.items.begin(), p.items.end(), lookLess );
		Int group = -1;
		for( Int i = 0; i < (Int)p.items.size(); ++i )
		{
			LookItem &item = p.items[ i ];
			if( item.kind == LOOK_HEAD )
				++group;
			item.group = group;
			if( ( item.kind == LOOK_ROW || item.kind == LOOK_FADER ) && lookRowVisible( page, item ) )
				++p.settings;
			s_lookItemOf[ item.window ] = ( page << 16 ) | i;
		}
	}
	s_lookBuilt = TRUE;
}

/// a window and every window under it but a gadget's own parts, each with its rect on the board as the
/// loader put it, parents first
struct LookAuthored
{
	GameWindow *window;
	Int left, top, right, bottom;
};

static void lookCollectAuthored( GameWindow *parent, std::vector< LookAuthored > &out )
{
	for( GameWindow *child = parent->winGetChild(); child; child = child->winGetNext() )
	{
		const IRegion2D r = lookWindowRect( child );
		LookAuthored a;
		a.window = child;
		a.left = lookBoardOf( r.lo.x, FALSE );
		a.top = lookBoardOf( r.lo.y, TRUE );
		a.right = lookBoardOf( r.hi.x, FALSE );
		a.bottom = lookBoardOf( r.hi.y, TRUE );
		out.push_back( a );
		// a combo's field, arrow and list and a slider's thumb follow their gadget's resize (GGM_RESIZED)
		if( !BitTest( child->winGetStyle(), GWS_GADGET_WINDOW ) )
			lookCollectAuthored( child, out );
	}
}

/** The phone's screen across a screen wider than its board: every window under the layout's root again
	* at its authored rect through lookX, so the rows and the pane take the width and nothing leaves an
	* empty strip inside the panel.  The loader put them on the plain board, which lookBuildPages has read;
	* the rows' later moves (lookLayoutPage) go through lookX as well.  Accept keeps its 200 dp at the right
	* and the quality track runs up to 32 short of it.  At 1920 with 36 dp insets nothing moves. */
static void lookStretchForTouch( void )
{
	if( !TouchUI_enabled() )
		return;
	GameWindow *root = lookFind( "OptionsMenuParent" );
	while( root && root->winGetParent() )
		root = root->winGetParent();
	if( root == NULL )
		return;
	std::vector< LookAuthored > all;
	lookCollectAuthored( root, all );
	// the root takes the whole screen, so a finger on BACK or Defaults left of the plain board still lands in it
	IRegion2D screen;
	screen.lo.x = screen.lo.y = 0;
	screen.hi.x = TheDisplay->getWidth();
	screen.hi.y = TheDisplay->getHeight();
	lookPlaceOnScreen( root, screen );
	for( Int i = 0; i < (Int)all.size(); ++i )
		lookPlace( all[ i ].window, all[ i ].left, all[ i ].top, all[ i ].right, all[ i ].bottom );
	if( GameWindow *accept = lookFind( "ButtonAccept" ) )
	{
		IRegion2D box = lookWindowRect( accept );
		box.lo.x = lookTouchAcceptLeft();
		box.hi.x = lookX( TOUCH_RIGHT );
		lookPlaceOnScreen( accept, box );
	}
	if( GameWindow *defaults = lookFind( "ButtonDefaults" ) )
	{
		IRegion2D box = lookWindowRect( defaults );
		box.lo.x = lookTouchDefaultsLeft();
		box.hi.x = lookX( TOUCH_RIGHT );
		lookPlaceOnScreen( defaults, box );
	}
	if( s_lookQuality )
	{
		IRegion2D box = lookWindowRect( s_lookQuality );
		box.hi.x = lookTouchQualityRight();
		lookPlaceOnScreen( s_lookQuality, box );
	}
}

/// Hotkeys on screen, not a search over it: its commands scroll under the keyboard and have no pane beside them
static Bool lookOnHotkeys( void )
{
	return !s_lookSearching && s_lookShown == OPTIONS_PAGE_HOTKEYS;
}

static Int lookRowsTop( void )
{
	return lookOnHotkeys() ? LOOK_COMMANDS_TOP : LOOK_ROWS_TOP;
}

static Int lookRowsBottom( void )
{
	return lookOnHotkeys() ? LOOK_COMMANDS_BOTTOM : LOOK_BODY_BOTTOM;
}

/// what the desktop's pane explains from now on: the row, or the first one drawn under a head
static void lookExplain( const LookRef &at )
{
	const std::vector< LookItem > &items = s_lookPage[ at.page ].items;
	for( Int i = at.index; i < (Int)items.size(); ++i )
		if( items[ i ].kind != LOOK_HEAD && !items[ i ].window->winIsHidden() )
		{
			s_lookExplained.page = at.page;
			s_lookExplained.index = i;
			return;
		}
}

/// a hidden row is under no pointer: the hover goes with one scrolled out of the body
static void lookDropHiddenHover( void )
{
	const LookItem *hover = lookItem( s_lookHoverPage, s_lookHover );
	if( hover != NULL && !hover->window->winIsHidden() )
		return;
	s_lookHoverPage = -1;
	s_lookHover = -1;
}

/** Where the pages stand under a column about to be placed.  The window in front takes every click over the
	* ones behind it, so while a search lays rows of several pages down one column each page stands round its
	* own rows alone.  System's, behind them all, keeps the whole body for the wheel and the scroll bar. */
static void lookPlacePages( const std::vector< LookRef > &column, const std::vector< OptionsFlowItem > &flow )
{
	const IRegion2D body = lookWindowRect( optionsPage[ OPTIONS_PAGE_SYSTEM ] );
	const IRegion2D commands = lookRect( LOOK_ROWS_LEFT, LOOK_COMMANDS_TOP, LOOK_ROWS_RIGHT, LOOK_COMMANDS_BOTTOM );
	for( Int page = OPTIONS_PAGE_SYSTEM + 1; page < OPTIONS_PAGE_COUNT; ++page )
	{
		IRegion2D rows = page == OPTIONS_PAGE_HOTKEYS && !s_lookSearching ? commands : body;
		if( s_lookSearching )
		{
			Int top = -1, bottom = -1;
			for( size_t i = 0; i < column.size(); ++i )
				if( column[ i ].page == page && flow[ i ].top >= 0 )
				{
					top = top < 0 ? flow[ i ].top : top;
					bottom = flow[ i ].top + flow[ i ].drawnHeight;
				}
			optionsPage[ page ]->winHide( top < 0 );
			rows.lo.y = lookY( top );
			rows.hi.y = lookY( bottom );
		}
		lookPlaceOnScreen( optionsPage[ page ], rows );
	}
}

/** Items laid down the body one under the other, scrolled by *scroll, which is brought back into its range:
	* the windows in sight placed, the others hidden.  A long column keeps a band at its foot for the phone's
	* cue where it is `cued` (lookPageDraw), and what it draws spreads down to that. */
static OptionsFlowResult lookLayoutColumn( const std::vector< LookRef > &column, Bool cued, Int *scroll )
{
	std::vector< OptionsFlowItem > flow;
	const LookItem *before = NULL;
	for( size_t i = 0; i < column.size(); ++i )
	{
		const LookItem &item = *lookItem( column[ i ].page, column[ i ].index );
		OptionsFlowItem f;
		f.beside = before != NULL && lookIsHalf( item ) && lookIsHalf( *before ) && before->top == item.top && before->left < item.left;
		before = &item;
		f.kind = item.kind == LOOK_HEAD ? OPTIONS_FLOW_HEAD : item.kind == LOOK_FADER ? OPTIONS_FLOW_FADER : OPTIONS_FLOW_ROW;
		f.height = item.bottom - item.top;
		f.shown = TRUE;
		flow.push_back( f );
	}
	OptionsFlowMetrics m;
	m.top = lookRowsTop();
	m.bottom = lookRowsBottom();
	m.groupGap = LOOK_GROUP_GAP;
	m.faderMin = TouchUI_enabled() ? TOUCH_FADER_MIN : 300;
	// the phone's NETWORK never stands on the foot with LAN IP past it
	m.headWithRow = TouchUI_enabled();
	m.spreadDrawn = cued;
	OptionsFlowItem *const items = flow.empty() ? NULL : &flow[ 0 ];
	OptionsFlowResult result = optionsFlow( items, (Int)flow.size(), m, *scroll );
	if( cued && result.maxScroll > 0 )
	{
		m.bottom = LOOK_BODY_BOTTOM - TOUCH_CUE;
		result = optionsFlow( items, (Int)flow.size(), m, *scroll );
	}
	*scroll = max( 0, min( *scroll, result.maxScroll ) );
	lookPlacePages( column, flow );
	Int headLeft = LOOK_ROWS_LEFT;
	for( size_t i = 0; i < column.size(); ++i )
	{
		LookItem &item = *lookItem( column[ i ].page, column[ i ].index );
		item.offset = flow[ i ].offset;
		if( item.kind == LOOK_HEAD )
			headLeft = item.left;
		// the second column's box takes the first's place where that has nothing on its line
		const Int left = lookIsHalf( item ) && !flow[ i ].beside ? headLeft : item.left;
		if( flow[ i ].top >= 0 )
			lookPlace( item.window, left, flow[ i ].top, left + item.right - item.left, flow[ i ].top + flow[ i ].drawnHeight );
		item.window->winHide( flow[ i ].top < 0 );
	}
	lookDropHiddenHover();
	return result;
}

static void lookLayoutPage( Int page )
{
	if( !s_lookBuilt || page < 0 || page >= OPTIONS_PAGE_COUNT )
		return;
	LookPage &p = s_lookPage[ page ];
	std::vector< LookRef > column;
	for( Int i = 0; i < (Int)p.items.size(); ++i )
	{
		const LookRef ref = { page, i };
		if( p.items[ i ].kind == LOOK_HEAD ? lookSectionShown( page, i ) : lookRowVisible( page, p.items[ i ] ) )
			column.push_back( ref );
		else
			p.items[ i ].window->winHide( TRUE );
	}
	p.flow = lookLayoutColumn( column, TouchUI_enabled(), &p.scroll );
	lookLayoutRail();
}

/// the search's column again: it was scrolled, or walked
static void lookLayoutSearch( void )
{
	s_lookSearchFlow = lookLayoutColumn( s_lookSearchRows, FALSE, &s_lookSearchScroll );
	lookLayoutRail();
}

/** What the search finds: the settings whose names hold it, or, where no name on any page does, the ones
	* whose explanation does.  A page or a section named by it counts itself, unless a row under it does.  A
	* section with a match stands whole in the column, an Advanced row only where it was found or Advanced is
	* on, so a setting is found among its neighbours. */
static void lookSearch( void )
{
	if( !s_lookBuilt )
		return;
	s_lookSearchRows.clear();
	s_lookSearchMatches.clear();
	for( Int pass = 0; pass < 2 && s_lookSearchMatches.empty(); ++pass )
	{
		const Bool byName = pass == 0;
		for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
		{
			const std::vector< LookItem > &items = s_lookPage[ page ].items;
			const Bool pageNamed = byName && lookFoundAt( lookPageName( page ) ) >= 0;
			for( Int start = 0, end; start < (Int)items.size(); start = end )
			{
				std::vector< LookRef > rows, matches;
				const LookRef head = { page, start };
				const Bool headed = items[ start ].kind == LOOK_HEAD;
				for( end = headed ? start + 1 : start; end < (Int)items.size() && items[ end ].kind != LOOK_HEAD; ++end )
				{
					const LookItem &item = items[ end ];
					if( !lookRowHere( item ) || lookClassicHidesRow( page, item ) )
						continue;
					const Bool found = byName ? lookFoundAt( item.window->winGetText() ) >= 0 || lookFoundAt( item.fullName ) >= 0
						: lookFoundAt( lookStemText( "OPTIONTIP", item.stem ) ) >= 0;
					const LookRef ref = { page, end };
					if( found )
						matches.push_back( ref );
					if( found || lookRowVisible( page, item ) )
						rows.push_back( ref );
				}
				if( matches.empty() && headed && byName && !rows.empty()
						&& ( pageNamed || lookFoundAt( GadgetStaticTextGetText( items[ start ].window ) ) >= 0 ) )
					matches.push_back( head );
				if( matches.empty() )
					continue;
				if( headed )
					s_lookSearchRows.push_back( head );
				s_lookSearchRows.insert( s_lookSearchRows.end(), rows.begin(), rows.end() );
				s_lookSearchMatches.insert( s_lookSearchMatches.end(), matches.begin(), matches.end() );
			}
		}
	}

	std::set< GameWindow * > column;
	for( size_t i = 0; i < s_lookSearchRows.size(); ++i )
		column.insert( lookItem( s_lookSearchRows[ i ].page, s_lookSearchRows[ i ].index )->window );
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		if( optionsPage[ page ] )
			optionsPage[ page ]->winHide( page == OPTIONS_PAGE_NEW );
		for( size_t i = 0; i < s_lookPage[ page ].items.size(); ++i )
			if( column.count( s_lookPage[ page ].items[ i ].window ) == 0 )
				s_lookPage[ page ].items[ i ].window->winHide( TRUE );
	}
	s_lookSearchAt = max( 0, min( s_lookSearchAt, (Int)s_lookSearchMatches.size() - 1 ) );
	if( s_lookSearchMatches.empty() )
		s_lookExplained.page = s_lookExplained.index = -1;
	lookLayoutSearch();
	lookShowKeys();
}

/// everything on the screen laid out again after a choice added or took away rows
static void lookLayoutShown( void )
{
	if( s_lookSearching )
		lookSearch();
	else
		lookLayoutPage( s_lookShown );
}

/// the scroll that puts an item in the middle of the body
static Int lookCentred( const LookItem &item )
{
	return item.offset - ( lookRowsBottom() - lookRowsTop() - ( item.bottom - item.top ) ) / 2;
}

void OptionsMenuShowCommand( Int command )
{
	LookPage &p = s_lookPage[ OPTIONS_PAGE_HOTKEYS ];
	for( size_t i = 0; i < p.items.size() && lookOnHotkeys(); ++i )
		if( p.items[ i ].kind == LOOK_COMMAND && lookCommandOf( p.items[ i ] ) == command && p.items[ i ].window->winIsHidden() )
		{
			p.scroll = lookCentred( p.items[ i ] );
			s_lookSection = -1;
			lookLayoutPage( OPTIONS_PAGE_HOTKEYS );
		}
}

void OptionsMenuCommandsChanged( void )
{
	lookLayoutShown();
}

/// a match brought into the body, lit and explained until the mouse moves
static void lookGoToMatch( Int at )
{
	const Int count = (Int)s_lookSearchMatches.size();
	if( count == 0 )
		return;
	s_lookSearchAt = ( at + count ) % count;
	const LookRef match = s_lookSearchMatches[ s_lookSearchAt ];
	const LookItem &item = *lookItem( match.page, match.index );
	if( item.window->winIsHidden() )
	{
		s_lookSearchScroll = item.kind == LOOK_HEAD ? item.offset : lookCentred( item );
		lookLayoutSearch();
	}
	s_lookSearchMouse = TheMouse->getMouseStatus()->pos;
}

/// the open page scrolled until the section stands first, or to its top for -1
static void lookGoToSection( Int head )
{
	LookPage &p = s_lookPage[ s_lookShown ];
	p.scroll = head >= 0 ? p.items[ head ].offset : 0;
	s_lookSection = head;
	lookLayoutPage( s_lookShown );
	const LookRef first = { s_lookShown, max( head, 0 ) };
	lookExplain( first );
}

static void lookAddRailLine( OptionsTreeDepth depth, const LookRef &at, Int *top, Int height )
{
	const LookRailLine line = { depth, at.page, at.index, *top, *top + height };
	s_lookRailLines.push_back( line );
	*top = line.bottom;
}

/// a search's tree: every page with a match, its sections under it, then what was found in each
static void lookAddTreeLines( void )
{
	std::vector< LookRailLine > tree;
	Int counts[ OPTIONS_TREE_DEPTHS ] = { 0, 0, 0 };
	LookRef last = { -1, -1 };
	for( size_t i = 0; i < s_lookSearchMatches.size(); ++i )
	{
		const LookRef match = s_lookSearchMatches[ i ];
		const Int head = lookHeadOf( match.page, match.index );
		const Bool isNew[ OPTIONS_TREE_DEPTHS ] = { match.page != last.page, head >= 0 && ( match.page != last.page || head != last.index ), match.index != head };
		const Int index[ OPTIONS_TREE_DEPTHS ] = { -1, head, match.index };
		for( Int depth = 0; depth < OPTIONS_TREE_DEPTHS; ++depth )
			if( isNew[ depth ] )
			{
				const LookRailLine line = { depth, match.page, index[ depth ], 0, 0 };
				tree.push_back( line );
				++counts[ depth ];
			}
		last.page = match.page;
		last.index = head;
	}
	const OptionsTreeFit fit = optionsTreeFit( counts, LOOK_RAIL_BOTTOM - LOOK_RAIL_TOP, LOOK_TREE_PITCH_LEAST, LOOK_TREE_PITCH );
	Int top = LOOK_RAIL_TOP;
	for( size_t i = 0; i < tree.size(); ++i )
		if( tree[ i ].depth <= fit.depth )
		{
			const LookRef at = { tree[ i ].page, tree[ i ].index };
			lookAddRailLine( (OptionsTreeDepth)tree[ i ].depth, at, &top, fit.pitch );
		}
}

/// the pages one under the other, the open one holding its sections
static void lookAddPageLines( void )
{
	std::vector< LookRef > sections;
	for( Int i = 0; i < (Int)s_lookPage[ s_lookShown ].items.size(); ++i )
	{
		const LookRef at = { s_lookShown, i };
		if( s_lookPage[ s_lookShown ].items[ i ].kind == LOOK_HEAD && lookSectionShown( s_lookShown, i ) )
			sections.push_back( at );
	}
	const Int firstPage = s_lookNews.empty() ? OPTIONS_PAGE_SYSTEM : OPTIONS_PAGE_NEW;
	const Int spare = LOOK_RAIL_BOTTOM - LOOK_RAIL_TOP - ( OPTIONS_PAGE_COUNT - firstPage ) * ( LOOK_TAB_HEIGHT + LOOK_TAB_GAP ) - LOOK_SECTIONS_FOOT;
	const Int pitch = min( LOOK_SECTION_PITCH, spare / max( 1, (Int)sections.size() ) );
	Int top = LOOK_RAIL_TOP;
	for( Int page = firstPage; page < OPTIONS_PAGE_COUNT; ++page )
	{
		const LookRef at = { page, -1 };
		lookAddRailLine( OPTIONS_TREE_PAGES, at, &top, LOOK_TAB_HEIGHT );
		if( page == s_lookShown )
			for( size_t i = 0; i < sections.size(); ++i )
				lookAddRailLine( OPTIONS_TREE_SECTIONS, sections[ i ], &top, pitch );
		top += LOOK_TAB_GAP + ( page == s_lookShown && !sections.empty() ? LOOK_SECTIONS_FOOT : 0 );
	}
}

/** The desktop's rail under the search box: the pages with the open one's sections, or the tree of what a
	* search found.  Each page's tab stands over its own lines, so a click on any of them is that tab's
	* (lookRailClicked); a page a search found nothing on has none. */
static void lookLayoutRail( void )
{
	if( TouchUI_enabled() )
		return;
	s_lookRailLines.clear();
	if( s_lookSearching )
		lookAddTreeLines();
	else
		lookAddPageLines();
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		if( optionsTab[ page ] == NULL )
			continue;
		Int top = -1, bottom = -1;
		for( size_t i = 0; i < s_lookRailLines.size(); ++i )
			if( s_lookRailLines[ i ].page == page )
			{
				top = top < 0 ? s_lookRailLines[ i ].top : top;
				bottom = s_lookRailLines[ i ].bottom;
			}
		if( top >= 0 )
			lookPlace( optionsTab[ page ], LOOK_RAIL_LEFT, top, LOOK_RAIL_RIGHT,
				bottom + ( bottom - top > LOOK_TAB_HEIGHT && !s_lookSearching ? LOOK_SECTIONS_FOOT : 0 ) );
		optionsTab[ page ]->winHide( top < 0 );
	}
}

/// the line of a page's under the pointer, NULL for none
static const LookRailLine *lookRailLineUnder( Int page )
{
	const Int y = TheMouse->getMouseStatus()->pos.y;
	for( size_t i = 0; i < s_lookRailLines.size(); ++i )
		if( s_lookRailLines[ i ].page == page && y >= lookY( s_lookRailLines[ i ].top ) && y < lookY( s_lookRailLines[ i ].bottom ) )
			return &s_lookRailLines[ i ];
	return NULL;
}

/// a click on a page's lines: its name opens it, a section scrolls to its head, and a search goes to what the line found
static void lookRailClicked( Int page )
{
	const LookRailLine *line = TouchUI_enabled() ? NULL : lookRailLineUnder( page );
	const Int index = line ? line->index : -1;
	if( s_lookSearching && !TouchUI_enabled() )
	{
		for( Int at = 0; at < (Int)s_lookSearchMatches.size(); ++at )
		{
			const LookRef match = s_lookSearchMatches[ at ];
			if( match.page != page || ( index >= 0 && match.index != index && lookHeadOf( page, match.index ) != index ) )
				continue;
			lookGoToMatch( at );
			return;
		}
	}
	else if( page == s_lookShown && !s_lookSearching )
		lookGoToSection( index );
	else
	{
		lookClearSearch();
		showOptionsPage( page );
	}
}

static void lookClearSearch( void )
{
	if( s_lookSearchBox )
		GadgetTextEntrySetText( s_lookSearchBox, UnicodeString::TheEmptyString );
	s_lookSearchText.clear();
	s_lookSearchNeedle.clear();
	s_lookSearchScroll = 0;
	s_lookSearchRows.clear();
	s_lookSearchMatches.clear();
	s_lookSearching = FALSE;
}

static void lookSyncSearch( void )
{
	if( !s_lookBuilt || s_lookSearchBox == NULL )
		return;
	const UnicodeString now = GadgetTextEntryGetText( s_lookSearchBox );
	if( now.compare( s_lookSearchText ) == 0 )
		return;
	UnicodeString query = now;
	query.trim();
	if( !query.isEmpty() )
	{
		s_lookSearching = TRUE;
		s_lookSearchText = now;
		s_lookSearchNeedle = lookFolded( query );
		s_lookSearchScroll = 0;
		lookSearch();
		lookGoToMatch( 0 );
	}
	else if( s_lookSearching )
	{
		lookClearSearch();
		showOptionsPage( s_lookShown );
	}
}

static Bool lookHandleEscape( void )
{
	if( s_lookSearching )
	{
		lookClearSearch();
		showOptionsPage( s_lookShown );
		return TRUE;
	}
	if( s_lookSearchBox && TheWindowManager->winGetFocus() == s_lookSearchBox )
	{
		TheWindowManager->winSetFocus( NULL );
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// what greys a row
//-------------------------------------------------------------------------------------------------
static LookItem *lookFindStem( const char *stem, Int *pageOut = NULL )
{
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
			if( s_lookPage[ page ].items[ i ].stem == stem && s_lookPage[ page ].items[ i ].kind != LOOK_HEAD )
			{
				if( pageOut )
					*pageOut = page;
				return &s_lookPage[ page ].items[ i ];
			}
	return NULL;
}

static Bool lookClassicPicked( void )
{
	GameWindow *box = classicGraphicsCheckBox();
	return box != NULL && GadgetCheckBoxIsChecked( box );
}

/// the words standing in place of a row's control, NULL while it can be changed
static const char *lookReasonOf( const LookItem &item )
{
	if( item.kind != LOOK_ROW || item.control == NULL )
		return NULL;
	if( !TheGlobalData->m_direct3D11 && lookDirect3D11Only( item.stem ) )
		return "GUI:OptionsReasonD3D11";
	if( ( item.flags & ROW_REFORGED ) && lookClassicPicked() )
		return "GUI:OptionsReasonReforged";
	for( Int n = 0; n < ARRAY_SIZE( TheLookRowNeeds ); ++n )
	{
		const LookRowNeed &need = TheLookRowNeeds[ n ];
		if( need.hideWhenEqual || item.stem != need.stem )
			continue;
		LookItem *other = lookFindStem( need.needs );
		if( other && lookValueOf( other->control ) != need.value )
			return need.reason;
	}
	return NULL;
}

//-------------------------------------------------------------------------------------------------
// New: a card a setting that came since the last release, until the player closes it
//-------------------------------------------------------------------------------------------------
static Bool lookNewsShown( void )
{
	return !s_lookSearching && s_lookShown == OPTIONS_PAGE_NEW && !s_lookNews.empty();
}

/// a card as Options.ini knows it: with its day, so a setting that changes again is news again
static AsciiString lookNewsId( const LookNews &news )
{
	AsciiString id;
	id.format( "%s.%d%02d%02d", news.stem, news.year, news.month, news.day );
	return id;
}

static Bool lookNewsIsClosed( const LookNews &news )
{
	AsciiString closed, id;
	closed.format( " %s ", s_lookNewsClosed.str() );
	id.format( " %s ", lookNewsId( news ).str() );
	return strstr( closed.str(), id.str() ) != NULL;
}

/// the pane explains a card's setting
static void lookExplainNews( Int card )
{
	s_lookNewsAt = card;
	const LookItem *item = lookFindStem( s_lookNews[ card ]->stem, &s_lookExplained.page );
	s_lookExplained.index = (Int)( item - &s_lookPage[ s_lookExplained.page ].items[ 0 ] );
}

/// the cards again, after a look or a close that can have changed them; the last one gone takes the page with it
static void lookRefreshNews( void )
{
	s_lookNews.clear();
	for( Int i = 0; i < ARRAY_SIZE( TheLookNews ) && !TouchUI_enabled(); ++i )
	{
		Int page = -1;
		const LookItem *item = lookFindStem( TheLookNews[ i ].stem, &page );
		if( item && lookRowHere( *item ) && !lookClassicHidesRow( page, *item ) && !lookNewsIsClosed( TheLookNews[ i ] ) )
			s_lookNews.push_back( &TheLookNews[ i ] );
	}
	for( Int card = 0; card < LOOK_NEWS_CARDS; ++card )
	{
		s_lookNewsCard[ card ]->winHide( card >= (Int)s_lookNews.size() );
		s_lookNewsClose[ card ]->winHide( card >= (Int)s_lookNews.size() );
	}
	if( s_lookNews.empty() && s_lookShown == OPTIONS_PAGE_NEW )
		showOptionsPage( OPTIONS_PAGE_SYSTEM );
	else if( lookNewsShown() )
		lookExplainNews( min( s_lookNewsAt, (Int)s_lookNews.size() - 1 ) );
}

/// `count` cards from `first` down closed for good.  Kept at once, being no setting that waits for Accept
static void lookCloseNews( Int first, Int count )
{
	AsciiString closed;
	for( Int i = 0; i < ARRAY_SIZE( TheLookNews ); ++i )
	{
		const std::vector< const LookNews * >::const_iterator from = s_lookNews.begin() + first;
		if( !lookNewsIsClosed( TheLookNews[ i ] ) && std::find( from, from + count, &TheLookNews[ i ] ) == from + count )
			continue;
		if( !closed.isEmpty() )
			closed.concat( ' ' );
		closed.concat( lookNewsId( TheLookNews[ i ] ) );
	}
	s_lookNewsClosed = closed;
	// a fresh read of the file, so nothing the page holds before Accept is written with it
	OptionPreferences stored;
	stored[ LOOK_NEWS_CLOSED_KEY ] = closed;
	stored.write();
	(*pref)[ LOOK_NEWS_CLOSED_KEY ] = closed;
	lookRefreshNews();
	lookLayoutRail();
}

/// a card's setting on its own page, in the middle of the column, or the section it tells of
static void lookOpenNews( const LookNews &news )
{
	LookRef at = { -1, -1 };
	const LookItem *item = lookFindStem( news.stem, &at.page );
	at.index = (Int)( item - &s_lookPage[ at.page ].items[ 0 ] );
	if( item->flags & ROW_ADVANCED )
	{
		s_lookAdvanced = TRUE;
		lookRefreshCounts();
	}
	showOptionsPage( at.page );
	if( news.section )
	{
		lookGoToSection( lookHeadOf( at.page, at.index ) );
		return;
	}
	s_lookPage[ at.page ].scroll = lookCentred( *item );
	lookLayoutPage( at.page );
	lookExplain( at );
}

/// every row's grey and the rows a choice hides, after anything that can change them
static void lookRefreshRows( void )
{
	if( !s_lookBuilt )
		return;
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			LookItem &item = s_lookPage[ page ].items[ i ];
			if( item.kind != LOOK_ROW || item.control == NULL )
				continue;
			Bool greyable = ( item.flags & ROW_REFORGED ) != 0;
			for( Int n = 0; n < ARRAY_SIZE( TheLookRowNeeds ); ++n )
			{
				const LookRowNeed &need = TheLookRowNeeds[ n ];
				if( item.stem != need.stem )
					continue;
				LookItem *other = lookFindStem( need.needs );
				if( need.hideWhenEqual )
				{
					// forced on there, so the row goes rather than greying
					if( other && !lookLocked( item.control ) )
						item.control->winHide( lookValueOf( other->control ) == need.value );
				}
				else
					greyable = TRUE;
			}
			if( greyable && !lookLocked( item.control ) )
				item.control->winEnable( lookReasonOf( item ) == NULL );
		}
	lookRefreshCounts();
	lookRefreshNews();
	lookLayoutShown();
}

/// a control the player cannot change this time: hidden where the device lacks it, greyed by -d3d9
/// or a match.  A row greyed by another row's choice is not, so the slider and Defaults still set it.
static Bool lookLocked( GameWindow *control )
{
	if( control == NULL )
		return TRUE;
	if( s_lookLockedBuilt )
		return s_lookLocked.count( control ) != 0;
	return ( control->winIsHidden() && !lookMergedModel( control ) ) || !control->winGetEnabled();
}

static void lookBuildLocked( void )
{
	s_lookLocked.clear();
	s_lookLockedBuilt = FALSE;
	GameWindow *sunShafts = findOptionWidget( *findOptionDef( "SunShafts" ) );
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		GameWindow *control = findOptionWidget( TheOptionCatalog[ i ] );
		if( control == NULL )
			continue;
		// the sun shafts are greyed by the Classic box too, which the player can untick
		const Bool locked = control == sunShafts ? !TheGlobalData->m_direct3D11 : lookLocked( control );
		if( locked )
			s_lookLocked.insert( control );
	}
	for( Int row = 0; row < TheGraphicsQualityTableCount; ++row )
	{
		GameWindow *control = graphicsQualityWidget( TheGraphicsQualityTable[ row ] );
		if( control && control != sunShafts && lookLocked( control ) )
			s_lookLocked.insert( control );
	}
	s_lookLockedBuilt = TRUE;
}

//-------------------------------------------------------------------------------------------------
// the merged lists
//-------------------------------------------------------------------------------------------------
static void lookFillView( GameWindow *view, const char *keyFormat, Int count )
{
	if( view == NULL )
		return;
	GadgetComboBoxReset( view );
	for( Int entry = 0; entry < count; ++entry )
	{
		AsciiString key;
		key.format( keyFormat, entry );
		GadgetComboBoxAddEntry( view, TheGameText->fetch( key ), MENU_ENTRY_COLOR );
	}
}

static const Int TheParticleCapValues[ 4 ] = { 5000, 100000, 500000, 1000000 };

static Int particleCapEntryForCount( Int count )
{
	if( count <= 50000 )
		return 0;
	if( count <= 250000 )
		return 1;
	if( count <= 750000 )
		return 2;
	return 3;
}

static Int particleCapCountForEntry( Int entry )
{
	if( entry < 0 )
		entry = 0;
	if( entry >= ARRAY_SIZE( TheParticleCapValues ) )
		entry = ARRAY_SIZE( TheParticleCapValues ) - 1;
	return TheParticleCapValues[ entry ];
}

/// the views read off their models
static void lookShowViews( void )
{
	const Bool was = ignoreSelected;
	ignoreSelected = TRUE;
	GameWindow *filter = lookFind( "ComboBoxTextureFilter" );
	GameWindow *anisotropy = lookFind( "SliderAnisotropy" );
	if( s_lookFiltering && filter && anisotropy )
		GadgetComboBoxSetSelectedPos( s_lookFiltering, textureFilteringEntry( lookValueOf( filter ), lookValueOf( anisotropy ) ) );
	GameWindow *enabled = lookFind( "CheckWaterReflectionEnabled" );
	GameWindow *mode = lookFind( "ComboBoxWaterReflection" );
	if( s_lookReflections && enabled && mode )
		GadgetComboBoxSetSelectedPos( s_lookReflections, waterReflectionsEntry( lookValueOf( enabled ), lookValueOf( mode ) ) );
	if( s_lookParticleCap && sliderParticleCap )
	{
		Int entry = particleCapEntryForCount( GadgetSliderGetPosition( sliderParticleCap ) );
		if( TouchUI_enabled() && entry > 1 )
			entry = 1;
		GadgetComboBoxSetSelectedPos( s_lookParticleCap, entry );
	}
	ignoreSelected = was;
}

/// a view picked: its models take it, and the page is nobody's preset any more.  TRUE when control was one.
static Bool lookViewPicked( GameWindow *control )
{
	if( control == NULL )
		return FALSE;
	const Bool was = ignoreSelected;
	if( control == s_lookParticleCap )
	{
		if( sliderParticleCap )
		{
			ignoreSelected = TRUE;
			GadgetSliderSetPosition( sliderParticleCap, particleCapCountForEntry( lookValueOf( control ) ) );
			ignoreSelected = was;
			updateSliderReadouts();
		}
		markDetailCustom();
		return TRUE;
	}
	if( control == s_lookFiltering )
	{
		GameWindow *filter = lookFind( "ComboBoxTextureFilter" );
		GameWindow *anisotropy = lookFind( "SliderAnisotropy" );
		Int f = lookValueOf( filter ), a = lookValueOf( anisotropy );
		textureFilteringRows( lookValueOf( control ), &f, &a );
		ignoreSelected = TRUE;
		if( filter )
			GadgetComboBoxSetSelectedPos( filter, f );
		if( anisotropy )
			GadgetSliderSetPosition( anisotropy, a );
		ignoreSelected = was;
		markDetailCustom();
		return TRUE;
	}
	if( control == s_lookReflections )
	{
		GameWindow *enabled = lookFind( "CheckWaterReflectionEnabled" );
		GameWindow *mode = lookFind( "ComboBoxWaterReflection" );
		Int e = lookValueOf( enabled ), m = lookValueOf( mode );
		waterReflectionsRows( lookValueOf( control ), &e, &m );
		ignoreSelected = TRUE;
		if( enabled )
			GadgetCheckBoxSetChecked( enabled, e != 0 );
		if( mode )
			GadgetComboBoxSetSelectedPos( mode, m );
		ignoreSelected = was;
		markDetailCustom();
		return TRUE;
	}
	return FALSE;
}

/// Look's two boxes hold the choice as their pushed state, the picked one pushed, so the gadgets
/// say what the screen shows (ui_walk.py reads it)
static void lookShowLook( void )
{
	const Bool classic = lookClassicPicked();
	if( s_lookClassic && BitTest( s_lookClassic->winGetStatus(), WIN_STATUS_CHECK_LIKE ) )
		GadgetCheckLikeButtonSetVisualCheck( s_lookClassic, classic );
	if( s_lookReforged && BitTest( s_lookReforged->winGetStatus(), WIN_STATUS_CHECK_LIKE ) )
		GadgetCheckLikeButtonSetVisualCheck( s_lookReforged, !classic );
}

/// Look's two boxes stand for the hidden Classic Graphics box
static void lookPickLook( Bool classic )
{
	GameWindow *box = classicGraphicsCheckBox();
	if( box == NULL || lookClassicPicked() == classic )
		return;
	GadgetCheckBoxSetChecked( box, classic );
	showClassicGraphicsChoice();
	lookShowViews();
	lookRefreshRows();
}

//-------------------------------------------------------------------------------------------------
// the draws
//-------------------------------------------------------------------------------------------------
static Bool lookHovered( GameWindow *window, WinInstanceData *instData )
{
	return BitTest( instData->getState(), WIN_STATE_HILITED ) && window->winGetEnabled();
}

/// a row's control, drawn unless the row says why it cannot be changed in its place
static void lookControlDraw( GameWindow *window, WinInstanceData *instData )
{
	const LookItem *item = lookItemOfWindow( window );
	if( item && lookReasonOf( *item ) != NULL )
		return;
	std::map< GameWindow *, GameWinDrawFunc >::iterator it = s_lookControlDraws.find( window );
	if( it != s_lookControlDraws.end() && it->second )
		it->second( window, instData );
	// an empty entry (no port override, no proxy) is the row off: the field says Off, greyed, as the
	// pane's AS SET does, until the player types in it
	if( item && item->control == window && BitTest( window->winGetStyle(), GWS_ENTRY_FIELD ) && window != TheWindowManager->winGetFocus() )
	{
		UnicodeString text = GadgetTextEntryGetText( window );
		text.trim();
		if( text.isEmpty() )
		{
			const IRegion2D r = lookWindowRect( window );
			lookDraw( TheGameText->fetch( "GUI:OptionsValueOff" ), window->winGetFont(), r.lo.x + 5, ( r.lo.y + r.hi.y ) / 2, UIStyle::MUTED );
		}
	}
}

static void lookWrapDraw( GameWindow *window )
{
	if( window == NULL || window->winGetDrawFunc() == lookControlDraw )
		return;
	s_lookControlDraws[ window ] = window->winGetDrawFunc();
	window->winSetDrawFunc( lookControlDraw );
}

/// a row's check box: the room's square at the control column; the row draws the words
static void lookCheckDraw( GameWindow *window, WinInstanceData *instData )
{
	const LookItem *item = lookItemOfWindow( window );
	if( item && lookReasonOf( *item ) != NULL )
		return;
	const IRegion2D r = lookWindowRect( window );
	// the phone's is UIStyle's touch check box with a second pixel of edge
	const Bool touch = TouchUI_enabled();
	const Int side = touch ? min( r.hi.y - r.lo.y, TouchUI_dp( UIStyle::TOUCH_CHECK_BOX_DP ) ) : lookPx( 18.0f * lookMarkScale() );
	IRegion2D box;
	box.lo.x = item == NULL ? r.lo.x : lookIsHalf( *item ) ? r.lo.x + lookPx( (Real)LOOK_LABEL_INSET ) : lookX( item->left + LOOK_CONTROL_INSET );
	box.lo.y = ( r.lo.y + r.hi.y - side ) / 2;
	box.hi.x = box.lo.x + side;
	box.hi.y = box.lo.y + side;
	const Bool enabled = window->winGetEnabled();
	lookFill( box, GameMakeColor( 0, 0, 0, 170 ) );
	const Color edge = !enabled ? UIStyle::FRAME : lookHovered( window, instData ) ? UIStyle::EDGE_LIT : UIStyle::EDGE;
	lookOutline( box, edge );
	if( touch )
	{
		IRegion2D second = box;
		second.lo.x++;
		second.lo.y++;
		second.hi.x--;
		second.hi.y--;
		lookOutline( second, edge );
	}
	if( BitTest( instData->getState(), WIN_STATE_SELECTED ) )
	{
		// lit inside when on
		IRegion2D inner = box;
		const Int inset = touch ? max( 5, side / 6 ) : max( 3, lookPx( 4.0f ) );
		inner.lo.x += inset;
		inner.lo.y += inset;
		inner.hi.x -= inset;
		inner.hi.y -= inset;
		if( enabled )
			UIStyle::litLine( inner.lo.x, inner.lo.y, inner.hi.x - inner.lo.x, inner.hi.y - inner.lo.y, UIStyle::ACTIVE );
		else
			lookFill( inner, UIStyle::MUTED );
	}
}

/// the phone's thumb on a slider: 48 dp square, as tall as its 48 dp slider, which a finger takes whole
static const Real LOOK_TOUCH_THUMB_W_DP = 48.0f, LOOK_TOUCH_THUMB_H_DP = 48.0f;
/// the phone's cap on a fader: 48 dp square; the whole fader takes the finger as well (lookFaderInput)
static const Real LOOK_TOUCH_CAP_W_DP = 48.0f, LOOK_TOUCH_CAP_H_DP = 48.0f;

/** A slider's thumb on cx: 10 by 22 with a cyan edge; on the phone finger-sized, 48 dp square (never
	* taller than its slider), edged twice, its grip
	* the middle third.  The slider window under it is 48 dp tall and takes the finger anywhere along it. */
static void lookThumb( Int cx, Int middle, Int height, Bool enabled )
{
	IRegion2D mark;
	const Color edge = enabled ? UIStyle::EDGE_LIT : UIStyle::FRAME;
	if( TouchUI_enabled() )
	{
		const Int w = TouchUI_dp( LOOK_TOUCH_THUMB_W_DP ), h = min( height, TouchUI_dp( LOOK_TOUCH_THUMB_H_DP ) );
		mark.lo.x = cx - w / 2;
		mark.hi.x = mark.lo.x + w;
		mark.lo.y = middle - h / 2;
		mark.hi.y = mark.lo.y + h;
		lookFill( mark, GameMakeColor( 0, 0, 0, 220 ) );
		lookOutline( mark, edge );
		IRegion2D second = mark;
		second.lo.x++;
		second.lo.y++;
		second.hi.x--;
		second.hi.y--;
		lookOutline( second, edge );
		// a grip down its middle, so it reads as a thing to hold
		TheDisplay->drawFillRect( cx - 1, mark.lo.y + h / 3, 2, h / 3, edge );
		return;
	}
	const Real scale = lookMarkScale();
	mark.lo.x = cx - lookPx( 5.0f * scale );
	mark.hi.x = mark.lo.x + max( 4, lookPx( 10.0f * scale ) );
	mark.lo.y = middle - lookPx( 11.0f * scale );
	mark.hi.y = mark.lo.y + max( 8, lookPx( 22.0f * scale ) );
	lookFill( mark, GameMakeColor( 0, 0, 0, 220 ) );
	lookOutline( mark, edge );
}

/// on the phone a track runs half the wide thumb in from either end of its slider and the thumb stands
/// by the value, so it never hangs over the readout beside it; the desktop's follows its thumb window
static void lookTouchTrack( GameWindow *slider, const IRegion2D &r, Int *x0, Int *x1, Int *cx )
{
	if( !TouchUI_enabled() )
		return;
	const Int half = TouchUI_dp( LOOK_TOUCH_THUMB_W_DP ) / 2;
	*x0 = r.lo.x + half;
	*x1 = max( *x0 + 1, r.hi.x - half );
	Int lo = 0, hi = 100;
	GadgetSliderGetMinMax( slider, &lo, &hi );
	const Real frac = hi > lo ? (Real)( GadgetSliderGetPosition( slider ) - lo ) / (Real)( hi - lo ) : 0.0f;
	*cx = *x0 + REAL_TO_INT_FLOOR( max( 0.0f, min( 1.0f, frac ) ) * (Real)( *x1 - *x0 ) + 0.5f );
}

/// a slider: a FRAME track, the filled part a lit EDGE line, the thumb (lookThumb)
static void lookSliderDraw( GameWindow *window, WinInstanceData *instData )
{
	const LookItem *item = lookItemOfWindow( window );
	if( item && lookReasonOf( *item ) != NULL )
		return;
	const IRegion2D r = lookWindowRect( window );
	GameWindow *thumb = GadgetSliderGetThumb( window );
	Int tw = lookPx( 10.0f );
	IRegion2D t = r;
	if( thumb )
	{
		t = lookWindowRect( thumb );
		tw = t.hi.x - t.lo.x;
	}
	const Bool enabled = window->winGetEnabled();
	const Int middle = ( r.lo.y + r.hi.y ) / 2;
	Int x0 = r.lo.x + tw / 2, x1 = r.hi.x - tw / 2;
	Int cx = ( t.lo.x + t.hi.x ) / 2;
	lookTouchTrack( window, r, &x0, &x1, &cx );
	const Int line = max( 1, lookPx( 2.0f ) );
	TheDisplay->drawFillRect( x0, middle - line / 2, max( 1, x1 - x0 ), line, UIStyle::FRAME );
	if( enabled )
		UIStyle::litLine( x0, middle - line / 2, max( 1, cx - x0 ), line, UIStyle::EDGE );
	else
		TheDisplay->drawFillRect( x0, middle - line / 2, max( 1, cx - x0 ), line, UIStyle::MUTED );
	lookThumb( cx, middle, r.hi.y - r.lo.y, enabled );
}

static void lookNothingDraw( GameWindow *, WinInstanceData * )
{
}

/// a group head: its words in green 14 px capitals, its page's before them while a search lays sections of
/// several pages under one another, a FRAME rule in its soft light at its foot
static void lookHeadDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = lookWindowRect( window );
	const Bool touch = TouchUI_enabled();
	const Int middle = r.lo.y + lookPx( touch ? 28.0f : 17.0f );
	Int x = r.lo.x + lookPx( 16.0f );
	Int page = -1;
	const LookItem *item = lookItemOfWindow( window, &page );
	if( s_lookSearching && item != NULL )
	{
		UnicodeString before = lookPageName( page );
		before.concat( u"  \u203A  " );
		x += lookCaps( before, x, middle, UIStyle::MUTED );
	}
	// a head is a static text, whose words live in the gadget and not in the window's own text
	lookCapsFound( GadgetStaticTextGetText( window ), x, middle, UIStyle::ACTIVE );
	UIStyle::litLine( r.lo.x, r.lo.y + lookPx( touch ? 56.0f : 31.0f ), r.hi.x - r.lo.x, 1, UIStyle::FRAME );

	// Notifications' head is taller by a line, which names the two columns under it
	Int pingPage = -1;
	const LookItem *feed = lookFindStem( "FeedDefeated" ), *ping = lookFindStem( "PingLook", &pingPage );
	if( item == NULL || ping == NULL || page != pingPage || item->bottom != ping->top )
		return;
	const Int columnMiddle = r.hi.y - lookPx( touch ? 40.0f : 16.0f );
	x = r.lo.x + lookPx( (Real)LOOK_LABEL_INSET );
	if( lookFeedHere() )
	{
		lookCaps( TheGameText->fetch( "GUI:OptionsMatchFeed" ), x, columnMiddle, UIStyle::MUTED );
		x += lookPx( (Real)( ping->left - feed->left ) );
	}
	lookCaps( TheGameText->fetch( "GUI:OptionsPingSounds" ), x, columnMiddle, UIStyle::MUTED );
}

static Bool lookIsHover( const LookItem *item )
{
	return s_lookRail == 0 && item != NULL && lookItem( s_lookHoverPage, s_lookHover ) == item;
}

/// a command: its name on a plate, bold while it is picked, and its key in a cell at the right
static void lookCommandDraw( GameWindow *window, WinInstanceData *instData )
{
	const LookItem *item = lookItemOfWindow( window );
	if( item == NULL )
		return;
	const Int command = lookCommandOf( *item );
	const Bool isPicked = OptionsHotkeysIsPicked( command );
	IRegion2D plate = lookWindowRect( window );
	plate.hi.y -= lookPx( (Real)LOOK_COMMAND_GAP );
	IRegion2D cell = plate;
	cell.lo.x = cell.hi.x - lookPx( (Real)HOTKEY_CELL_WIDTH );
	plate.hi.x = cell.lo.x - lookPx( 4.0f );
	OptionsHotkeysDrawPlate( plate, isPicked, lookIsHover( item ) );
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY, isPicked );
	const Int x = plate.lo.x + lookPx( 12.0f );
	lookDrawFound( UIStyle::fitText( window->winGetText(), font, plate.hi.x - x - lookPx( 8.0f ) ), font, x, ( plate.lo.y + plate.hi.y ) / 2, UIStyle::INK );
	OptionsHotkeysDrawCell( command, cell );
}

/// a row: the lift when hovered or focused, the label and its badges, or the reason
static void lookRowDraw( GameWindow *window, WinInstanceData *instData )
{
	const LookItem *item = lookItemOfWindow( window );
	if( item == NULL )
		return;
	const IRegion2D r = lookWindowRect( window );
	const Int middle = ( r.lo.y + r.hi.y ) / 2;
	if( lookIsHover( item ) )
		UIStyle::menuRow( r, UIStyle::ROW_HOVER );
	if( lookItemDirty( *item ) )
		UIStyle::litLine( r.lo.x, r.lo.y + lookPx( 4.0f ), max( 2, lookPx( 3.0f ) ), max( 4, r.hi.y - r.lo.y - lookPx( 8.0f ) ), UIStyle::EDGE_LIT );

	const char *reason = lookReasonOf( *item );
	const Bool enabled = reason == NULL && ( item->control == NULL || item->control->winGetEnabled() );
	GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	const Int labelX = r.lo.x + lookPx( (Real)LOOK_LABEL_INSET );
	if( item->control && BitTest( item->control->winGetStyle(), GWS_PUSH_BUTTON ) )
	{
		// the connection test: its key, then the result in words
		const IRegion2D key = lookWindowRect( item->control );
		const UnicodeString result = TheGameText->fetch( s_lookTested ? "GUI:OptionsTestDone" : "GUI:OptionsTestNotRun" );
		lookDraw( UIStyle::fitText( result, body, r.hi.x - key.hi.x - lookPx( 32.0f ) ), body, key.hi.x + lookPx( 16.0f ), middle, UIStyle::MUTED );
		return;
	}
	const Bool touch = TouchUI_enabled();
	if( lookIsHalf( *item ) )
	{
		// the box first (lookCheckDraw), then the word, which goes quiet with the box off
		const Int wordX = labelX + ( touch ? TouchUI_dp( UIStyle::TOUCH_CHECK_BOX_DP + 12.0f ) : lookPx( 30.0f ) );
		const Bool isOn = item->control != NULL && GadgetCheckBoxIsChecked( item->control );
		const UnicodeString word = UIStyle::fitText( lookRowName( *item, body, r.hi.x - wordX ), body, r.hi.x - wordX );
		lookDrawFound( word, body, wordX, middle, isOn ? UIStyle::INK : UIStyle::MUTED );
		return;
	}
	// the phone's control column stretches with the row across a wide screen, where its controls stand
	const Int controlX = touch ? lookX( item->left + LOOK_CONTROL_INSET ) : r.lo.x + lookPx( (Real)LOOK_CONTROL_INSET );
	// the phone keeps 16 dp between a badge and the control, so a badge never reads into a greyed value;
	// the name alone needs 12 dp, so a name that fits is never shortened ("Cmra Scroll Speed")
	const Int labelRoom = controlX - labelX - ( touch ? TouchUI_dp( 16.0f ) : lookPx( 12.0f ) );
	const Int nameRoom = touch ? controlX - labelX - TouchUI_dp( 12.0f ) : labelRoom;
	const UnicodeString label = UIStyle::fitText( lookRowName( *item, body, nameRoom ), body, nameRoom );
	const Color ink = enabled ? UIStyle::INK : UIStyle::MUTED;
	if( !touch )
	{
		// a search shows an Advanced row with Advanced off, so it says what it is
		Int bx = labelX + lookDrawFound( label, body, labelX, middle, ink ) + lookPx( 12.0f );
		if( s_lookSearching && ( item->flags & ROW_ADVANCED ) && bx - labelX < labelRoom )
			bx += lookBadge( "GUI:OptionsAdvanced", bx, middle ) + lookPx( 6.0f );
		if( bx - labelX < labelRoom )
			lookBadges( item->flags, bx, middle );
	}
	else
	{
		// the phone's slider shows its value under its name (the readout window draws nothing), so the
		// track has the control column whole; badges stand beside the name where they fit, else on that
		// second line, never dropped
		const UnicodeString value = item->readout && reason == NULL ? GadgetStaticTextGetText( item->readout ) : UnicodeString::TheEmptyString;
		const Int labelW = lookWidth( label, body );
		const Int badgesW = lookBadgesWidth( item->flags );
		const Bool badgesBeside = badgesW == 0 || labelW + lookPx( 12.0f ) + badgesW <= labelRoom;
		Int labelMiddle = middle, secondMiddle = middle;
		if( !value.isEmpty() || !badgesBeside )
		{
			GameFont *caps = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
			const Int bodyH = body ? body->height : 0;
			const Int badgeH = badgesBeside ? 0 : max( lookPx( 20.0f ), ( caps ? caps->height : 0 ) + lookPx( 6.0f ) );
			const Int secondH = max( value.isEmpty() ? 0 : bodyH, badgeH );
			const Int block = bodyH + lookPx( 6.0f ) + secondH;
			labelMiddle = middle - block / 2 + bodyH / 2;
			secondMiddle = middle + block / 2 - secondH / 2;
		}
		lookDrawFound( label, body, labelX, labelMiddle, ink );
		Int x = labelX;
		if( !value.isEmpty() )
			x += lookDraw( value, body, labelX, secondMiddle, ink ) + lookPx( 12.0f );
		if( badgesBeside )
			lookBadges( item->flags, labelX + labelW + lookPx( 12.0f ), labelMiddle );
		else
			lookBadges( item->flags, x, secondMiddle );
	}
	if( reason )
	{
		GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
		lookDraw( UIStyle::fitText( TheGameText->fetch( reason ), hint, r.hi.x - controlX - lookPx( 8.0f ) ), hint, controlX, middle, UIStyle::MUTED );
	}
}

static Int lookCapsMeasure( const UnicodeString &text, void * )
{
	return lookCapsWidth( text );
}

/// the room a fader's name has: its width less 12 px of air either side's neighbour keeps
static Int lookFaderRoom( const LookItem &item )
{
	const IRegion2D r = lookWindowRect( item.window );
	return r.hi.x - r.lo.x - lookPx( 12.0f );
}

/// a fader's short name, GUI:<stem>_Short (MUSIC for Music Volume), empty without one
static UnicodeString lookFaderShort( const LookItem &item )
{
	AsciiString key;
	key.format( "GUI:%s_Short", item.stem.str() );
	return UIStyle::hasText( key.str() ) ? TheGameText->fetch( key ) : UnicodeString::TheEmptyString;
}

/** Whether every fader's name on the page (the full ones, or the short forms where a fader has one)
	* stands whole: each line's names start centred on their faders and are pushed aside only as far as
	* 12 px between them needs (optionsSpreadSpans), the first 12 px inside its fader, clear of the lit
	* bar at that edge, the last clear of the column's right, where a long page's track runs, and every
	* name's middle still over its own fader.  want's name's left goes in wantLeft. */
static Bool lookFaderNamesPlace( Int page, Bool shortForms, const LookItem *want, Int *wantLeft )
{
	const LookPage &p = s_lookPage[ page ];
	const Int air = lookPx( 12.0f );
	const Int edge = lookX( LOOK_ROWS_RIGHT ) - lookPx( 16.0f );
	std::vector< const LookItem * > line;
	std::vector< Int > lefts, rights;
	for( Int i = 0; i <= (Int)p.items.size(); ++i )
	{
		const LookItem *each = i < (Int)p.items.size() ? &p.items[ i ] : NULL;
		if( each != NULL && each->kind != LOOK_FADER )
			continue;
		if( !line.empty() && ( each == NULL || each->top != line.back()->top ) )
		{
			const Int count = (Int)line.size();
			if( !optionsSpreadSpans( &lefts[ 0 ], &rights[ 0 ], count, lookWindowRect( line.front()->window ).lo.x + air, edge, air ) )
				return FALSE;
			for( Int j = 0; j < count; ++j )
			{
				const IRegion2D r = lookWindowRect( line[ j ]->window );
				const Int middle = ( lefts[ j ] + rights[ j ] ) / 2;
				if( middle < r.lo.x || middle >= r.hi.x )
					return FALSE;
				if( line[ j ] == want && wantLeft )
					*wantLeft = lefts[ j ];
			}
			line.clear();
			lefts.clear();
			rights.clear();
		}
		if( each == NULL )
			break;
		const UnicodeString shortForm = shortForms ? lookFaderShort( *each ) : UnicodeString::TheEmptyString;
		const Int w = lookCapsWidth( shortForm.isEmpty() ? each->window->winGetText() : shortForm );
		const IRegion2D r = lookWindowRect( each->window );
		line.push_back( each );
		lefts.push_back( ( r.lo.x + r.hi.x ) / 2 - w / 2 );
		rights.push_back( lefts.back() + w );
	}
	return TRUE;
}

/** A fader's name under it.  The six stand side by side, so when one name does not fit its fader
	* every one takes its short form, the row reading alike; a short form still too wide, or a name
	* with none, is shortened by the language's own rule (UIStyle::abbreviate), never run into the next. */
static UnicodeString lookFaderLabel( Int page, const LookItem &item, Int *touchLeft )
{
	// the phone's faders stand closer than their names' own widths need: a set of names (the full ones,
	// else the short forms) stands whole when each keeps 12 px from its neighbours' and the outer two stay
	// in the column, so MASTER and AMBIENT are never cut to two styles of abbreviation; touchLeft takes
	// where that set put the name, -1 when it stands centred on its fader
	if( TouchUI_enabled() && page >= 0 )
		for( Int form = 0; form < 2; ++form )
		{
			*touchLeft = -1;
			if( lookFaderNamesPlace( page, form == 1, &item, touchLeft ) )
			{
				const UnicodeString shortForm = lookFaderShort( item );
				return form == 1 && !shortForm.isEmpty() ? shortForm : item.window->winGetText();
			}
		}
	*touchLeft = -1;
	Bool shortAll = FALSE;
	if( page >= 0 )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			const LookItem &each = s_lookPage[ page ].items[ i ];
			if( each.kind == LOOK_FADER && lookCapsWidth( each.window->winGetText() ) > lookFaderRoom( each ) )
				shortAll = TRUE;
		}
	const UnicodeString shortForm = lookFaderShort( item );
	const UnicodeString words = shortAll && !shortForm.isEmpty() ? shortForm : item.window->winGetText();
	return UIStyle::abbreviate( words, shortForm, lookFaderRoom( item ), TheGlobalData->m_textLanguage, lookCapsMeasure, NULL );
}

/** A fader's parts down its window: the value's middle, the track's top and foot, the name's middle.
	* The phone's cap is finger-sized (lookFaderCap), so the track stops half a cap short of the words
	* either end, and the name stands higher, clear of the next group's head. */
static void lookFaderSpan( const IRegion2D &r, Int *valueMiddle, Int *top, Int *bottom, Int *labelMiddle )
{
	*valueMiddle = r.lo.y + lookPx( 22.0f );
	*top = r.lo.y + lookPx( 48.0f );
	*bottom = r.hi.y - lookPx( 40.0f );
	*labelMiddle = r.hi.y - lookPx( 16.0f );
	if( !TouchUI_enabled() )
		return;
	GameFont *figure = UIStyle::menuFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE );
	GameFont *caps = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const Int figureH = figure ? figure->height : 0, capsH = caps ? caps->height : 0;
	const Int capH = TouchUI_dp( LOOK_TOUCH_CAP_H_DP ), air = lookPx( 8.0f );
	*valueMiddle = r.lo.y + air + figureH / 2;
	*top = r.lo.y + 2 * air + figureH + capH / 2;
	*labelMiddle = r.hi.y - lookPx( 34.0f );
	*bottom = max( *top + 1, *labelMiddle - capsH / 2 - air - capH / 2 );
}

/// a fader's cap on x, y: 22 by 10; on the phone 48 dp by 24 (never wider than its fader), edged twice
static void lookFaderCap( Int x, Int y, Int faderWidth )
{
	IRegion2D mark;
	const Bool touch = TouchUI_enabled();
	const Int w = touch ? min( faderWidth - lookPx( 24.0f ), TouchUI_dp( LOOK_TOUCH_CAP_W_DP ) ) : 2 * lookPx( 11.0f );
	const Int h = touch ? TouchUI_dp( LOOK_TOUCH_CAP_H_DP ) : 2 * lookPx( 5.0f );
	mark.lo.x = x - w / 2;
	mark.hi.x = mark.lo.x + w;
	mark.lo.y = y - h / 2;
	mark.hi.y = mark.lo.y + h;
	lookFill( mark, GameMakeColor( 0, 0, 0, 220 ) );
	lookOutline( mark, UIStyle::EDGE_LIT );
	if( touch )
	{
		IRegion2D second = mark;
		second.lo.x++;
		second.lo.y++;
		second.hi.x--;
		second.hi.y--;
		lookOutline( second, UIStyle::EDGE_LIT );
		TheDisplay->drawFillRect( mark.lo.x + w / 4, y - 1, w / 2, 2, UIStyle::EDGE_LIT );
	}
}

/// a fader: its value over it at 24 px, the track standing upright, its name under it
static void lookFaderDraw( GameWindow *window, WinInstanceData *instData )
{
	Int page = -1;
	const LookItem *item = lookItemOfWindow( window, &page );
	if( item == NULL )
		return;
	const IRegion2D r = lookWindowRect( window );
	Int nameLeft = -1;
	const UnicodeString name = lookFaderLabel( page, *item, &nameLeft );
	if( lookIsHover( item ) )
	{
		// a name the phone spread off its fader (MASTER past its right edge) stays inside the lit band
		IRegion2D band = r;
		if( nameLeft >= 0 )
		{
			const Int pad = lookPx( 6.0f );
			band.lo.x = min( band.lo.x, nameLeft - pad );
			band.hi.x = max( band.hi.x, nameLeft + lookCapsWidth( name ) + pad );
		}
		UIStyle::menuRow( band, UIStyle::ROW_HOVER );
	}
	const Int cx = ( r.lo.x + r.hi.x ) / 2;
	Int valueMiddle, top, bottom, labelMiddle;
	lookFaderSpan( r, &valueMiddle, &top, &bottom, &labelMiddle );
	GameFont *figure = UIStyle::menuFont( UIStyle::MENU_TEXT_ROW_FIGURE, TRUE );
	if( item->readout )
		lookDraw( GadgetStaticTextGetText( item->readout ), figure, cx, valueMiddle, UIStyle::INK, 1 );
	if( nameLeft >= 0 )
		lookCaps( name, nameLeft, labelMiddle, UIStyle::MUTED );
	else
		lookCaps( name, cx, labelMiddle, UIStyle::MUTED, 1 );

	Int lo = 0, hi = 100;
	if( item->control )
		GadgetSliderGetMinMax( item->control, &lo, &hi );
	const Int value = item->control ? GadgetSliderGetPosition( item->control ) : 0;
	const Real frac = hi > lo ? (Real)( value - lo ) / (Real)( hi - lo ) : 0.0f;
	const Int line = max( 2, lookPx( 4.0f ) );
	TheDisplay->drawFillRect( cx - line / 2, top, line, max( 1, bottom - top ), UIStyle::FRAME );
	const Int at = bottom - REAL_TO_INT_FLOOR( frac * (Real)( bottom - top ) );
	UIStyle::litLine( cx - line / 2, at, line, max( 1, bottom - at ), UIStyle::EDGE );
	lookFaderCap( cx, at, r.hi.x - r.lo.x );
}

static void lookApplyLiveAudio( const AsciiString &stem, Int val )
{
	if( TheAudio == NULL )
		return;
	s_lookAudioPreviewed = TRUE;
	const Real vol = max( 0.0f, min( 1.0f, (Real)val / 100.0f ) );
	if( stem == "MasterVolume" )
		TheAudio->setVolume( vol, (AudioAffect)( AudioAffect_Master | AudioAffect_SystemSetting ) );
	else if( stem == "MusicVolume" )
		TheAudio->setVolume( vol, (AudioAffect)( AudioAffect_Music | AudioAffect_SystemSetting ) );
	else if( stem == "SFXVolume" )
	{
		Real sound2D = vol, sound3D = vol;
		Real rel = MIN( 1.0f, MAX( -1.0f, TheAudio->getAudioSettings()->m_relative2DVolume ) );
		if( rel < 0.0f )
			sound2D *= 1.0f + rel;
		else
			sound3D *= 1.0f - rel;
		TheAudio->setVolume( sound2D, (AudioAffect)( AudioAffect_Sound | AudioAffect_SystemSetting ) );
		TheAudio->setVolume( sound3D, (AudioAffect)( AudioAffect_Sound3D | AudioAffect_SystemSetting ) );
	}
	else if( stem == "VoiceVolume" )
		TheAudio->setVolume( vol, (AudioAffect)( AudioAffect_Speech | AudioAffect_SystemSetting ) );
	else if( stem == "AmbientVolume" )
		TheAudio->setVolume( vol, (AudioAffect)( AudioAffect_Ambient | AudioAffect_SystemSetting ) );
	else if( stem == "AnnouncerVolume" )
		TheWritableGlobalData->m_announcerVolume = val;
}

static void lookPlayAudioSample( const AsciiString &stem, Int val )
{
	if( TheAudio == NULL || val <= 0 )
		return;
	if( stem == "SFXVolume" || stem == "MasterVolume" || stem == "AmbientVolume" )
	{
		AudioEventRTS sample( "GUIClick" );
		TheAudio->addAudioEvent( &sample );
	}
	else if( stem == "VoiceVolume" )
	{
		AudioEventRTS sample( "Taunts_GCAnnouncer12" );
		TheAudio->addAudioEvent( &sample );
	}
	else if( stem == "AnnouncerVolume" )
	{
		AudioEventRTS sample( "Taunts_GCAnnouncer12" );
		sample.setVolume( max( 0.0f, min( 1.0f, (Real)val / 100.0f ) ) );
		TheAudio->addAudioEvent( &sample );
	}
}

static void lookRestoreAudioPreview( void )
{
	if( !s_lookAudioPreviewed )
		return;
	static const char *const stems[ 6 ] = { "MasterVolume", "MusicVolume", "SFXVolume", "VoiceVolume", "AmbientVolume", "AnnouncerVolume" };
	for( Int i = 0; i < 6; ++i )
		lookApplyLiveAudio( AsciiString( stems[ i ] ), s_lookInitialAudio[ i ] );
	s_lookAudioPreviewed = FALSE;
}

static void lookSnapshotInitial( void )
{
	s_lookInitialClassic = lookClassicPicked();
	s_lookAudioPreviewed = FALSE;
	static const char *const audioStems[ 6 ] = { "MasterVolume", "MusicVolume", "SFXVolume", "VoiceVolume", "AmbientVolume", "AnnouncerVolume" };
	for( Int page = 0; page < OPTIONS_PAGE_HOTKEYS; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			LookItem &item = s_lookPage[ page ].items[ i ];
			item.initialValue = -1;
			item.initialText.clear();
			if( item.kind == LOOK_HEAD || item.control == NULL )
				continue;
			if( BitTest( item.control->winGetStyle(), GWS_ENTRY_FIELD ) )
				item.initialText = GadgetTextEntryGetText( item.control );
			else
				item.initialValue = lookValueOf( item.control );
			for( Int a = 0; a < 6; ++a )
				if( item.stem == audioStems[ a ] )
					s_lookInitialAudio[ a ] = item.initialValue;
		}
	s_lookInitialReady = TRUE;
}

static Bool lookItemDirty( const LookItem &item )
{
	if( !s_lookInitialReady || item.kind == LOOK_HEAD || item.control == NULL )
		return FALSE;
	if( BitTest( item.control->winGetStyle(), GWS_PUSH_BUTTON ) )
		return FALSE;
	if( BitTest( item.control->winGetStyle(), GWS_ENTRY_FIELD ) )
		return GadgetTextEntryGetText( item.control ).compare( item.initialText ) != 0;
	return lookValueOf( item.control ) != item.initialValue;
}

static Bool lookAnyDirty( void )
{
	if( !s_lookInitialReady )
		return FALSE;
	if( lookClassicPicked() != s_lookInitialClassic )
		return TRUE;
	for( Int page = 0; page < OPTIONS_PAGE_HOTKEYS; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
			if( lookItemDirty( s_lookPage[ page ].items[ i ] ) )
				return TRUE;
	return FALSE;
}

static Bool lookAnyRestartDirty( void )
{
	if( !s_lookInitialReady )
		return FALSE;
	if( lookClassicPicked() != s_lookInitialClassic )
		return TRUE;
	for( Int page = 0; page < OPTIONS_PAGE_HOTKEYS; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			const LookItem &item = s_lookPage[ page ].items[ i ];
			if( ( item.flags & ROW_RESTART ) && lookItemDirty( item ) )
				return TRUE;
		}
	return FALSE;
}

/// a fader moved by the pointer: the hidden slider it stands for takes the value, live volume previews, and a sample plays on release
static WindowMsgHandledType lookFaderInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	if( msg != GWM_LEFT_DOWN && msg != GWM_LEFT_DRAG && msg != GWM_LEFT_UP )
		return MSG_IGNORED;
	const LookItem *item = lookItemOfWindow( window );
	if( item == NULL || item->control == NULL )
		return MSG_IGNORED;
	if( msg == GWM_LEFT_DOWN )
		TheWindowManager->winCapture( window );
	else if( msg == GWM_LEFT_UP )
	{
		TheWindowManager->winRelease( window );
		const Int val = GadgetSliderGetPosition( item->control );
		lookApplyLiveAudio( item->stem, val );
		lookPlayAudioSample( item->stem, val );
		return MSG_HANDLED;
	}
	const Int mouseY = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	const IRegion2D r = lookWindowRect( window );
	Int valueMiddle, top, bottom, labelMiddle;
	lookFaderSpan( r, &valueMiddle, &top, &bottom, &labelMiddle );
	Int lo = 0, hi = 100;
	GadgetSliderGetMinMax( item->control, &lo, &hi );
	const Real frac = bottom > top ? (Real)( bottom - max( top, min( bottom, mouseY ) ) ) / (Real)( bottom - top ) : 0.0f;
	const Int newVal = lo + REAL_TO_INT_FLOOR( frac * (Real)( hi - lo ) + 0.5f );
	GadgetSliderSetPosition( item->control, newVal );
	updateSliderReadouts();
	lookApplyLiveAudio( item->stem, newVal );
	return MSG_HANDLED;
}

/// one of the menu's own icons (Tools/options_icons.py), white tinted `color`, `size` tall, centred on x, middle
static void lookIcon( const char *name, Int x, Int middle, Real size, Color color )
{
	const Image *image = TheMappedImageCollection->findImageByName( AsciiString( name ) );
	const Int half = lookPx( size * 0.5f );
	if( image )
		TheDisplay->drawImage( image, x - half, middle - half, x + half, middle + half, color );
}

/// the pages' icons, in the tabs' order
static const char *const TheLookPageIcons[ OPTIONS_PAGE_COUNT ] =
{
	"ReforgedOptionsIconNew", "ReforgedOptionsIconSystem", "ReforgedOptionsIconGraphics", "ReforgedOptionsIconAudio",
	"ReforgedOptionsIconControls", "ReforgedOptionsIconInterface", "ReforgedOptionsIconHotkeys",
};

/// the section the column stands on: the one last picked in the rail, else the first drawn item's
static Int lookSectionInView( void )
{
	if( s_lookSection >= 0 )
		return s_lookSection;
	const std::vector< LookItem > &items = s_lookPage[ s_lookShown ].items;
	for( Int i = 0; i < (Int)items.size(); ++i )
		if( !items[ i ].window->winIsHidden() )
			return lookHeadOf( s_lookShown, i );
	return -1;
}

/// a page's name with its icon and its count: the settings on it, or how many of them a search found
static void lookRailPageDraw( const LookRailLine &line, const IRegion2D &r, Bool open )
{
	const Int middle = ( r.lo.y + r.hi.y ) / 2;
	const Color ink = open ? UIStyle::ACTIVE : UIStyle::INK;
	Int count = s_lookPage[ line.page ].settings;
	if( s_lookSearching )
	{
		count = 0;
		for( size_t i = 0; i < s_lookSearchMatches.size(); ++i )
			count += s_lookSearchMatches[ i ].page == line.page;
	}
	lookIcon( TheLookPageIcons[ line.page ], r.lo.x + lookPx( s_lookSearching ? 12.0f : 28.0f ), middle, s_lookSearching ? 20.0f : 22.0f, ink );
	lookDrawFound( lookPageName( line.page ), UIStyle::menuFont( s_lookSearching ? UIStyle::MENU_TEXT_BODY : UIStyle::MENU_TEXT_KEY, TRUE ),
		r.lo.x + lookPx( s_lookSearching ? 34.0f : 52.0f ), middle, ink );
	UnicodeString figure;
	// a command is no setting, and there are more of them than of everything else
	if( line.page == OPTIONS_PAGE_HOTKEYS && !s_lookSearching )
		return;
	if( line.page == OPTIONS_PAGE_NEW )
	{
		// news is counted in a filled box, so it reads as something to look at and not as settings
		const Int halfHeight = lookPx( 12.0f ), right = r.hi.x - lookPx( 12.0f );
		const IRegion2D box = { { right - lookPx( 32.0f ), middle - halfHeight }, { right, middle + halfHeight } };
		figure.format( u"%d", (Int)s_lookNews.size() );
		lookFill( box, UIStyle::FRAME );
		lookDraw( figure, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY, TRUE ), ( box.lo.x + box.hi.x ) / 2, middle, UIStyle::INK, 1 );
		return;
	}
	if( count == 0 )
		return;
	figure.format( u"%d", count );
	lookDraw( figure, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ), r.hi.x - lookPx( s_lookSearching ? 8.0f : 14.0f ), middle, open ? UIStyle::ACTIVE : UIStyle::MUTED, 2 );
}

/** The desktop's rail, a page's lines: its name, boxed while the pages are browsed, the open one's sections
	* with the one in view lifted; or a search's tree of what it found there, its letters marked, the match the
	* keys stand on lit. */
static void lookRailDraw( GameWindow *window, WinInstanceData *instData )
{
	Int page = 0;
	while( optionsTab[ page ] != window )
		++page;
	const IRegion2D tab = lookWindowRect( window );
	const Bool open = !s_lookSearching && page == s_lookShown;
	const LookRailLine *under = BitTest( instData->getState(), WIN_STATE_HILITED ) ? lookRailLineUnder( page ) : NULL;
	if( !s_lookSearching )
	{
		lookFill( tab, GameMakeColor( 0, 0, 0, open ? 150 : 110 ) );
		lookOutline( tab, open ? GameMakeColor( 90, 120, 40, 255 ) : under ? UIStyle::EDGE_LIT : UIStyle::withAlpha( UIStyle::TAB_EDGE, 150 ) );
		if( open )
			UIStyle::litLine( tab.lo.x, tab.lo.y, max( 2, lookPx( 3.0f ) ), tab.hi.y - tab.lo.y, UIStyle::ACTIVE );
	}
	const Int inView = open ? lookSectionInView() : -1;
	const LookRef none = { -1, -1 };
	const LookRef match = s_lookSearching && !s_lookSearchMatches.empty() ? s_lookSearchMatches[ s_lookSearchAt ] : none;
	GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
	for( size_t i = 0; i < s_lookRailLines.size(); ++i )
	{
		const LookRailLine &line = s_lookRailLines[ i ];
		if( line.page != page )
			continue;
		const IRegion2D r = lookRect( LOOK_RAIL_LEFT, line.top, LOOK_RAIL_RIGHT, line.bottom );
		if( line.depth == OPTIONS_TREE_PAGES )
		{
			lookRailPageDraw( line, r, open );
			continue;
		}
		const Int middle = ( r.lo.y + r.hi.y ) / 2, right = r.hi.x - lookPx( 8.0f );
		const LookItem &item = *lookItem( page, line.index );
		if( s_lookSearching ? page == match.page && line.index == match.index : line.index == inView )
		{
			if( s_lookSearching )
				UIStyle::menuRow( r, UIStyle::ROW_HOVER );
			else
				lookFill( { { r.lo.x + lookPx( 3.0f ), r.lo.y }, { r.hi.x - 1, r.hi.y } }, UIStyle::withAlpha( UIStyle::INK, 22 ) );
		}
		const Color ink = under == &line || line.index == inView || line.depth == OPTIONS_TREE_SETTINGS ? UIStyle::INK : UIStyle::MUTED;
		if( line.depth == OPTIONS_TREE_SETTINGS )
		{
			const Int x = r.lo.x + lookPx( 48.0f );
			lookDrawFound( UIStyle::fitText( lookRowName( item, hint, right - x ), hint, right - x ), hint, x, middle, ink );
		}
		else if( s_lookSearching )
			lookCapsFound( GadgetStaticTextGetText( item.window ), r.lo.x + lookPx( 34.0f ), middle, ink );
		else
		{
			const Int x = r.lo.x + lookPx( 52.0f );
			lookDraw( UIStyle::fitText( GadgetStaticTextGetText( item.window ), hint, right - x ), hint, x, middle, ink );
		}
	}
}

/// the phone's tab: a 1 px box, the name at 20 px and its count at the right, its groups under it;
/// the open one green with a lit left edge
static void lookTabDraw( GameWindow *window, WinInstanceData *instData )
{
	Int page = -1;
	for( Int p = 0; p < OPTIONS_PAGE_COUNT; ++p )
		if( optionsTab[ p ] == window )
			page = p;
	const IRegion2D r = lookWindowRect( window );
	const Bool open = !s_lookSearching && page == s_lookShown;
	const Bool hovered = BitTest( instData->getState(), WIN_STATE_HILITED ) && !open;
	lookFill( r, GameMakeColor( 0, 0, 0, open ? 150 : 110 ) );
	lookOutline( r, open ? GameMakeColor( 90, 120, 40, 255 ) : hovered ? UIStyle::EDGE_LIT : UIStyle::withAlpha( UIStyle::TAB_EDGE, 150 ) );
	if( open )
		UIStyle::litLine( r.lo.x, r.lo.y, max( 2, lookPx( 3.0f ) ), r.hi.y - r.lo.y, UIStyle::ACTIVE );
	const Int x = r.lo.x + lookPx( 16.0f );
	const Int right = r.hi.x - lookPx( 14.0f );
	GameFont *name = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE );
	// the name and the groups line from their fonts' own heights, the tab's air shared in three, so
	// neither sits on the tab's edge
	GameFont *caps = UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE );
	const Int nameH = name ? name->height : 0, capsH = caps ? caps->height : 0;
	const Int air = max( 0, ( r.hi.y - r.lo.y ) - nameH - capsH ) / 3;
	const Int nameMiddle = r.lo.y + air + nameH / 2;
	const Int groupsMiddle = r.lo.y + 2 * air + nameH + capsH / 2;
	lookDraw( window->winGetText(), name, x, nameMiddle, open ? UIStyle::ACTIVE : UIStyle::INK );
	if( page >= 0 && s_lookPage[ page ].settings > 0 )
	{
		UnicodeString count;
		count.format( u"%d", s_lookPage[ page ].settings );
		lookDraw( count, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ), right, nameMiddle, UIStyle::MUTED, 2 );
	}
	if( page < 0 )
		return;

	// the groups line, the table of contents: shortened first, then its last groups dropped
	std::vector< UnicodeString > heads;
	for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
	{
		const LookItem &headItem = s_lookPage[ page ].items[ i ];
		if( headItem.kind == LOOK_HEAD && lookSectionShown( page, i ) )
			heads.push_back( GadgetStaticTextGetText( headItem.window ) );
	}
	const UnicodeString longRate = TheGameText->fetch( "GUI:OptionsHeadFrameRate" );
	const Int room = r.hi.x - lookPx( 10.0f ) - x;
	for( Int pass = 0; pass < 2; ++pass )
	{
		for( Int keep = (Int)heads.size(); keep > 0; --keep )
		{
			UnicodeString line;
			for( Int h = 0; h < keep; ++h )
			{
				if( h > 0 )
					line.concat( UIStyle::HEADER_JOINER );
				const Bool shorten = pass == 1 && heads[ h ].compare( longRate ) == 0 && UIStyle::hasText( "GUI:OptionsHeadFrameRate_Short" );
				line.concat( shorten ? TheGameText->fetch( "GUI:OptionsHeadFrameRate_Short" ) : heads[ h ] );
			}
			// the first pass tries every group whole; the second shortens and then drops
			if( lookCapsWidth( line ) <= room && ( pass == 1 || keep == (Int)heads.size() ) )
			{
				lookCaps( line, x, groupsMiddle, open ? UIStyle::ACTIVE : UIStyle::MUTED );
				return;
			}
			if( pass == 0 )
				break;
		}
	}
}

/// Look's box: the picked one green
static void lookLookDraw( GameWindow *window, WinInstanceData *instData )
{
	const Bool picked = ( window == s_lookClassic ) == lookClassicPicked();
	// Defaults and the page's own Classic box move the choice too; the boxes follow it here
	lookShowLook();
	UIStyle::menuTab( lookWindowRect( window ), instData->getTextDisplayString(), picked,
		BitTest( instData->getState(), WIN_STATE_HILITED ) );
}

/** The notches' words for a track from x0 to x1, inside left to right, their middle on y, the preset
	* in use lit: LOW and ULTRA flush with the ends (centred on their notches, held inside, when
	* `centred`), HIGH centred on its notch and pushed left only as far as ULTRA needs; a word reaching
	* into hideLo..hideHi (the phone's thumb) is not drawn, and where MEDIUM and HIGH would touch, the
	* unlit one goes and its tick stays. */
static void lookQualityWords( Int x0, Int x1, Int left, Int right, Int y, Bool centred, Int hideLo, Int hideHi )
{
	static const char *const steps[] = { "GUI:OptionsQualityStep0", "GUI:OptionsQualityStep1", "GUI:OptionsQualityStep2", "GUI:OptionsQualityStep3" };
	Int lefts[ 4 ], rights[ 4 ];
	for( Int level = 0; level < 4; ++level )
	{
		const Int nx = x0 + ( x1 - x0 ) * TheGraphicsQualityAnchors[ level ] / ( GRAPHICS_QUALITY_STEPS - 1 );
		const Int w = lookCapsWidth( TheGameText->fetch( steps[ level ] ) );
		if( centred )
			lefts[ level ] = max( left, min( right - w, nx - w / 2 ) );
		else
			lefts[ level ] = level == 0 ? left : level == 3 ? right - w : nx - w / 2;
		rights[ level ] = lefts[ level ] + w;
	}
	// a word under the thumb steps off it to the side its notch is on, and is left out if it still meets it
	Bool hidden[ 4 ];
	const Int air = lookPx( 4.0f );
	for( Int level = 0; level < 4; ++level )
	{
		const Int w = rights[ level ] - lefts[ level ];
		if( rights[ level ] > hideLo && lefts[ level ] < hideHi )
		{
			const Int nx = x0 + ( x1 - x0 ) * TheGraphicsQualityAnchors[ level ] / ( GRAPHICS_QUALITY_STEPS - 1 );
			lefts[ level ] = nx < ( hideLo + hideHi ) / 2 ? hideLo - air - w : hideHi + air;
			if( lefts[ level ] < left || lefts[ level ] + w > right )
				lefts[ level ] = max( left, min( right - w, lefts[ level ] ) );
			rights[ level ] = lefts[ level ] + w;
		}
		hidden[ level ] = rights[ level ] > hideLo && lefts[ level ] < hideHi;
		for( Int before = 0; before < level && !hidden[ level ]; ++before )
			if( !hidden[ before ] && rights[ before ] + air > lefts[ level ] && lefts[ before ] < rights[ level ] + air )
				hidden[ level ] = before != 1 || level != 2;	// MEDIUM against HIGH: the rule below picks
	}
	// a hidden ULTRA leaves HIGH where it is: pushed back toward it, HIGH would land under the thumb
	const Bool thumbHides = hideLo < hideHi;
	if( !( thumbHides && hidden[ 3 ] ) && rights[ 2 ] > lefts[ 3 ] - lookPx( 6.0f ) )
	{
		lefts[ 2 ] -= rights[ 2 ] - ( lefts[ 3 ] - lookPx( 6.0f ) );
		rights[ 2 ] = lefts[ 3 ] - lookPx( 6.0f );
		hidden[ 2 ] = hidden[ 2 ] || ( thumbHides && rights[ 2 ] > hideLo && lefts[ 2 ] < hideHi );
	}
	Int detail = CUSTOMDETAIL;
	if( comboBoxDetail )
		GadgetComboBoxGetSelectedPos( comboBoxDetail, &detail );
	const Int lit = detail >= ULTRADETAIL && detail < CUSTOMDETAIL ? (Int)detailLevel( detail ) : -1;
	const Bool touching = !hidden[ 1 ] && !hidden[ 2 ] && rights[ 1 ] > lefts[ 2 ] - lookPx( 4.0f );
	const Int dropped = touching ? ( lit == 1 ? 2 : 1 ) : -1;
	for( Int level = 0; level < 4; ++level )
		if( level != dropped && !hidden[ level ] )
			lookCaps( TheGameText->fetch( steps[ level ] ), lefts[ level ], y, level == lit ? UIStyle::ACTIVE : UIStyle::MUTED );
}

/// the quality track: its Low, Medium, High and Ultra notches, the thumb on it
static void lookQualityDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = lookWindowRect( window );
	const Bool enabled = window->winGetEnabled();
	GameWindow *thumb = GadgetSliderGetThumb( window );
	const IRegion2D t = thumb ? lookWindowRect( thumb ) : r;
	const Int tw = t.hi.x - t.lo.x;
	Int x0 = r.lo.x + tw / 2, x1 = r.hi.x - tw / 2;
	// the phone's thumb keeps its 48 dp in both directions, as every other slider's, and the notch words
	// stand under the track inside the slider's height, the one under the thumb hidden by it
	const Int thumbH = r.hi.y - r.lo.y;
	const Int middle = ( r.lo.y + r.hi.y ) / 2;
	const Int line = max( 1, lookPx( 2.0f ) );
	Int cx = ( t.lo.x + t.hi.x ) / 2;
	lookTouchTrack( window, r, &x0, &x1, &cx );
	TheDisplay->drawFillRect( x0, middle - line / 2, max( 1, x1 - x0 ), line, UIStyle::FRAME );
	if( enabled )
		UIStyle::litLine( x0, middle - line / 2, max( 1, cx - x0 ), line, UIStyle::EDGE );
	for( Int level = STATIC_GAME_LOD_LOW; level <= STATIC_GAME_LOD_ULTRA; ++level )
	{
		const Int step = TheGraphicsQualityAnchors[ level ];
		const Int nx = x0 + ( x1 - x0 ) * step / ( GRAPHICS_QUALITY_STEPS - 1 );
		TheDisplay->drawFillRect( nx, middle - lookPx( 6.0f ), 1, lookPx( 12.0f ), UIStyle::FRAME );
	}
	if( TouchUI_enabled() )
	{
		const Int half = TouchUI_dp( LOOK_TOUCH_THUMB_W_DP ) / 2;
		lookQualityWords( x0, x1, r.lo.x, r.hi.x, ( middle + r.hi.y ) / 2 + lookPx( 2.0f ), TRUE, cx - half, cx + half );
	}
	lookThumb( cx, middle, thumbH, enabled );
}

static void lookAdvancedDraw( GameWindow *window, WinInstanceData *instData )
{
	UIStyle::menuTab( lookWindowRect( window ), instData->getTextDisplayString(), s_lookAdvanced,
		BitTest( instData->getState(), WIN_STATE_HILITED ) );
}

/// a cross to close or clear by, `half` each way
static void lookCross( Int x, Int middle, Int half, Color color )
{
	TheDisplay->drawLine( x - half, middle - half, x + half, middle + half, 2.0f, color );
	TheDisplay->drawLine( x + half, middle - half, x - half, middle + half, 2.0f, color );
}

/// what a card tells of, by the name it has on its page
static UnicodeString lookNewsName( const LookNews &news )
{
	if( news.section == NULL )
		return lookRowName( *lookFindStem( news.stem ), NULL, 0 );
	AsciiString head;
	head.format( "GUI:OptionsHead%s", news.section );
	return TheGameText->fetch( head );
}

/// a whole card, its key's rect out to the rows' right edge
static IRegion2D lookNewsRect( Int card )
{
	IRegion2D r = lookWindowRect( s_lookNewsCard[ card ] );
	r.hi.x = lookX( LOOK_ROWS_RIGHT );
	return r;
}

static Bool lookNewsHovered( Int card )
{
	const IRegion2D r = lookNewsRect( card );
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	return mouse.x >= r.lo.x && mouse.x < r.hi.x && mouse.y >= r.lo.y && mouse.y < r.hi.y;
}

/// a card: its page's mark, the setting's name over one line, the day it came and what it is
static void lookNewsDraw( GameWindow *window, WinInstanceData *instData )
{
	const Int card = (Int)( std::find( s_lookNewsCard, s_lookNewsCard + LOOK_NEWS_CARDS, window ) - s_lookNewsCard );
	const LookNews &news = *s_lookNews[ card ];
	const IRegion2D r = lookNewsRect( card );
	const Int middle = ( r.lo.y + r.hi.y ) / 2;
	lookFill( r, GameMakeColor( 0, 0, 0, 110 ) );
	lookOutline( r, UIStyle::FRAME );
	if( lookNewsHovered( card ) )
		UIStyle::menuRow( r, UIStyle::ROW_HOVER );

	Int page = -1;
	lookFindStem( news.stem, &page );
	lookIcon( TheLookPageIcons[ page ], lookX( 424 ), middle, 28.0f, UIStyle::INK );

	GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	GameFont *name = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE );
	AsciiString monthKey;
	monthKey.format( "GUI:MonthDay%d", news.month );
	UnicodeString date;
	date.format( TheGameText->fetch( monthKey ).str(), news.day );
	const Int dateRight = lookX( 1100 ), left = lookX( 460 );
	const Int room = dateRight - lookDraw( date, body, dateRight, middle, UIStyle::MUTED, 2 ) - lookPx( 16.0f ) - left;
	lookDraw( UIStyle::fitText( lookNewsName( news ), name, room ), name, left, r.lo.y + lookPx( 29.0f ), UIStyle::INK );
	lookDraw( UIStyle::fitText( lookStemText( "OPTIONNEWS", news.stem ), body, room ), body, left, r.lo.y + lookPx( 60.0f ), UIStyle::MUTED );

	const Color ink = news.isUpdate ? UIStyle::EDGE_LIT : UIStyle::ACTIVE;
	const Int halfHeight = lookPx( 14.0f );
	const IRegion2D badge = { { lookX( 1120 ), middle - halfHeight }, { lookX( 1248 ), middle + halfHeight } };
	lookFill( badge, UIStyle::withAlpha( ink, 50 ) );
	lookOutline( badge, ink );
	lookCaps( TheGameText->fetch( news.isUpdate ? "GUI:OptionsNewsUpdated" : "GUI:OptionsTabNew" ), ( badge.lo.x + badge.hi.x ) / 2, middle, ink, 1 );
}

static void lookNewsCloseDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = lookWindowRect( window );
	const Bool lit = BitTest( instData->getState(), WIN_STATE_HILITED );
	lookFill( r, GameMakeColor( 0, 0, 0, 150 ) );
	lookOutline( r, lit ? UIStyle::EDGE_LIT : UIStyle::FRAME );
	lookCross( ( r.lo.x + r.hi.x ) / 2, ( r.lo.y + r.hi.y ) / 2, lookPx( 5.0f ), UIStyle::INK );
}

/// a chevron centred on x, middle, its point `drop` under the middle, over it for a negative one
static void lookChevron( Int x, Int middle, Int halfWidth, Int drop, Real line, Color color )
{
	TheDisplay->drawLine( x - halfWidth, middle - drop, x, middle + drop, line, color );
	TheDisplay->drawLine( x, middle + drop, x + halfWidth, middle - drop, line, color );
}

/// the keys that walk a search's matches
static void lookStepDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = lookWindowRect( window );
	const Bool hovered = BitTest( instData->getState(), WIN_STATE_HILITED );
	lookFill( r, GameMakeColor( 0, 0, 0, 170 ) );
	lookOutline( r, hovered ? UIStyle::EDGE_LIT : UIStyle::EDGE );
	const Int drop = window == s_lookSearchNext ? lookPx( 3.0f ) : -lookPx( 3.0f );
	lookChevron( ( r.lo.x + r.hi.x ) / 2, ( r.lo.y + r.hi.y ) / 2, lookPx( 6.0f ), drop, 2.0f, UIStyle::INK );
}

/// what stands over the rows and beside them: Hotkeys' keyboard and bar or the pane, and the keys that walk a search
static void lookShowKeys( void )
{
	const Bool rows = !lookOnHotkeys();
	lookFind( "PageHotkeys" )->winHide( rows );
	if( s_lookPane )
		s_lookPane->winHide( !rows );
	if( s_lookAdvancedBtn )
		s_lookAdvancedBtn->winHide( !rows || lookNewsShown() );
	s_lookNewsCloseAll->winHide( !lookNewsShown() );
	GameWindow *const steps[] = { s_lookSearchPrevious, s_lookSearchNext };
	for( Int i = 0; i < ARRAY_SIZE( steps ); ++i )
		if( steps[ i ] )
			steps[ i ]->winHide( !s_lookSearching || s_lookSearchMatches.size() < 2 );
	// the phone's box stands over the rows, the desktop's heads the rail and stays
	if( s_lookSearchBox )
		s_lookSearchBox->winHide( TouchUI_enabled() && !rows );
}

static WindowMsgHandledType lookSearchInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	const Int key = (Int)( mData1 & 0xFF );
	if( msg == GWM_CHAR && s_lookSearching && ( key == KEY_UP || key == KEY_DOWN ) )
	{
		if( BitTest( mData2, KEY_STATE_DOWN ) )
			lookGoToMatch( s_lookSearchAt + ( key == KEY_DOWN ? 1 : -1 ) );
		return MSG_HANDLED;
	}
	if( msg == GWM_LEFT_DOWN && !GadgetTextEntryGetText( window ).isEmpty() )
	{
		const IRegion2D r = lookWindowRect( window );
		const Int mouseX = (Int)( mData1 & 0xFFFF );
		if( mouseX >= r.hi.x - ( r.hi.y - r.lo.y ) )
		{
			lookClearSearch();
			showOptionsPage( s_lookShown );
			TheWindowManager->winSetFocus( window );
			return MSG_HANDLED;
		}
	}
	return s_lookSearchOrigInput ? s_lookSearchOrigInput( window, msg, mData1, mData2 ) : MSG_IGNORED;
}

static void lookSearchDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = lookWindowRect( window );
	if( !TouchUI_enabled() )
	{
		// the box takes in the magnifier left of the entry, whose own box is not drawn
		const Bool lit = BitTest( instData->getState(), WIN_STATE_HILITED ) || TheWindowManager->winGetFocus() == window;
		const IRegion2D box = { { lookX( LOOK_RAIL_LEFT ), r.lo.y }, { r.hi.x, r.hi.y } };
		lookFill( box, GameMakeColor( 0, 0, 0, 150 ) );
		lookOutline( box, lit ? UIStyle::EDGE_LIT : UIStyle::FRAME );
		lookIcon( "ReforgedOptionsIconSearch", ( box.lo.x + r.lo.x ) / 2, ( r.lo.y + r.hi.y ) / 2, 18.0f, lit ? UIStyle::INK : UIStyle::MUTED );
	}
	if( GameWinDrawFunc original = s_lookControlDraws[ window ] )
		original( window, instData );
	const UnicodeString text = GadgetTextEntryGetText( window );
	if( text.isEmpty() )
	{
		GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
		lookDraw( TheGameText->fetch( "GUI:OptionsSearchPlaceholder" ), body,
			r.lo.x + lookPx( TouchUI_enabled() ? 14.0f : 5.0f ), ( r.lo.y + r.hi.y ) / 2, UIStyle::MUTED );
	}
	else
	{
		const Int h = r.hi.y - r.lo.y;
		const Int cx = r.hi.x - h / 2;
		const Int cy = ( r.lo.y + r.hi.y ) / 2;
		const Int d = max( 4, h / 6 );
		lookCross( cx, cy, d, BitTest( instData->getState(), WIN_STATE_HILITED ) ? UIStyle::INK : UIStyle::MUTED );
	}
}

/// the phone's scroll thumb is never shorter than a finger
static const Real LOOK_TOUCH_SCROLL_THUMB_DP = 48.0f;
static Bool s_lookScrollDragging = FALSE;	///< the thumb is held, by a finger or the left button
static Int s_lookScrollGrab = 0;					///< where on the thumb, screen pixels from its top

/// a long page's scroll track on the screen
static IRegion2D lookScrollTrack( void )
{
	return lookRect( LOOK_TRACK_LEFT, lookRowsTop(), LOOK_TRACK_RIGHT, lookRowsBottom() );
}

/// the thumb's top and height on track for a page scrolled scroll of maxScroll
static void lookScrollThumb( const IRegion2D &track, Int scroll, Int maxScroll, Int *top, Int *height )
{
	const Int span = track.hi.y - track.lo.y;
	const Int least = TouchUI_enabled() ? TouchUI_dp( LOOK_TOUCH_SCROLL_THUMB_DP ) : 4;
	*height = min( span, max( least, span * span / max( 1, span + lookPx( (Real)maxScroll ) ) ) );
	*top = track.lo.y + ( span - *height ) * scroll / max( 1, maxScroll );
}

/** A long page's scroll bar: on the desktop a FRAME line with a cyan thumb; on the phone a groove down
	* the bar's middle and a thumb its whole width, edged twice with a grip across it, as a slider's. */
static void lookScrollBarDraw( Int scroll, Int maxScroll )
{
	const IRegion2D track = lookScrollTrack();
	Int top, height;
	lookScrollThumb( track, scroll, maxScroll, &top, &height );
	if( !TouchUI_enabled() )
	{
		lookFill( track, UIStyle::FRAME );
		UIStyle::litLine( track.lo.x, top, track.hi.x - track.lo.x, height, UIStyle::EDGE_LIT );
		return;
	}
	const Int middle = ( track.lo.x + track.hi.x ) / 2;
	const Int groove = max( 2, lookPx( 6.0f ) );
	const IRegion2D line = { middle - groove / 2, track.lo.y, middle - groove / 2 + groove, track.hi.y };
	lookFill( line, UIStyle::FRAME );
	const IRegion2D thumb = { track.lo.x, top, track.hi.x, top + height };
	lookFill( thumb, GameMakeColor( 0, 0, 0, 255 ) );
	lookOutline( thumb, UIStyle::EDGE_LIT );
	const IRegion2D inner = { thumb.lo.x + 1, thumb.lo.y + 1, thumb.hi.x - 1, thumb.hi.y - 1 };
	lookOutline( inner, UIStyle::EDGE_LIT );
	const Int grip = ( thumb.hi.x - thumb.lo.x ) / 3;
	const Int gripMiddle = ( thumb.lo.y + thumb.hi.y ) / 2;
	const Int gripGap = max( 3, lookPx( 8.0f ) );
	for( Int k = -1; k <= 1; ++k )
		TheDisplay->drawFillRect( middle - grip / 2, gripMiddle + k * gripGap - 1, grip, 2, UIStyle::EDGE_LIT );
}

/** A press on the bar takes the thumb where it lands, or brings the thumb's middle under it, and the
	* drag that follows moves the page with it.  TRUE when the message was the bar's. */
static Bool lookScrollBarInput( UnsignedInt msg, WindowMsgData mData1, Int maxScroll, Int *scroll )
{
	const Int x = (Int)( mData1 & 0xFFFF );
	const Int y = (Int)( ( mData1 >> 16 ) & 0xFFFF );
	const IRegion2D track = lookScrollTrack();
	Int top, height;
	lookScrollThumb( track, *scroll, maxScroll, &top, &height );
	if( msg == GWM_LEFT_DOWN )
	{
		s_lookScrollDragging = FALSE;
		const Bool touch = TouchUI_enabled();
		if( x < track.lo.x - lookPx( touch ? 16.0f : 10.0f ) || x > track.hi.x + lookPx( touch ? 8.0f : 4.0f ) )
			return FALSE;
		s_lookScrollGrab = ( y >= top && y < top + height ) ? y - top : height / 2;
		s_lookScrollDragging = TRUE;
	}
	else if( msg == GWM_LEFT_UP )
	{
		const Bool held = s_lookScrollDragging;
		s_lookScrollDragging = FALSE;
		return held;
	}
	else if( msg != GWM_LEFT_DRAG || !s_lookScrollDragging )
		return FALSE;
	const Int travel = max( 1, track.hi.y - track.lo.y - height );
	*scroll = max( 0, min( maxScroll, maxScroll * ( y - s_lookScrollGrab - track.lo.y ) / travel ) );
	return TRUE;
}

/// the page's own figure under its rows: the scroll track
static void lookPageDraw( GameWindow *window, WinInstanceData *instData )
{
	Int page = -1;
	for( Int p = 0; p < OPTIONS_PAGE_COUNT; ++p )
		if( optionsPage[ p ] == window )
			page = p;
	if( page < 0 )
		return;
	if( s_lookSearching )
	{
		if( page != OPTIONS_PAGE_SYSTEM )
			return;
		if( s_lookSearchMatches.empty() )
		{
			const IRegion2D area = lookRect( TouchUI_enabled() ? 424 : LOOK_ROWS_LEFT, LOOK_ROWS_TOP, LOOK_ROWS_RIGHT, LOOK_BODY_BOTTOM );
			lookDraw( TheGameText->fetch( "GUI:OptionsSearchEmpty" ), UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ),
				( area.lo.x + area.hi.x ) / 2, area.lo.y + lookPx( 60.0f ), UIStyle::MUTED, 1 );
			return;
		}
		if( s_lookSearchFlow.maxScroll > 0 )
			lookScrollBarDraw( s_lookSearchScroll, s_lookSearchFlow.maxScroll );
		return;
	}
	LookPage &p = s_lookPage[ page ];

	if( p.flow.maxScroll > 0 )
		lookScrollBarDraw( p.scroll, p.flow.maxScroll );

	// the phone's cue in the band under the rows: two chevrons and how many settings lie past the body,
	// below while any do, else above, as the rooms' "13 SEATS BELOW" reads
	if( TouchUI_enabled() && p.flow.maxScroll > 0 )
	{
		Int above = 0, below = 0, first = -1;
		for( Int i = 0; i < (Int)p.items.size(); ++i )
		{
			const LookItem &item = p.items[ i ];
			if( item.kind == LOOK_HEAD || !lookRowHere( item ) || lookClassicHidesRow( page, item ) )
				continue;
			if( !item.window->winIsHidden() )
			{
				if( first < 0 )
					first = i;
			}
			else if( first < 0 )
				++above;
			else
				++below;
		}
		if( below > 0 || above > 0 )
		{
			const Bool down = below > 0;
			const Int middle = lookY( LOOK_BODY_BOTTOM - TOUCH_CUE / 2 );
			const Int size = lookPx( 14.0f ), line = max( 2, lookPx( 3.0f ) );
			Int x = lookWindowRect( window ).lo.x + lookPx( 16.0f );
			for( Int c = 0; c < 2; ++c, x += size + lookPx( 6.0f ) )
				lookChevron( x + size / 2, middle, size / 2, down ? size / 2 : -( size / 2 ), (Real)line, UIStyle::EDGE_LIT );
			UnicodeString words;
			words.format( TheGameText->fetch( down ? "GUI:OptionsRowsBelow" : "GUI:OptionsRowsAbove" ).str(), down ? below : above );
			lookCaps( words, x + lookPx( 6.0f ), middle, UIStyle::EDGE_LIT );
		}
	}
}

/// the wheel scrolls a page taller than its body, and so does its bar (lookScrollBarInput)
static WindowMsgHandledType lookPageInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	LookPage &p = s_lookPage[ s_lookShown ];
	const Int maxScroll = s_lookSearching ? s_lookSearchFlow.maxScroll : p.flow.maxScroll;
	Int *const scroll = s_lookSearching ? &s_lookSearchScroll : &p.scroll;
	if( maxScroll <= 0 )
		return MSG_IGNORED;
	if( msg == GWM_WHEEL_UP || msg == GWM_WHEEL_DOWN )
		*scroll += msg == GWM_WHEEL_UP ? -LOOK_WHEEL_STEP : LOOK_WHEEL_STEP;
	else if( !lookScrollBarInput( msg, mData1, maxScroll, scroll ) )
		return MSG_IGNORED;
	s_lookSection = -1;
	if( s_lookSearching )
		lookLayoutSearch();
	else
		lookLayoutPage( s_lookShown );
	return MSG_HANDLED;
}

//-------------------------------------------------------------------------------------------------
// the pane
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// The pane's pictures: what a row changes, one frame a value, the value in use framed green.  Every
// frame is a still from the game where one ships, the mapped image OptPreview_<Stem>_<value> (a check's
// 0 or 1, a list's entry, a slider's two ends).  The stills are shots of the game, so they ship vendored
// outside the repository (experiments/proofs/2026-12-18/options-previews/ in the wrapper lists them);
// while one is missing its frame is left out, and with none the pane says what it said before.  The
// rows that place the interface or mark units are drawn here from the game's own rects until their
// stills ship.
//-------------------------------------------------------------------------------------------------
namespace
{
	enum { LOOK_SHOTS_MAX = 4, LOOK_SHOT_GAP = 12, LOOK_SHOT_WORDS = 34 };	///< the last the line under a picture
	const Real LOOK_SWEEP_SECONDS = 5.0f;	///< a before and after's line, across and back

	/// one value's frame
	struct LookShot
	{
		Int value;
		UnicodeString words;
		const Image *image;		///< its still, NULL where the frame is drawn
	};

	/// a screen of w x h shrunk into a box and centred in it
	struct LookMini
	{
		Real s, x, y;
		LookMini( const IRegion2D &box, Real w, Real h )
		{
			const Real bw = (Real)( box.hi.x - box.lo.x ), bh = (Real)( box.hi.y - box.lo.y );
			s = min( bw / max( 1.0f, w ), bh / max( 1.0f, h ) );
			x = (Real)box.lo.x + ( bw - s * w ) * 0.5f;
			y = (Real)box.lo.y + ( bh - s * h ) * 0.5f;
		}
		IRegion2D map( Real l, Real t, Real r, Real b ) const
		{
			IRegion2D out;
			out.lo.x = REAL_TO_INT_FLOOR( x + l * s + 0.5f );
			out.lo.y = REAL_TO_INT_FLOOR( y + t * s + 0.5f );
			out.hi.x = max( out.lo.x + 1, REAL_TO_INT_FLOOR( x + r * s + 0.5f ) );
			out.hi.y = max( out.lo.y + 1, REAL_TO_INT_FLOOR( y + b * s + 0.5f ) );
			return out;
		}
		IRegion2D map( const IRegion2D &r ) const { return map( (Real)r.lo.x, (Real)r.lo.y, (Real)r.hi.x, (Real)r.hi.y ); }
	};

	/// the rows drawn while none of their stills ships (Graphics and Interface only)
	const char *const TheLookDrawnRows[] =
	{
		"HudLayout", "HudWidth", "MinimapSize", "HealthBars", "HealthBarColors", "PlayerColors",
		"Ragdoll", "TerrainRelief", "AllyViews", "IncomeReadout", "MenuTransitionSpeed", "TargetMarkers", "HitFlash",
	};
}

/// what another row shows now, or otherwise when it is not on the screen
static Int lookShownValue( const char *stem, Int otherwise )
{
	LookItem *item = lookFindStem( stem );
	const Int value = item ? lookValueOf( item->control ) : -1;
	return value >= 0 ? value : otherwise;
}

/// the layout the HudLayout box shows now, its entry turned back into the layout
static Int lookShownLayout( void )
{
	const OptionDef *layouts = findOptionDef( "HudLayout" );
	const Int entry = lookShownValue( "HudLayout", -1 );
	return entry >= 0 && layouts != NULL ? optionValueForEntry( *layouts, entry ) : (Int)HUD_LAYOUT_CLASSIC;
}

static void lookMiniWorld( const IRegion2D &r )
{
	lookFill( r, GameMakeColor( 46, 52, 40, 255 ) );
	lookOutline( r, UIStyle::FRAME );
}

static void lookMiniPlate( const IRegion2D &r )
{
	lookFill( r, UIStyle::withAlpha( UIStyle::EDGE, 110 ) );
	lookOutline( r, UIStyle::EDGE );
}

static void lookMiniRadar( const IRegion2D &r )
{
	lookFill( r, GameMakeColor( 18, 56, 36, 255 ) );
	lookOutline( r, UIStyle::EDGE_LIT );
}

/** The interface on rects.screen as a layout places it.  The bottom bar paints its own plates, so those
	* are its painting's boxes at 1920x1080 (hud_command_bar.py's layout()), anchored to the area as the
	* bar is: the radar box left, the centre plate centred, the
	* right box right, all at the rects' scale.  layout is the row's value (Classic keeps no command tabs),
	* minimap Minimap Size's percent, growing the radar up and right from its corner. */
static void lookMiniHud( const LookMini &m, const HudLayoutRects &r, Int layout, Int minimap )
{
	lookMiniWorld( m.map( r.screen ) );
	if( layout == HUD_LAYOUT_GRID )
	{
		// Key Grid's console on today's glass, grown by minimap (KeyGridLayoutForScreen), and the Reforged right box
		KeyGridRects kg;
		KeyGridLayoutForScreen( r.screen.width(), r.screen.height(), r.area, (Real)r.screen.height() / KEY_GRID_DESIGN_H, 0.0f, minimap, &kg );
		lookMiniPlate( m.map( kg.box ) );
		lookMiniPlate( m.map( kg.shelf ) );
		lookMiniPlate( m.map( kg.spine ) );
		lookMiniPlate( m.map( kg.head ) );
		for( Int row = 0; row < 3; ++row )
		{
			IRegion2D back = kg.cells[ row * COMMAND_PLACE_COLUMNS ];
			back.hi = kg.cells[ row * COMMAND_PLACE_COLUMNS + COMMAND_PLACE_COLUMNS - 1 ].hi;
			lookMiniPlate( m.map( back ) );
		}
		for( Int place = 0; place < COMMAND_PLACE_COUNT; ++place )
			lookOutline( m.map( kg.cells[ place ] ), UIStyle::FRAME );
		lookFill( m.map( kg.meter ), UIStyle::EDGE_LIT );
		lookMiniRadar( m.map( kg.glass ) );
		const Real k = r.scale, foot = (Real)r.screen.hi.y, right = (Real)r.area.hi.x;
		lookMiniPlate( m.map( right - ( 1920.0f - 1626.0f ) * k, foot - ( 1080.0f - 863.0f ) * k, right, foot ) );
	}
	else
	{
		const Real k = r.scale, foot = (Real)r.screen.hi.y;
		const Real left = (Real)r.area.lo.x, right = (Real)r.area.hi.x, middle = ( left + right ) * 0.5f;
		auto atLeft = [ & ]( Real l, Real t, Real rr, Real b )
			{ return m.map( left + l * k, foot - ( 1080.0f - t ) * k, left + rr * k, foot - ( 1080.0f - b ) * k ); };
		auto atMiddle = [ & ]( Real l, Real t, Real rr, Real b )
			{ return m.map( middle + ( l - 960.0f ) * k, foot - ( 1080.0f - t ) * k, middle + ( rr - 960.0f ) * k, foot - ( 1080.0f - b ) * k ); };
		auto atRight = [ & ]( Real l, Real t, Real rr, Real b )
			{ return m.map( right - ( 1920.0f - l ) * k, foot - ( 1080.0f - t ) * k, right - ( 1920.0f - rr ) * k, foot - ( 1080.0f - b ) * k ); };
		lookMiniPlate( atLeft( 0, 735, 345, 1080 ) );
		lookMiniPlate( atMiddle( 566, 878, 1384, 1080 ) );
		lookMiniPlate( atRight( 1626, 863, 1920, 1080 ) );
		lookMiniPlate( atRight( 1816, 794, 1920, 863 ) );
		for( Int row = 0; row < 2; ++row )
			for( Int col = 0; col < 7; ++col )
				lookOutline( atMiddle( 600.0f + 88.0f * col, 916.0f + 76.0f * row, 680.0f + 88.0f * col, 984.0f + 76.0f * row ), UIStyle::FRAME );
		if( hudLayoutHasCommandTabs( layout ) )
			for( Int tab = 0; tab < 3; ++tab )
				lookOutline( atMiddle( 600.0f + 84.0f * tab, 852, 680.0f + 84.0f * tab, 878 ), UIStyle::EDGE_LIT );
		// the radar's glass, 322x232 at 100, grown from its bottom left corner and stopped at the centre plate
		const Real grow = (Real)max( 100, min( minimap, 200 ) ) / 100.0f;
		lookMiniRadar( atLeft( 5, 1064.0f - 232.0f * grow, min( 5.0f + 322.0f * grow, 560.0f ), 1064 ) );
	}
	// a narrower interface area: its two edges down the screen
	if( r.area.lo.x > r.screen.lo.x || r.area.hi.x < r.screen.hi.x )
	{
		const IRegion2D a = m.map( r.area );
		TheDisplay->drawFillRect( a.lo.x, a.lo.y, 1, a.hi.y - a.lo.y, UIStyle::MUTED );
		TheDisplay->drawFillRect( a.hi.x - 1, a.lo.y, 1, a.hi.y - a.lo.y, UIStyle::MUTED );
	}
}

/** A few units on the ground: yours, an ally's and two enemies', some hurt, two selected, one under
	* the pointer.  bars is Health Bars' value (-1 draws none), barColors Health Bar Colors', colors
	* Player Colors' (PlayerColorScheme.h: the lobby's own, you blue and allies green and foes red, a
	* hue per team). */
static void lookMiniUnits( const IRegion2D &box, Int bars, Int barColors, Int colors )
{
	struct Unit { Real x, y; Int owner; Real health; Bool selected, pointed; };
	static const Unit units[] =
	{
		{ 0.16f, 0.42f, 0, 1.0f, TRUE, FALSE },
		{ 0.28f, 0.66f, 0, 0.45f, TRUE, FALSE },
		{ 0.40f, 0.34f, 1, 0.8f, FALSE, FALSE },
		{ 0.64f, 0.40f, 2, 1.0f, FALSE, TRUE },
		{ 0.80f, 0.62f, 2, 0.3f, FALSE, FALSE },
		{ 0.58f, 0.74f, 3, 1.0f, FALSE, FALSE },
	};
	const Color original[ 4 ] = { GameMakeColor( 240, 150, 30, 255 ), GameMakeColor( 230, 220, 60, 255 ), GameMakeColor( 60, 190, 70, 255 ), GameMakeColor( 160, 80, 220, 255 ) };
	const Color relation[ 4 ] = { GameMakeColor( 60, 110, 250, 255 ), GameMakeColor( 60, 200, 70, 255 ), GameMakeColor( 220, 40, 40, 255 ), GameMakeColor( 220, 40, 40, 255 ) };
	const Color team[ 4 ] = { GameMakeColor( 80, 140, 255, 255 ), GameMakeColor( 40, 80, 190, 255 ), GameMakeColor( 235, 70, 55, 255 ), GameMakeColor( 160, 30, 30, 255 ) };
	const Color *owner = colors == 1 ? relation : colors == 2 ? team : original;

	lookMiniWorld( box );
	const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
	const Int size = max( 6, h / 9 );
	for( Int i = 0; i < ARRAY_SIZE( units ); ++i )
	{
		const Unit &u = units[ i ];
		const Int cx = box.lo.x + REAL_TO_INT_FLOOR( u.x * w ), cy = box.lo.y + REAL_TO_INT_FLOOR( u.y * h );
		IRegion2D body;
		body.lo.x = cx - size / 2;
		body.lo.y = cy - size / 2;
		body.hi.x = body.lo.x + size;
		body.hi.y = body.lo.y + size;
		lookFill( body, owner[ u.owner ] );
		lookOutline( body, GameMakeColor( 0, 0, 0, 220 ) );
		if( u.selected )
		{
			IRegion2D ring = body;
			ring.lo.x -= 4;
			ring.lo.y -= 4;
			ring.hi.x += 4;
			ring.hi.y += 4;
			lookOutline( ring, UIStyle::INK );
		}
		if( u.pointed )
		{
			const Int px = body.hi.x + 2, py = body.hi.y + 2, len = max( 6, size );
			TheDisplay->drawLine( px, py, px, py + len, 1.0f, UIStyle::INK );
			TheDisplay->drawLine( px, py, px + len * 2 / 3, py + len * 2 / 3, 1.0f, UIStyle::INK );
			TheDisplay->drawLine( px, py + len, px + len * 2 / 3, py + len * 2 / 3, 1.0f, UIStyle::INK );
		}
		// Always, Smart (hurt, selected or pointed at), Selection Only, Never
		const Bool barShown = bars == 0 || ( bars == 1 && ( u.health < 1.0f || u.selected || u.pointed ) ) || ( bars == 2 && u.selected );
		if( !barShown )
			continue;
		IRegion2D bar;
		bar.lo.x = body.lo.x - 3;
		bar.hi.x = body.hi.x + 3;
		bar.hi.y = body.lo.y - ( u.selected ? 6 : 3 );
		bar.lo.y = bar.hi.y - max( 3, size / 4 );
		lookFill( bar, GameMakeColor( 0, 0, 0, 230 ) );
		IRegion2D fill = bar;
		fill.hi.x = fill.lo.x + max( 1, REAL_TO_INT_FLOOR( u.health * ( bar.hi.x - bar.lo.x ) + 0.5f ) );
		const Color byHealth = GameMakeColor( REAL_TO_INT_FLOOR( 255.0f * min( 1.0f, 2.0f * ( 1.0f - u.health ) ) ),
			REAL_TO_INT_FLOOR( 255.0f * min( 1.0f, 2.0f * u.health ) ), 0, 255 );
		lookFill( fill, barColors == 1 ? owner[ u.owner ] : byHealth );
	}
}

/** A 4:3 picture on a 16:9 monitor: stretched over it, or kept in shape between black bars.  The
	* square in the picture shows the shape. */
static void lookMiniScaling( const IRegion2D &box, Int keepShape )
{
	lookFill( box, GameMakeColor( 0, 0, 0, 255 ) );
	IRegion2D picture = box;
	if( keepShape )
	{
		const LookMini m( box, 4.0f, 3.0f );
		picture = m.map( 0, 0, 4, 3 );
	}
	lookMiniWorld( picture );
	const Real sx = (Real)( picture.hi.x - picture.lo.x ) / 4.0f, sy = (Real)( picture.hi.y - picture.lo.y ) / 3.0f;
	IRegion2D square;
	square.lo.x = picture.lo.x + REAL_TO_INT_FLOOR( 1.5f * sx );
	square.hi.x = picture.lo.x + REAL_TO_INT_FLOOR( 2.5f * sx );
	square.lo.y = picture.lo.y + REAL_TO_INT_FLOOR( 1.0f * sy );
	square.hi.y = picture.lo.y + REAL_TO_INT_FLOOR( 2.0f * sy );
	lookMiniPlate( square );
}

/// a drawn row's value in its box
static void lookDrawRowValue( const AsciiString &stem, Int value, const IRegion2D &box )
{
	HudLayoutRects r;
	if( stem == "HudLayout" )
	{
		HudLayoutForScreen( 1920, 1080, HUD_WIDTH_FULL, &r );
		lookMiniHud( LookMini( box, 1920.0f, 1080.0f ), r, value, 100 );
	}
	else if( stem == "HudWidth" )
	{
		// a 32:9 screen, where every choice parts from the others
		HudLayoutForScreen( 5120, 1440, value, &r );
		lookFill( box, GameMakeColor( 0, 0, 0, 200 ) );
		lookMiniHud( LookMini( box, 5120.0f, 1440.0f ), r, lookShownLayout(), 100 );
	}
	else if( stem == "MinimapSize" )
	{
		HudLayoutForScreen( 1920, 1080, HUD_WIDTH_FULL, &r );
		lookMiniHud( LookMini( box, 1920.0f, 1080.0f ), r, lookShownLayout(), value );
	}
	else if( stem == "HealthBars" )
		lookMiniUnits( box, value, lookShownValue( "HealthBarColors", 0 ), lookShownValue( "PlayerColors", 0 ) );
	else if( stem == "HealthBarColors" )
		lookMiniUnits( box, 0, value, lookShownValue( "PlayerColors", 0 ) );
	else if( stem == "PlayerColors" )
		lookMiniUnits( box, -1, 0, value );
	else if( stem == "TerrainRelief" )
	{
		lookMiniWorld( box );
		const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
		for( Int r = 0; r < 5; ++r )
		{
			const Int y0 = box.lo.y + ( r + 1 ) * h / 6;
			const Int lift = value ? ( ( r % 2 ) ? 8 : -6 ) : 0;
			TheDisplay->drawLine( box.lo.x + w / 8, y0, box.lo.x + w / 2, y0 - lift, 2.0f,
				value ? GameMakeColor( 165, 148, 108, 220 ) : GameMakeColor( 95, 98, 86, 170 ) );
			TheDisplay->drawLine( box.lo.x + w / 2, y0 - lift, box.hi.x - w / 8, y0, 2.0f,
				value ? GameMakeColor( 48, 44, 34, 220 ) : GameMakeColor( 95, 98, 86, 170 ) );
		}
	}
	else if( stem == "Ragdoll" )
	{
		lookMiniWorld( box );
		const Int cx = ( box.lo.x + box.hi.x ) / 2, cy = ( box.lo.y + box.hi.y ) / 2;
		const Int u = max( 8, ( box.hi.y - box.lo.y ) / 5 );
		const Color ink = GameMakeColor( 220, 228, 238, 235 );
		if( value == 0 )
		{
			TheDisplay->drawLine( cx - u, cy + u / 2, cx + u, cy + u / 2, 2.0f, ink );
			IRegion2D head = { cx + u, cy + u / 2 - 4, cx + u + 7, cy + u / 2 + 3 };
			lookFill( head, ink );
		}
		else
		{
			TheDisplay->drawLine( cx - u, cy - u / 2, cx, cy, 2.0f, ink );
			TheDisplay->drawLine( cx, cy, cx + u, cy - u / 3, 2.0f, ink );
			TheDisplay->drawLine( cx, cy, cx - u / 2, cy + u, 2.0f, ink );
			TheDisplay->drawLine( cx, cy, cx + u / 2, cy + u, 2.0f, ink );
			IRegion2D head = { cx - u - 6, cy - u / 2 - 6, cx - u + 1, cy - u / 2 + 1 };
			lookFill( head, UIStyle::EDGE_LIT );
		}
	}
	else if( stem == "AllyViews" )
	{
		lookFill( box, GameMakeColor( 16, 36, 22, 240 ) );
		lookOutline( box, UIStyle::FRAME );
		const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
		IRegion2D own = { box.lo.x + w / 8, box.lo.y + h / 2, box.lo.x + w / 8 + w / 4, box.lo.y + h / 2 + h / 4 };
		lookOutline( own, UIStyle::INK );
		if( value )
		{
			IRegion2D ally = { box.lo.x + w / 2, box.lo.y + h / 5, box.lo.x + w / 2 + w / 4, box.lo.y + h / 5 + h / 4 };
			lookOutline( ally, UIStyle::EDGE_LIT );
			const Int px = ally.lo.x + ( ally.hi.x - ally.lo.x ) / 2, py = ally.lo.y + ( ally.hi.y - ally.lo.y ) / 2;
			TheDisplay->drawLine( px, py, px + 7, py + 7, 2.0f, UIStyle::EDGE_LIT );
		}
	}
	else if( stem == "IncomeReadout" )
	{
		lookMiniWorld( box );
		const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
		IRegion2D bar = { box.lo.x + w / 6, box.lo.y + h / 3, box.hi.x - w / 6, box.hi.y - h / 3 };
		lookFill( bar, GameMakeColor( 14, 20, 28, 235 ) );
		lookOutline( bar, UIStyle::FRAME );
		GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
		UnicodeString money( u"$5000" );
		if( value == 1 )
			money.set( u"$5000  +120/m" );
		else if( value >= 2 )
			money.set( u"$5000  +2/s" );
		lookDraw( money, hint, ( bar.lo.x + bar.hi.x ) / 2, ( bar.lo.y + bar.hi.y ) / 2, value ? UIStyle::ACTIVE : UIStyle::INK, 1 );
	}
	else if( stem == "MenuTransitionSpeed" )
	{
		lookFill( box, GameMakeColor( 12, 16, 22, 235 ) );
		const Int w = box.hi.x - box.lo.x, h = box.hi.y - box.lo.y;
		const Real seconds = (Real)std::chrono::duration< double >( std::chrono::steady_clock::now().time_since_epoch() ).count();
		const Real speed = max( 0.25f, (Real)value / 100.0f );
		const Real phase = fmodf( seconds * speed * 0.6f, 1.0f );
		const Int fillW = max( 4, REAL_TO_INT_FLOOR( phase * (Real)( w - 24 ) ) );
		IRegion2D track = { box.lo.x + 12, box.lo.y + h / 2 - 6, box.hi.x - 12, box.lo.y + h / 2 + 6 };
		lookFill( track, UIStyle::FRAME );
		IRegion2D bar = { track.lo.x, track.lo.y, track.lo.x + fillW, track.hi.y };
		lookFill( bar, UIStyle::EDGE_LIT );
	}
	else if( stem == "TargetMarkers" )
	{
		lookMiniWorld( box );
		const Int cx = ( box.lo.x + box.hi.x ) / 2, cy = ( box.lo.y + box.hi.y ) / 2;
		const Int rad = max( 12, ( box.hi.y - box.lo.y ) / 4 );
		if( value == 0 )
		{
			IRegion2D outer = { cx - rad, cy - rad, cx + rad, cy + rad };
			IRegion2D inner = { cx - rad / 2, cy - rad / 2, cx + rad / 2, cy + rad / 2 };
			lookOutline( outer, UIStyle::EDGE_LIT );
			lookOutline( inner, UIStyle::ACTIVE );
		}
		else
		{
			TheDisplay->drawLine( cx - rad, cy, cx + rad, cy, 2.0f, GameMakeColor( 240, 80, 60, 240 ) );
			TheDisplay->drawLine( cx, cy - rad, cx, cy + rad, 2.0f, GameMakeColor( 240, 80, 60, 240 ) );
		}
	}
	else if( stem == "HitFlash" )
	{
		lookMiniWorld( box );
		const Int cx = ( box.lo.x + box.hi.x ) / 2, cy = ( box.lo.y + box.hi.y ) / 2;
		const Int s = max( 14, ( box.hi.y - box.lo.y ) / 3 );
		IRegion2D unit = { cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2 };
		lookFill( unit, value ? GameMakeColor( 255, 248, 220, 255 ) : GameMakeColor( 70, 120, 210, 255 ) );
		lookOutline( unit, value ? UIStyle::EDGE_LIT : GameMakeColor( 0, 0, 0, 220 ) );
	}
}

/// gather before/after preview shots for a row (or Look); returns TRUE when at least one preview exists
static Bool lookCollectShots( const AsciiString &stem, const LookItem *item, std::vector< LookShot > &shotsOut, Int &pickedOut )
{
	shotsOut.clear();
	pickedOut = -1;
	Bool drawn = FALSE;
	for( Int i = 0; i < ARRAY_SIZE( TheLookDrawnRows ); ++i )
		if( stem == TheLookDrawnRows[ i ] )
			drawn = TRUE;

	std::vector< LookShot > values;
	Int picked = -1;
	GameWindow *control = item ? item->control : NULL;
	LookShot shot;
	shot.image = NULL;
	if( s_lookRail == 1 )
	{
		picked = lookClassicPicked() ? 0 : 1;
		shot.value = 0;
		shot.words = TheGameText->fetch( "GUI:OptionsLookClassic" );
		values.push_back( shot );
		shot.value = 1;
		shot.words = TheGameText->fetch( "GUI:OptionsLookReforged" );
		values.push_back( shot );
	}
	else if( control && BitTest( control->winGetStyle(), GWS_CHECK_BOX ) )
	{
		picked = lookValueOf( control );
		for( Int v = 0; v < 2; ++v )
		{
			shot.value = v;
			shot.words = TheGameText->fetch( v ? "GUI:OptionsValueOn" : "GUI:OptionsValueOff" );
			values.push_back( shot );
		}
	}
	else if( control && BitTest( control->winGetStyle(), GWS_COMBO_BOX ) )
	{
		picked = lookValueOf( control );
		GameWindow *list = GadgetComboBoxGetListBox( control );
		const Int count = list ? GadgetListBoxGetNumEntries( list ) : 0;
		const OptionDef *levels = stem == "Smoke" || stem == "HudLayout" ? findOptionDef( stem.str() ) : NULL;
		if( levels )
			picked = optionValueForEntry( *levels, picked );
		for( Int e = 0; e < count; ++e )
		{
			shot.value = levels ? optionValueForEntry( *levels, e ) : e;
			shot.words = lookEntryText( control, e );
			values.push_back( shot );
		}
	}
	else if( control && BitTest( control->winGetStyle(), GWS_HORZ_SLIDER | GWS_VERT_SLIDER ) )
	{
		Int lo = 0, hi = 100;
		GadgetSliderGetMinMax( control, &lo, &hi );
		picked = GadgetSliderGetPosition( control );
		const Int ends[ 3 ] = { lo, picked, hi };
		for( Int e = 0; e < 3; ++e )
		{
			if( e == 1 && ( !drawn || picked <= lo || picked >= hi ) )
				continue;
			shot.value = ends[ e ];
			if( drawn )
				shot.words.format( u"%d%%", ends[ e ] );
			else
				shot.words = TheGameText->fetch( e == 0 ? "GUI:OptionsQualityStep0" : "GUI:OptionsQualityStep2" );
			values.push_back( shot );
		}
	}

	Int stills = 0;
	for( Int v = 0; v < (Int)values.size(); ++v )
	{
		AsciiString name;
		name.format( "OptPreview_%s_%d", stem.str(), values[ v ].value );
		values[ v ].image = TheMappedImageCollection ? TheMappedImageCollection->findImageByName( name ) : NULL;
		if( values[ v ].image == NULL && TouchUI_enabled() && TheMappedImageCollection && control && v == (Int)values.size() - 1
			&& BitTest( control->winGetStyle(), GWS_HORZ_SLIDER | GWS_VERT_SLIDER ) )
			if( const GraphicsQualityRow *row = findGraphicsQualityRow( lookShortName( control ).str() ) )
			{
				name.format( "OptPreview_%s_%d", stem.str(), row->values[ GRAPHICS_QUALITY_STEPS - 1 ] );
				values[ v ].image = TheMappedImageCollection->findImageByName( name );
			}
		if( values[ v ].image )
			++stills;
	}
	for( Int v = 0; v < (Int)values.size() && (Int)shotsOut.size() < LOOK_SHOTS_MAX; ++v )
		if( values[ v ].image || ( drawn && stills == 0 ) )
			shotsOut.push_back( values[ v ] );
	pickedOut = picked;
	return !shotsOut.empty();
}

/// one picture in its box, its still or the row drawn, lit green where it is the value in use
static void lookShotDraw( const AsciiString &stem, const LookShot &shot, const IRegion2D &box, Bool inUse )
{
	if( shot.image )
		TheDisplay->drawImage( shot.image, box.lo.x, box.lo.y, box.hi.x, box.hi.y );
	else
		lookDrawRowValue( stem, shot.value, box );
	if( inUse )
		UIStyle::litEdge( box, UIStyle::ACTIVE );
	else
		lookOutline( box, UIStyle::FRAME );
}

/// the board height the phone's popover gives its pictures
static Int lookShotsHeight( const std::vector< LookShot > &shots )
{
	const Int innerPx = lookSpan( LOOK_PANE_INNER_LEFT, LOOK_PANE_INNER_RIGHT );
	if( shots.size() == 2 && shots[ 0 ].image && shots[ 1 ].image )
		return lookBoardLength( innerPx * 9 / 16 ) + 36;
	GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
	const Int shotWPx = shots.size() == 1 ? innerPx : ( innerPx - lookPx( (Real)LOOK_SHOT_GAP ) ) / 2;
	const Int shotPitch = lookBoardLength( shotWPx * 9 / 16 ) + ( hint ? lookBoardLength( hint->height ) : 26 ) + 18;
	return ( ( (Int)shots.size() + 1 ) / 2 ) * shotPitch + 4;
}

/// the phone's pictures from board y: two as a before and an after under a line that sweeps between them
static void lookDrawShots( const AsciiString &stem, const std::vector< LookShot > &shots, Int picked, Int y )
{
	GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
	const Int innerPx = lookSpan( LOOK_PANE_INNER_LEFT, LOOK_PANE_INNER_RIGHT );
	if( shots.size() == 2 && shots[ 0 ].image && shots[ 1 ].image )
	{
		const Int height = lookBoardLength( innerPx * 9 / 16 );
		IRegion2D box = lookRect( LOOK_PANE_INNER_LEFT, y, LOOK_PANE_INNER_RIGHT, y + height );
		box.hi.y = box.lo.y + innerPx * 9 / 16;
		const Real seconds = (Real)std::chrono::duration< double >( std::chrono::steady_clock::now().time_since_epoch() ).count();
		const Real at = 0.5f + 0.42f * sinf( seconds * 6.2831853f / LOOK_SWEEP_SECONDS );
		const Int split = box.lo.x + REAL_TO_INT_FLOOR( at * ( box.hi.x - box.lo.x ) );
		TheDisplay->drawImage( shots[ 0 ].image, box.lo.x, box.lo.y, box.hi.x, box.hi.y );
		IRegion2D right = box;
		right.lo.x = split;
		TheDisplay->setClipRegion( &right );
		TheDisplay->drawImage( shots[ 1 ].image, box.lo.x, box.lo.y, box.hi.x, box.hi.y );
		TheDisplay->enableClipping( FALSE );
		UIStyle::litLine( split, box.lo.y, 1, box.hi.y - box.lo.y, UIStyle::EDGE_LIT );
		lookOutline( box, UIStyle::FRAME );
		const Int half = innerPx / 2 - lookPx( 8.0f );
		const Int middle = lookY( y + height + 16 );
		for( Int i = 0; i < 2; ++i )
			lookDraw( UIStyle::fitText( shots[ i ].words, hint, half ), hint, i ? box.hi.x : box.lo.x, middle,
				shots[ i ].value == picked ? UIStyle::ACTIVE : UIStyle::INK, i ? 2 : 0 );
		return;
	}

	const Int gapPx = lookPx( (Real)LOOK_SHOT_GAP );
	const Int shotWPx = shots.size() == 1 ? innerPx : ( innerPx - gapPx ) / 2;
	const Int shotH = lookBoardLength( shotWPx * 9 / 16 );
	const Int hintH = hint ? lookBoardLength( hint->height ) : 26;
	for( Int i = 0; i < (Int)shots.size(); ++i )
	{
		const Int top = y + ( i / 2 ) * ( shotH + hintH + 18 );
		IRegion2D box;
		box.lo.x = lookX( LOOK_PANE_INNER_LEFT ) + ( i % 2 ) * ( shotWPx + gapPx );
		box.lo.y = lookY( top );
		box.hi.x = box.lo.x + shotWPx;
		box.hi.y = box.lo.y + shotWPx * 9 / 16;
		lookShotDraw( stem, shots[ i ], box, shots[ i ].value == picked );
		lookDraw( UIStyle::fitText( shots[ i ].words, hint, shotWPx ), hint, box.lo.x, lookY( top + shotH + hintH / 2 + 6 ),
			shots[ i ].value == picked ? UIStyle::ACTIVE : UIStyle::INK );
	}
}

/** The desktop's pictures from board y, returning the board y under them: one or two whole, one under the
	* other; more as the value in use whole over all of them in pairs.  `tight`, the pairs alone, for a row whose
	* words need the room. */
static Int lookStillsDraw( const AsciiString &stem, const std::vector< LookShot > &shots, Int picked, Int y, Bool tight, Bool measured )
{
	const Int whole = LOOK_PANE_INNER_RIGHT - LOOK_PANE_INNER_LEFT, half = ( whole - LOOK_SHOT_GAP ) / 2;
	const Bool stacked = shots.size() <= 2 && !tight;
	if( !stacked && !tight )
	{
		size_t inUse = 0;
		for( size_t i = 0; i < shots.size(); ++i )
			if( shots[ i ].value == picked )
				inUse = i;
		if( !measured )
			lookShotDraw( stem, shots[ inUse ], lookRect( LOOK_PANE_INNER_LEFT, y, LOOK_PANE_INNER_RIGHT, y + whole * 9 / 16 ), FALSE );
		y += whole * 9 / 16 + LOOK_SHOT_GAP + 4;
	}
	const Int across = stacked ? 1 : 2, width = stacked ? whole : half, height = width * 9 / 16;
	GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
	for( Int i = 0; i < (Int)shots.size() && !measured; ++i )
	{
		const Int left = LOOK_PANE_INNER_LEFT + ( i % across ) * ( width + LOOK_SHOT_GAP ), top = y + ( i / across ) * ( height + LOOK_SHOT_WORDS );
		const Bool inUse = shots[ i ].value == picked;
		lookShotDraw( stem, shots[ i ], lookRect( left, top, left + width, top + height ), inUse );
		lookDraw( UIStyle::fitText( shots[ i ].words, hint, lookPx( (Real)width ) ), hint, lookX( left ), lookY( top + height + LOOK_SHOT_WORDS / 2 ),
			inUse ? UIStyle::ACTIVE : UIStyle::INK );
	}
	return y + ( ( (Int)shots.size() + across - 1 ) / across ) * ( height + LOOK_SHOT_WORDS );
}

/** The desktop's pane, from the body's top down as far as it has something to say: the name of the setting,
	* what each of its values looks like, then its words.  It keeps the last row pointed at, so the mouse can
	* leave it; a line ties it to the row while the pointer is there. */
static void lookExplainDraw( void )
{
	const LookItem *item = s_lookRail == 0 ? lookItem( s_lookExplained.page, s_lookExplained.index ) : NULL;
	if( s_lookRail == 0 && item == NULL )
		return;
	const LookNews *news = item && lookNewsShown() ? s_lookNews[ s_lookNewsAt ] : NULL;
	const AsciiString stem = news && news->section ? AsciiString( news->section ) : item ? item->stem : AsciiString( s_lookRail == 1 ? "Look" : "Quality" );
	const UnicodeString label = news ? lookNewsName( *news ) : item ? lookRowName( *item, NULL, 0 )
		: TheGameText->fetch( s_lookRail == 1 ? "GUI:OptionsLookName" : "GUI:OptionsQualityName" );
	const UnicodeString tip = item && item->kind == LOOK_COMMAND ? OptionsHotkeysSays( lookCommandOf( *item ) ) : lookStemText( "OPTIONTIP", stem );
	std::vector< LookShot > shots;
	Int picked = -1;
	lookCollectShots( stem, item, shots, picked );
	if( shots.empty() && tip.isEmpty() )
		return;

	if( s_lookTipWords == NULL )
		s_lookTipWords = TheDisplayStringManager->newDisplayString();
	s_lookTipWords->setFont( UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ) );
	s_lookTipWords->setWordWrap( lookSpan( LOOK_PANE_INNER_LEFT, LOOK_PANE_INNER_RIGHT ) );
	s_lookTipWords->setText( tip );
	Int tipWidth = 0, tipHeight = 0;
	if( !tip.isEmpty() )
		s_lookTipWords->getSize( &tipWidth, &tipHeight );

	const Int air = 14, picturesTop = LOOK_BODY_TOP + 52;
	const Int wordsHeight = tip.isEmpty() ? 0 : lookBoardLength( tipHeight ) + air;
	const Bool tight = lookStillsDraw( stem, shots, picked, picturesTop, FALSE, TRUE ) + wordsHeight > LOOK_BODY_BOTTOM;
	const Int wordsTop = lookStillsDraw( stem, shots, picked, picturesTop, tight, TRUE );
	const IRegion2D pane = lookRect( LOOK_PANE_LEFT, LOOK_BODY_TOP, LOOK_PANE_RIGHT, wordsTop + wordsHeight );
	if( news ? lookNewsHovered( s_lookNewsAt ) : item && lookIsHover( item ) )
	{
		const IRegion2D row = news ? lookNewsRect( s_lookNewsAt ) : lookWindowRect( item->window );
		const Int middle = ( row.lo.y + row.hi.y ) / 2, from = item->kind == LOOK_FADER ? lookX( LOOK_ROWS_RIGHT ) : row.hi.x;
		if( middle < pane.hi.y )
			UIStyle::litLine( from, middle, max( 1, pane.lo.x - from ), 1, UIStyle::EDGE_LIT );
	}
	lookFill( pane, GameMakeColor( 8, 12, 18, 232 ) );
	lookOutline( pane, UIStyle::EDGE );
	GameFont *title = UIStyle::menuFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE );
	lookDraw( UIStyle::fitText( label, title, lookSpan( LOOK_PANE_INNER_LEFT, LOOK_PANE_INNER_RIGHT ) ), title, lookX( LOOK_PANE_INNER_LEFT ), lookY( LOOK_BODY_TOP + 28 ), UIStyle::INK );
	lookStillsDraw( stem, shots, picked, picturesTop, tight, FALSE );
	s_lookTipWords->draw( lookX( LOOK_PANE_INNER_LEFT ), lookY( wordsTop ), UIStyle::INK, GameMakeColor( 0, 0, 0, 180 ) );
}

/// the phone's popover beside the row under the finger: drawn only for Look, Graphics and Interface rows
static void lookPopoverDraw( void )
{
	const Int activePage = s_lookSearching && s_lookHoverPage >= 0 ? s_lookHoverPage : s_lookShown;
	if( s_lookRail != 1 && activePage != OPTIONS_PAGE_GRAPHICS && activePage != OPTIONS_PAGE_INTERFACE )
		return;
	LookItem *item = s_lookRail == 0 ? lookItem( activePage, s_lookHover ) : NULL;
	AsciiString stem;
	UnicodeString label;
	Int anchorY = ( LOOK_BODY_TOP + LOOK_BODY_BOTTOM ) / 2;
	Int connectFromX = -1;
	Int connectY = -1;
	if( s_lookRail == 1 )
	{
		stem = "Look";
		label = TheGameText->fetch( "GUI:OptionsLookName" );
		anchorY = 820;
	}
	else if( item )
	{
		stem = item->stem;
		label = lookRowName( *item, NULL, 0 );
		const IRegion2D row = lookWindowRect( item->window );
		connectY = ( row.lo.y + row.hi.y ) / 2;
		anchorY = lookBoardOf( connectY, TRUE );
		connectFromX = item->kind == LOOK_FADER ? max( row.hi.x, lookX( LOOK_ROWS_RIGHT ) ) : row.hi.x;
	}
	if( stem.isEmpty() || stem == "MinimapSize" )
		return;

	std::vector< LookShot > shots;
	Int picked = -1;
	const Bool hasShots = lookCollectShots( stem, item, shots, picked );
	const UnicodeString tipText = lookStemText( "OPTIONTIP", stem );
	if( !hasShots && tipText.isEmpty() )
		return;

	GameFont *title = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE );
	const Int innerW = lookSpan( LOOK_PANE_INNER_LEFT, LOOK_PANE_INNER_RIGHT );
	const Int titleH = max( 36, lookBoardLength( title ? title->height : 0 ) + 12 );
	if( !hasShots )
	{
		// Text-only description popover for options without preview stills (e.g. Squad Builds, #347).
		GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, FALSE );
		DisplayString *ds = TheDisplayStringManager->newDisplayString();
		if( ds == NULL )
			return;
		ds->setFont( body );
		ds->setWordWrap( innerW );
		ds->setText( tipText );
		Int textW = 0, textH = 0;
		ds->getSize( &textW, &textH );
		const Int bodyBoardH = max( 44, lookBoardLength( textH ) + 16 );
		const Int popH = 14 + titleH + 8 + bodyBoardH + 10;
		Int popTop = anchorY - popH / 2;
		popTop = max( LOOK_BODY_TOP, min( LOOK_BODY_BOTTOM - popH, popTop ) );
		const IRegion2D pop = lookRect( LOOK_PANE_LEFT, popTop, LOOK_PANE_RIGHT, popTop + popH );
		if( connectFromX >= 0 && connectY >= pop.lo.y && connectY <= pop.hi.y )
			UIStyle::litLine( connectFromX, connectY, max( 1, pop.lo.x - connectFromX ), 1, UIStyle::EDGE_LIT );
		lookFill( pop, GameMakeColor( 8, 12, 18, 232 ) );
		lookOutline( pop, UIStyle::EDGE );
		lookDraw( UIStyle::fitText( label, title, innerW ), title, lookX( LOOK_PANE_INNER_LEFT ), lookY( popTop + 14 + titleH / 2 ), UIStyle::INK );
		ds->draw( lookX( LOOK_PANE_INNER_LEFT ), lookY( popTop + 14 + titleH + 8 ), UIStyle::INK, GameMakeColor( 0, 0, 0, 180 ) );
		TheDisplayStringManager->freeDisplayString( ds );
		return;
	}
	const Int contentH = lookShotsHeight( shots );
	const Int popH = 14 + titleH + 8 + contentH + 10;
	Int popTop = anchorY - popH / 2;
	popTop = max( LOOK_BODY_TOP, min( LOOK_BODY_BOTTOM - popH, popTop ) );
	const IRegion2D pop = lookRect( LOOK_PANE_LEFT, popTop, LOOK_PANE_RIGHT, popTop + popH );

	if( connectFromX >= 0 && connectY >= pop.lo.y && connectY <= pop.hi.y )
		UIStyle::litLine( connectFromX, connectY, max( 1, pop.lo.x - connectFromX ), 1, UIStyle::EDGE_LIT );
	lookFill( pop, GameMakeColor( 8, 12, 18, 232 ) );
	lookOutline( pop, UIStyle::EDGE );
	lookDraw( UIStyle::fitText( label, title, innerW ), title, lookX( LOOK_PANE_INNER_LEFT ), lookY( popTop + 14 + titleH / 2 ), UIStyle::INK );
	lookDrawShots( stem, shots, picked, popTop + 14 + titleH + 8 );
}

static void lookPaneDraw( GameWindow *window, WinInstanceData *instData )
{
	if( TouchUI_enabled() )
		lookPopoverDraw();
	else
		lookExplainDraw();
}

/** What stands over the desktop's rows: the page's name beside its icon, or the words searched for and
	* which of their matches the keys stand on. */
static void lookHeadingDraw( void )
{
	GameFont *font = UIStyle::menuFont( UIStyle::MENU_TEXT_BOX_TITLE, TRUE );
	const Int middle = lookY( LOOK_HEADING_MIDDLE );
	const Int x = lookX( LOOK_ROWS_LEFT + 40 );
	Int right = lookX( LOOK_COUNT_RIGHT );
	UnicodeString words = lookPageName( s_lookShown );
	if( s_lookSearching )
	{
		UnicodeString query = s_lookSearchText;
		query.trim();
		words.format( u"\"%s\"", query.str() );
		if( !s_lookSearchMatches.empty() )
		{
			UnicodeString count;
			count.format( TheGameText->fetch( "GUI:OptionsSearchAt" ).str(), s_lookSearchAt + 1, (Int)s_lookSearchMatches.size() );
			right -= lookDraw( count, UIStyle::menuFont( UIStyle::MENU_TEXT_BODY ), right, middle, UIStyle::MUTED, 2 ) + lookPx( 16.0f );
		}
	}
	lookIcon( s_lookSearching ? "ReforgedOptionsIconSearch" : TheLookPageIcons[ s_lookShown ], lookX( LOOK_ROWS_LEFT + 14 ), middle, 28.0f, UIStyle::INK );
	lookDraw( UIStyle::fitText( words, font, right - x ), font, x, middle, UIStyle::INK );
}

/// the row under the pointer; one whose list hangs open keeps it, its entries lying over the rows below
static LookRef lookRowUnder( const ICoord2D &mouse )
{
	LookRef under = { -1, -1 };
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		if( !s_lookSearching && page != s_lookShown )
			continue;
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			const LookItem &item = s_lookPage[ page ].items[ i ];
			if( item.kind == LOOK_HEAD || item.window->winIsHidden() )
				continue;
			const LookRef row = { page, i };
			if( lookListOpen( item ) )
				return row;
			if( item.window->winPointInWindow( mouse.x, mouse.y ) )
				under = row;
		}
	}
	return under;
}

/// the panel under everything: the glass, frame A, the title row, the rail's captions, the foot
static void lookFrameDraw( GameWindow *window, WinInstanceData *instData )
{
	hideMainMenuColumns();
	lookSyncSearch();
	const Bool touch = TouchUI_enabled();
	// the phone's panel is the whole safe area and its frame stands wholly inside it, the insets round it
	// darkened, so nothing of the screen beneath shows at the sides or at the top and foot
	IRegion2D panel = lookRect( UIStyle::MENU_PANEL_LEFT, UIStyle::MENU_PANEL_TOP, UIStyle::MENU_PANEL_RIGHT, UIStyle::MENU_PANEL_BOTTOM );
	if( touch )
	{
		panel.lo.x = TouchUI_insetLeft();
		// the rows stand on the board, which keeps the screen's whole height whatever a phone's top and
		// foot insets say, so the frame takes the board's top and foot where they pass the insets: BACK
		// and Defaults sat over a frame drawn at a 35 dp top inset
		panel.lo.y = min( TouchUI_insetTop(), lookY( 0 ) );
		panel.hi.x = TheDisplay->getWidth() - TouchUI_insetRight();
		panel.hi.y = max( (Int)TheDisplay->getHeight() - TouchUI_insetBottom(), lookY( 1080 ) );
	}
	UIStyle::glass( panel, 168 );
	if( touch )
		UIStyle::frameTouch( panel, 240 );
	else
		UIStyle::frameA( panel );
	GameFont *titleFont = UIStyle::menuFont( UIStyle::MENU_TEXT_TITLE, TRUE );
	const UnicodeString title = UIStyle::capitals( s_lookTitle ? GadgetStaticTextGetText( s_lookTitle ) : TheGameText->fetch( "GUI:Options" ) );
	if( touch )
	{
		// the title sits beside BACK, top left, over its own rule
		lookDraw( title, titleFont, lookX( TOUCH_TITLE_LEFT ), lookY( TOUCH_TITLE_MIDDLE ), UIStyle::INK );
		// the rule from frameTouch's edge, which stands two glow passes inside the panel, to the other
		const Int rule = lookY( TOUCH_HEADER_RULE ), in = 2 * lookPx( 2.0f );
		TheDisplay->drawFillRect( panel.lo.x + in, rule, panel.hi.x - panel.lo.x - 2 * in, max( 1, lookPx( 2.0f ) ), UIStyle::FRAME );
	}
	else
		UIStyle::menuHeader( lookText( title, titleFont ), NULL );
	// the phone's version stands left of Defaults at the top right
	if( s_lookVersion )
		lookDraw( GadgetStaticTextGetText( s_lookVersion ), UIStyle::menuFont( UIStyle::MENU_TEXT_HINT ),
			touch ? lookTouchDefaultsLeft() - TouchUI_dp( 16.0f ) : lookX( 1860 ), lookY( touch ? TOUCH_TITLE_MIDDLE : 70 ), UIStyle::MUTED, 2 );

	// which row is lit: the one under the pointer; a finger only while it is down
	const Bool pointing = TheMouse && ( !touch || TheMouse->getMouseStatus()->leftState != MBS_Up );
	ICoord2D mouse;
	mouse.x = mouse.y = -1;
	if( pointing )
		mouse = TheMouse->getMouseStatus()->pos;
	LookRef hover = lookRowUnder( mouse );
	// the match a search stands on is lit until the mouse goes to a row of its own accord
	const Bool still = mouse.x == s_lookSearchMouse.x && mouse.y == s_lookSearchMouse.y;
	if( !touch && s_lookSearching && !s_lookSearchMatches.empty() && ( still || hover.page < 0 ) )
	{
		const LookRef match = s_lookSearchMatches[ s_lookSearchAt ];
		if( !lookItem( match.page, match.index )->window->winIsHidden() )
			hover = match;
	}
	const IRegion2D look = touch ? lookRect( TOUCH_LOOK_LEFT, TOUCH_KEYS_TOP, TOUCH_LOOK_RIGHT, TOUCH_KEYS_BOTTOM )
		: lookRect( LOOK_RAIL_LEFT, 774, LOOK_RAIL_RIGHT, 840 );
	IRegion2D quality = touch ? lookRect( TOUCH_QUALITY_LEFT, TOUCH_KEYS_TOP, TOUCH_QUALITY_RIGHT, TOUCH_KEYS_BOTTOM )
		: lookRect( LOOK_RAIL_LEFT, 858, LOOK_RAIL_RIGHT, 926 );
	// the phone's track runs up to Accept, which keeps its width at the right (lookStretchForTouch)
	if( touch )
		quality.hi.x = lookTouchQualityRight();
	const Bool inLook = mouse.x >= look.lo.x && mouse.x < look.hi.x && mouse.y >= look.lo.y && mouse.y < look.hi.y;
	const Bool inQuality = mouse.x >= quality.lo.x && mouse.x < quality.hi.x && mouse.y >= quality.lo.y && mouse.y < quality.hi.y;
	s_lookRail = inLook ? 1 : inQuality ? 2 : 0;
	s_lookHoverPage = s_lookRail ? -1 : hover.page;
	s_lookHover = s_lookRail ? -1 : hover.index;
	if( s_lookHoverPage >= 0 )
		lookExplain( hover );
	if( lookNewsShown() )
		for( Int card = 0; card < (Int)s_lookNews.size(); ++card )
			if( lookNewsHovered( card ) )
				lookExplainNews( card );
	if( !touch )
	{
		lookHeadingDraw();
		lookFill( lookRect( LOOK_RAIL_LEFT, LOOK_RAIL_BOTTOM + 6, LOOK_RAIL_RIGHT, LOOK_RAIL_BOTTOM + 7 ), UIStyle::withAlpha( UIStyle::FRAME, 160 ) );
	}

	// Look, with its badge; Quality with its word, its preset, the desktop's notch words, and LOCKED IN A MATCH in one
	const Int lookCaption = lookY( touch ? TOUCH_FOOT_CAPTION : 784 );
	const Int qualityCaption = lookY( touch ? TOUCH_FOOT_CAPTION : 868 );
	Int x = lookX( touch ? TOUCH_LOOK_LEFT : LOOK_RAIL_LEFT );
	// the phone's badge stands 16 dp off the caption, so LOOK and RESTART read as two things
	x += lookCaps( TheGameText->fetch( "GUI:OptionsLook" ), x, lookCaption, UIStyle::MUTED ) + ( touch ? TouchUI_dp( 16.0f ) : lookPx( 12.0f ) );
	lookBadges( ROW_RESTART, x, lookCaption );
	const Int qualityWord = lookCaps( TheGameText->fetch( "GUI:OptionsQuality" ), lookX( touch ? TOUCH_QUALITY_LEFT : LOOK_RAIL_LEFT ), qualityCaption, UIStyle::MUTED );
	Int detail = CUSTOMDETAIL;
	if( comboBoxDetail )
		GadgetComboBoxGetSelectedPos( comboBoxDetail, &detail );
	UnicodeString preset = TheGameText->fetch( detail >= ULTRADETAIL && detail < CUSTOMDETAIL ? TheDetailCaptions[ detail ] : "GUI:Custom" );
	if( touch )
	{
		// the preset right of the word with air between, shortened by the language's rule before they touch
		const Int room = quality.hi.x - quality.lo.x - qualityWord - lookPx( 16.0f );
		preset = UIStyle::abbreviate( UIStyle::capitals( preset ), UnicodeString::TheEmptyString, room, TheGlobalData->m_textLanguage, lookCapsMeasure, NULL );
	}
	lookCaps( preset, touch ? quality.hi.x : lookX( LOOK_RAIL_RIGHT ), qualityCaption, UIStyle::INK, 2 );
	if( s_lookQuality && !touch )
	{
		const IRegion2D r = lookWindowRect( s_lookQuality );
		GameWindow *thumb = GadgetSliderGetThumb( s_lookQuality );
		const Int tw = thumb ? lookWindowRect( thumb ).hi.x - lookWindowRect( thumb ).lo.x : 0;
		lookQualityWords( r.lo.x + tw / 2, r.hi.x - tw / 2, r.lo.x, r.hi.x, lookY( 914 ), FALSE, 0, 0 );
	}
	if( s_lookInMatch && !touch )
		lookCaps( TheGameText->fetch( "GUI:OptionsLocked" ), lookX( LOOK_RAIL_LEFT ), lookY( 938 ), UIStyle::MUTED );

	// the foot: a faint rule, the badges' legend beside the keys; a phone's foot holds Look and Quality
	// instead, its rule from the rail's right, the rail running down beside it
	IRegion2D foot = lookRect( UIStyle::MENU_PANEL_LEFT + 2, LOOK_FOOT_RULE, UIStyle::MENU_PANEL_RIGHT - 2, LOOK_FOOT_RULE + 1 );
	if( touch )
	{
		foot.lo.x = lookX( OPTIONS_TOUCH_STRETCH_LEFT );
		foot.hi.x = panel.hi.x - 2 * lookPx( 2.0f );
	}
	lookFill( foot, UIStyle::withAlpha( UIStyle::FRAME, 160 ) );
	if( touch )
		return;
	GameFont *hint = UIStyle::menuFont( UIStyle::MENU_TEXT_HINT );
	const Int middle = lookY( LOOK_KEYS_MIDDLE );
	x = lookX( LOOK_ROWS_LEFT );
	x += lookBadge( "GUI:OptionsBadgeRestart", x, middle ) + lookPx( 8.0f );
	x += lookDraw( TheGameText->fetch( "GUI:OptionsLegendRestart" ), hint, x, middle, UIStyle::MUTED ) + lookPx( 24.0f );
	x += lookBadge( "GUI:OptionsBadgeNextMap", x, middle ) + lookPx( 8.0f );
	lookDraw( TheGameText->fetch( "GUI:OptionsLegendNextMap" ), hint, x, middle, UIStyle::MUTED );
}

/// the screen's look, once its layout is up: fonts, draws, the pages as items
static void lookStyle( void )
{
	lookUseTouchGeometry();
	s_lookTitle = lookFind( "LabelTitle" );
	s_lookVersion = lookFind( "LabelVersion" );
	s_lookPane = lookFind( "OptionsPane" );
	s_lookQuality = graphicsQualitySlider();
	s_lookClassic = lookFind( "ButtonLookClassic" );
	s_lookReforged = lookFind( "ButtonLookReforged" );
	s_lookFiltering = lookFind( "ComboBoxTextureFiltering" );
	s_lookReflections = lookFind( "ComboBoxReflections" );
	s_lookParticleCap = lookFind( "ComboBoxParticleCap" );
	s_lookSearchBox = lookFind( "TextEntryOptionsSearch" );
	s_lookAdvancedBtn = lookFind( "ButtonOptionsAdvanced" );
	s_lookSearchPrevious = lookFind( "ButtonSearchPrevious" );
	s_lookSearchNext = lookFind( "ButtonSearchNext" );
	for( Int card = 0; card < LOOK_NEWS_CARDS; ++card )
	{
		AsciiString name;
		name.format( "ButtonNews%d", card );
		s_lookNewsCard[ card ] = lookFind( name.str() );
		s_lookNewsCard[ card ]->winSetDrawFunc( lookNewsDraw );
		name.format( "ButtonNewsClose%d", card );
		s_lookNewsClose[ card ] = lookFind( name.str() );
		s_lookNewsClose[ card ]->winSetDrawFunc( lookNewsCloseDraw );
	}
	s_lookNewsCloseAll = lookFind( "ButtonNewsCloseAll" );
	s_lookNewsClosed = (*pref)[ LOOK_NEWS_CLOSED_KEY ];
	s_lookAdvanced = FALSE;
	lookClearSearch();
	static const char *const drawnByTheFrame[] = { "LabelTitle", "LabelVersion", "Line" };
	for( Int i = 0; i < ARRAY_SIZE( drawnByTheFrame ); ++i )
		if( GameWindow *w = lookFind( drawnByTheFrame[ i ] ) )
			w->winHide( TRUE );

	GameWindow *parent = lookFind( "OptionsMenuParent" );
	if( parent )
	{
		parent->winClearStatus( WIN_STATUS_SEE_THRU );
		parent->winSetDrawFunc( lookFrameDraw );
	}
	if( GameWindow *old = lookFind( "OptionsMenuParentOld" ) )
		old->winSetDrawFunc( lookNothingDraw );
	if( s_lookPane )
	{
		s_lookPane->winClearStatus( WIN_STATUS_SEE_THRU );
		s_lookPane->winSetDrawFunc( lookPaneDraw );
	}
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		if( optionsTab[ page ] )
		{
			optionsTab[ page ]->winSetDrawFunc( TouchUI_enabled() ? lookTabDraw : lookRailDraw );
			optionsTab[ page ]->winSetFont( UIStyle::menuFont( UIStyle::MENU_TEXT_KEY, TRUE ) );
		}
		if( optionsPage[ page ] )
		{
			optionsPage[ page ]->winClearStatus( WIN_STATUS_SEE_THRU );
			optionsPage[ page ]->winSetDrawFunc( lookPageDraw );
			optionsPage[ page ]->winSetInputFunc( lookPageInput );
		}
	}
	if( s_lookQuality )
	{
		s_lookQuality->winSetDrawFunc( lookQualityDraw );
		if( GameWindow *thumb = GadgetSliderGetThumb( s_lookQuality ) )
			thumb->winSetDrawFunc( lookNothingDraw );
	}
	GameWindow *looks[] = { s_lookClassic, s_lookReforged };
	for( Int i = 0; i < ARRAY_SIZE( looks ); ++i )
		if( looks[ i ] )
		{
			looks[ i ]->winSetDrawFunc( lookLookDraw );
			GadgetButtonEnableCheckLike( looks[ i ], TRUE, FALSE );
		}
	if( s_lookSearchBox )
	{
		GameFont *searchFont = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
		GadgetTextEntrySetFont( s_lookSearchBox, searchFont );
		s_lookSearchBox->winClearStatus( WIN_STATUS_IMAGE );
		s_lookSearchBox->winSetDrawFunc( TheWindowManager->getTextEntryDrawFunc() );
		// the desktop's box is lookSearchDraw's, the magnifier inside it
		const Bool boxed = TouchUI_enabled();
		GadgetTextEntrySetEnabledColor( s_lookSearchBox, boxed ? GameMakeColor( 0, 0, 0, 150 ) : WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetEnabledBorderColor( s_lookSearchBox, boxed ? UIStyle::FRAME : WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetHiliteColor( s_lookSearchBox, boxed ? GameMakeColor( 0, 0, 0, 170 ) : WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetHiliteBorderColor( s_lookSearchBox, boxed ? UIStyle::EDGE_LIT : WIN_COLOR_UNDEFINED );
		GadgetTextEntrySetDisabledColor( s_lookSearchBox, GameMakeColor( 0, 0, 0, 120 ) );
		GadgetTextEntrySetDisabledBorderColor( s_lookSearchBox, UIStyle::withAlpha( UIStyle::FRAME, 140 ) );
		s_lookControlDraws[ s_lookSearchBox ] = s_lookSearchBox->winGetDrawFunc();
		s_lookSearchBox->winSetDrawFunc( lookSearchDraw );
		if( s_lookSearchBox->winGetInputFunc() != lookSearchInput )
		{
			s_lookSearchOrigInput = s_lookSearchBox->winGetInputFunc();
			s_lookSearchBox->winSetInputFunc( lookSearchInput );
		}
	}
	if( s_lookAdvancedBtn )
	{
		s_lookAdvancedBtn->winSetFont( UIStyle::menuFont( UIStyle::MENU_TEXT_LABEL, TRUE ) );
		s_lookAdvancedBtn->winSetDrawFunc( lookAdvancedDraw );
	}
	GameWindow *const steps[] = { s_lookSearchPrevious, s_lookSearchNext };
	for( Int i = 0; i < ARRAY_SIZE( steps ); ++i )
		if( steps[ i ] )
			steps[ i ]->winSetDrawFunc( lookStepDraw );
	lookShowLook();
	static const char *const keys[] = { "ButtonDefaults", "ButtonBack", "ButtonNewsCloseAll", "ButtonFirewallRefresh", "ButtonHotkeyClear", "ButtonHotkeyDefault",
		"ButtonHotkeyExport", "ButtonHotkeyFolder", "ButtonHotkeyReset" };
	for( Int i = 0; i < ARRAY_SIZE( keys ); ++i )
		UIStyle::setMenuKey( lookFind( keys[ i ] ), FALSE );
	UIStyle::setMenuKey( lookFind( "ButtonAccept" ), TRUE );
	// in capitals as the foot's keys read; the phone's, top left, is every screen's BACK
	if( GameWindow *back = lookFind( "ButtonBack" ) )
		GadgetButtonSetText( back, UIStyle::capitals( TouchUI_enabled() ? TheGameText->fetch( "GUI:Back" ) : back->winGetText() ) );

	// the merged views' entries; Reflections only where Modern water's reflections draw
	// the phone's list stops at Anisotropic 4x, and its water is Classic, which has no reflections
	lookFillView( s_lookFiltering, "GUI:OptionsFiltering%d",
		TouchUI_enabled() ? phoneTextureFilteringEntryCount() : (Int)TEXTURE_FILTERING_ENTRY_COUNT );
	lookFillView( s_lookReflections, "GUI:OptionsReflections%d", WATER_REFLECTIONS_ENTRY_COUNT );
	if( s_lookReflections )
		s_lookReflections->winHide( !modernWaterSettingsSupported() || TouchUI_enabled() );
	lookFillView( s_lookParticleCap, "GUI:OptionsParticleCap%d", TouchUI_enabled() ? 2 : 4 );
	// one monitor is no choice
	if( comboBoxMonitor && menuMonitorCount < 2 )
		comboBoxMonitor->winHide( TRUE );

	// a phone has no keys
	if( !TouchUI_enabled() )
		lookMakeCommands();
	lookBuildPages();
	// after the pages read their rows where the loader put them
	lookStretchForTouch();
	GameFont *body = UIStyle::menuFont( UIStyle::MENU_TEXT_BODY );
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
		for( Int i = 0; i < (Int)s_lookPage[ page ].items.size(); ++i )
		{
			LookItem &item = s_lookPage[ page ].items[ i ];
			item.window->winClearStatus( WIN_STATUS_SEE_THRU );
			if( item.kind == LOOK_HEAD )
				item.window->winSetDrawFunc( lookHeadDraw );
			else if( item.kind == LOOK_FADER )
			{
				item.window->winSetDrawFunc( lookFaderDraw );
				item.window->winSetInputFunc( lookFaderInput );
			}
			else if( item.kind == LOOK_COMMAND )
			{
				item.window->winSetDrawFunc( lookCommandDraw );
				item.window->winSetInputFunc( OptionsHotkeysRowInput );
			}
			else
			{
				item.window->winSetDrawFunc( lookRowDraw );
				if( item.readout )
				{
					item.readout->winSetFont( body );
					item.readout->winSetEnabledTextColors( UIStyle::INK, GameMakeColor( 0, 0, 0, 160 ) );
					item.readout->winSetDisabledTextColors( UIStyle::MUTED, GameMakeColor( 0, 0, 0, 160 ) );
					// the phone's row draws the value under the slider's name (lookRowDraw)
					if( TouchUI_enabled() )
						item.readout->winSetDrawFunc( lookNothingDraw );
				}
				GameWindow *control = item.control;
				if( control == NULL )
					continue;
				const UnsignedInt style = control->winGetStyle();
				if( BitTest( style, GWS_CHECK_BOX ) )
					control->winSetDrawFunc( lookCheckDraw );
				else if( BitTest( style, GWS_HORZ_SLIDER | GWS_VERT_SLIDER ) )
				{
					control->winSetDrawFunc( lookSliderDraw );
					if( GameWindow *thumb = GadgetSliderGetThumb( control ) )
						thumb->winSetDrawFunc( lookNothingDraw );
				}
				else if( BitTest( style, GWS_COMBO_BOX ) )
				{
					UIStyle::setMenuComboBox( control );
					UIStyle::setMenuComboField( control );
					GadgetComboBoxSetFont( control, body );
					if( GameWindow *list = GadgetComboBoxGetListBox( control ) )
						UIStyle::setMenuListBox( list );
					lookWrapDraw( control );
					lookWrapDraw( GadgetComboBoxGetEditBox( control ) );
					lookWrapDraw( GadgetComboBoxGetDropDownButton( control ) );
				}
				else if( BitTest( style, GWS_ENTRY_FIELD ) )
				{
					GadgetTextEntrySetFont( control, body );
					// the menu's field, as a combo's beside it: a FRAME edge, lit only under the pointer.  EA's
					// art edged both network entries in bright cyan at once, which read as two focus rings
					if( control->winGetDrawFunc() != lookControlDraw )
					{
						control->winClearStatus( WIN_STATUS_IMAGE );
						control->winSetDrawFunc( TheWindowManager->getTextEntryDrawFunc() );
					}
					GadgetTextEntrySetEnabledColor( control, GameMakeColor( 0, 0, 0, 120 ) );
					GadgetTextEntrySetEnabledBorderColor( control, UIStyle::FRAME );
					GadgetTextEntrySetHiliteColor( control, GameMakeColor( 0, 0, 0, 120 ) );
					GadgetTextEntrySetHiliteBorderColor( control, UIStyle::EDGE_LIT );
					GadgetTextEntrySetDisabledColor( control, GameMakeColor( 0, 0, 0, 120 ) );
					GadgetTextEntrySetDisabledBorderColor( control, UIStyle::withAlpha( UIStyle::FRAME, 140 ) );
					lookWrapDraw( control );
				}
			}
		}
	// the bar's head on the Hotkeys page, the boxes over its keyboard and its combos
	GameWindow *hotkeys = lookFind( "PageHotkeys" );
	hotkeys->winSetDrawFunc( lookNothingDraw );
	for( GameWindow *child = hotkeys->winGetChild(); child; child = child->winGetNext() )
	{
		if( lookShortName( child ).startsWith( "Head" ) )
		{
			child->winClearStatus( WIN_STATUS_SEE_THRU );
			child->winSetDrawFunc( lookHeadDraw );
		}
		else if( BitTest( child->winGetStyle(), GWS_CHECK_BOX ) )
			UIStyle::setMenuCheckBox( child );
		else if( BitTest( child->winGetStyle(), GWS_COMBO_BOX ) )
		{
			UIStyle::setMenuComboBox( child );
			UIStyle::setMenuComboField( child );
			GadgetComboBoxSetFont( child, body );
			if( GameWindow *list = GadgetComboBoxGetListBox( child ) )
				UIStyle::setMenuListBox( list );
		}
	}
}

/// the page on screen: laid down its column, the pane beside it but on Hotkeys
static void lookShowPage( Int page )
{
	s_lookShown = page;
	s_lookHoverPage = page;
	s_lookHover = -1;
	s_lookRail = 0;
	s_lookSection = -1;
	lookLayoutPage( page );
	lookShowKeys();
	const LookRef first = { page, 0 };
	if( lookNewsShown() )
		lookExplainNews( 0 );
	else
		lookExplain( first );
}

/// the layout is going: nothing here may point into it any more
static void lookForget( void )
{
	lookFreeTexts();
	s_lookControlDraws.clear();
	s_lookItemOf.clear();
	s_lookLocked.clear();
	s_lookLockedBuilt = FALSE;
	s_lookBuilt = FALSE;
	s_lookSearchBox = NULL;
	lookClearSearch();
	s_lookRailLines.clear();
	s_lookSection = -1;
	s_lookHoverPage = s_lookExplained.page = -1;
	s_lookHover = s_lookExplained.index = -1;
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
		s_lookPage[ page ].items.clear();
	s_lookTitle = s_lookVersion = s_lookPane = s_lookQuality = NULL;
	s_lookClassic = s_lookReforged = s_lookFiltering = s_lookReflections = s_lookParticleCap = NULL;
	s_lookAdvancedBtn = s_lookSearchPrevious = s_lookSearchNext = NULL;
	s_lookSearchOrigInput = NULL;
	s_lookInitialReady = FALSE;
	s_lookAudioPreviewed = FALSE;
}

/// a click the screen's own windows answer: Look's boxes, the Advanced toggle, a search's keys.
/// TRUE when it was one of them.
static Bool lookClicked( GameWindow *control )
{
	if( control == s_lookClassic || control == s_lookReforged )
	{
		// the press flipped the box's pushed state; the choice puts both back where they belong
		lookPickLook( control == s_lookClassic );
		lookShowLook();
		return TRUE;
	}
	for( Int card = 0; card < (Int)s_lookNews.size(); ++card )
	{
		if( control == s_lookNewsCard[ card ] )
			lookOpenNews( *s_lookNews[ card ] );
		else if( control == s_lookNewsClose[ card ] )
			lookCloseNews( card, 1 );
		else
			continue;
		return TRUE;
	}
	if( control == s_lookNewsCloseAll )
	{
		lookCloseNews( 0, (Int)s_lookNews.size() );
		return TRUE;
	}
	if( control == s_lookAdvancedBtn )
	{
		s_lookAdvanced = !s_lookAdvanced;
		lookRefreshCounts();
		lookLayoutShown();
		return TRUE;
	}
	if( control != NULL && ( control == s_lookSearchPrevious || control == s_lookSearchNext ) )
	{
		lookGoToMatch( s_lookSearchAt + ( control == s_lookSearchNext ? 1 : -1 ) );
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Initialize the options menu */
//-------------------------------------------------------------------------------------------------
void OptionsMenuInit( WindowLayout *layout, void *userData )
{
	ignoreSelected = TRUE;
	defaultsPressed = FALSE;
	if (TheGameEngine->getQuitting())
		return;
	OptionsLayout = layout;
	if (!pref)
	{
		pref = NEW OptionPreferences;
	}

	SignalUIInteraction(SHELL_SCRIPT_HOOK_OPTIONS_OPENED);

	comboBoxLANIPID				 = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxIP" ) );
	comboBoxLANIP					 = TheWindowManager->winGetWindowFromId( NULL,  comboBoxLANIPID);
	comboBoxOnlineIPID		 = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxOnlineIP" ) );
	comboBoxOnlineIP			 = TheWindowManager->winGetWindowFromId( NULL,  comboBoxOnlineIPID);
	checkAlternateMouseID  = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckAlternateMouse" ) );
	checkAlternateMouse	   = TheWindowManager->winGetWindowFromId( NULL, checkAlternateMouseID);
	checkRetaliationID		 = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:Retaliation" ) );
	checkRetaliation	     = TheWindowManager->winGetWindowFromId( NULL, checkRetaliationID);
	checkDoubleClickAttackMoveID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckDoubleClickAttackMove" ) );
	checkDoubleClickAttackMove   = TheWindowManager->winGetWindowFromId( NULL, checkDoubleClickAttackMoveID );
	sliderScrollSpeedID	   = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:SliderScrollSpeed" ) );
	sliderScrollSpeed		   = TheWindowManager->winGetWindowFromId( NULL,  sliderScrollSpeedID);
	comboBoxAntiAliasingID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxAntiAliasing" ) );
	comboBoxAntiAliasing   = TheWindowManager->winGetWindowFromId( NULL, comboBoxAntiAliasingID );
	comboBoxResolutionID   = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxResolution" ) );
	comboBoxResolution     = TheWindowManager->winGetWindowFromId( NULL, comboBoxResolutionID );
	comboBoxMonitorID      = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxMonitor" ) );
	comboBoxMonitor        = TheWindowManager->winGetWindowFromId( NULL, comboBoxMonitorID );
	comboBoxDetailID			 = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ComboBoxDetail" ) );
	comboBoxDetail		   = TheWindowManager->winGetWindowFromId( NULL, comboBoxDetailID );

	checkLanguageFilterID  = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckLanguageFilter" ) );
	checkLanguageFilter    = TheWindowManager->winGetWindowFromId( NULL, checkLanguageFilterID );
	checkSendDelayID       = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckSendDelay" ) );
	checkSendDelay				 = TheWindowManager->winGetWindowFromId( NULL, checkSendDelayID);
	buttonFirewallRefreshID	= TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ButtonFirewallRefresh" ) );
	buttonFirewallRefresh		= TheWindowManager->winGetWindowFromId( NULL, buttonFirewallRefreshID);
	if( buttonFirewallRefresh && s_lookTested )
		buttonFirewallRefresh->winEnable( FALSE );
	checkDrawAnchorID       = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckBoxDrawAnchor" ) );
	checkDrawAnchor				 = TheWindowManager->winGetWindowFromId( NULL, checkDrawAnchorID);
	checkMoveAnchorID       = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckBoxMoveAnchor" ) );
	checkMoveAnchor				 = TheWindowManager->winGetWindowFromId( NULL, checkMoveAnchorID);

	// Replay camera
	checkSaveCameraID      = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckBoxSaveCamera" ) );
	checkSaveCamera        = TheWindowManager->winGetWindowFromId( NULL, checkSaveCameraID );
	checkUseCameraID       = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckBoxUseCamera" ) );
	checkUseCamera         = TheWindowManager->winGetWindowFromId( NULL, checkUseCameraID );

//	// Speakers and 3-D Audio
//	checkAudioSurroundID   = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckAudioSurround" ) );
//	checkAudioSurround     = TheWindowManager->winGetWindowFromId( NULL, checkAudioSurroundID );
//	checkAudioHardwareID   = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckAudioHardware" ) );
//	checkAudioHardware     = TheWindowManager->winGetWindowFromId( NULL, checkAudioHardwareID );
//
	// Volume Controls
	sliderMusicVolumeID    = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:SliderMusicVolume" ) );
	sliderMusicVolume      = TheWindowManager->winGetWindowFromId( NULL, sliderMusicVolumeID );
	sliderSFXVolumeID      = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:SliderSFXVolume" ) );
	sliderSFXVolume        = TheWindowManager->winGetWindowFromId( NULL, sliderSFXVolumeID );
	sliderVoiceVolumeID    = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:SliderVoiceVolume" ) );
	sliderVoiceVolume      = TheWindowManager->winGetWindowFromId( NULL, sliderVoiceVolumeID );
 	sliderGammaID    = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:SliderGamma" ) );
 	sliderGamma      = TheWindowManager->winGetWindowFromId( NULL, sliderGammaID );

//	checkBoxLowTextureDetailID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckLowTextureDetail" ) );
//	checkBoxLowTextureDetail      = TheWindowManager->winGetWindowFromId( NULL, checkBoxLowTextureDetailID );
	
	sliderTextureResolutionID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:LowResSlider" ) );
	sliderTextureResolution = TheWindowManager->winGetWindowFromId( NULL, sliderTextureResolutionID );

	check3DShadowsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:Check3DShadows" ) );
	check3DShadows   = TheWindowManager->winGetWindowFromId( NULL, check3DShadowsID);

	check2DShadowsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:Check2DShadows" ) );
	check2DShadows   = TheWindowManager->winGetWindowFromId( NULL, check2DShadowsID);

	checkCloudShadowsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckCloudShadows" ) );
	checkCloudShadows   = TheWindowManager->winGetWindowFromId( NULL, checkCloudShadowsID);

	checkGroundLightingID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckGroundLighting" ) );
	checkGroundLighting   = TheWindowManager->winGetWindowFromId( NULL, checkGroundLightingID);

	checkSmoothWaterID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckSmoothWater" ) );
	checkSmoothWater   = TheWindowManager->winGetWindowFromId( NULL, checkSmoothWaterID);

	checkExtraAnimationsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckExtraAnimations" ) );
	checkExtraAnimations   = TheWindowManager->winGetWindowFromId( NULL, checkExtraAnimationsID);

	checkNoDynamicLodID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckNoDynamicLOD" ) );
	checkNoDynamicLod   = TheWindowManager->winGetWindowFromId( NULL, checkNoDynamicLodID);

	checkHeatEffectsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckHeatEffects" ) );
	checkHeatEffects   = TheWindowManager->winGetWindowFromId( NULL, checkHeatEffectsID);

	checkTreeSwayID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckTreeSway" ) );
	checkTreeSway   = TheWindowManager->winGetWindowFromId( NULL, checkTreeSwayID);

	checkUnlockFpsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckUnlockFPS" ) );
	checkUnlockFps   = TheWindowManager->winGetWindowFromId( NULL, checkUnlockFpsID);

	checkBuildingOcclusionID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckBehindBuilding" ) );
	checkBuildingOcclusion   = TheWindowManager->winGetWindowFromId( NULL, checkBuildingOcclusionID);

	checkPropsID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:CheckShowProps" ) );
	checkProps   = TheWindowManager->winGetWindowFromId( NULL, checkPropsID);

	sliderParticleCapID = TheNameKeyGenerator->nameToKey( AsciiString( "OptionsMenu.wnd:ParticleCapSlider" ) );
  sliderParticleCap = TheWindowManager->winGetWindowFromId( NULL, sliderParticleCapID );

	Color color =  GameMakeColor(255,255,255,255);

  enum AliasingMode
  {
    OFF = 0,
    LOW,
    HIGH,
    NUM_ALIASING_MODES
  };

	NameKeyType versionID = TheNameKeyGenerator->nameToKey( AsciiString("OptionsMenu.wnd:LabelVersion") );
	GameWindow *labelVersion = TheWindowManager->winGetWindowFromId( NULL, versionID );
	// The fork's release number rather than EA's registry "Version 1.04".
	UnicodeString versionString( u"Reforged " );
	UnicodeString releaseVersion;
	releaseVersion.translate( TheVersion->getReleaseVersion() );
	versionString.concat( releaseVersion );
	if (TheGlobalData->m_modName.isNotEmpty())
	{
		// the label is one line under the menu; a long -mod list keeps its start, the replay keeps all of it
		const Int MAX_MOD_CHARS = 48;
		UnicodeString mods = TheVersion->getUnicodeModName();
		if (mods.getLength() > MAX_MOD_CHARS)
		{
			UnicodeString cut;
			for (Int i = 0; i < MAX_MOD_CHARS - 3; ++i)
				cut.concat( mods.getCharAt( i ) );
			cut.concat( u"..." );
			mods = cut;
		}
		versionString.concat( u" [" );
		versionString.concat( mods );
		versionString.concat( u"]" );
	}

	if (TheVersion->showFullVersion())
	{
		if (TheVersion)
		{
			UnicodeString version;
			version.format(u"(%s) %s -- %s", versionString.str(), TheVersion->getFullUnicodeVersion().str(), TheVersion->getUnicodeBuildTime().str());
			GadgetStaticTextSetText( labelVersion, version );
		}
		else
		{
			labelVersion->winHide( TRUE );
		}
	}
	else
	{
		GadgetStaticTextSetText( labelVersion, versionString );
	}


	// Choose an IP address, then initialize the IP combo box
	UnsignedInt selectedIP = pref->getLANIPAddress();

	UnicodeString str;
	IPEnumeration IPs;
	EnumeratedIP *IPlist = IPs.getAddresses();
	Int index;
	Int selectedIndex = -1;
	Int count = 0;
	GadgetComboBoxReset(comboBoxLANIP);
	while (IPlist)
	{
		count++;
		str.translate(IPlist->getIPstring());
		index = GadgetComboBoxAddEntry(comboBoxLANIP, str, color);
		GadgetComboBoxSetItemData(comboBoxLANIP, index, (void *)(uintptr_t)(IPlist->getIP()));
		if (selectedIP == IPlist->getIP())
		{
			selectedIndex = index;
		}
		IPlist = IPlist->getNext();
	}
	if (selectedIndex >= 0)
	{
		GadgetComboBoxSetSelectedPos(comboBoxLANIP, selectedIndex);
	}
	else
	{
		GadgetComboBoxSetSelectedPos(comboBoxLANIP, 0);
		if (IPs.getAddresses())
		{
			pref->setLANIPAddress(IPs.getAddresses()->getIPstring());
		}
	}

	// And now the GameSpy one
	if (comboBoxOnlineIP)
	{
		UnsignedInt selectedIP = pref->getOnlineIPAddress();
		UnicodeString str;
		IPEnumeration IPs;
		EnumeratedIP *IPlist = IPs.getAddresses();
		Int index;
		Int selectedIndex = -1;
		Int count = 0;
		GadgetComboBoxReset(comboBoxOnlineIP);
		while (IPlist)
		{
			count++;
			str.translate(IPlist->getIPstring());
			index = GadgetComboBoxAddEntry(comboBoxOnlineIP, str, color);
			GadgetComboBoxSetItemData(comboBoxOnlineIP, index, (void *)(uintptr_t)(IPlist->getIP()));
			if (selectedIP == IPlist->getIP())
			{
				selectedIndex = index;
			}
			IPlist = IPlist->getNext();
		}
		if (selectedIndex >= 0)
		{
			GadgetComboBoxSetSelectedPos(comboBoxOnlineIP, selectedIndex);
		}
		else
		{
			GadgetComboBoxSetSelectedPos(comboBoxOnlineIP, 0);
			if (IPs.getAddresses())
			{
				pref->setOnlineIPAddress(IPs.getAddresses()->getIPstring());
			}
		}
	}

	// HTTP Proxy
	GameWindow *textEntryHTTPProxy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("OptionsMenu.wnd:TextEntryHTTPProxy"));
	if (textEntryHTTPProxy)
	{
		UnicodeString uStr;
		std::string proxy;
		GetStringFromRegistry("", "Proxy", proxy);
		uStr.translate(proxy.c_str());
		GadgetTextEntrySetText(textEntryHTTPProxy, uStr);
	}

	// Firewall Port Override
	GameWindow *textEntryFirewallPortOverride = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("OptionsMenu.wnd:TextEntryFirewallPortOverride"));
	if (textEntryFirewallPortOverride)
	{
			UnicodeString uStr;
			if (TheGlobalData->m_firewallPortOverride != 0)
			{	AsciiString aStr;
				aStr.format("%d",TheGlobalData->m_firewallPortOverride);
				uStr.translate(aStr);
			}
			GadgetTextEntrySetText(textEntryFirewallPortOverride,uStr);
	}

	// populate anti aliasing modes
	AsciiString selectedAliasingMode = (*pref)["AntiAliasing"];
	GadgetComboBoxReset(comboBoxAntiAliasing);
	AsciiString temp;
	for (Int i=0; i < NUM_ALIASING_MODES; ++i)
	{
		temp.format("GUI:AntiAliasing%d", i);
		str = TheGameText->fetch( temp );
		index = GadgetComboBoxAddEntry(comboBoxAntiAliasing, str, color);
	}
	Int val = atoi(selectedAliasingMode.str());
	if( val < 0 || val > NUM_ALIASING_MODES )
	{
		TheWritableGlobalData->m_antiAliasBoxValue = val = 0;
	}
	GadgetComboBoxSetSelectedPos(comboBoxAntiAliasing, val);

	// the monitor the game is on, and the size it is showing there
	fillMonitorList();
	fillResolutionList( selectedMonitor(), TheDisplay->getWidth(), TheDisplay->getHeight() );
	fillAudioOutputLists();
	fillMenuBackgroundList();

	// set the display detail
	GadgetComboBoxReset(comboBoxDetail);
	for (Int entry = ULTRADETAIL; entry < DETAIL; ++entry)
		GadgetComboBoxAddEntry(comboBoxDetail, TheGameText->fetch(TheDetailCaptions[entry]), color);

	//Check if level was never set and default to setting most suitable for system.
	if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)
		TheGameLODManager->setStaticLODLevel(TheGameLODManager->findStaticLODLevel());

	switch (TheGameLODManager->getStaticLODLevel())
	{
	case STATIC_GAME_LOD_LOW:
		GadgetComboBoxSetSelectedPos(comboBoxDetail, LOWDETAIL);
		break;
	case STATIC_GAME_LOD_MEDIUM:
		GadgetComboBoxSetSelectedPos(comboBoxDetail, MEDIUMDETAIL);
		break;
	case STATIC_GAME_LOD_HIGH:
		GadgetComboBoxSetSelectedPos(comboBoxDetail, HIGHDETAIL);
		break;
	case STATIC_GAME_LOD_ULTRA:
		GadgetComboBoxSetSelectedPos(comboBoxDetail, ULTRADETAIL);
		break;
	case STATIC_GAME_LOD_CUSTOM:
		GadgetComboBoxSetSelectedPos(comboBoxDetail, CUSTOMDETAIL);
		break;
	default:
		DEBUG_ASSERTCRASH(FALSE,("Tried to set comboBoxDetail to a value of %d ", TheGameLODManager->getStaticLODLevel()) );
	};

	Int txtFact=TheGameLODManager->getCurrentTextureReduction();

	GadgetSliderSetPosition( sliderTextureResolution, 2-txtFact);

	GadgetCheckBoxSetChecked( check3DShadows, TheGlobalData->m_useShadowVolumes);

	GadgetCheckBoxSetChecked( check2DShadows, TheGlobalData->m_useShadowDecals);

	GadgetCheckBoxSetChecked( checkCloudShadows, TheGlobalData->m_useCloudMap);

	GadgetCheckBoxSetChecked( checkGroundLighting, TheGlobalData->m_useLightMap);

	GadgetCheckBoxSetChecked( checkSmoothWater, TheGlobalData->m_showSoftWaterEdge);

	GadgetCheckBoxSetChecked( checkExtraAnimations, !TheGlobalData->m_useDrawModuleLOD);

	if( checkTreeSway )
		GadgetCheckBoxSetChecked( checkTreeSway, TheGlobalData->m_useTreeSway);

	GadgetCheckBoxSetChecked( checkNoDynamicLod, !TheGlobalData->m_enableDynamicLOD);

	GadgetCheckBoxSetChecked( checkHeatEffects, TheGlobalData->m_useHeatEffects);

	GadgetCheckBoxSetChecked( checkUnlockFps, !TheGlobalData->m_useFpsLimit);

	GadgetCheckBoxSetChecked( checkBuildingOcclusion, TheGlobalData->m_enableBehindBuildingMarkers);

	GadgetCheckBoxSetChecked( checkProps, TheGlobalData->m_useTrees);
	//checkProps->winEnable(false);	//gray out the option for now.

	GadgetSliderSetPosition( sliderParticleCap, TheGlobalData->m_maxParticleCount );

	//set language filter
	AsciiString languageFilter = (*pref)["LanguageFilter"];
	if (languageFilter == "true" )
	{
		GadgetCheckBoxSetChecked( checkLanguageFilter, true);
		TheWritableGlobalData->m_languageFilterPref = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkLanguageFilter, false);
		TheWritableGlobalData->m_languageFilterPref = false;
	}
	
	//set replay camera
	if (pref->saveCameraInReplays())
	{
		GadgetCheckBoxSetChecked( checkSaveCamera, true);
		TheWritableGlobalData->m_saveCameraInReplay = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkSaveCamera, false);
		TheWritableGlobalData->m_saveCameraInReplay = false;
	}
	if (pref->useCameraInReplays())
	{
		GadgetCheckBoxSetChecked( checkUseCamera, true);
		TheWritableGlobalData->m_useCameraInReplay = true;
	}
	else
	{
		GadgetCheckBoxSetChecked( checkUseCamera, false);
		TheWritableGlobalData->m_useCameraInReplay = false;
	}

	//set scroll options
	AsciiString test = (*pref)["DrawScrollAnchor"];
	DEBUG_LOG(("DrawScrollAnchor == [%s]\n", test.str()));
	if (test == "Yes" || (test.isEmpty() && TheInGameUI->getDrawRMBScrollAnchor()))
	{
		GadgetCheckBoxSetChecked( checkDrawAnchor, true);
		TheInGameUI->setDrawRMBScrollAnchor(true);
	}
	else
	{
		GadgetCheckBoxSetChecked( checkDrawAnchor, false);
		TheInGameUI->setDrawRMBScrollAnchor(false);
	}
	test = (*pref)["MoveScrollAnchor"];
	DEBUG_LOG(("MoveScrollAnchor == [%s]\n", test.str()));
	if (test == "Yes" || (test.isEmpty() && TheInGameUI->getMoveRMBScrollAnchor()))
	{
		GadgetCheckBoxSetChecked( checkMoveAnchor, true);
		TheInGameUI->setMoveRMBScrollAnchor(true);
	}
	else
	{
		GadgetCheckBoxSetChecked( checkMoveAnchor, false);
		TheInGameUI->setMoveRMBScrollAnchor(false);
	}

//	// Audio Init shiznat
//	GadgetCheckBoxSetChecked(checkAudioHardware, TheAudio->getHardwareAccelerated());
//	GadgetCheckBoxSetChecked(checkAudioSurround, TheAudio->getSpeakerSurround());

	// set the mouse mode
	GadgetCheckBoxSetChecked(checkAlternateMouse, TheGlobalData->alternateMouse());
	GadgetCheckBoxSetChecked(checkRetaliation, TheGlobalData->m_clientRetaliationModeEnabled);
	GadgetCheckBoxSetChecked( checkDoubleClickAttackMove, TheGlobalData->m_doubleClickAttackMove );

	// set scroll speed slider
	Int scrollPos = (Int)(TheGlobalData->m_keyboardScrollFactor*100.0f);
	GadgetSliderSetPosition( sliderScrollSpeed, scrollPos );
	DEBUG_LOG(("Scroll SPeed %d\n", scrollPos));

	// set the send delay check box
	GadgetCheckBoxSetChecked(checkSendDelay, TheGlobalData->m_firewallSendDelay);

 	// set volume sliders

	// set music volume slider
	GadgetSliderSetPosition( sliderMusicVolume, REAL_TO_INT(pref->getMusicVolume()) );

	//set SFX volume slider
	Real maxVolume = MAX( pref->getSoundVolume(), pref->get3DSoundVolume() );
	GadgetSliderSetPosition( sliderSFXVolume, REAL_TO_INT( maxVolume ) );

	//set voice volume slider
	GadgetSliderSetPosition( sliderVoiceVolume, REAL_TO_INT(pref->getSpeechVolume()) );
	
	// set the gamma slider
 	GadgetSliderSetPosition( sliderGamma, REAL_TO_INT(pref->getGammaValue()) );

	//-------------------------------------------------------------------------------------------------
	// the pages, their buttons, and everything the catalog puts on them
	for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
	{
		optionsPage[ page ] = TheWindowManager->winGetWindowFromId(
			NULL, TheNameKeyGenerator->nameToKey( AsciiString( TheOptionsPageNames[ page ] ) ) );
		optionsTabID[ page ] = TheNameKeyGenerator->nameToKey( AsciiString( TheOptionsTabNames[ page ] ) );
		optionsTab[ page ] = TheWindowManager->winGetWindowFromId( NULL, optionsTabID[ page ] );
	}

	fillCatalogWidgets();
	hidePhoneRows();
	OptionsHotkeysInit();
	s_lookInMatch = ( TheGameLogic->isInGame() && TheGameLogic->getGameMode() != GAME_SHELL ) || TheGameSpyInfo;
	lookStyle();
	showOptionsPage( OPTIONS_PAGE_SYSTEM );

	// show menu
	layout->hide( FALSE );

	// the main menu's buttons go while this is up; the backdrop's draw keeps them gone
	// (a layout kept from an earlier open already draws through it)
	GameWindow *backdrop = layout->getFirstWindow();
	if( backdrop->winGetDrawFunc() != drawOptionsPanel )
	{
		optionsPanelDraw = backdrop->winGetDrawFunc();
		backdrop->winSetDrawFunc( drawOptionsPanel );
	}
	hideMainMenuColumns();

	// set keyboard focus to main parent
	AsciiString parentName( "OptionsMenu.wnd:OptionsMenuParent" );
	NameKeyType parentID = TheNameKeyGenerator->nameToKey( parentName );
	GameWindow *parent = TheWindowManager->winGetWindowFromId( NULL, parentID );
	TheWindowManager->winSetFocus( parent );
	
	if( (TheGameLogic->isInGame() && TheGameLogic->getGameMode() != GAME_SHELL) || TheGameSpyInfo )
	{
		// disable controls that you can't change the options for in game
		comboBoxLANIP->winEnable(FALSE);
		if (comboBoxOnlineIP)
			comboBoxOnlineIP->winEnable(FALSE);
		checkSendDelay->winEnable(FALSE);
		buttonFirewallRefresh->winEnable(FALSE);

		if (comboBoxDetail)
			comboBoxDetail->winEnable(FALSE);
		graphicsQualitySlider()->winEnable(FALSE);

		// and what the detail box decides with it: a preset is picked outside a match, where the
		// shadows and textures it changes can be rebuilt
		for( Int control = 0; control < GRAPHICS_DETAIL_CONTROL_COUNT; ++control )
			if( *TheGraphicsDetailControls[ control ] )
				(*TheGraphicsDetailControls[ control ])->winEnable( FALSE );

		//
		// The resolution list used to be greyed out here too.  It is not any more: changing it in a
		// match rebuilds the menus and the command bar and leaves you looking at the battlefield -
		// see the resolution block in saveOptions.
		//

//		if (checkAudioSurround)
//			checkAudioSurround->winEnable(FALSE);
//
//		if (checkAudioHardware)
//			checkAudioHardware->winEnable(FALSE);
	}

	// three looks only the Direct3D 11 picture draws; under -d3d9 their boxes keep the saved value, greyed
	if( !TheGlobalData->m_direct3D11 )
	{
		// Heat Haze stays: its box sets EA's heat shimmer too, which -d3d9 draws (TheDirect3D11OnlyRows)
		for( Int i = 0; i < ARRAY_SIZE( TheDirect3D11OnlyRows ); ++i )
			findOptionWidget( *findOptionDef( TheDirect3D11OnlyRows[ i ] ) )->winEnable( FALSE );
	}
	showSunShaftsAvailable();

#if !defined(_WIN32)
	// This existing next-map option has an actual native HDR provider as well.
	// Enabling its widget never changes the saved value or retags already loaded meshes.
	findOptionWidget(*findOptionDef("TeamGlow"))->winEnable(RenderTeamGlow::Available());
	findOptionWidget(*findOptionDef("WaterFoam"))->winEnable(RenderWaterFoam::Available());
	static const char *const worldEffects[] = { "GroundMarks", "WaterSplashes" };
	for( Int i = 0; i < (Int)( sizeof( worldEffects ) / sizeof( worldEffects[ 0 ] ) ); ++i )
		findOptionWidget( *findOptionDef( worldEffects[ i ] ) )->winEnable( RenderEffects::WorldEffectsAvailable() );
	findOptionWidget(*findOptionDef("Firelight"))->winEnable(TheDisplay && TheDisplay->supportsPerPixelLighting());
	findOptionWidget(*findOptionDef("HemiAmbient"))->winEnable(TheDisplay && TheDisplay->supportsHemisphericAmbient());
	findOptionWidget(*findOptionDef("UnitContrast"))->winEnable(FALSE);	// the SDL renderer does not take DRAW_EFFECT_UNIT
#endif
#if defined(__linux__)
	// The game side of the haze, the atmosphere and the weather is built for Linux only so far.
	findOptionWidget(*findOptionDef("Atmosphere"))->winEnable(RenderPost::EnvironmentAvailable());
	findOptionWidget(*findOptionDef("Weather"))->winEnable(RenderPost::EnvironmentAvailable());
	findOptionWidget(*findOptionDef("MapLight"))->winEnable(RenderPost::EnvironmentAvailable());
#endif
	// what the player cannot change this time is settled; from here a grey is the screen's own
	lookBuildLocked();
	lookShowViews();
	lookRefreshRows();

	// A preset is its own step on the quality slider, whatever step Options.ini kept from a Custom mix,
	// as long as the boxes show that step.  An Options.ini from before the slider can hold a preset
	// with boxes ticked by hand beside it, and then the page is the Custom mix it really is.  Run after
	// the greying above, which decides what the slider sets; in a match the box keeps its preset.
	Int detailIndex = CUSTOMDETAIL;
	GadgetComboBoxGetSelectedPos( comboBoxDetail, &detailIndex );
	if( detailIndex != CUSTOMDETAIL )
	{
		const Int step = TheGraphicsQualityAnchors[ detailLevel( detailIndex ) ];
		if( !comboBoxDetail->winGetEnabled() || graphicsQualityStepShown( step ) )
			GadgetSliderSetPosition( graphicsQualitySlider(), step );
		else
			GadgetComboBoxSetSelectedPos( comboBoxDetail, CUSTOMDETAIL );
	}
	updateSliderReadouts();
	updateDetailNote();


	// borderless owns the resolution; the list is grey while it is picked
	updateResolutionEnabled();
	updateResolutionNote();

	lookSnapshotInitial();
	TheWindowManager->winSetModal(parent);
	ignoreSelected = FALSE;
}  // end OptionsMenuInit

//-------------------------------------------------------------------------------------------------
/** options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void OptionsMenuShutdown( WindowLayout *layout, void *userData )
{
/* moved into the back button stuff
	if (pref)
	{
		pref->write();
		delete pref;
		pref = NULL;
	}

	comboBoxIP = NULL;

	// hide menu
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout );
*/

}  // end OptionsMenuShutdown

//-------------------------------------------------------------------------------------------------
/** options menu update method */
//-------------------------------------------------------------------------------------------------
void OptionsMenuUpdate( WindowLayout *layout, void *userData )
{
	lookSyncSearch();
	OptionsHotkeysUpdate();
}  // end OptionsMenuUpdate

//-------------------------------------------------------------------------------------------------
/** Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType OptionsMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{

	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;

			// the Hotkeys page waiting for a key takes every key, Esc included
			if( OptionsHotkeysKey( key, (Int)mData2 ) )
				return MSG_HANDLED;

			// Ctrl+F focuses the live search box
			if( key == KEY_F && BitTest( mData2, KEY_STATE_DOWN ) && BitTest( mData2, KEY_STATE_CONTROL )
				&& s_lookSearchBox && !s_lookSearchBox->winIsHidden() )
			{
				TheWindowManager->winSetFocus( s_lookSearchBox );
				return MSG_HANDLED;
			}

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{
					
					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitTest( state, KEY_STATE_UP ) )
					{
						if( lookHandleEscape() )
							return MSG_HANDLED;

						AsciiString buttonName( "OptionsMenu.wnd:ButtonBack" );
						NameKeyType buttonID = TheNameKeyGenerator->nameToKey( buttonName );
						GameWindow *button = TheWindowManager->winGetWindowFromId( window, buttonID );

						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED, 
																								(WindowMsgData)button, buttonID );

					}  // end if

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}  // end escape

			}  // end switch( key )

		}  // end char

	}  // end switch( msg )

	return MSG_IGNORED;

}  // end OptionsMenuInput

static void lookDiscardAndClose( void )
{
	lookRestoreAudioPreview();
	OptionsHotkeysClose();
	if( pref )
	{
		delete pref;
		pref = NULL;
	}
	comboBoxLANIP = NULL;
	comboBoxOnlineIP = NULL;
	if( GameSpyIsOverlayOpen( GSOVERLAY_OPTIONS ) )
		GameSpyCloseOverlay( GSOVERLAY_OPTIONS );
	else
		DestroyOptionsLayout();
}

static void lookRestartGameNow( void )
{
#ifdef _WIN32
	wchar_t exePath[ MAX_PATH ];
	if( GetModuleFileNameW( NULL, exePath, MAX_PATH ) > 0 )
	{
		STARTUPINFOW si;
		PROCESS_INFORMATION pi;
		ZeroMemory( &si, sizeof( si ) );
		ZeroMemory( &pi, sizeof( pi ) );
		si.cb = sizeof( si );
		if( CreateProcessW( exePath, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi ) )
		{
			CloseHandle( pi.hProcess );
			CloseHandle( pi.hThread );
		}
	}
#endif
	if( TheGameEngine )
		TheGameEngine->setQuitting( TRUE );
}

//-------------------------------------------------------------------------------------------------
/** options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType OptionsMenuSystem( GameWindow *window, UnsignedInt msg, 
																				WindowMsgData mData1, WindowMsgData mData2 )
{
	static NameKeyType buttonBack = NAMEKEY_INVALID;
	static NameKeyType buttonDefaults = NAMEKEY_INVALID;
	static NameKeyType buttonAccept = NAMEKEY_INVALID;
	static NameKeyType buttonReplayMenu = NAMEKEY_INVALID;

	switch( msg ) 
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{

			// get ids for our children controls
			buttonBack = TheNameKeyGenerator->nameToKey( AsciiString("OptionsMenu.wnd:ButtonBack") );
			buttonDefaults = TheNameKeyGenerator->nameToKey( AsciiString("OptionsMenu.wnd:ButtonDefaults") );
			buttonAccept = TheNameKeyGenerator->nameToKey( AsciiString("OptionsMenu.wnd:ButtonAccept") );

			break;

		}  // end create

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{

			break;

		}  // end case

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			return MSG_HANDLED;

		}  // end input

		//---------------------------------------------------------------------------------------------
		case GEM_UPDATE_TEXT:
		case GEM_EDIT_DONE:
		{
			lookSyncSearch();
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GCM_SELECTED:
			{
				if(ignoreSelected)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				if( OptionsHotkeysSystem( msg, control ) )
					break;

				if( lookViewPicked( control ) )
				{
				}
				else if (controlID == comboBoxDetailID)
				{
					Int index = CUSTOMDETAIL;
					GadgetComboBoxGetSelectedPos( comboBoxDetail, &index );
					showDetailPreset( index );
					updateDetailNote();
				}
				else if( controlID == comboBoxMonitorID )
				{
					// another monitor offers other sizes; keep the picked one where it has it
					Int index = -1;
					GadgetComboBoxGetSelectedPos( comboBoxResolution, &index );
					const Bool picked = ( index >= 0 && index < menuModeCount );
					fillResolutionList( selectedMonitor(),
															picked ? menuModes[ index ].width : TheDisplay->getWidth(),
															picked ? menuModes[ index ].height : TheDisplay->getHeight() );
				}
				else if( isGraphicsQualityControl( control ) )
				{
					markDetailCustom();
				}

				// picking borderless greys the resolution list out, the other two hand it back
				updateResolutionEnabled();
				updateResolutionNote();
				// a choice another row waits on: window mode, water style
				lookRefreshRows();
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GSM_SLIDER_TRACK:
		case GSM_SLIDER_DONE:
		{
			if( ignoreSelected )
				break;

			updateSliderReadouts();
			// the quality slider sets the controls rather than being one of them, so it never makes Custom itself
			if( (GameWindow *)mData1 == graphicsQualitySlider() )
				showGraphicsQualityStep( GadgetSliderGetPosition( (GameWindow *)mData1 ) );
			else if( isGraphicsDetailControl( (GameWindow *)mData1 ) || isGraphicsQualityControl( (GameWindow *)mData1 ) )
				markDetailCustom();
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{
			if(ignoreSelected)
				break;
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			for( Int page = 0; page < OPTIONS_PAGE_COUNT; ++page )
				if( controlID == optionsTabID[ page ] )
				{
					lookRailClicked( page );
					return MSG_HANDLED;
				}
			if( OptionsHotkeysSystem( msg, control ) )
				return MSG_HANDLED;
			if( lookClicked( control ) )
				return MSG_HANDLED;
			// a box another row waits on: Cast Shadows, Legacy Sound
			if( BitTest( control->winGetStyle(), GWS_CHECK_BOX ) )
				lookRefreshRows();
			// Heat Haze's box is EA's heat shimmer as well, which keeps its own row
			if( control == findOptionWidget( *findOptionDef( "HeatHaze" ) ) && checkHeatEffects && !lookLocked( checkHeatEffects ) )
				GadgetCheckBoxSetChecked( checkHeatEffects, GadgetCheckBoxIsChecked( control ) );

			if( controlID == buttonBack )
			{
				if( lookAnyDirty() )
				{
					MessageBoxYesNo( TheGameText->fetch( "GUI:OptionsDiscardTitle" ),
						TheGameText->fetch( "GUI:OptionsDiscardMsg" ), lookDiscardAndClose, NULL );
				}
				else
				{
					lookDiscardAndClose();
				}

			}  // end if
			else if (controlID == buttonAccept )
			{
				const Bool needsRestart = lookAnyRestartDirty();
				s_lookAudioPreviewed = FALSE;
				saveOptions();
				// Hotkeys.ini, and every key read again from it
				OptionsHotkeysSave();

				// the command bar rebuilds its grid letters on its next update
				if( TheControlBar )
					TheControlBar->markUIDirty();

				if (pref)
				{
					pref->write();
					delete pref;
					pref = NULL;
				}

				comboBoxLANIP = NULL;
				comboBoxOnlineIP = NULL;
				
				if(!TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
					destroyQuitMenu(); // if we're in a game, the change res then enter the same kind of game, we nee the quit menu to be gone.


				if(GameSpyIsOverlayOpen(GSOVERLAY_OPTIONS))
				{
					GameSpyCloseOverlay(GSOVERLAY_OPTIONS);
					applyPendingShellRebuild();
				}
				else
				{
					DestroyOptionsLayout();
					applyPendingShellRebuild();
					if (dispChanged)
					{
						DoResolutionDialog();
					}
					else if( needsRestart )
					{
						MessageBoxYesNo( TheGameText->fetch( "GUI:OptionsRestartTitle" ),
							TheGameText->fetch( "GUI:OptionsRestartMsg" ), lookRestartGameNow, NULL );
					}
				}

			}
			else if (controlID == buttonDefaults )
			{
				setDefaults();
				showClassicDefaults();
			}
			else if( control == classicGraphicsCheckBox() )
			{
				showClassicGraphicsChoice();
			}
			else if( isGraphicsDetailControl( control ) || isGraphicsQualityControl( control ) )
			{
				markDetailCustom();
			}
			else if(controlID == checkDrawAnchorID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheInGameUI->setDrawRMBScrollAnchor(true);
          	(*pref)["DrawScrollAnchor"] = "Yes";
        }
				else
        {
          	TheInGameUI->setDrawRMBScrollAnchor(false);
          	(*pref)["DrawScrollAnchor"] = "No";
        }
      }
			else if(controlID == checkMoveAnchorID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheInGameUI->setMoveRMBScrollAnchor(true);
          	(*pref)["MoveScrollAnchor"] = "Yes";
        }
				else
        {
          	TheInGameUI->setMoveRMBScrollAnchor(false);
          	(*pref)["MoveScrollAnchor"] = "No";
        }
      }
			else if(controlID == checkSaveCameraID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheWritableGlobalData->m_saveCameraInReplay = true;
          	(*pref)["SaveCameraInReplays"] = "yes";
        }
				else
        {
          	TheWritableGlobalData->m_saveCameraInReplay = false;
          	(*pref)["SaveCameraInReplays"] = "no";
        }
      }
			else if(controlID == checkUseCameraID )
      {
        if( GadgetCheckBoxIsChecked( control ) )
        {
          	TheWritableGlobalData->m_useCameraInReplay = true;
          	(*pref)["UseCameraInReplays"] = "yes";
        }
				else
        {
          	TheWritableGlobalData->m_useCameraInReplay = false;
          	(*pref)["UseCameraInReplays"] = "no";
        }
      }
			else if (controlID == buttonFirewallRefreshID)
			{
				// setting the behavior to unknown will force the firewall helper to detect the firewall behavior
				// the next time we log into gamespy/WOL/whatever.
				char num[16];
				num[0] = 0;
				TheWritableGlobalData->m_firewallBehavior = FirewallHelperClass::FIREWALL_TYPE_UNKNOWN;
				snprintf(num, sizeof(num), "%d", (Int)TheGlobalData->m_firewallBehavior);
				AsciiString numstr;
				numstr = num;
				(*pref)["FirewallBehavior"] = numstr;
				s_lookTested = TRUE;
				// asked once is asked: the key greys and its row says the test waits for the sign-in
				buttonFirewallRefresh->winEnable( FALSE );
			}
			break;

		}  // end selected

		default:
			return MSG_IGNORED;

	}  // end switch

	return MSG_HANDLED;

}  // end OptionsMenuSystem
