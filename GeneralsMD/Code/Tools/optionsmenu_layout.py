#!/usr/bin/env python3
"""Lay the options screen out in the menu language, authored at 1920x1080.

The design is experiments/proofs/2026-11-24/screens/settings/README-settings.md in the wrapper
(menu package 8 of docs/plans/MENU-REDESIGN.md): frame A's panel on 32,28 to 1888,1052, a rail of
eight tabs down the left with Look and Quality under them, one column of rows in the middle and the
pane on the right that explains whatever row the pointer or the focus is on.

Eight pages: System, Graphics, World, Effects, Audio, Controls, Interface, Hotkeys.  Each is a list of
groups, each group a head and its rows, a group's first rows before its second-tier ones, the way the
plan orders them.  A row is a container window named Row<Stem> holding its label and its control, so the code moves, hides and lights a row as one; its TEXT is the
label key the pane names it by, and OPTIONTIP:<Stem> in Patch.str is the pane's two sentences.  The
Audio page's six volumes are faders, Fader<Stem>, drawn by the code over the six sliders it keeps
hidden.  Everything that is a line, a frame, a state or a figure is drawn by OptionsMenu.cpp; this
file holds where the windows stand and which ones exist.

Every row of a page stands in the column; there is no fold (the owner, 2026-11-27: scroll, not More).
The rows of this file stand as the screen opens, a long page's last rows past the body's foot.
OptionsMenu.cpp lays a page out again whenever a row goes (a second monitor unplugged, a borderless
window owning edge scrolling) or the page scrolls under the wheel, taking the rows in the order of
their top edges here.

    python optionsmenu_layout.py <OptionsMenuClassic.wnd in> <out>
    python optionsmenu_layout.py touch <OptionsMenuClassic.wnd in> <OptionsMenuClassicTouch.wnd out>

The second is the phone's screen (TOUCH below), made from the desktop's master; the window manager
opens it in its place while TheGlobalData->m_touchControls is on.  The input is the tracked master (Shell.cpp opens OptionsMenuClassic.wnd), at 800x600 before package
8 and at 1920x1080 since; a layout still at 800x600 is first scaled to the 1920x1080 grid.  Running
it on its own output changes nothing.  The retail OptionsMenu.wnd in WindowZH.big was the input of
the tabbed layout before this one (git history of this file).

    python optionsmenu_layout.py selfcheck

reads the tracked files back and checks they agree: every widget TheOptionCatalog names is in the
layout, every row has its pane sentences in English and Turkish, every window is authored at
1920x1080, no two visible windows in one container overlap, and the script reproduces the tracked
file byte for byte.  Run by CTest as
optionsmenu_selfcheck.  Layouts are not in the multiplayer INI checksum.
"""

import os
import re
import sys

import wndlayout
from wndlayout import clone

WIDE = (1920, 1080)

# frame A and the rects of README-settings.md, "Rects at 1920x1080"
PANEL = (32, 28, 1888, 1052)
TITLE = (60, 46, 660, 94)
VERSION = (1260, 46, 1860, 94)
RULE = (34, 110, 1886, 112)
BODY_TOP, BODY_BOTTOM = 132, 954
ROWS_TOP = 186
ADVANCED_BUTTON = (1152, 132, 1340, 172)
# the keys that walk a search's matches, beside its count over the rows
SEARCH_STEPS = ((1028, 132, 1068, 172), (1076, 132, 1116, 172))
SEARCH_STEP_NAMES = ("ButtonSearchPrevious", "ButtonSearchNext")
RAIL_LEFT, RAIL_RIGHT = 60, 360
# the search heads the rail, its magnifier drawn in the 40 px left of the entry
SEARCH_BOX = (100, 132, 360, 172)
# the tree under it: a page's tab closed; the code grows the open one over its sections, down to RAIL_BOTTOM
RAIL_TOP, RAIL_BOTTOM = 188, 762
TAB_HEIGHT, TAB_PITCH = 46, 52
LOOK_TOP, LOOK_BOTTOM = 804, 840
LOOK_BOXES = ((60, 206), (214, 360))
QUALITY_SLIDER = (60, 880, 360, 904)
ROWS_LEFT, ROWS_RIGHT = 388, 1340
LABEL_LEFT, LABEL_RIGHT = 404, 928
CONTROL_LEFT, CONTROL_RIGHT = 940, 1324
SLIDER_LEFT, SLIDER_RIGHT = 944, 1220
READOUT_LEFT = 1236
ROW_HEIGHT, HEAD_HEIGHT, GROUP_GAP = 40, 36, 16
BUTTON_ROW_HEIGHT = 48
FADER_MIN = 300
PANE = (1364, 132, 1860, 954)
KEYS_TOP, KEYS_BOTTOM = 980, 1032
DEFAULTS_KEY = (60, 340)
BACK_KEY = (1296, 1536)
ACCEPT_KEY = (1560, 1860)


class Geometry(object):
    """Where the windows stand on the 1920x1080 board: the desktop's, or the phone's."""

    def __init__(self, **values):
        self.__dict__.update(values)


DESKTOP = Geometry(
    PANEL=PANEL, TITLE=TITLE, VERSION=VERSION, RULE=RULE, BODY_TOP=BODY_TOP, BODY_BOTTOM=BODY_BOTTOM,
    ROWS_TOP=ROWS_TOP, SEARCH_BOX=SEARCH_BOX, SEARCH_STEPS=SEARCH_STEPS, ADVANCED_BUTTON=ADVANCED_BUTTON,
    RAIL_TOP=RAIL_TOP, RAIL_BOTTOM=RAIL_BOTTOM, RAIL_LEFT=RAIL_LEFT, RAIL_RIGHT=RAIL_RIGHT, TAB_HEIGHT=TAB_HEIGHT, TAB_PITCH=TAB_PITCH,
    LOOK_TOP=LOOK_TOP, LOOK_BOTTOM=LOOK_BOTTOM, LOOK_BOXES=LOOK_BOXES, QUALITY_SLIDER=QUALITY_SLIDER,
    ROWS_LEFT=ROWS_LEFT, ROWS_RIGHT=ROWS_RIGHT, PAGE_RIGHT=ROWS_RIGHT, LABEL_LEFT=LABEL_LEFT, LABEL_RIGHT=LABEL_RIGHT,
    CONTROL_LEFT=CONTROL_LEFT, CONTROL_RIGHT=CONTROL_RIGHT, SLIDER_LEFT=SLIDER_LEFT, SLIDER_RIGHT=SLIDER_RIGHT,
    READOUT_LEFT=READOUT_LEFT, READOUT_UNDER_LABEL=False, ROW_HEIGHT=ROW_HEIGHT, HEAD_HEIGHT=HEAD_HEIGHT, GROUP_GAP=GROUP_GAP,
    BUTTON_ROW_HEIGHT=BUTTON_ROW_HEIGHT, FADER_MIN=FADER_MIN, PANE=PANE,
    # the two columns of check boxes in Notifications
    HALF_LEFTS=(388, 864), HALF_WIDTH=468, HALF_HEIGHT=32,
    # a combo or an entry, a slider and the test's key inside their row; the test key's width
    CONTROL_INSET=4, SLIDER_INSET=8, BUTTON_INSET=4, BUTTON_WIDTH=160,
    # the air the last fader leaves before the column's right edge, where a long page's track runs
    FADER_END_AIR=0,
    DEFAULTS=(DEFAULTS_KEY[0], KEYS_TOP, DEFAULTS_KEY[1], KEYS_BOTTOM),
    BACK=(BACK_KEY[0], KEYS_TOP, BACK_KEY[1], KEYS_BOTTOM),
    ACCEPT=(ACCEPT_KEY[0], KEYS_TOP, ACCEPT_KEY[1], KEYS_BOTTOM),
    HIDDEN_TABS=())

# The phone's screen (docs/plans/ANDROID-TOUCH-MENUS.md in the wrapper), OptionsMenuClassicTouch.wnd,
# which the window manager opens in place of the desktop's while TheGlobalData->m_touchControls is on.
# The same windows and names on the same 1920x1080 board, so the code's board rects serve both; sized in
# dp, the screen's height over 460.8, 2.34 board pixels: a target 48 dp (112), a list row 56 (131), a gap
# 8 (19), a primary key 64 by 200 (150 by 469).  The BACK key at the top left with the title beside it
# and Defaults at the top right, the rail of tabs under BACK down to the foot (Hotkeys is no phone's
# page), Look and Quality in the foot between the rail and Accept, which stands at the bottom right under
# the right thumb.  Everything stands inside the 36 dp (84 px) side inset of a 1920 wide screen, the
# camera hole's and the Back swipe's: the panel's edge on it, the windows 28 inside.  OptionsMenu.cpp
# holds the same numbers (TOUCH_* and lookUseTouchGeometry).
TOUCH_TARGET = 112                  # 48 dp
TOUCH_ROW = 131                     # 56 dp
TOUCH_GAP = 19                      # 8 dp
# Seven tabs share the rail from the body's top to the keys' foot (152 to 1056), 131 a tab: each 116
# tall, past 48 dp (112.5) whatever a box's edge takes, with 15 between.
TOUCH_TAB, TOUCH_TAB_PITCH = 116, 131
TOUCH_KEYS_TOP, TOUCH_KEYS_BOTTOM = 906, 1056   # 64 dp
TOUCH_LEFT, TOUCH_RIGHT = 112, 1808             # the 84 px inset and 28 of air, both sides
TOUCH_FADER_MIN = 400               # a 48 dp cap with room to travel; OptionsMenu.cpp's TOUCH_FADER_MIN
#
# The control column starts at 768, not the desktop's proportion: a combo 382 wide keeps 269 for its words
# beside the 113 square of its arrow, so an IP address or Stereo Speakers stands whole, and a slider runs
# the column whole, its value drawn under its name (READOUT_UNDER_LABEL).  Look's boxes and the quality
# track are 116 tall, 940 to 1056, so Look's caption and its RESTART badge stand clear between the foot's
# rule (886, OptionsMenu.cpp) and them.  On a screen wider than the board OptionsMenu.cpp stretches
# everything between the rail and the pane's right (optionsTouchX).
#
# A long page's scroll bar is a thumb's width (24 dp, 56) at 1112 to 1168, between the rows, which end at
# 1096, and the pane; the page window reaches 1176 so the bar is its own and takes the finger (lookPageInput).
TOUCH = Geometry(
    PANEL=(84, 8, 1836, 1072), TITLE=(400, 16, 1000, 128), VERSION=(1000, 16, 1504, 128), RULE=(86, 140, 1834, 142),
    BODY_TOP=152, BODY_BOTTOM=882, ROWS_TOP=280,
    SEARCH_BOX=(424, 152, 940, 264), SEARCH_STEPS=(), ADVANCED_BUTTON=(956, 152, 1160, 264),
    RAIL_TOP=152, RAIL_BOTTOM=TOUCH_KEYS_BOTTOM,
    RAIL_LEFT=TOUCH_LEFT, RAIL_RIGHT=400, TAB_HEIGHT=TOUCH_TAB, TAB_PITCH=TOUCH_TAB_PITCH,
    LOOK_TOP=940, LOOK_BOTTOM=1056, LOOK_BOXES=((424, 624), (640, 840)), QUALITY_SLIDER=(872, 940, 1307, 1056),
    ROWS_LEFT=424, ROWS_RIGHT=1096, PAGE_RIGHT=1176, LABEL_LEFT=440, LABEL_RIGHT=760,
    CONTROL_LEFT=768, CONTROL_RIGHT=1086, SLIDER_LEFT=772, SLIDER_RIGHT=1086,
    READOUT_LEFT=1040, READOUT_UNDER_LABEL=True, ROW_HEIGHT=TOUCH_ROW, HEAD_HEIGHT=64, GROUP_GAP=TOUCH_GAP,
    BUTTON_ROW_HEIGHT=TOUCH_ROW, FADER_MIN=TOUCH_FADER_MIN, PANE=(1184, 152, TOUCH_RIGHT, 882),
    HALF_LEFTS=(424, 764), HALF_WIDTH=332, HALF_HEIGHT=TOUCH_TARGET,
    CONTROL_INSET=9, SLIDER_INSET=9, BUTTON_INSET=9, BUTTON_WIDTH=240, FADER_END_AIR=24,
    DEFAULTS=(1520, 16, TOUCH_RIGHT, 128),
    BACK=(TOUCH_LEFT, 16, 376, 128),
    ACCEPT=(1339, TOUCH_KEYS_TOP, TOUCH_RIGHT, TOUCH_KEYS_BOTTOM),
    HIDDEN_TABS=("TabNew", "TabHotkeys"))

# New's cards, one under the other: OptionsMenu.cpp's LookNews table says which settings they tell of, and
# draws each from its key's rect out to the rows' right edge.
NEWS_CARDS = 8
NEWS_TOP, NEWS_PITCH, NEWS_HEIGHT = 188, 97, 89
NEWS_OPEN_RIGHT = 1268
NEWS_CLOSE = (1276, 24, 1316, 64)       # its top and bottom from the card's top

#   (page, tab, tab caption)
TABS = [
    ("PageNew",       "TabNew",       "GUI:OptionsTabNew"),
    ("PageSystem",    "TabSystem",    "GUI:OptionsTabGeneral"),
    ("PageGraphics",  "TabGraphics",  "GUI:OptionsTabGraphics"),
    ("PageAudio",     "TabAudio",     "GUI:OptionsTabAudio"),
    ("PageControls",  "TabControls",  "GUI:OptionsTabControls"),
    ("PageInterface", "TabInterface", "GUI:OptionsTabInterface"),
    ("PageHotkeys",   "TabHotkeys",   "GUI:OptionsTabHotkeys"),
]
# The rail's line under each tab's name is its group heads joined, which the code shortens (Frame
# rate to FPS, GUI:OptionsHeadFrameRate_Short) and then drops the last of; it needs no key of its own.


# A row, by kind:
#   check   (stem, "check", check box)                     the box is the whole row; its caption the label
#   combo   (stem, "combo", label, combo box)
#   entry   (stem, "entry", label, text entry)
#   slider  (stem, "slider", label, slider, readout)
#   button  (stem, "button", push button)                  the connection test
#   fader   (stem, "fader", label, slider, readout)        Audio's volumes, drawn upright by the code
#   half    (stem, "half", check box, column)              Notifications' two columns; the code slides the
#                                                          second to the first's place where that is empty
# with ("more",) appended for a row of the plan's second tier, which stood behind the More fold until
# 2026-11-27 and now only marks the order: it stands after its group's first rows.
def check(stem, name, *more):
    return (stem, "check", name) + more


def combo(stem, label, name, *more):
    return (stem, "combo", label, name) + more


def entry(stem, label, name, *more):
    return (stem, "entry", label, name) + more


def slider(stem, label, name, readout, *more):
    return (stem, "slider", label, name, readout) + more


def pair(stem, column):
    """A check box in one of its section's two columns, 0 or 1, its word beside it."""
    return (stem, "half", "Check%s" % stem, column)


MORE = "more"

# The Notifications boxes, the catalog's Feed and Ping rows (2026-12-22), in the feed's order of weight and
# the ping wheel's clockwise one.
#   (stem, text key)
FEED_BOXES = [
    ("FeedDefeated", "GUI:NoticeDefeated"), ("FeedBuilt", "GUI:GraphSuperweaponBuilt"),
    ("FeedReady", "GUI:NoticeReady"), ("FeedFired", "GUI:GraphSuperweaponFired"),
    ("FeedPower", "GUI:GraphGeneralPower"), ("FeedRank", "GUI:GraphPromotion"), ("FeedHero", "GUI:NoticeHero"),
    ("FeedCaptured", "GUI:NoticeCaptured"), ("FeedBounty", "GUI:NoticeBounty"), ("FeedMoney", "GUI:NoticeMoney"),
    ("FeedBuilders", "GUI:NoticeBuilders"),
]
PING_BOXES = [(stem, "GUI:%s" % stem) for stem in (
    "PingLook", "PingAttack", "PingHelp", "PingDefend", "PingScout", "PingEnemy", "PingDanger", "PingOnMyWay")]

#   (page, [(head key, [rows])]) in the plan's order: SETTINGS-PLAN.md, "The new order", with the
#   eight tabs and groups of settings.py's TABS
GROUP_LAYOUT = [
    ("PageSystem", [
        ("GUI:OptionsHeadGame", [
            combo("Language", "LabelLanguage", "ComboBoxLanguage"),
            combo("MenuBackground", "LabelMenuBackground", "ComboBoxMenuBackground"),
            combo("GameSpeedMissions", "LabelGameSpeedMissions", "ComboGameSpeedMissions"),
            check("SkipIntro", "CheckSkipIntro"),
            check("SkipCutscenes", "CheckSkipCutscenes"),
            check("DisableAIContent", "CheckDisableAIContent", MORE),
            check("SaveCamera", "CheckBoxSaveCamera", MORE),
            check("UseCamera", "CheckBoxUseCamera", MORE)]),
        ("GUI:OptionsHeadScreen", [
            combo("Resolution", "ResolutionLabel", "ComboBoxResolution"),
            combo("WindowMode", "LabelWindowMode", "ComboBoxWindowMode"),
            combo("Monitor", "LabelMonitor", "ComboBoxMonitor"),
            combo("FrameRateLimit", "LabelFrameRateLimit", "ComboBoxFrameRateLimit"),
            check("VSync", "CheckVSync"),
            combo("LowLatency", "LabelLowLatency", "ComboBoxLowLatency"),
            check("FrameGeneration", "CheckFrameGeneration"),
            slider("Gamma", "GammaLabel", "SliderGamma", "ValueGamma"),
            combo("FullscreenScaling", "LabelFullscreenScaling", "ComboBoxFullscreenScaling", MORE),
            check("SmoothMotion", "CheckSmoothMotion", MORE)]),
        ("GUI:OptionsHeadNetwork", [
            combo("LANIP", "StaticTextLANIpAddresses", "ComboBoxIP", MORE),
            entry("FirewallPortOverride", "StaticTextFirewallPortOverride", "TextEntryFirewallPortOverride", MORE),
            combo("OnlineIP", "StaticTextOnlineIpAddresses", "ComboBoxOnlineIP", MORE),
            check("SendDelay", "CheckSendDelay", MORE),
            entry("HTTPProxy", "StaticTextHTTPProxy", "TextEntryHTTPProxy", MORE),
            ("ConnectionTest", "button", "ButtonFirewallRefresh", MORE)])]),

    ("PageGraphics", [
        ("GUI:OptionsHeadDetail", [
            slider("TextureResolution", "LabelTextureResolution", "LowResSlider", "ValueTextureResolution"),
            combo("GraphicsApi", "LabelGraphicsApi", "ComboBoxGraphicsApi"),
            combo("MSAA", "LabelMSAA", "ComboBoxMSAA"),
            slider("RenderScale", "LabelRenderScale", "SliderRenderScale", "ValueRenderScale"),
            combo("Upscaler", "LabelUpscaler", "ComboBoxUpscaler"),
            slider("Sharpening", "LabelSharpening", "SliderSharpening", "ValueSharpening"),
            combo("DepthOfField", "LabelDepthOfField", "ComboBoxDepthOfField"),
            check("HDTextures", "CheckHDTextures"),
            check("DetailedModels", "CheckDetailedModels"),
            combo("ShadowQuality", "LabelShadowQuality", "ComboBoxShadowQuality"),
            slider("SunSize", "LabelSunSize", "SliderSunSize", "ValueSunSize"),
            slider("TracedLightResolution", "LabelTracedLightResolution", "SliderTracedLightResolution", "ValueTracedLightResolution"),
            slider("LightBounces", "LabelLightBounces", "SliderLightBounces", "ValueLightBounces"),
            check("RayDenoiser", "CheckRayDenoiser"),
            check("CastShadows", "Check3DShadows"),
            combo("TextureFiltering", "LabelTextureFiltering", "ComboBoxTextureFiltering", MORE),
            check("CloudShadows", "CheckCloudShadows", MORE)]),
        ("GUI:OptionsHeadWorldEffects", [
            combo("LightingStyle", "LabelLightingStyle", "ComboBoxLightingStyle"),
            check("UnitContrast", "CheckUnitContrast"),
            combo("Bloom", "LabelBloom", "ComboBoxBloom"),
            combo("WaterStyle", "LabelWaterStyle", "ComboBoxWaterStyle"),
            combo("Smoke", "LabelSmoke", "ComboBoxSmoke"),
            # toxin and radiation clouds, hidden for the Quality slider alone until the owner asked for it back (2026-12-18)
            combo("CloudStyle", "LabelCloudStyle", "ComboBoxCloudStyle"),
            combo("ParticleCap", "LabelParticleCap", "ComboBoxParticleCap"),
            check("Weather", "CheckWeather"),
            check("SnowCover", "CheckSnowCover"),
            check("Ragdoll", "CheckRagdoll"),
            check("StructureCollapse", "CheckStructureCollapse"),
            check("KeepWrecks", "CheckKeepWrecks"),
            combo("FoliageQuality", "LabelFoliageQuality", "ComboBoxFoliageQuality"),
            combo("SunShafts", "LabelSunShafts", "ComboBoxSunShafts", MORE),
            check("AmbientOcclusion", "CheckAmbientOcclusion", MORE),
            check("MapLight", "CheckMapLight", MORE),
            check("Atmosphere", "CheckAtmosphere", MORE),
            check("ShowProps", "CheckShowProps", MORE),
            check("TerrainRelief", "CheckTerrainRelief", MORE),
            check("SmoothWater", "CheckSmoothWater", MORE),
            check("Firelight", "CheckFirelight", MORE),
            check("HeatHaze", "CheckHeatHaze", MORE),
            check("GroundMarks", "CheckGroundMarks", MORE),
            # Modern water's tiers, which only the Linux renderer draws: shown there, gone elsewhere
            combo("WaterFftResolution", "LabelWaterFftResolution", "ComboBoxWaterFftResolution", MORE),
            combo("WaterRefractionQuality", "LabelWaterRefractionQuality", "ComboBoxWaterRefractionQuality", MORE),
            check("MapAwareWaveHeading", "CheckMapAwareWaveHeading", MORE),
            check("UnderwaterClarity", "CheckUnderwaterClarity", MORE),
            combo("Reflections", "LabelReflections", "ComboBoxReflections", MORE),
            combo("WaterReflectionDetail", "LabelWaterReflectionDetail", "ComboBoxWaterReflectionDetail", MORE)])]),

    ("PageAudio", [
        ("GUI:OptionsHeadVolume", [
            ("MasterVolume", "fader", "LabelMasterVolume", "SliderMasterVolume", "ValueMasterVolume"),
            ("MusicVolume", "fader", "MusicVolumeLabel", "SliderMusicVolume", "ValueMusicVolume"),
            ("SFXVolume", "fader", "SFXVolumeLabel", "SliderSFXVolume", "ValueSFXVolume"),
            ("VoiceVolume", "fader", "VoiceVolumeLabel", "SliderVoiceVolume", "ValueVoiceVolume"),
            ("AmbientVolume", "fader", "LabelAmbientVolume", "SliderAmbientVolume", "ValueAmbientVolume"),
            ("AnnouncerVolume", "fader", "LabelAnnouncerVolume", "SliderAnnouncerVolume", "ValueAnnouncerVolume")]),
        ("GUI:OptionsHeadOutput", [
            combo("AudioDevice", "LabelAudioDevice", "ComboBoxAudioDevice"),
            check("MuteInBackground", "CheckMuteInBackground"),
            combo("SpeakerType", "LabelSpeakerType", "ComboBoxSpeakerType", MORE)]),
        ("GUI:OptionsHeadMix", [
            check("IncomeSound", "CheckIncomeSound", MORE),
            check("LegacySound", "CheckLegacySound", MORE),
            check("DynamicMusic", "CheckDynamicMusic", MORE)])]),

    ("PageControls", [
        ("GUI:OptionsHeadCamera", [
            slider("ScrollSpeed", "ScrollSpeedLabel", "SliderScrollSpeed", "ValueScrollSpeed"),
            slider("ZoomSpeed", "LabelZoomSpeed", "SliderZoomSpeed", "ValueZoomSpeed"),
            slider("TouchDragSpeed", "LabelTouchDragSpeed", "SliderTouchDragSpeed", "ValueTouchDragSpeed"),
            check("ZoomToCursor", "CheckZoomToCursor"),
            check("CameraShake", "CheckCameraShake"),
            check("ScreenFlashes", "CheckScreenFlashes"),
            check("StartAtMaxZoom", "CheckStartAtMaxZoom", MORE),
            check("IdleWorkerCamera", "CheckIdleWorkerCamera", MORE),
            check("EdgeScrollWindowed", "CheckEdgeScrollWindowed", MORE),
            check("IsometricCamera", "CheckIsometricCamera", MORE),
            check("DrawAnchor", "CheckBoxDrawAnchor", MORE),
            check("MoveAnchor", "CheckBoxMoveAnchor", MORE)]),
        ("GUI:OptionsHeadOrders", [
            # EA's Alternate Mouse Setup, each mouse's own box (2026-11-28), not a catalog row
            check("AlternateMouse", "CheckAlternateMouse"),
            check("Retaliation", "Retaliation"),
            check("FormationDrag", "CheckFormationDrag"),
            check("DoubleClickAttackMove", "CheckDoubleClickAttackMove", MORE),
            slider("DragTolerance", "LabelDragTolerance", "SliderDragTolerance", "ValueDragTolerance", MORE)]),
        ("GUI:OptionsHeadBuilding", [
            check("BuildWithoutWorker", "CheckBuildWithoutWorker"),
            check("GridBuild", "CheckGridBuild", MORE),
            check("SnapBuildNeighbour", "CheckSnapBuildNeighbour", MORE),
            check("NudgeBuild", "CheckNudgeBuild", MORE)]),
        ("GUI:OptionsHeadDevices", [
            check("ChromaLighting", "CheckChromaLighting", MORE)])]),

    ("PageInterface", [
        ("GUI:OptionsHeadBar", [
            combo("TouchLayout", "LabelTouchLayout", "ComboBoxTouchLayout"),
            combo("HudLayout", "LabelHudLayout", "ComboBoxHudLayout"),
            check("GroupProduction", "CheckGroupProduction"),
            slider("MinimapSize", "LabelMinimapSize", "SliderMinimapSize", "ValueMinimapSize"),
            check("AllyViews", "CheckAllyViews"),
            check("NetBox", "CheckNetBox"),
            combo("IncomeReadout", "LabelIncomeReadout", "ComboBoxIncomeReadout", MORE),
            combo("HudWidth", "LabelHudWidth", "ComboBoxHudWidth", MORE),
            slider("MenuTransitionSpeed", "LabelMenuTransitionSpeed", "SliderMenuTransitionSpeed",
                   "ValueMenuTransitionSpeed", MORE)]),
        ("GUI:OptionsHeadMarkers", [
            combo("HealthBars", "LabelHealthBars", "ComboBoxHealthBars"),
            combo("PlayerColors", "LabelPlayerColors", "ComboBoxPlayerColors"),
            check("SelectionOutlines", "CheckSelectionOutlines"),
            check("OrderLines", "CheckOrderLines"),
            check("DamageNumbers", "CheckDamageNumbers"),
            combo("ProductionBadge", "LabelProductionBadge", "ComboBoxProductionBadge"),
            combo("TargetMarkers", "LabelTargetMarkers", "ComboBoxTargetMarkers", MORE),
            check("HitFlash", "CheckHitFlash", MORE),
            check("BehindBuilding", "CheckBehindBuilding", MORE),
            combo("HealthBarColors", "LabelHealthBarColors", "ComboBoxHealthBarColors", MORE),
            check("AircraftAltitudeLine", "CheckAircraftAltitudeLine", MORE),
            check("EmptyBuildingPips", "CheckEmptyBuildingPips", MORE)]),
        ("GUI:OptionsHeadNotifications",
            [pair(stem, 0) for stem, _text in FEED_BOXES] + [pair(stem, 1) for stem, _text in PING_BOXES])]),
]

# the rail's two choices, not rows: their pane sentences are OPTIONTIP:Look and OPTIONTIP:Quality
RAIL_STEMS = ["Look", "Quality"]

# Controls whose catalog row was removed: a master that still holds one loses it on the next run.
# The two 45 degree snap boxes went when Ctrl became the step (GitHub #292, #300, 2026-12-12), the four
# foliage boxes when Foliage Quality took their place (2026-12-19).
RETIRED_CONTROLS = ("CheckSnapCamera45", "CheckSnapBuild45", "CheckGroundFoliage", "CheckEnhancedGrass",
                    "CheckEnhancedTrees", "CheckLeafLightingMotion")

# Controls a merge, the rail, or the Quality preset took off the screen.  They stay, hidden, as the model
# the code reads and writes: a catalog row keeps its widget and its Options.ini key, so nobody's choice
# changes and the Quality slider still drives them.
#   (page, name)
HIDDEN_MODELS = [
    ("PageSystem", "ResolutionNote"),
    ("PageSystem", "AntiAliasingLabel"),
    ("PageSystem", "ComboBoxAntiAliasing"),
    ("PageGraphics", "DetailLabel"),
    ("PageGraphics", "ComboBoxDetail"),
    ("PageGraphics", "DetailNote"),
    ("PageGraphics", "LabelGraphicsQuality"),
    ("PageGraphics", "ValueGraphicsQuality"),
    ("PageGraphics", "CheckClassicGraphics"),
    ("PageGraphics", "CheckUnlockFPS"),
    ("PageGraphics", "LabelTextureFilter"),
    ("PageGraphics", "ComboBoxTextureFilter"),
    ("PageGraphics", "LabelAnisotropy"),
    ("PageGraphics", "SliderAnisotropy"),
    ("PageGraphics", "ValueAnisotropy"),
    ("PageGraphics", "CheckWaterReflectionEnabled"),
    ("PageGraphics", "LabelWaterReflection"),
    ("PageGraphics", "ComboBoxWaterReflection"),
    ("PageGraphics", "CheckHeatEffects"),
    # micro-graphics controls driven by the Quality slider
    ("PageGraphics", "Check2DShadows"),
    ("PageGraphics", "CheckInfantryShadows"),
    ("PageGraphics", "CheckProjectileShadows"),
    ("PageGraphics", "CheckPropShadows"),
    ("PageGraphics", "CheckParticleShadows"),
    ("PageGraphics", "CheckVolumetricSmoke"),
    ("PageGraphics", "CheckHemiAmbient"),
    ("PageGraphics", "CheckInternalHdr"),
    ("PageGraphics", "CheckTeamGlow"),
    ("PageGraphics", "CheckGroundLighting"),
    ("PageGraphics", "CheckTreeSway"),
    ("PageGraphics", "CheckNoDynamicLOD"),
    ("PageGraphics", "CheckFullDetailAtDistance"),
    ("PageGraphics", "CheckDebrisTrails"),
    ("PageGraphics", "CheckParticleBounce"),
    ("PageGraphics", "CheckSmokeFireLighting"),
    ("PageGraphics", "CheckExtraAnimations"),
    ("PageGraphics", "CheckWaterFoam"),
    ("PageGraphics", "CheckWaterSplashes"),
    ("PageGraphics", "ParticleCapSlider"),
    ("PageGraphics", "ValueParticleCap"),
]
# merged and preset-driven models the quality slider still sets though hidden (OptionsMenu.cpp, lookMergedModel)
MERGED_MODELS = [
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
]

# The views new to this layout: the two merged lists, cloned beside the models they speak for.
#   (template, name, text key)
NEW_VIEWS = [
    ("LABEL", "LabelTextureFiltering", "GUI:OptionsTextureFiltering"),
    ("COMBO", "ComboBoxTextureFiltering", None),
    ("LABEL", "LabelReflections", "GUI:OptionsReflections"),
    ("COMBO", "ComboBoxReflections", None),
    ("COMBO", "ComboBoxParticleCap", None),
    # Key Grid's Grid Keys box (2026-11-27), the catalog's GridKeys row
    ("CHECK", "CheckGridKeys", "GUI:GridKeys"),
    # the catalog's GroupProduction row, building into a squad, off by default (2026-12-12)
    ("CHECK", "CheckGroupProduction", "GUI:GroupProduction"),
    # the catalog's TerrainRelief row, Ground Relief (2026-11-27)
    ("CHECK", "CheckTerrainRelief", "GUI:TerrainRelief"),
    # the catalog's FoliageQuality row, in the place of the four foliage boxes (2026-12-19)
    ("LABEL", "LabelFoliageQuality", "GUI:FoliageQuality"),
    ("COMBO", "ComboBoxFoliageQuality", None),
    # the catalog's IncomeSound row, the cash ding on a deposit (2026-11-28)
    ("CHECK", "CheckIncomeSound", "GUI:IncomeSound"),
    # the catalog's IncomeReadout row, the income beside the bar's money (2026-11-28)
    ("LABEL", "LabelIncomeReadout", "GUI:IncomeReadout"),
    ("COMBO", "ComboBoxIncomeReadout", None),
    # the catalog's AllyViews row, allies' cameras and mice on the minimap (2026-11-29)
    ("CHECK", "CheckAllyViews", "GUI:AllyViews"),
    # the catalog's SkipIntro and SkipCutscenes rows, no logo and no movies (2026-11-29)
    ("CHECK", "CheckSkipIntro", "GUI:SkipIntro"),
    ("CHECK", "CheckSkipCutscenes", "GUI:SkipCutscenes"),
    ("CHECK", "CheckDisableAIContent", "GUI:DisableAIContent"),
    # the catalog's ScreenFlashes row, a map script's white flash drawn or not (issue 313, 2026-12-12)
    ("CHECK", "CheckScreenFlashes", "GUI:ScreenFlashes"),
    # the catalog's TouchDragSpeed row, how fast two fingers drag the map (2026-12-05); shown under touch only
    ("LABEL", "LabelTouchDragSpeed", "GUI:TouchDragSpeed"),
    ("SLIDER", "SliderTouchDragSpeed", None),
    ("VALUE", "ValueTouchDragSpeed", None),
    # the catalog's RenderScale row, the world drawn at a share of the screen (2026-12-20)
    ("LABEL", "LabelRenderScale", "GUI:RenderScale"),
    ("SLIDER", "SliderRenderScale", None),
    ("VALUE", "ValueRenderScale", None),
    # the photo's rows (2026-12-20): Upscaler, Sharpening, Sun Size and Graphics API
    ("LABEL", "LabelUpscaler", "GUI:Upscaler"),
    ("COMBO", "ComboBoxUpscaler", None),
    ("LABEL", "LabelSharpening", "GUI:Sharpening"),
    ("SLIDER", "SliderSharpening", None),
    ("VALUE", "ValueSharpening", None),
    ("LABEL", "LabelSunSize", "GUI:SunSize"),
    ("SLIDER", "SliderSunSize", None),
    ("VALUE", "ValueSunSize", None),
    ("LABEL", "LabelTracedLightResolution", "GUI:TracedLightResolution"),
    ("SLIDER", "SliderTracedLightResolution", None),
    ("VALUE", "ValueTracedLightResolution", None),
    # the catalog's LightBounces row, the Ray Traced level's bounce light (2026-12-20)
    ("LABEL", "LabelLightBounces", "GUI:LightBounces"),
    ("SLIDER", "SliderLightBounces", None),
    ("VALUE", "ValueLightBounces", None),
    # the catalog's DepthOfField row, a lens in cutscenes and a tilt-shift in play (2026-12-20)
    ("LABEL", "LabelDepthOfField", "GUI:DepthOfField"),
    ("COMBO", "ComboBoxDepthOfField", None),
    # the catalog's RayDenoiser row, the bounce light's edge filter (2026-12-20)
    ("CHECK", "CheckRayDenoiser", "GUI:RayDenoiser"),
    # the catalog's UnitContrast row, units' paint apart from the ground's (2026-12-22)
    ("CHECK", "CheckUnitContrast", "GUI:UnitContrast"),
    ("LABEL", "LabelGraphicsApi", "GUI:GraphicsApi"),
    ("COMBO", "ComboBoxGraphicsApi", None),
    # the catalog's LowLatency row, Reflex or Anti-Lag 2 (2026-12-20)
    ("LABEL", "LabelLowLatency", "GUI:LowLatency"),
    ("COMBO", "ComboBoxLowLatency", None),
    # the catalog's FrameGeneration row, a picture between every two drawn (2026-12-20)
    ("CHECK", "CheckFrameGeneration", "GUI:FrameGeneration"),
    # the catalog's TouchLayout row, the phone's PC or Android match controls (2026-12-11); shown under touch only
    # the menus' map: Zero Hour's, the base game's or a mod's, filled by OptionsMenu.cpp (2026-12-21)
    ("LABEL", "LabelMenuBackground", "GUI:MenuBackground"),
    ("COMBO", "ComboBoxMenuBackground", None),
    ("LABEL", "LabelTouchLayout", "GUI:TouchLayout"),
    ("COMBO", "ComboBoxTouchLayout", None),
    # the catalog's TargetMarkers row, Reforged or Classic power markers (2026-12-07)
    ("LABEL", "LabelTargetMarkers", "GUI:TargetMarkers"),
    ("COMBO", "ComboBoxTargetMarkers", None),
    # the catalog's ProductionBadge row, the badge over a building that is building (2026-12-21)
    ("LABEL", "LabelProductionBadge", "GUI:ProductionBadge"),
    ("COMBO", "ComboBoxProductionBadge", None),
    # the catalog's AnnouncerVolume row, the game modes' announcers on a fader of their own (2026-12-08)
    ("LABEL", "LabelAnnouncerVolume", "GUI:AnnouncerVolume"),
    ("SLIDER", "SliderAnnouncerVolume", None),
    ("VALUE", "ValueAnnouncerVolume", None),
    # the catalog's KeepWrecks row, hulks and ruins lie where they fell (2026-12-22)
    ("CHECK", "CheckKeepWrecks", "GUI:KeepWrecks"),
    # the catalog's SnowCover row, lying snow with tracks through it (2026-12-22)
    ("CHECK", "CheckSnowCover", "GUI:SnowCover"),
] + [("CHECK", "Check%s" % stem, text) for stem, text in FEED_BOXES + PING_BOXES]

# Renamed captions (the plan's renames and the two Turkish words the writing rule forced), and the
# keys under the panel.  A catalog row keeps its own label key; the screen shows these.
#   (control, text key)
TEXT_OVERRIDES = [
    ("CheckNoDynamicLOD", "GUI:OptionsKeepDetail"),
    ("CheckInternalHdr", "GUI:OptionsFireColors"),
    ("CheckDebrisTrails", "GUI:OptionsExplosionDebris"),
    ("CheckParticleBounce", "GUI:OptionsBouncingDebris"),
    ("LabelCloudStyle", "GUI:OptionsToxinClouds"),
    ("CheckHeatHaze", "GUI:OptionsHeatHaze"),
    ("CheckAmbientOcclusion", "GUI:OptionsAmbientOcclusion"),
    ("CheckHDTextures", "GUI:OptionsHDTextures"),
    ("CheckDynamicMusic", "GUI:OptionsDynamicMusic"),
    ("ButtonFirewallRefresh", "GUI:OptionsTest"),
    ("ButtonBack", "GUI:OptionsCancel"),
]
# the pane's name for the test row, which has no label of its own
BUTTON_ROW_KEYS = {"ConnectionTest": "GUI:OptionsConnectionTest"}

# The Hotkeys page: over its top the drawn keyboard with what goes with it (the layout's name, Grid Keys,
# the modifiers, import and export), under it three columns, the commands, the bar of one building or unit
# and the picked command over its keys, and the note at the foot.  Its lists are cloned from the LAN
# lobby's chat list.  OptionsMenuHotkeys.cpp fills all of it in.
#   (name, left, top, right, bottom)
HOTKEY_LIST_SOURCE = "ListboxChatWindowLanGame"
HOTKEY_LAYOUT = ("HotkeyLayout", 372, 132, 704, 168)
# the catalog's GridKeys row, off the Interface page since 2026-12-22 (the owner's)
HOTKEY_GRID_KEYS = ("CheckGridKeys", 720, 132, 928, 168)
HOTKEY_MODIFIERS = [("CheckHotkeyCtrl", 1016, 132, 1096, 168), ("CheckHotkeyAlt", 1104, 132, 1184, 168),
                    ("CheckHotkeyShift", 1192, 132, 1280, 168)]
HOTKEY_IMPORT = ("ComboBoxHotkeyImport", 1304, 132, 1524, 168)
# KEYBOARD_MAP_WIDTH by KEYBOARD_MAP_HEIGHT quarter keys (KeyboardMap.h) at 16.5 by 13.8
HOTKEY_KEYBOARD = ("HotkeyKeyboard", 372, 176, 1860, 520)
HOTKEY_HEAD_TOP = 528
# after the commands' head, over the list's right end
HOTKEY_SHOW_COMMANDS = ("CheckHotkeyCommands", 760, 528, 868, 564)
# 8 under the heads, 16 between a column's parts, 8 between the keys
HOTKEY_COMMANDS = ("ListboxHotkeyCommands", 372, 572, 868, 906)
HOTKEY_FACTION = ("ComboBoxHotkeyFaction", 892, 572, 1136, 608)
HOTKEY_OBJECT = ("ComboBoxHotkeyObject", 1144, 572, 1388, 608)
HOTKEY_BUTTONS = ("ListboxHotkeyButtons", 892, 616, 1388, 906)
HOTKEY_PICKED = ("HotkeyPicked", 1412, 572, 1860, 790)
HOTKEY_NOTE = ("HotkeyNote", 372, 914, 1860, 950)
# what is dragged is drawn over the whole page (BODY_TOP to BODY_BOTTOM); the code shows it for a drag
HOTKEY_GHOST = ("HotkeyGhost", 372, 132, 1860, 954)
HOTKEY_HEADINGS = [("GUI:HotkeysCommands", 372, 744), ("GUI:HotkeysCommandBar", 892, 1388),
                   ("GUI:HotkeysPicked", 1412, 1860)]
#   (name, caption key, left, top, right, bottom)
HOTKEY_KEYS = [("ButtonHotkeyExport", "GUI:HotkeysExport", 1532, 132, 1692, 168),
               ("ButtonHotkeyFolder", "GUI:HotkeysFolder", 1700, 132, 1860, 168),
               ("ButtonHotkeyChange", "GUI:HotkeysChange", 1412, 806, 1860, 852),
               ("ButtonHotkeyClear", "GUI:HotkeysClear", 1412, 860, 1632, 906),
               ("ButtonHotkeyDefault", "GUI:HotkeysDefault", 1640, 860, 1860, 906)]
HOTKEY_COMMAND_COLUMNS = (62, 38)
HOTKEY_BUTTON_COLUMNS = (8, 64, 28)
HOTKEY_STRINGS = ["GUI:HotkeysNone", "GUI:HotkeysPressKey", "GUI:HotkeysPressLetter",
                  "GUI:HotkeysClash", "GUI:HotkeysAlsoOn", "GUI:HotkeysFixed", "GUI:HotkeysGameKey",
                  "GUI:HotkeysMoved", "GUI:HotkeysPick", "GUI:HotkeysOnFixedKey",
                  "GUI:HotkeysButtonMoved", "GUI:HotkeysAlsoOnKey",
                  "GUI:HotkeysShow", "GUI:HotkeysOffLayout",
                  "GUI:HotkeysKeyboard", "GUI:HotkeysImport",
                  "GUI:HotkeysExported", "GUI:HotkeysExportFailed", "GUI:HotkeysNoKeysIn",
                  "GUI:HotkeysImported0", "GUI:HotkeysImported1",
                  "TOOLTIP:HotkeyChange", "TOOLTIP:HotkeyClear", "TOOLTIP:HotkeyDefault"]

# Slider ranges, held to the catalog rows' own bounds by selfcheck.
SLIDER_RANGES = [("SliderAnisotropy", 0, 16), ("SliderDragTolerance", 2, 50),
                 ("SliderAmbientVolume", 0, 100), ("SliderAnnouncerVolume", 0, 100), ("SliderZoomSpeed", 25, 300),
                 ("SliderMenuTransitionSpeed", 25, 400), ("SliderMasterVolume", 0, 100),
                 ("SliderGraphicsQuality", 0, 10), ("SliderMinimapSize", 100, 200),
                 ("SliderTouchDragSpeed", 50, 200), ("ParticleCapSlider", 100, 1000000),
                 ("SliderRenderScale", 50, 100), ("SliderSharpening", 0, 100), ("SliderSunSize", 5, 50),
                 ("SliderTracedLightResolution", 25, 100), ("SliderLightBounces", 0, 8)]

# Strings the code draws besides the rows' own: the rail, the fold, the badges, the pane's blocks,
# the reasons a row is greyed, the merged lists' entries, the connection test.
CODE_STRINGS = (
    ["GUI:OptionsTabGeneral", "GUI:OptionsHeadWorldEffects",
     "GUI:OptionsSearchPlaceholder", "GUI:OptionsSearchEmpty", "GUI:OptionsSearchAt", "GUI:OptionsAdvanced",
     "GUI:OptionsDiscardTitle", "GUI:OptionsDiscardMsg", "GUI:OptionsRestartTitle", "GUI:OptionsRestartMsg",
     "GUI:OptionsLook", "GUI:OptionsLookName", "GUI:OptionsLookClassic", "GUI:OptionsLookReforged",
     "GUI:OptionsQuality", "GUI:OptionsQualityName", "GUI:OptionsLocked", "GUI:OptionsHeadFrameRate_Short",
     "GUI:OptionsBadgeRestart", "GUI:OptionsBadgeNextMap", "GUI:OptionsLegendRestart",
     "GUI:OptionsLegendNextMap",
     "GUI:OptionsValueOn", "GUI:OptionsValueOff", "GUI:OptionsTestNotRun",
     "GUI:OptionsTestDone", "GUI:OptionsReasonReforged", "GUI:OptionsReasonD3D11",
     "GUI:OptionsReasonClassicWater", "GUI:OptionsReasonCastShadows", "GUI:OptionsReasonLegacySound",
     "GUI:OptionsReasonFullscreen", "GUI:OptionsReasonRayTraced", "GUI:OptionsMatchFeed", "GUI:OptionsPingSounds",
     "GUI:OptionsNewsUpdated", "GUI:OptionsNewsCloseAll"]
    + ["GUI:MonthDay%d" % month for month in range(1, 13)]
    + ["GUI:OptionsQualityStep%d" % step for step in range(4)]
    + ["GUI:OptionsFiltering%d" % entry for entry in range(5)]
    + ["GUI:OptionsReflections%d" % entry for entry in range(4)]
    + ["GUI:OptionsParticleCap%d" % entry for entry in range(4)]
    + [key for _control, key in TEXT_OVERRIDES] + list(BUTTON_ROW_KEYS.values())
    + [key for _t, _n, key in NEW_VIEWS if key])

TEMPLATES = {"CHECK": "Retaliation", "LABEL": "DetailLabel", "COMBO": "ComboBoxDetail",
             "BUTTON": "ButtonDefaults", "SLIDER": "SliderZoomSpeed", "VALUE": "ValueZoomSpeed",
             "ENTRY": "TextEntryHTTPProxy"}


def _named(name):
    return "OptionsMenu.wnd:%s" % name


def short(window):
    return (window.name or "").split(":")[-1]


def statement_end(props, start):
    end = start
    while ";" not in props[end]:
        end += 1
    return end


def drop_prop(window, key):
    start = window.prop_index(key)
    if start >= 0:
        del window.props[start:statement_end(window.props, start) + 1]


def text_key(window):
    statement = window.prop("TEXT")
    if statement is None:
        return None
    match = re.search(r'"([^"]*)"', statement)
    return match.group(1) if match else None


def set_status(window, hidden):
    """The window's STATUS with HIDDEN put in or taken out, the rest as it was."""
    statement = window.prop("STATUS") or "STATUS = ENABLED;"
    flags = [flag for flag in re.sub(r"^\s*STATUS\s*=\s*|;\s*$", "", statement).split("+") if flag.strip()]
    flags = [flag.strip() for flag in flags if flag.strip() != "HIDDEN"]
    if hidden:
        flags.append("HIDDEN")
    window.put_prop("STATUS", "+".join(flags) or "ENABLED")


def place(window, left, top, right, bottom):
    window.rect = (left, top, right, bottom) + WIDE


def to_wide(layout):
    """A layout still at 800x600, scaled to the 1920x1080 grid the way the shell stretched it."""
    for node in layout.root.walk():
        left, top, right, bottom, cw, ch = node.rect
        if (cw, ch) == WIDE:
            continue
        sx, sy = WIDE[0] / float(cw), WIDE[1] / float(ch)
        node.rect = (int(round(left * sx)), int(round(top * sy)), int(round(right * sx)),
                     int(round(bottom * sy))) + WIDE


def container(template, name):
    """A USER window that passes its children's messages up, see-through until the code draws it."""
    window = clone(template, _named(name))
    window.children = []
    window.put_prop("STATUS", "ENABLED+NOFOCUS+SEE_THRU")
    window.put_prop("SYSTEMCALLBACK", '"PassMessagesToParentSystem"')
    drop_prop(window, "TEXT")
    drop_prop(window, "TOOLTIPTEXT")
    return window


def make_list(template, spec, columns):
    name, left, top, right, bottom = spec
    listbox = clone(template, _named(name))
    place(listbox, left, top, right, bottom)
    listbox.set_prop("STATUS", "ENABLED")
    widths = "".join("COLUMNSWIDTH: %d, " % share for share in columns)
    listbox.set_prop("LISTBOXDATA", "LENGTH: 300, AUTOSCROLL: 0, SCROLLIFATEND: 0, AUTOPURGE: 0, SCROLLBAR: 1, "
                     "MULTISELECT: 0, COLUMNS: %d, %sFORCESELECT: 0" % (len(columns), widths))
    return listbox


def row_names(row):
    """The windows a row holds, label first."""
    kind = row[1]
    if kind in ("check", "button", "half"):
        return [row[2]]
    if kind in ("combo", "entry"):
        return [row[2], row[3]]
    return [row[2], row[3], row[4]]


def build(layout, g=DESKTOP):
    to_wide(layout)
    root = layout.root
    place(root, 0, 0, WIDE[0] - 1, WIDE[1] - 1)
    parent = layout.find("OptionsMenuParent")
    old = layout.find("OptionsMenuParentOld")
    lan = wndlayout.load(LAN_LAYOUT)
    lan_list = lan.find(HOTKEY_LIST_SOURCE)
    # the LAN lobby's list is authored at 1920x1080 or older; it is placed again below either way
    page_template = None

    # Everything on a page or generated by an earlier run comes off the old parent: the controls go
    # into waiting by name, what this script makes (pages, tabs, rows, heads, the pane, the rail's
    # boxes, the merged views) is made again.
    waiting = {}
    generated = ("Row", "Fader", "Head", "GroupHeading", "ButtonMore", "ButtonLook", "OptionsPane", "HotkeyPicked",
                 "HotkeyLayout", "HotkeyKeyboard", "HotkeyGhost", "CheckHotkey", "ComboBoxHotkeyImport",
                 "ButtonHotkey", "ButtonNews", "TextEntryOptionsSearch", "ButtonOptionsAdvanced") + SEARCH_STEP_NAMES
    kept = []
    for child in old.children:
        name = short(child)
        if name.startswith("Page"):
            if page_template is None:
                page_template = clone(child)
                page_template.children = []
            for node in child.children:
                inner = short(node)
                if inner.startswith(("Row", "Fader")):
                    for control in node.children:
                        waiting[short(control)] = control
                elif inner.startswith(generated) or inner in [n for _t, n, _k in NEW_VIEWS]:
                    continue
                else:
                    waiting[inner] = node
        elif name.startswith("Tab") or name.startswith(generated):
            continue
        elif name == "SliderGraphicsQuality":
            waiting[name] = child
        else:
            kept.append(child)
    old.children = kept
    for name in RETIRED_CONTROLS:
        waiting.pop(name, None)

    templates = {}
    for key, name in TEMPLATES.items():
        source = waiting.get(name) or layout.find(name)
        templates[key] = clone(source)
        # ComboBoxDetail and DetailLabel are hidden models after the first run
        set_status(templates[key], False)
    for template, name, text in NEW_VIEWS:
        control = clone(templates[template], _named(name))
        control.children = []
        if text:
            control.put_prop("TEXT", '"%s"' % text)
        else:
            drop_prop(control, "TEXT")
        waiting[name] = control
    for name, key in TEXT_OVERRIDES:
        target = waiting.get(name) or layout.find(name)
        target.put_prop("TEXT", '"%s"' % key)
    for name, low, high in SLIDER_RANGES:
        waiting[name].put_prop("SLIDERDATA", "MINVALUE: %d, MAXVALUE: %d" % (low, high))

    def take(name):
        control = waiting.pop(name)
        drop_prop(control, "TOOLTIPTEXT")
        set_status(control, False)
        return control

    def make_page(name):
        page = clone(page_template, _named(name))
        page.children = []
        # the Hotkeys page stands over the pane's column and toolbar too; the phone never shows it
        top = g.BODY_TOP if name == "PageHotkeys" else g.ROWS_TOP
        place(page, g.ROWS_LEFT, top, g.PAGE_RIGHT if name != "PageHotkeys" else PANE[2], g.BODY_BOTTOM)
        page.set_prop("STATUS", "ENABLED+NOFOCUS+SEE_THRU")
        return page

    def make_head(page_name, index, key, left, right, top, height):
        head = clone(templates["LABEL"], _named("Head%s%d" % (page_name[len("Page"):], index)))
        head.children = []
        head.put_prop("TEXT", '"%s"' % key)
        drop_prop(head, "TOOLTIPTEXT")
        head.put_prop("STATICTEXTDATA", "CENTERED: 0")
        place(head, left, top, right, top + height)
        return head

    pages = []
    for page_name, _tab, _text in TABS:
        page = make_page(page_name)
        pages.append(page)
        if page_name == "PageHotkeys":
            build_hotkeys_page(page, templates, lan_list, take)
            continue
        if page_name == "PageNew":
            build_news_page(page, templates)
            continue
        groups = dict(GROUP_LAYOUT)[page_name]
        fixed = (len(groups) * g.HEAD_HEIGHT + (len(groups) - 1) * g.GROUP_GAP
                 + sum(g.ROW_HEIGHT for _h, rows in groups for row in rows if row[1] != "fader"))
        fader_height = max(g.FADER_MIN, g.BODY_BOTTOM - g.ROWS_TOP - fixed)
        y = g.ROWS_TOP
        for index, (head_key, rows) in enumerate(groups):
            if index:
                y += g.GROUP_GAP
            halves = any(row[1] == "half" for row in rows)
            # the two columns' own names are drawn in a head that much taller
            head_height = g.HEAD_HEIGHT + (g.HALF_HEIGHT if halves else 0)
            page.children.append(make_head(page_name, index, head_key, g.ROWS_LEFT, g.ROWS_RIGHT, y, head_height))
            y += head_height
            half_y = [y, y]
            faders = [row for row in rows if row[1] == "fader"]
            if faders:
                width = (g.ROWS_RIGHT - g.FADER_END_AIR - g.ROWS_LEFT) // len(faders)
                for at, row in enumerate(faders):
                    stem, _kind, label, control, readout = row
                    fader = container(page_template, "Fader%s" % stem)
                    fader.put_prop("TEXT", '"%s"' % text_key(waiting[label]))
                    left = g.ROWS_LEFT + at * width
                    place(fader, left + 2, y, left + width - 2, y + fader_height)
                    # the slider and its words stay inside as the model; the code draws the fader
                    for name in (label, control, readout):
                        part = take(name)
                        place(part, left + 4, y + 4, left + 24, y + 24)
                        set_status(part, True)
                        fader.children.append(part)
                    page.children.append(fader)
                y += fader_height
                continue
            for row in rows:
                stem, kind = row[0], row[1]
                box = container(page_template, "Row%s" % stem)
                if kind == "half":
                    control, column = take(row[2]), row[3]
                    rect = (g.HALF_LEFTS[column], half_y[column], g.HALF_LEFTS[column] + g.HALF_WIDTH,
                            half_y[column] + g.HALF_HEIGHT)
                    place(box, *rect)
                    place(control, *rect)
                    box.children.append(control)
                    box.put_prop("TEXT", '"%s"' % text_key(control))
                    page.children.append(box)
                    half_y[column] = rect[3]
                    y = max(half_y)
                    continue
                height = g.BUTTON_ROW_HEIGHT if kind == "button" else g.ROW_HEIGHT
                place(box, g.ROWS_LEFT, y, g.ROWS_RIGHT, y + height)
                names = row_names(row)
                if kind == "check":
                    control = take(names[0])
                    place(control, g.ROWS_LEFT, y, g.ROWS_RIGHT, y + height)
                    box.children.append(control)
                    key = text_key(control)
                elif kind == "button":
                    control = take(names[0])
                    place(control, g.LABEL_LEFT, y + g.BUTTON_INSET, g.LABEL_LEFT + g.BUTTON_WIDTH, y + height - g.BUTTON_INSET)
                    box.children.append(control)
                    key = BUTTON_ROW_KEYS[stem]
                else:
                    label = take(names[0])
                    label.put_prop("STATICTEXTDATA", "CENTERED: 0")
                    place(label, g.LABEL_LEFT, y, g.LABEL_RIGHT, y + height)
                    box.children.append(label)
                    key = text_key(label)
                    control = take(names[1])
                    if kind == "slider":
                        place(control, g.SLIDER_LEFT, y + g.SLIDER_INSET, g.SLIDER_RIGHT, y + height - g.SLIDER_INSET)
                        readout = take(names[2])
                        readout.put_prop("STATICTEXTDATA", "CENTERED: 0")
                        if g.READOUT_UNDER_LABEL:
                            # the phone's value stands under its name, the code drawing both
                            place(label, g.LABEL_LEFT, y, g.LABEL_RIGHT, y + height // 2)
                            place(readout, g.LABEL_LEFT, y + height // 2, g.LABEL_RIGHT, y + height)
                        else:
                            place(readout, g.READOUT_LEFT, y, g.CONTROL_RIGHT, y + height)
                        box.children.append(control)
                        box.children.append(readout)
                    else:
                        place(control, g.CONTROL_LEFT, y + g.CONTROL_INSET, g.CONTROL_RIGHT, y + height - g.CONTROL_INSET)
                        box.children.append(control)
                box.put_prop("TEXT", '"%s"' % key)
                page.children.append(box)
                y += height

    for page_name, name in HIDDEN_MODELS:
        control = waiting.pop(name)
        page = pages[[p for p, _t, _x in TABS].index(page_name)]
        place(control, g.ROWS_LEFT, g.ROWS_TOP, g.ROWS_LEFT + 20, g.ROWS_TOP + 20)
        set_status(control, True)
        page.children.append(control)

    # the toolbar above the rows column: live search across all tabs + Advanced toggle
    search_box = clone(templates["ENTRY"], _named("TextEntryOptionsSearch"))
    search_box.children = []
    drop_prop(search_box, "TEXT")
    drop_prop(search_box, "TOOLTIPTEXT")
    search_box.put_prop("ENTRYDATA", "MAXLEN: 64, SECRETTEXT: 0, NUMERICALONLY: 0, ALPHANUMERICALONLY: 0, ASCIIONLY: 0")
    place(search_box, *g.SEARCH_BOX)
    advanced_btn = clone(templates["BUTTON"], _named("ButtonOptionsAdvanced"))
    advanced_btn.children = []
    advanced_btn.put_prop("TEXT", '"GUI:OptionsAdvanced"')
    drop_prop(advanced_btn, "TOOLTIPTEXT")
    place(advanced_btn, *g.ADVANCED_BUTTON)
    # New has no advanced settings: its own key stands in the same place, one of the two hidden
    close_all = clone(advanced_btn, _named("ButtonNewsCloseAll"))
    close_all.put_prop("TEXT", '"GUI:OptionsNewsCloseAll"')
    set_status(close_all, True)
    # hidden until a search has matches to walk; the code draws their chevrons
    steps = []
    for name, rect in zip(SEARCH_STEP_NAMES, g.SEARCH_STEPS):
        step = clone(templates["BUTTON"], _named(name))
        step.children = []
        drop_prop(step, "TEXT")
        drop_prop(step, "TOOLTIPTEXT")
        place(step, *rect)
        set_status(step, True)
        steps.append(step)

    # the rail: the quality slider, Look's two boxes, the tabs (the phone's Look and Quality in the foot)
    quality = take("SliderGraphicsQuality")
    place(quality, *g.QUALITY_SLIDER)
    look = []
    for (left, right), name, key in zip(g.LOOK_BOXES, ("ButtonLookClassic", "ButtonLookReforged"),
                                        ("GUI:OptionsLookClassic", "GUI:OptionsLookReforged")):
        box = clone(templates["BUTTON"], _named(name))
        box.children = []
        box.put_prop("TEXT", '"%s"' % key)
        drop_prop(box, "TOOLTIPTEXT")
        place(box, left, g.LOOK_TOP, right, g.LOOK_BOTTOM)
        look.append(box)
    pane = container(page_template, "OptionsPane")
    place(pane, *g.PANE)

    if waiting:
        raise KeyError("given no place: %s" % ", ".join(sorted(waiting)))

    # the frame, the title, the keys: under the foot rule, the phone's BACK at the top left
    place(parent, *g.PANEL)
    place(old, *g.PANEL)
    place(layout.find("LabelTitle"), *g.TITLE)
    place(layout.find("LabelVersion"), *g.VERSION)
    place(layout.find("Line"), *g.RULE)
    place(layout.find("ButtonDefaults"), *g.DEFAULTS)
    place(layout.find("ButtonBack"), *g.BACK)
    place(layout.find("ButtonAccept"), *g.ACCEPT)
    for name in ("ButtonDefaults", "ButtonBack", "ButtonAccept"):
        drop_prop(layout.find(name), "TOOLTIPTEXT")

    # last in the file is drawn first: the pane, toolbar, rail and the tabs, then the pages over them
    old.children.append(pane)
    old.children.append(search_box)
    old.children.append(advanced_btn)
    old.children.append(close_all)
    old.children.extend(steps)
    old.children.append(quality)
    old.children.extend(look)
    shown_tabs = [name for _page, name, _text in TABS if name not in g.HIDDEN_TABS]
    for _page, tab_name, text in TABS:
        tab = clone(templates["BUTTON"], _named(tab_name))
        tab.children = []
        tab.put_prop("TEXT", '"%s"' % text)
        drop_prop(tab, "TOOLTIPTEXT")
        # a page the screen leaves out keeps its tab, hidden over the first, for the code to find
        hidden = tab_name in g.HIDDEN_TABS
        top = g.RAIL_TOP + (0 if hidden else shown_tabs.index(tab_name) * g.TAB_PITCH)
        place(tab, g.RAIL_LEFT, top, g.RAIL_RIGHT, top + g.TAB_HEIGHT)
        if hidden:
            set_status(tab, True)
        old.children.append(tab)
    old.children.extend(pages)
    return layout


def build_news_page(page, templates):
    """New's cards, a key each that opens the setting and a cross that closes the card, hidden until the
    code has something to tell."""
    left, top, right, bottom = NEWS_CLOSE
    for index in range(NEWS_CARDS):
        card = NEWS_TOP + index * NEWS_PITCH
        # the cross last: a later window is drawn over an earlier one, and the card's own draw runs under it
        for name, rect in (("ButtonNews%d", (ROWS_LEFT, card, NEWS_OPEN_RIGHT, card + NEWS_HEIGHT)),
                           ("ButtonNewsClose%d", (left, card + top, right, card + bottom))):
            key = clone(templates["BUTTON"], _named(name % index))
            key.children = []
            drop_prop(key, "TEXT")
            drop_prop(key, "TOOLTIPTEXT")
            place(key, *rect)
            set_status(key, True)
            page.children.append(key)


def build_hotkeys_page(page, templates, lan_list, take):
    def make(template, spec, text=None):
        name, left, top, right, bottom = spec
        window = clone(templates[template], _named(name))
        drop_prop(window, "TOOLTIPTEXT")
        if text:
            window.put_prop("TEXT", '"%s"' % text)
        else:
            drop_prop(window, "TEXT")
        place(window, left, top, right, bottom)
        page.children.append(window)
        return window

    # a later window is drawn over an earlier one: the Import list hangs over the keyboard
    for spec in (HOTKEY_LAYOUT, HOTKEY_KEYBOARD, HOTKEY_PICKED):
        make("LABEL", spec).children = []
    for spec in HOTKEY_MODIFIERS:
        make("CHECK", spec)
    make("COMBO", HOTKEY_IMPORT)
    for name, key, left, top, right, bottom in HOTKEY_KEYS:
        button = make("BUTTON", (name, left, top, right, bottom), key)
        tooltip = "TOOLTIP:%s" % name[len("Button"):]
        if tooltip in HOTKEY_STRINGS:
            button.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)
    for index, (key, left, right) in enumerate(HOTKEY_HEADINGS):
        head = make("LABEL", ("HeadHotkeys%d" % index, left, HOTKEY_HEAD_TOP, right, HOTKEY_HEAD_TOP + HEAD_HEIGHT), key)
        head.children = []
        head.put_prop("STATICTEXTDATA", "CENTERED: 0")
    make("CHECK", HOTKEY_SHOW_COMMANDS, "GUI:HotkeysShow")
    # the lists are cloned afresh from the LAN lobby's, which the page's old copies came from
    for spec, columns in ((HOTKEY_COMMANDS, HOTKEY_COMMAND_COLUMNS), (HOTKEY_BUTTONS, HOTKEY_BUTTON_COLUMNS)):
        take(spec[0])
        page.children.append(make_list(lan_list, spec, columns))
    for name, left, top, right, bottom in (HOTKEY_FACTION, HOTKEY_OBJECT, HOTKEY_NOTE, HOTKEY_GRID_KEYS):
        control = take(name)
        place(control, left, top, right, bottom)
        page.children.append(control)
    ghost = make("LABEL", HOTKEY_GHOST)
    ghost.children = []
    set_status(ghost, True)


# ---------------------------------------------------------------------------
# selfcheck: the files have to agree
# ---------------------------------------------------------------------------

_HERE = os.path.dirname(os.path.abspath(__file__))
_CODE = os.path.dirname(_HERE)

CATALOG = os.path.join(_CODE, "GameEngine", "Source", "Common", "OptionsCatalog.cpp")
OPTIONS_MENU = os.path.join(_CODE, "GameEngine", "Source", "GameClient", "GUI", "GUICallbacks", "Menus", "OptionsMenu.cpp")
STRINGS = os.path.join(_CODE, "Data", "Patch.str")
TURKISH = os.path.join(_CODE, "Data", "Turkish", "Generals.str")
LAYOUT = os.path.join(_CODE, "Data", "Window", "Menus", "OptionsMenuClassic.wnd")
TOUCH_LAYOUT = os.path.join(_CODE, "Data", "Window", "Menus", "OptionsMenuClassicTouch.wnd")
LAYOUTS = [(LAYOUT, DESKTOP), (TOUCH_LAYOUT, TOUCH)]
# what a finger takes on the phone's layout, held to TOUCH_TARGET by the selfcheck
TOUCH_TARGET_TYPES = ("PUSHBUTTON", "CHECKBOX", "COMBOBOX", "HORZSLIDER", "ENTRYFIELD", "RADIOBUTTON")
LAN_LAYOUT = os.path.join(_CODE, "Data", "Window", "Menus", "LanGameOptionsMenu.wnd")
INCLUDE = os.path.join(_CODE, "GameEngine", "Include")

_ROW = re.compile(
    r'\{\s*"(?P<ini>[^"]+)",\s*'
    r'(?:OPT_WND\(\s*"(?P<widget>[^"]+)"\s*\)|"")\s*,\s*'
    r'"(?P<label>[^"]*)",\s*'
    r'(?P<kind>OPTION_\w+),\s*APPLY_\w+,\s*(?P<lo>[^,]+?),\s*(?P<hi>[^,]+?),')


def read_catalog():
    with open(CATALOG, "rb") as fp:
        text = fp.read().decode("latin-1")
    return [match.groupdict() for match in _ROW.finditer(text)]


_QUALITY_ROW = re.compile(r'\{\s*"(?P<control>\w+)",\s*(?P<cost>-?[\d.]+)f?,\s*\{(?P<values>[^}]*)\}\s*\}')


def read_news():
    """OptionsMenu.cpp's TheLookNews: each card's (stem, section or None)."""
    with open(OPTIONS_MENU, "rb") as fp:
        text = fp.read().decode("latin-1")
    table = text[text.index("TheLookNews[] ="):]
    rows = re.findall(r'\{ "(\w+)", (?:"(\w+)"|NULL), \d+, \d+, \d+, (?:TRUE|FALSE) \}', table[:table.index("};")])
    return [(stem, section or None) for stem, section in rows]


def read_quality_table():
    with open(CATALOG, "rb") as fp:
        text = fp.read().decode("latin-1")
    table = text[text.index("TheGraphicsQualityTable[] ="):]
    table = table[:table.index("};")]
    return [(match.group("control"), [int(value) for value in match.group("values").split(",")])
            for match in _QUALITY_ROW.finditer(table)]


def bound(text):
    text = text.strip()
    return int(text) if text.lstrip("-").isdigit() else enum_count(text.split()[0]) - 1


def read_strings(path=STRINGS):
    """The keys a .str file defines.  A key is a line of its own, the value the quoted line under it,
    and '//' the only comment GameText.cpp's parseStringFile knows."""
    keys = set()
    with open(path, "rb") as fp:
        for line in fp.read().decode("utf-8", "replace").splitlines():
            line = line.strip()
            if line and not line.startswith("//") and not line.startswith('"') and line != "END":
                keys.add(line)
    return keys


def enum_count(name):
    pattern = re.compile(r"\b%s\s*=\s*(\d+)" % re.escape(name))
    listed = re.compile(r"\benum\s*\{([^{}=]*?)\b%s\s*[,}]" % re.escape(name))
    for root, _dirs, files in os.walk(INCLUDE):
        for filename in files:
            if not filename.endswith(".h"):
                continue
            with open(os.path.join(root, filename), "rb") as fp:
                text = fp.read().decode("latin-1")
            match = pattern.search(text)
            if match:
                return int(match.group(1))
            match = listed.search(text)
            if match:
                return len([entry for entry in match.group(1).split(",") if entry.strip()])
    return None


def retired_values(count_name):
    """The values of an enum that a removed choice keeps reserved (HUD_LAYOUT_REMOVED_SIDEBAR = 1):
    no combo entry shows them, so they need no caption."""
    prefix = count_name.rsplit("_COUNT", 1)[0]
    pattern = re.compile(r"\b%s_REMOVED_\w+\s*=\s*(\d+)" % re.escape(prefix))
    found = set()
    for root, _dirs, files in os.walk(INCLUDE):
        for filename in files:
            if filename.endswith(".h"):
                with open(os.path.join(root, filename), "rb") as fp:
                    found.update(int(value) for value in pattern.findall(fp.read().decode("latin-1")))
    return found


def overlaps(container_window):
    """Two visible windows in one container drawn over each other, through the whole tree."""
    found = []
    # the pages stand on one another and the code shows one at a time, the pane hidden under Hotkeys
    visible = [(short(child), child.rect[:4]) for child in container_window.children
               if "HIDDEN" not in (child.prop("STATUS") or "")
               and not short(child).startswith(("Page", "OptionsPane"))]
    for index, (name, (left, top, right, bottom)) in enumerate(visible):
        for other, (o_left, o_top, o_right, o_bottom) in visible[index + 1:]:
            if left < o_right and o_left < right and top < o_bottom and o_top < bottom:
                found.append("%s: %s and %s overlap" % (short(container_window), name, other))
    for child in container_window.children:
        found.extend(overlaps(child))
    return found


def selfcheck():
    rows = read_catalog()
    keys = read_strings()
    turkish = read_strings(TURKISH)
    problems = []
    if len(rows) < 9:
        problems.append("only %d catalog rows parsed, the regex has stopped matching" % len(rows))

    for row in rows:
        widget, label = row["widget"], row["label"]
        if widget is None:
            if label:
                problems.append("%s has a label key and no widget" % row["ini"])
            continue
        if not label:
            problems.append("%s has a widget and no label key" % row["ini"])
            continue
        if label not in keys:
            problems.append("%s label %s is not in Patch.str" % (row["ini"], label))
        if row["kind"] == "OPTION_INT":
            bounds = (bound(row["lo"]), bound(row["hi"]))
            if dict((name, (low, high)) for name, low, high in SLIDER_RANGES).get(widget) != bounds:
                problems.append("%s runs %d to %d and SLIDER_RANGES does not give %s that range"
                                % ((row["ini"],) + bounds + (widget,)))
        if row["kind"] == "OPTION_ENUM":
            constant = row["hi"].split()[0]
            count = enum_count(constant)
            if count is None:
                problems.append("%s: no header declares %s" % (row["ini"], constant))
                continue
            retired = retired_values(constant)
            for entry_index in range(int(row["lo"]), count):
                if entry_index not in retired and "%s%d" % (label, entry_index) not in keys:
                    problems.append("%s entry %s%d is not in Patch.str" % (row["ini"], label, entry_index))

    # every row, fader and rail choice has its pane sentences in both languages, and its name
    stems = [row[0] for _page, groups in GROUP_LAYOUT for _h, rs in groups for row in rs] + RAIL_STEMS
    # the plan's 118, Ground Relief (2026-11-27), Income Sound, Income
    # Readout and Alternate Mouse (2026-11-28), Ally Cameras, Skip Intro and Skip Cutscenes (2026-11-29),
    # No AI Content (2026-12-01), the touch controls' Map Drag Speed (2026-12-05) and Target Markers
    # (2026-12-07), Announcer (2026-12-08), the phone's Touch Layout (2026-12-11), Screen Flashes
    # (2026-12-12), Squad Builds (2026-12-12), Toxin Clouds back on the page (2026-12-18), 3D Grass,
    # Tree Canopy Lighting and Leaf Lighting (2026-12-18), less the two 45 degree snap boxes that Ctrl
    # replaced (GitHub #292, #300), the four foliage boxes as one Foliage Quality (2026-12-19) and
    # Render Scale, Upscaler, Sharpening, Sun Size and Graphics API (2026-12-20), Menu Map (2026-12-21), and
    # the nineteen Notifications boxes (2026-12-22)
    if len(stems) != 146:
        problems.append("%d settings on the screen, expected 146" % len(stems))
    for stem in stems:
        for table, language in ((keys, "Patch.str"), (turkish, "Turkish/Generals.str")):
            if "OPTIONTIP:%s" % stem not in table:
                problems.append("OPTIONTIP:%s is not in %s" % (stem, language))
    for key in CODE_STRINGS + [head for _p, groups in GROUP_LAYOUT for head, _r in groups] \
            + [text for _p, _t, text in TABS] + [key for key, _l, _r in HOTKEY_HEADINGS] \
            + [spec[1] for spec in HOTKEY_KEYS] + HOTKEY_STRINGS:
        for table, language in ((keys, "Patch.str"), (turkish, "Turkish/Generals.str")):
            if key not in table and not key.startswith("TOOLTIP:") and not key.startswith("GUI:Hotkeys"):
                problems.append("%s is not in %s" % (key, language))
        if key not in keys and key not in turkish:
            problems.append("%s is in neither string table" % key)

    # New's cards fit the page, each tells of a setting that is there and has its words
    news = read_news()
    if not 0 < len(news) <= NEWS_CARDS:
        problems.append("%d news cards, the page holds 1 to %d" % (len(news), NEWS_CARDS))
    for stem, section in news:
        if stem not in stems:
            problems.append("the news tells of %s, which is no setting on the screen" % stem)
        for key in ["OPTIONNEWS:%s" % stem] + (["GUI:OptionsHead%s" % section, "OPTIONTIP:%s" % section] if section else []):
            if key not in keys or key not in turkish:
                problems.append("%s is not in both string tables" % key)

    for name in MERGED_MODELS:
        if name not in [n for _p, n in HIDDEN_MODELS]:
            problems.append("merged model %s is not kept hidden" % name)
    steps = enum_count("GRAPHICS_QUALITY_STEPS")
    quality = read_quality_table()
    if len(quality) < 9:
        problems.append("only %d quality rows parsed, the regex has stopped matching" % len(quality))
    for control, values in quality:
        if len(values) != steps:
            problems.append("quality row %s has %d values for %d steps" % (control, len(values), steps))

    # the desktop's layout and the phone's, both read by the same code
    for path, geometry in LAYOUTS:
        problems.extend(check_layout(path, geometry, rows, quality))

    for problem in problems:
        print("optionsmenu: %s" % problem)
    if problems:
        return 1
    print("optionsmenu: %d catalog rows and %d settings agree with %s, Patch.str and the Turkish table"
          % (len(rows), len(stems), " and ".join(os.path.basename(path) for path, _g in LAYOUTS)))
    return 0


def touch_targets(window, hidden=False):
    """Visible controls on the phone's layout smaller than its 48 dp target, the Hotkeys page aside."""
    found = []
    hidden = hidden or "HIDDEN" in (window.prop("STATUS") or "") or short(window) == "PageHotkeys"
    kind = re.sub(r"^\s*WINDOWTYPE\s*=\s*|;\s*$", "", window.prop("WINDOWTYPE") or "")
    if not hidden and kind in TOUCH_TARGET_TYPES:
        left, top, right, bottom = window.rect[:4]
        if bottom - top < TOUCH_TARGET or right - left < TOUCH_TARGET:
            found.append("%s is %dx%d, under the phone's %d px target" % (short(window), right - left, bottom - top,
                                                                          TOUCH_TARGET))
    for child in window.children:
        found.extend(touch_targets(child, hidden))
    return found


def check_layout(path, g, rows, quality):
    problems = []
    name_of = os.path.basename(path)
    if not os.path.exists(path):
        return ["%s is missing; python optionsmenu_layout.py%s %s %s" % (
            name_of, " touch" if g is TOUCH else "", os.path.basename(LAYOUT), name_of)]
    layout = wndlayout.load(path)
    controls = set(short(node) for node in layout.root.walk())
    for row in rows:
        if row["widget"] is not None and row["widget"] not in controls:
            problems.append("%s names %s, which is not in %s" % (row["ini"], row["widget"], name_of))

    # every window the code looks up
    wanted = ([page for page, _t, _x in TABS] + [tab for _p, tab, _x in TABS]
              + [name for _p, name in HIDDEN_MODELS] + ["OptionsPane", "ButtonLookClassic", "ButtonLookReforged",
                                                       "SliderGraphicsQuality", "TextEntryOptionsSearch",
                                                       "ButtonOptionsAdvanced", "ButtonNewsCloseAll"]
              + ["ButtonNews%s%d" % (part, card) for part in ("", "Close") for card in range(NEWS_CARDS)]
              + [name for name, _rect in zip(SEARCH_STEP_NAMES, g.SEARCH_STEPS)]
              + [spec[0] for spec in [HOTKEY_LAYOUT, HOTKEY_GRID_KEYS, HOTKEY_IMPORT, HOTKEY_KEYBOARD, HOTKEY_SHOW_COMMANDS,
                                      HOTKEY_COMMANDS, HOTKEY_FACTION,
                                      HOTKEY_OBJECT, HOTKEY_BUTTONS, HOTKEY_PICKED, HOTKEY_NOTE, HOTKEY_GHOST]
                 + HOTKEY_MODIFIERS + HOTKEY_KEYS])
    for page, groups in GROUP_LAYOUT:
        for _h, rs in groups:
            for row in rs:
                prefix = "Fader" if row[1] == "fader" else "Row"
                wanted.append(prefix + row[0])
                wanted.extend(row_names(row))
    for name in wanted:
        if name not in controls:
            problems.append("%s has no %s" % (name_of, name))

    # every row of the quality slider names a control on Graphics or System
    on_pages = set()
    for page in ("PageSystem", "PageGraphics"):
        window = layout.find(page)
        if window is not None:
            on_pages.update(short(node) for node in window.walk())
    for control, _values in quality:
        if control not in on_pages:
            problems.append("quality row %s is not a control on System or Graphics of %s"
                            % (control, name_of))

    # authored at 1920x1080, nothing drawn over anything, no fold left (a page too long scrolls)
    for node in layout.root.walk():
        if tuple(node.rect[4:]) != WIDE:
            problems.append("%s: %s is authored at %dx%d" % (name_of, short(node) or "the root", node.rect[4],
                                                            node.rect[5]))
        if short(node).startswith(("RowMore", "ButtonMore")):
            problems.append("%s is a fold's window; every row stands in the column" % short(node))
    problems.extend("%s: %s" % (name_of, found) for found in overlaps(layout.root))
    for _page, tab, _text in TABS:
        control = layout.find(tab)
        if control is None or control.rect[0] < g.RAIL_LEFT or control.rect[2] > g.RAIL_RIGHT:
            problems.append("%s: %s is not in the rail" % (name_of, tab))
        # the desktop's tree ends over Look and Quality; the phone's rail runs down beside the foot
        elif "HIDDEN" not in (control.prop("STATUS") or "") and \
                (control.rect[1] < g.RAIL_TOP or control.rect[3] > g.RAIL_BOTTOM):
            problems.append("%s: %s runs %d to %d, out of the rail's %d to %d"
                            % (name_of, tab, control.rect[1], control.rect[3], g.RAIL_TOP, g.RAIL_BOTTOM))
    # the phone's: every control a finger takes at least 48 dp both ways
    if g is TOUCH:
        problems.extend("%s: %s" % (name_of, found) for found in touch_targets(layout.root))

    # the script reproduces the tracked file from the desktop's master
    with open(path, "rb") as fp:
        tracked = fp.read().decode("latin-1").replace("\r\n", "\n")
    again = build(wndlayout.load(LAYOUT), g).text().replace("\r\n", "\n")
    if again != tracked:
        problems.append("running the script on %s changes %s; regenerate it" % (os.path.basename(LAYOUT), name_of))
    return problems


def main(argv):
    if len(argv) == 2 and argv[1] == "selfcheck":
        return selfcheck()
    geometry = DESKTOP
    if len(argv) == 4 and argv[1] == "touch":
        geometry = TOUCH
        argv = argv[1:]
    if len(argv) != 3:
        print(__doc__)
        return 2
    layout = wndlayout.load(argv[1])
    result = build(layout, geometry).text().replace("\r\n", "\n").encode("latin-1")
    with open(argv[2], "wb") as output:
        output.write(result)
    print("%s: %d windows" % (argv[2], sum(1 for _ in layout.root.walk())))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
