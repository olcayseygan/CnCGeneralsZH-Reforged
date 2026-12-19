#!/usr/bin/env python3
"""Lay the skirmish, LAN and online staging rooms out on one grid, authored at 1920x1080.

EA drew the three rooms at 800x600 and the shell stretched them to the screen, x and y apart, so on
a 16:9 monitor every emblem, start spot and map preview came out a third wider than tall. These
rooms are authored at 1920x1080 instead, and the window loader fits a shell screen authored wider
than 4:3 at one scale (GameWindowManagerScript.cpp, parseScreenRect): exact on 16:9, twice that on
4K, centred between bands of its own backdrop on 4:3 and 16:10.

The grid is frame A's (docs/plans/MENU-REDESIGN.md, package 3a; the design is
experiments/proofs/2026-11-24/lobbies/classic/README-classic-room.md in the wrapper): the panel on
32,28 to 1888,1052, the seat column 60 to 1294 and the right column 1318 to 1860, the foot rule at
962 and the keys under it. Everything that is a line, a frame, a head, a portrait or a figure is
drawn by GUIUtil.cpp (InitLobbySeatVisuals and the room look under it), never by this layout.

The seat rows here are only where each row's controls start. The code lays the rows out itself on
every update, grouped by team under a head a team, with a scroll past what fits, so the rows of this
file are the visible window of that list: 16 in every room, more than the 792 pixels of the seat
column ever show of the 32 seats it lists. Every row is one line of 40 tall boxes, 56 apart,
seated or open. A row's cells are the same at every count: player 152 to 444 (a computer's level to
292, its personality beside it from 300), army 460 to 780, colour 796 to 976, team 992 to 1104,
handicap 1120 to 1262. The windows an earlier grid drew a row with (SeatCard, SeatBar,
SeatSwatch, SeatTeam) stay, hidden, so a lookup still finds them.

The right column is the map, its name and Select Map, then the rules from y 506. The network rooms
put the chat on a tab beside the rules (TabLobbySettings and TabChat, the names InitLobbyTabs looks
up); the skirmish room has no chat, and its record and presets open as boxes over the room. Back
and the room's second key sit bottom left, Play / Start is the one lit key bottom right; the
skirmish room's presets key moves into the header, a network room's (the host's) stands left of Start
and opens the same box over the room.

Every control keeps its name; only its rectangle moves. A layout still at 800x600 is first scaled
to the 1920x1080 grid the way the stretch drew it, so a window this script does not place stays
where it appeared before.

    python lobbyroom_layout.py <Menus dir in> <Menus dir out>

Running it on its own output changes nothing.

    python lobbyroom_layout.py selfcheck

reads the tracked layouts back and checks that every window the menu code names is there, that the
script reproduces the tracked file byte for byte, that every window is authored at 1920x1080 and
that no two visible controls in one container overlap. Run by CTest as lobbyroom_selfcheck. Layouts
are not in the multiplayer INI checksum.

Each room also gets its touch form, <Menu>Touch.wnd (the wrapper's docs/plans/ANDROID-TOUCH-MENUS.md),
which the loader takes in its place while the phone UI is on. It is authored at 2400x1080 and made from
the desktop master: every rectangle goes through the room's lens, the knots GUIUtil.cpp draws the room
through, read out of that file so the two cannot part. Then the touch room's own parts: BACK top left,
PLAYERS, RULES and (in a network room) CHAT as 48 dp tabs in the foot, Start the 64 dp key under the
map, the rules four to a row on their page over the seat column, the chat on its page with its entry
48 dp tall, the record and presets boxes half as large again with 48 dp keys. The right column is 520
wide from 1796, so the seat rows (drawn by the code: name, army, colour) have the rest; a row's tap
opens SeatSheet, a hidden window last in the container that the code draws as a full-screen sheet with
the seat's own boxes on it. The selfcheck holds the touch masters to the same rules and to 48 dp for
every key on show.
"""

import os
import re
import sys

import wndlayout
from wndlayout import clone

HERE = os.path.dirname(os.path.abspath(__file__))
MENUS = os.path.join(HERE, "..", "Data", "Window", "Menus")

WIDE = (1920, 1080)
OLD = (800, 600)
SEAT_COUNT = 8

# The ruler frame an earlier grid drew the room in (MappedImage MainMenuRuler); frame A is drawn by
# the code now, so the window stays only so a second run finds it, hidden and imageless.
RULER_WINDOW = "RulerFrame"
# frame A's panel and the room's columns (README-classic-room.md, "The room's rects")
FRAME = (32, 28, 1856, 1024)
INNER_LEFT, INNER_RIGHT = 60, 1860
SEAT_RIGHT = 1294
COLUMN_LEFT = 1318   # the map and rules column
TITLE = (INNER_LEFT, 46, 520, 48)
RULE_TOP = 112
HEADER_TOP, HEADER_HEIGHT = 126, 32
ROW_TOP = 160
SEATS_BOTTOM = 952
GAP = 8
# a static text draws its first glyph a few pixels inside its rectangle; the boxes' inner rows
TEXT_NUDGE = 10
CONTROL_HEIGHT = 40

# Every room lists every seat the game has (MAX_SLOTS, NetworkDefs.h); its 16 rows are more than the
# seat column ever shows (15 seats of 52 and a head), cloned from the eighth, and the code binds them
# to the seats in view. The rows are placed by the code (GUIUtil.cpp, the room look); here each row
# stands at its eight-seat place so the file reads as a room.
SEAT_ROWS = 16
SEAT_ROW_PREFIXES = ("ComboBoxPlayer", "ComboBoxColor", "ComboBoxPlayerTemplate", "ComboBoxTeam",
                     "ComboBoxAIPersona", "ComboBoxHandicap")
# a network room's row has its READY mark too, and the online room's its name and ping light
NETWORK_ROW_PREFIXES = ("ButtonAccept", "StaticTextPlayer", "GenericPing")
SEAT_SCROLL_UP, SEAT_SCROLL_DOWN, SEAT_SCROLL_SLIDER = "ButtonSeatScrollUp", "ButtonSeatScrollDown", "SliderSeatScroll"
SEAT_SCROLL = (SEAT_SCROLL_UP, SEAT_SCROLL_DOWN, SEAT_SCROLL_SLIDER)
SEAT_SCROLL_ART = "ComboBoxTeam1"
SLIDER_TEMPLATE = ("WOLCustomLobby", "SliderChatAdjust")
# the track the code draws: 1280 to 1294, beside the cells
TRACK = (1280, ROW_TOP, 14, SEATS_BOTTOM - ROW_TOP)

# a seat row, seated, open or closed alike (GUIUtil.cpp's LOBBY_ROW_SEAT and placeRoomRow): 56 tall,
# one line of 40 tall boxes from +8; a computer's level (152 to 292) beside its personality (300 to
# 444); the online ping light 18 square in the portrait's top right corner (the portrait 96 to 140)
ROW_PITCH = 56
ROW_BOX_TOP, ROW_BOX_HEIGHT = 8, 40
BOX_HEIGHT = 44
LEVEL_RIGHT = 292
CELLS = {"player": (152, 444), "army": (460, 780), "colour": (796, 976), "team": (992, 1104),
         "handicap": (1120, 1262)}
PING, PING_RIGHT, PING_TOP = 18, 139, 7

MAP_TOP = ROW_TOP
MAP_WIDTH, MAP_HEIGHT = 542, 278
SELECT_MAP_WIDTH, SELECT_MAP_HEIGHT = 200, 46
MAP_CAPTION_TOP = MAP_TOP + MAP_HEIGHT + 10
RULES_Y = 506                  # the RULES head or the tabs, whatever the map (the pickers hold it too)
RULES_TOP = RULES_Y + 36
# a rule's cell: its label band in 14 px capitals, its keys under it, the gap to the next row
RULE_LOOKS = ((22, 48, 12), (20, 44, 10), (20, 40, 8))
CORE_RULE_LOOK = (20, 44, 10)
CORE_RULES_HEIGHT = 144        # two rows of core rules (y 542..686), badges strip under them (686..724)
MORE_RULES_RECT = (1672, 500, 188, 32)
CHAT_TOP = 724                 # always-visible network chat under core rules + active badges
RULE_CELL_GAP = 16
SPOT = 28
TAB_HEIGHT = 30
TABS_LAYOUT = (("TabLobbySettings", "GUI:RoomRules", 96), ("TabChat", "GUI:RoomChat", 96))
CHAT_ENTRY_HEIGHT, SEND_WIDTH = 38, 124

# the categorized "All Rules" modal (same box pattern as Record and Presets)
RULES_MODAL = (360, 160, 1200, 720)
RULE_PRESET_BUTTONS = (("ButtonRulePreset0", "GUI:RulePresetStandard"), ("ButtonRulePreset1", "GUI:RulePresetNoRush"),
                       ("ButtonRulePreset2", "GUI:RulePresetPro"), ("ButtonRulePreset3", "GUI:RulePresetChaos"))
RULE_PRESET_TOP, RULE_PRESET_WIDTH, RULE_PRESET_HEIGHT, RULE_PRESET_GAP = 252, 176, 38, 12
RULES_MODAL_COLS_TOP = 336
RULES_MODAL_COL_WIDTH, RULES_MODAL_COL_GAP = 352, 36
RULES_MODAL_ROW_LOOK = (20, 40, 12)
RULES_MODAL_WINDOWS = ("ButtonMoreRules", "RulesVeil", "RulesModal", "StaticTextRulesTitle", "ButtonRulesClose") \
    + tuple(name for name, _text in RULE_PRESET_BUTTONS)
MORE_RULES_TEXT, ALL_RULES_TEXT = "GUI:RoomMoreRules", "GUI:RoomAllRules"

FOOT_RULE = 962
BUTTON_TOP, BUTTON_HEIGHT = 976, 52
BACK_WIDTH, BUDDIES_WIDTH = 240, 240
KEY_PITCH = 256               # 16 between the two left keys, on the grid (252 left 12)
PRESETS_RECT = (1500, 50, 360, 42)
STAT_PITCH, STAT_VALUE_WIDTH = 40, 64
STATS_WIDTH = 372

# the skirmish room's record and presets, boxes centred on the room (mode.py's RECORD 1200x578 and
# PRESETS 1200x668); the veil dims whatever they cover
POPOVER = (360, 251, 1200, 578)
POPOVER_PADDING = 32
POPOVER_TITLE_HEIGHT = 50
CLOSE_WIDTH = 220
RECORD_WINDOWS = ("RecordVeil", "RecordPopover", "StaticTextRecordTitle", "ButtonRecordClose")
# the open record dims the whole room behind it
RECORD_VEIL = (0, 0, 0, 160)
# the button's label is in capitals like every layout button's; GUI:LobbyRecord titles the popover
RECORD_TEXT, RECORD_BUTTON_TEXT, CLOSE_TEXT = "GUI:LobbyRecord", "GUI:LobbyRecordButton", "GUI:LobbyRecordClose"

# The skirmish room's presets: a Presets button after Record opens a popover over the seats' foot, a
# title, the list of big games (filled by the menu code) and Close, under the record's veil. The list
# wears a seat dropdown's open-list art; the record's own list is a table of medals.
PRESET_SLOT_BUTTONS = (("ButtonPresetLoad", "GUI:SkirmishPresetLoad"), ("ButtonPresetSave", "GUI:SkirmishPresetSave"),
                       ("ButtonPresetClear", "GUI:SkirmishPresetClear"))
PRESET_SLOT_BUTTON_WIDTH = 150
PRESET_WINDOWS = ("ButtonPresets", "PresetPopover", "StaticTextPresetTitle", "ListboxPresets",
                  "ButtonPresetsClose") + tuple(name for name, _text in PRESET_SLOT_BUTTONS)
PRESET_TEXT, PRESET_BUTTON_TEXT, PRESET_TOOLTIP = "GUI:LobbyPresets", "GUI:LobbyPresetsButton", "TOOLTIP:LobbyPresets"
# every preset at once, its presets grouped under a heading a seat count
PRESET_POPOVER = (360, 206, 1200, 668)
PRESET_LIST_DATA = ("LENGTH: 64, AUTOSCROLL: 0, SCROLLIFATEND: 0, AUTOPURGE: 0, SCROLLBAR: 1, MULTISELECT: 0, "
                    "COLUMNS: 1, FORCESELECT: 0")

# UIStyle's tokens (UIStyle.cpp, UI-STYLE.md in the wrapper's docs/reference)
PANEL = (0, 0, 0, 200)
CARD = (10, 12, 22, 255)
FRAME_COLOR = (47, 55, 168, 255)
ACTIVE = (186, 255, 12, 255)

POPOVER_COLOR = CARD
POPOVER_BORDER = FRAME_COLOR
# GUIUtil.cpp gives a network room's cards the same, and turns them green or gold
CARD_COLOR = PANEL
CARD_BORDER = FRAME_COLOR
EMPTY_COLOR = (48, 54, 76, 255)
VEIL = (2, 4, 12, 120)

# The personality column: its combo boxes are cloned from the faction ones, so they keep EA's art.
# The heading an earlier grid gave it comes out again.
PERSONA_PREFIX, PERSONA_TOOLTIP = "ComboBoxAIPersona", "GUI:AIPersonaTooltip"
RETIRED_PERSONA_HEADING = "StaticTextAIPersona"

# The handicap column, on every row since a human takes a handicap too. Combo boxes and heading are
# cloned from the team's; the menu code fills the boxes.
HANDICAP_PREFIX, HANDICAP_TOOLTIP = "ComboBoxHandicap", "TOOLTIP:Handicap"
HANDICAP_HEADING, HANDICAP_TEXT = "StaticTextHandicap", "GUI:Handicap"

# The game speed, a label and a combo cloned from the tech respawn row's, so they inherit that row's
# art and lettering; the menu code fills the combo, and in the network rooms only the host may change
# it. All three rooms take the turbo box out that an earlier grid had cloned into the network ones.
GAME_SPEED_ROW = (("LabelGameSpeed", "LabelTechRespawn"), ("ComboBoxGameSpeed", "ComboBoxTechRespawn"))
GAME_SPEED_TEXT, GAME_SPEED_TOOLTIP = "GUI:GameSpeed", "TOOLTIP:GameSpeed"
# the network rooms' tooltip says the host picks it; the skirmish one talks about a skirmish
ROOM_GAME_SPEED_TOOLTIP = "TOOLTIP:RoomGameSpeed"
GAME_SPEED_DROPDOWN = tuple(name for name, _template in GAME_SPEED_ROW)
RETIRED_TURBO_BOX = "CheckBoxTurbo"
TABS = ("TabInfo", "TabChat", "TabLobbySettings")
SEAT_WINDOWS = ("SeatCard", "SeatBar", "SeatSwatch", "SeatTeam")
# what earlier versions of this grid added and this one takes out again
RETIRED_SEAT_WINDOWS = ("SeatBadge", "SeatStatus", "SeatEmblem")

STAT_ROWS = [
    ("StaticTextBestStreak", "StaticTextBestStreakValue"),
    ("StaticTextStreak", "StaticTextStreakValue"),
    ("StaticTextWins", "StaticTextWinsValue"),
    ("StaticTextLosses", "StaticTextLossesValue"),
]

# (heading, control prefixes, cell); a heading of None for a control under another's. The heads
# are drawn by the code; their windows are placed on them and hidden, so a lookup still finds them.
SEAT_COLUMNS = [
    ("StaticTextPlayers", ("ComboBoxPlayer",), "player"),
    (None, (PERSONA_PREFIX,), "player"),
    ("StaticTextFaction", ("ComboBoxPlayerTemplate",), "army"),
    ("StaticTextColor", ("ComboBoxColor",), "colour"),
    ("StaticTextTeam", ("ComboBoxTeam",), "team"),
    (HANDICAP_HEADING, (HANDICAP_PREFIX,), "handicap"),
]
# A seat's player name in the online room is a static text over its combo, as EA drew it; the code
# parks it. The ping light stands on the name's second line.
GAMESPY_COLUMNS = [(None, ("GenericPing",), "player"),
                   ("StaticTextPlayers", ("ComboBoxPlayer", "StaticTextPlayer"), "player")] + SEAT_COLUMNS[1:]

# The rules as keys, the owner's pick of 2026-11-28 (v3, "every choice on show"): a grid of cells, two
# to a row or one across, each its label over its control. A cell is a (label, combo) pair or a check
# box, whose label the code draws over it from the box's own words. The code draws a short list (game
# speed, superweapons, income, every check box) as segmented keys and a long one (cash, peace time,
# pile limit, tech respawn) as a stepper (GUIUtil.cpp, the room's rules); the windows stay EA's combos
# and check boxes, so a pick reaches the options string by their own messages.
CASH = ("StartingCashLabel", "ComboBoxStartingCash")
PEACE = ("LabelPeaceTime", "ComboBoxPeaceTime")
PILE = ("LabelSupplyPileLimit", "ComboBoxSupplyPileLimit")
TECH = ("LabelTechRespawn", "ComboBoxTechRespawn")
SUPERWEAPONS = ("LabelSuperweapons", "ComboBoxSuperweapons")
INCOME = ("LabelIncomeSharing", "ComboBoxIncomeSharing")
UNIT_LIMIT = ("LabelUnitLimit", "ComboBoxUnitLimit")
UNIT_LIMIT_TEXT, UNIT_LIMIT_TOOLTIP = "GUI:UnitLimit", "TOOLTIP:UnitLimit"
RETIRED_UNIT_LIMIT_BOX = "CheckBoxUnitLimit"
# The day and night cycle's box (DN in the options string) in all three rooms, cloned from the unit
# limit box so it wears that box's art, and put after it.
DAY_NIGHT = ("CheckBoxDayNight", "GUI:DayNight", "TOOLTIP:DayNight")
# Supply piles regrowing (RG=0 in the options string when off), cloned from the day and night box and
# put after it; the network rooms carry three Off/On keys on that row.
SUPPLY_REGROW = ("CheckBoxSupplyRegrow", "GUI:SupplyRegrow", "TOOLTIP:SupplyRegrow")
# The Hidden Map box sat between the two until the owner took it out of every room on 2026-11-25;
# ranked Quick Match dropped its black start on 2026-12-02 (SH in the options string, old replays).
RETIRED_HIDDEN_MAP_BOX = "CheckBoxStartShrouded"
# Extreme AI (the computer players' bonus income, off by default), cloned from the regrow box and put
# after it; GameInfo's ExtremeAI.
EXTREME_AI = ("CheckBoxExtremeAI", "GUI:ExtremeAI", "TOOLTIP:ExtremeAI")
# AI Surrender (on by default, AS=0 when off), cloned from Extreme AI and put after it.
AI_SURRENDER = ("CheckBoxAISurrender", "GUI:AISurrender", "TOOLTIP:AISurrender")
# Fearless AI (off by default, FA=1 when on), cloned from AI Surrender and put after it.
FEARLESS_AI = ("CheckBoxFearlessAI", "GUI:FearlessAI", "TOOLTIP:FearlessAI")
# The Captain box (CP in the options string, docs/plans/CAPTAIN-MODE.md in the wrapper) sat after Extreme AI
# in the network rooms until the owner made One Flag a mode of the Create Game question on 2026-12-06.
RETIRED_CAPTAIN_BOX = "CheckBoxCaptain"
# The Small Map box (SM, docs/plans/SMALL-MAP-MODE.md in the wrapper) sat after Extreme AI in the network
# rooms until the owner made it the Nomad mode of the Create Game question the same day.
RETIRED_SMALL_MAP_BOX = "CheckBoxSmallMap"
# the skirmish room is the mockup's; the network rooms add peace time and Pro Rules, the online room
# the two rules its host pins at creation (Record Stats, Original Armies Only) as a sixth row, Extreme AI
# beside them; the LAN room's four boxes go two and two
# The Direct Strike room's own two rules, in every room and hidden: its team size (a label and a combo
# cloned from the game speed row, filled by the code) and Mixed (a box cloned from the unit limit one).
# The code shows them in a Direct Strike room in place of the rules the mode sets itself, and acts on
# them itself (GUIUtil.cpp): the team size opens and closes seats through each seat's own box, Mixed
# sets the game's MX option.
DS_TEAMS = ("LabelDirectStrikeTeams", "ComboBoxDirectStrikeTeams")
DS_TEAMS_TEXT, DS_TEAMS_TOOLTIP = "GUI:DirectStrikeTeamsLabel", "TOOLTIP:DirectStrikeTeams"
DS_MIXED = ("CheckBoxDirectStrikeMixed", "GUI:DirectStrikeMixed", "TOOLTIP:DirectStrikeMixed")
# The Art of Defense room's difficulty, in every room and hidden: a label and a combo cloned from the game speed row,
# filled with the AI ladder's seven names and shown, placed and acted on by the code in an AOD room (GUIUtil.cpp).
AOD_LEVEL = ("LabelAodLevel", "ComboBoxAodLevel")
AOD_LEVEL_TEXT, AOD_LEVEL_TOOLTIP = "GUI:AodLevelLabel", "TOOLTIP:AodLevel"
# The King of the Hill room's two rules the same way: the points to win and the time limit (KothDirector.h).
KOTH_TARGET = ("LabelKothTarget", "ComboBoxKothTarget")
KOTH_TARGET_TEXT, KOTH_TARGET_TOOLTIP = "GUI:KothTargetLabel", "TOOLTIP:KothTarget"
KOTH_TIME = ("LabelKothTime", "ComboBoxKothTime")
KOTH_TIME_TEXT, KOTH_TIME_TOOLTIP = "GUI:KothTimeLabel", "TOOLTIP:KothTime"
SKIRMISH_GRID = [[GAME_SPEED_DROPDOWN], [CASH, PILE], [TECH, SUPERWEAPONS], [INCOME, UNIT_LIMIT],
                 [DAY_NIGHT[0], SUPPLY_REGROW[0]], [EXTREME_AI[0], AI_SURRENDER[0], FEARLESS_AI[0]]]
NETWORK_GRID = [[GAME_SPEED_DROPDOWN, CASH], [PEACE, PILE], [TECH, SUPERWEAPONS], [INCOME, UNIT_LIMIT]]
LAN_GRID = NETWORK_GRID + [[DAY_NIGHT[0], "CheckBoxProRules", SUPPLY_REGROW[0]],
                           [EXTREME_AI[0], AI_SURRENDER[0], FEARLESS_AI[0]]]
GAMESPY_GRID = NETWORK_GRID + [[DAY_NIGHT[0], "CheckBoxProRules", SUPPLY_REGROW[0]],
                               ["CheckBoxUseStats", "CheckBoxLimitArmies", EXTREME_AI[0], AI_SURRENDER[0]],
                               [FEARLESS_AI[0]]]
# desktop right column: 2 roomy rows of core rules; the rest live in the categorized RulesModal
CORE_SKIRMISH_GRID = [[GAME_SPEED_DROPDOWN], [CASH, SUPERWEAPONS]]
CORE_NETWORK_GRID = [[GAME_SPEED_DROPDOWN, CASH], [SUPERWEAPONS, PEACE]]
MODAL_ECONOMY = [PILE, TECH, INCOME, SUPPLY_REGROW[0], DAY_NIGHT[0]]
MODAL_COMBAT_SKIRMISH = [UNIT_LIMIT]
MODAL_COMBAT_LAN = [UNIT_LIMIT, "CheckBoxProRules"]
MODAL_COMBAT_ONLINE = [UNIT_LIMIT, "CheckBoxProRules", "CheckBoxLimitArmies", "CheckBoxUseStats"]
MODAL_AI = [EXTREME_AI[0], AI_SURRENDER[0], FEARLESS_AI[0]]
# the touch RULES page, four cells a row (GUIUtil.cpp's RULE_TOUCH_*); game speed's keys take two
TOUCH_SKIRMISH_RULES = [[GAME_SPEED_DROPDOWN, CASH, PILE], [TECH, SUPERWEAPONS, INCOME, UNIT_LIMIT],
                        [DAY_NIGHT[0], SUPPLY_REGROW[0], EXTREME_AI[0], AI_SURRENDER[0]], [FEARLESS_AI[0]]]
TOUCH_NETWORK_RULES = [[GAME_SPEED_DROPDOWN, CASH, PEACE], [PILE, TECH, SUPERWEAPONS, INCOME],
                       [UNIT_LIMIT, DAY_NIGHT[0], "CheckBoxProRules", SUPPLY_REGROW[0]]]
TOUCH_LAN_RULES = TOUCH_NETWORK_RULES + [[EXTREME_AI[0], AI_SURRENDER[0], FEARLESS_AI[0]]]
# sixteen cells hold the page and the online room has seventeen rules, so Record Stats, greyed and off in every
# custom online room (the host popup hides it), stays in the hidden rules box and Fearless AI takes its cell
TOUCH_GAMESPY_RULES = TOUCH_NETWORK_RULES + [["CheckBoxLimitArmies", EXTREME_AI[0], AI_SURRENDER[0], FEARLESS_AI[0]]]

ROOMS = {
    "SkirmishGameOptionsMenu": dict(container="SubParent", rule="Line", title="StaticTextTitle",
                                    columns=SEAT_COLUMNS, rules=SKIRMISH_GRID, core_rules=CORE_SKIRMISH_GRID,
                                    modal_cols=(MODAL_ECONOMY, MODAL_COMBAT_SKIRMISH, MODAL_AI),
                                    seat_rows=SEAT_ROWS, touch_rules=TOUCH_SKIRMISH_RULES),
    "LanGameOptionsMenu": dict(container="GadgetParent", rule="LINE", title="StaticTextTitle",
                               columns=SEAT_COLUMNS, rules=LAN_GRID, core_rules=CORE_NETWORK_GRID,
                               modal_cols=(MODAL_ECONOMY, MODAL_COMBAT_LAN, MODAL_AI),
                               chat="ListboxChatWindowLanGame", touch_rules=TOUCH_LAN_RULES, seat_rows=SEAT_ROWS),
    "GameSpyGameOptionsMenu": dict(container="FadeParent", rule="LINE", title="StaticTextGameName",
                                   columns=GAMESPY_COLUMNS, rules=GAMESPY_GRID, core_rules=CORE_NETWORK_GRID,
                                   modal_cols=(MODAL_ECONOMY, MODAL_COMBAT_ONLINE, MODAL_AI),
                                   chat="ListboxChatWindowGameSpyGameSetup", touch_rules=TOUCH_GAMESPY_RULES,
                                   seat_rows=SEAT_ROWS),
}

# every window the menu code looks up, besides the per-seat ones in the columns
NAMED = ["MapWindow", "ButtonSelectMap", "TextEntryMapDisplay", "StaticTextMapPreview", "ButtonBack",
         "ButtonStart", "PageLobbySettings"] + list(RULES_MODAL_WINDOWS) + list(DS_TEAMS) + [DS_MIXED[0]] \
    + list(AOD_LEVEL) + list(KOTH_TARGET) + list(KOTH_TIME)
NAMED_PER_SEAT = ["ComboBoxColor", "ComboBoxPlayerTemplate", "ComboBoxTeam", PERSONA_PREFIX,
                  "ButtonMapStartPosition"] + list(SEAT_WINDOWS)
NAMED_SKIRMISH = ["ButtonRecord", "ListboxInfo"] + list(RECORD_WINDOWS) + list(SEAT_SCROLL) + list(PRESET_WINDOWS)
NAMED_NETWORK_PER_SEAT = ["ButtonAccept"]
NAMED_NETWORK = ["ButtonPresets", "PresetVeil", "PresetPopover", "StaticTextPresetTitle", "ListboxPresets",
                 "ButtonPresetsClose"]


def short(window):
    return (window.name or "").split(":")[-1]


def need(layout, name):
    window = layout.find(name)
    if window is None:
        raise KeyError("layout has no %s" % name)
    return window


def left_align(window):
    if window.prop("STATICTEXTDATA") is not None:
        window.set_prop("STATICTEXTDATA", "CENTERED: 0")


def draw_data(color, border, image="NoImage"):
    first = "IMAGE: %s, COLOR: %d %d %d %d, BORDERCOLOR: %d %d %d %d" % ((image,) + color + border)
    rest = "IMAGE: NoImage, COLOR: 255 255 255 0, BORDERCOLOR: 255 255 255 0"
    return ", ".join([first] + [rest] * 8)


# ---------------------------------------------------------------------------
# what the rooms carried in before this grid, kept idempotent
# ---------------------------------------------------------------------------

def add_game_speed_row(layout, menu):
    """Clone the tech respawn row into the game speed row, once; a second run finds it there and
    only sets the room's tooltip again."""
    tooltip = GAME_SPEED_TOOLTIP if menu == "SkirmishGameOptionsMenu" else ROOM_GAME_SPEED_TOOLTIP
    for name, template in GAME_SPEED_ROW:
        control = layout.find(name)
        if control is None:
            source = need(layout, template)
            control = clone(source, "%s.wnd:%s" % (menu, name))
            if name.startswith("Label"):
                control.put_prop("TEXT", '"%s"' % GAME_SPEED_TEXT)
            layout.root.parent_of(source).children.append(control)
        control.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)


def add_check_box(layout, menu, spec, after="CheckBoxUnitLimit"):
    """Clone the `after` box into another box of that kind, put after it, once; a second run finds
    it there."""
    name, text, tooltip = spec
    if layout.find(name) is not None:
        return
    source = need(layout, after)
    box = clone(source, "%s.wnd:%s" % (menu, name))
    box.put_prop("TEXT", '"%s"' % text)
    box.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)
    parent = layout.root.parent_of(source)
    parent.children.insert(parent.children.index(source) + 1, box)


def add_direct_strike_rules(layout, menu):
    """The Direct Strike rules, cloned once and hidden; the code places and shows them."""
    add_hidden_combo_row(layout, menu, DS_TEAMS, DS_TEAMS_TEXT, DS_TEAMS_TOOLTIP)
    if layout.find(DS_MIXED[0]) is None:
        add_check_box(layout, menu, DS_MIXED, after=DAY_NIGHT[0])
        hide(need(layout, DS_MIXED[0]))


def add_combo_row(layout, menu, names, text, tooltip):
    """A visible label and combo cloned from the game speed row, once."""
    for name, template in zip(names, GAME_SPEED_DROPDOWN):
        control = layout.find(name)
        if control is None:
            source = need(layout, template)
            control = clone(source, "%s.wnd:%s" % (menu, name))
            if name.startswith("Label"):
                control.put_prop("TEXT", '"%s"' % text)
            layout.root.parent_of(source).children.append(control)
        control.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)


def add_hidden_combo_row(layout, menu, names, text, tooltip):
    """A label and a combo cloned from the game speed row, once and hidden; the code places and shows them."""
    for name, template in zip(names, GAME_SPEED_DROPDOWN):
        if layout.find(name) is None:
            source = need(layout, template)
            control = clone(source, "%s.wnd:%s" % (menu, name))
            if name.startswith("Label"):
                control.put_prop("TEXT", '"%s"' % text)
            control.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)
            hide(control)
            layout.root.parent_of(source).children.append(control)


def remove(layout, names):
    for name in names:
        window = layout.find(name)
        if window is not None:
            layout.root.parent_of(window).children.remove(window)


def add_combo_column(layout, menu, prefix, template, tooltip):
    """One combo box a seat, cloned from the template's and in once, ahead of the team heading, seat
    7 first like EA's columns. A layout that already has them is left alone."""
    if layout.find(prefix + "0") is not None:
        return
    named = lambda name: "%s.wnd:%s" % (menu, name)
    team = need(layout, "StaticTextTeam")
    container = layout.root.parent_of(team)
    added = []
    for seat in reversed(range(SEAT_COUNT)):
        combo = clone(need(layout, "%s%d" % (template, seat)), named("%s%d" % (prefix, seat)))
        combo.put_prop("TOOLTIPTEXT", '"%s"' % tooltip)
        added.append(combo)
    at = container.children.index(team)
    container.children[at:at] = added


def add_handicap_column(layout, menu):
    add_combo_column(layout, menu, HANDICAP_PREFIX, "ComboBoxTeam", HANDICAP_TOOLTIP)
    if layout.find(HANDICAP_HEADING) is not None:
        return
    team = need(layout, "StaticTextTeam")
    heading = clone(team, "%s.wnd:%s" % (menu, HANDICAP_HEADING))
    heading.put_prop("TEXT", '"%s"' % HANDICAP_TEXT)
    container = layout.root.parent_of(team)
    container.children.insert(container.children.index(team), heading)


def widen(layout):
    """Every rectangle still at 800x600 moves to where the stretch drew it on a 1920x1080 screen."""
    sx, sy = WIDE[0] / OLD[0], WIDE[1] / OLD[1]
    for node in layout.root.walk():
        left, top, right, bottom, cw, ch = node.rect
        if (cw, ch) == OLD:
            node.rect = (round(left * sx), round(top * sy), round(right * sx), round(bottom * sy)) + WIDE
    # EA's LAN root stops a pixel short; the loader only spreads a root that covers its whole
    # resolution over a wider screen, so all three are made exact
    node = layout.root
    node.rect = (0, 0) + WIDE + WIDE
    # EA's root draws the shell's ruler art, a 4:3 frame of its own: spread over a wide screen behind
    # the fitted panel it left a second outline and a stray title line. A plain veil darkens the
    # shell map instead, and the ruler comes back as a fitted window of its own (add_ruler).
    node.set_prop("STATUS", "ENABLED+NOFOCUS")
    node.set_prop("ENABLEDDRAWDATA", draw_data(VEIL, (0, 0, 0, 0)))


# ---------------------------------------------------------------------------
# the grid
# ---------------------------------------------------------------------------

def plain_window(template, name, image, color, border):
    """An empty window cloned from the room's container: no input, a colour fill or an image."""
    window = clone(template, name)
    window.children = []
    window.set_prop("STATUS", "ENABLED+NOINPUT+NOFOCUS" + ("+IMAGE" if image else ""))
    window.put_prop("SYSTEMCALLBACK", '"[None]"')
    window.set_prop("ENABLEDDRAWDATA", draw_data(color, border))
    return window


def add_ruler(layout, menu, container):
    """The ruler frame an earlier grid added, kept hidden and without its art: frame A is the code's."""
    if layout.find(RULER_WINDOW) is None:
        ruler = plain_window(container, "%s.wnd:%s" % (menu, RULER_WINDOW), False, (0, 0, 0, 0), (0, 0, 0, 0))
        layout.root.children.insert(0, ruler)
    ruler = need(layout, RULER_WINDOW)
    ruler.place(0, 0, WIDE[0], WIDE[1])
    ruler.set_prop("STATUS", "ENABLED+HIDDEN+NOINPUT+NOFOCUS")
    ruler.set_prop("ENABLEDDRAWDATA", draw_data((0, 0, 0, 0), (0, 0, 0, 0)))


def hide(window):
    status = window.prop("STATUS")
    if status is not None and "HIDDEN" not in status:
        window.set_prop("STATUS", statement(window, "STATUS") + "+HIDDEN")


def unhide(window):
    status = window.prop("STATUS")
    if status is not None and "HIDDEN" in status:
        parts = [p for p in statement(window, "STATUS").split("+") if p != "HIDDEN"]
        window.set_prop("STATUS", "+".join(parts))


def seat_rows(spec):
    return spec.get("seat_rows", SEAT_COUNT)


def add_seat_rows(layout, menu, spec):
    """The rows past the eighth: each seat control cloned from the eighth row's, once, next to it in its
    container; place_seats puts them on their rows."""
    prefixes = SEAT_ROW_PREFIXES + tuple(prefix for prefix in NETWORK_ROW_PREFIXES
                                         if layout.find("%s%d" % (prefix, SEAT_COUNT - 1)) is not None)
    for prefix in prefixes:
        source = need(layout, "%s%d" % (prefix, SEAT_COUNT - 1))
        container = layout.root.parent_of(source)
        for seat in range(SEAT_COUNT, seat_rows(spec)):
            if layout.find("%s%d" % (prefix, seat)) is None:
                container.children.insert(container.children.index(source),
                                          clone(source, "%s.wnd:%s%d" % (menu, prefix, seat)))


def add_seat_windows(layout, menu, container, spec):
    """One card, bar and two swatches a seat, at the front of the container, hidden: the code draws
    a row's wash, colour and team itself now, and only a lookup still wants them."""
    remove(layout, ["%s%d" % (kind, seat) for kind in SEAT_WINDOWS + RETIRED_SEAT_WINDOWS
                    for seat in range(seat_rows(spec))])
    template = need(layout, spec["container"])
    named = lambda kind, seat: "%s.wnd:%s%d" % (menu, kind, seat)
    added = {kind: [] for kind in SEAT_WINDOWS}
    for seat in range(seat_rows(spec)):
        for kind in SEAT_WINDOWS:
            card = kind == "SeatCard"
            added[kind].append(plain_window(template, named(kind, seat), False,
                                            CARD_COLOR if card else EMPTY_COLOR,
                                            CARD_BORDER if card else (0, 0, 0, 0)))
    for window in (window for kind in SEAT_WINDOWS for window in added[kind]):
        window.place(INNER_LEFT, ROW_TOP, 0, 0)
        hide(window)
    container.children[0:0] = [window for kind in SEAT_WINDOWS for window in added[kind]]


def row_top(seat):
    """Where a row's controls start in the file: the eight-seat place, the rows past it over them."""
    return ROW_TOP + (seat % SEAT_COUNT) * ROW_PITCH


def place_seats(layout, spec, seat_zero_player):
    """Every row's controls in their cells, a human's row: the player box centred, the personality
    under where a computer's level would stand. The code moves and sizes them per seat."""
    rows = seat_rows(spec)
    for seat in range(rows):
        accept = layout.find("ButtonAccept%d" % seat)
        if accept is not None:
            # the menu code still shows and colours it; the row says READY in words now
            accept.place(INNER_LEFT, row_top(seat), 0, 0)
    for heading_name, prefixes, cell in spec["columns"]:
        left, right = CELLS[cell]
        if heading_name is not None:
            heading = need(layout, heading_name)
            heading.place(left, HEADER_TOP, right - left, HEADER_HEIGHT)
            left_align(heading)
            hide(heading)
        for seat in range(rows):
            top = row_top(seat)
            for prefix in prefixes:
                name = "%s%d" % (prefix, seat)
                if seat == 0 and prefix == "ComboBoxPlayer" and seat_zero_player:
                    # in the skirmish room the local player's seat is a text entry, not a combo box
                    name = seat_zero_player
                control = need(layout, name)
                if prefix == "GenericPing":
                    control.place(PING_RIGHT - PING, top + PING_TOP, PING, PING)
                elif prefix == PERSONA_PREFIX:
                    control.place(LEVEL_RIGHT + GAP, top + ROW_BOX_TOP, right - LEVEL_RIGHT - GAP, ROW_BOX_HEIGHT)
                elif prefix in ("ComboBoxPlayer", "StaticTextPlayer"):
                    control.place(left, top + ROW_BOX_TOP, LEVEL_RIGHT - left, ROW_BOX_HEIGHT)
                else:
                    control.place(left, top + ROW_BOX_TOP, right - left, ROW_BOX_HEIGHT)
    return SEATS_BOTTOM


def statement(window, key):
    """A property's value as one line, without its keyword and semicolon."""
    text = window.prop(key)
    if text is None:
        raise KeyError("%s has no %s" % (short(window), key))
    return text.split("=", 1)[1].strip().rstrip(";").strip()


def place_seat_scroll(layout, menu, container, spec):
    """The skirmish room's scroll gadgets, an up and a down button and a slider wearing the art of
    a seat's dropdown list. The buttons start from Back's and the track from the online lobby's chat
    slider, once; every run sets their art and place."""
    named = lambda name: "%s.wnd:%s" % (menu, name)
    art = need(layout, SEAT_SCROLL_ART)
    for name in (SEAT_SCROLL_UP, SEAT_SCROLL_DOWN):
        if layout.find(name) is None:
            button = clone(need(layout, "ButtonBack"), named(name))
            container.children.append(button)
    if layout.find(SEAT_SCROLL_SLIDER) is None:
        menu_name, template_name = SLIDER_TEMPLATE
        template = wndlayout.load(os.path.join(MENUS, menu_name + ".wnd")).find(template_name)
        container.children.append(clone(template, named(SEAT_SCROLL_SLIDER)))

    for name, part in ((SEAT_SCROLL_UP, "UP"), (SEAT_SCROLL_DOWN, "DOWN")):
        button = need(layout, name)
        button.set_prop("STATUS", "ENABLED+IMAGE+NOFOCUS")
        button.set_prop("HEADERTEMPLATE", '"[None]"')
        button.set_prop("TEXT", '""')
        for state in ("ENABLED", "DISABLED", "HILITE"):
            button.set_prop(state + "DRAWDATA", statement(art, "LISTBOX%s%sBUTTONDRAWDATA" % (state, part)))
    slider = need(layout, SEAT_SCROLL_SLIDER)
    slider.set_prop("STATUS", "ENABLED+IMAGE")
    for state in ("ENABLED", "DISABLED", "HILITE"):
        slider.set_prop(state + "DRAWDATA", statement(art, "LISTBOX%sSLIDERDRAWDATA" % state))
        slider.set_prop("SLIDERTHUMB%sDRAWDATA" % state, statement(art, "SLIDERTHUMB%sDRAWDATA" % state))

    # the code draws the track and moves the seats by the wheel and a click on it; the gadgets stay
    # on it, hidden, for the lookups
    left, top, width, height = TRACK
    for name in SEAT_SCROLL:
        need(layout, name).place(left, top, width, height)
        hide(need(layout, name))


def place_map(layout):
    """The map at the column's top at the pickers' wide shape (542 by 278); the code fits a squarer
    map into it. Its name under it with Select Map at the right; the MAP head is the code's."""
    heading = need(layout, "StaticTextMapPreview")
    heading.place(COLUMN_LEFT, HEADER_TOP, INNER_RIGHT - COLUMN_LEFT, HEADER_HEIGHT)
    left_align(heading)
    hide(heading)
    map_window = need(layout, "MapWindow")
    map_window.place(COLUMN_LEFT, MAP_TOP, MAP_WIDTH, MAP_HEIGHT)
    # the start spots are placed by the menu code from the map; only their size is the layout's
    for spot in map_window.children:
        spot.place(COLUMN_LEFT, MAP_TOP, SPOT, SPOT)
    select = need(layout, "ButtonSelectMap")
    select.place(INNER_RIGHT - SELECT_MAP_WIDTH, MAP_CAPTION_TOP, SELECT_MAP_WIDTH, SELECT_MAP_HEIGHT)
    name = need(layout, "TextEntryMapDisplay")
    name.place(COLUMN_LEFT, MAP_CAPTION_TOP, INNER_RIGHT - SELECT_MAP_WIDTH - GAP - COLUMN_LEFT, 30)
    left_align(name)


def rule_look(rows):
    """The label band, box and row gap for that many rows: the mockup's where they fit the column."""
    for label, box, gap in RULE_LOOKS:
        if rows * (label + box) + (rows - 1) * gap <= SEATS_BOTTOM - RULES_TOP:
            return label, box, gap
    raise ValueError("%d rows of rules do not fit the column" % rows)


def move_window(layout, window, target_parent):
    """Move a window under target_parent if it is not already there."""
    old = layout.root.parent_of(window)
    if old is target_parent:
        return
    if old is not None:
        old.children.remove(window)
    target_parent.children.append(window)


def place_rules(layout, menu, container, spec):
    """Two-layer rules: 2 roomy core rows in PageLobbySettings (y 542..686), plus a categorized
    RulesModal (Economy & Map, Combat & Units, AI) opened by ButtonMoreRules in the RULES header."""
    named = lambda name: "%s.wnd:%s" % (menu, name)
    page = need(layout, "PageLobbySettings")
    page.place(COLUMN_LEFT, RULES_TOP, INNER_RIGHT - COLUMN_LEFT, CORE_RULES_HEIGHT)
    page.set_prop("STATUS", "ENABLED+NOFOCUS")
    label_height, box_height, gap = CORE_RULE_LOOK
    top = RULES_TOP
    for row in spec["core_rules"]:
        cell = (INNER_RIGHT - COLUMN_LEFT - RULE_CELL_GAP * (len(row) - 1)) // len(row)
        for index, item in enumerate(row):
            left = COLUMN_LEFT + index * (cell + RULE_CELL_GAP)
            right = INNER_RIGHT if index == len(row) - 1 else left + cell
            if isinstance(item, tuple):
                label = need(layout, item[0])
                move_window(layout, label, page)
                label.place(left, top, right - left, label_height)
                left_align(label)
                item = item[1]
            ctrl = need(layout, item)
            move_window(layout, ctrl, page)
            ctrl.place(left, top + label_height, right - left, box_height)
        top += label_height + box_height + gap

    # ButtonMoreRules in the RULES header, right-aligned to the column edge
    more = layout.find("ButtonMoreRules")
    if more is None:
        more = clone(need(layout, "ButtonBack"), named("ButtonMoreRules"))
        container.children.append(more)
    more.set_prop("TEXT", '"%s"' % MORE_RULES_TEXT)
    drop_prop(more, "TOOLTIPTEXT")
    unhide(more)
    more.place(*MORE_RULES_RECT)

    # RulesVeil and RulesModal (same box pattern as Record and Presets), last in container
    veil = layout.find("RulesVeil")
    if veil is None:
        veil = plain_window(container, named("RulesVeil"), False, RECORD_VEIL, (0, 0, 0, 0))
        veil.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        container.children.append(veil)
    veil.place(*FRAME)
    hide(veil)

    modal = layout.find("RulesModal")
    if modal is None:
        modal = plain_window(container, named("RulesModal"), False, POPOVER_COLOR, POPOVER_BORDER)
        modal.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        title = clone(need(layout, "StaticTextMapPreview"), named("StaticTextRulesTitle"))
        title.put_prop("TEXT", '"%s"' % ALL_RULES_TEXT)
        close = clone(need(layout, "ButtonBack"), named("ButtonRulesClose"))
        close.put_prop("TEXT", '"%s"' % CLOSE_TEXT)
        modal.children = [title, close]
        container.children.append(modal)
    # keep RulesVeil just before RulesModal, both at the end of container so they draw over everything
    for win in (veil, modal):
        container.children.remove(win)
        container.children.append(win)
    modal.place(*RULES_MODAL)
    modal.set_prop("ENABLEDDRAWDATA", draw_data(POPOVER_COLOR, POPOVER_BORDER))
    modal.put_prop("SYSTEMCALLBACK", '"PassMessagesToParentSystem"')
    hide(modal)

    m_left, m_top, m_width, m_height = RULES_MODAL
    m_right, m_bottom = m_left + m_width - POPOVER_PADDING, m_top + m_height - POPOVER_PADDING
    title = need(layout, "StaticTextRulesTitle")
    title.place(m_left + POPOVER_PADDING - TEXT_NUDGE, m_top + POPOVER_PADDING, m_width // 2, POPOVER_TITLE_HEIGHT)
    left_align(title)
    title.set_prop("TEXT", '"%s"' % ALL_RULES_TEXT)
    title.set_prop("TEXTCOLOR", "ENABLED: %d %d %d %d, ENABLEDBORDER: 0 0 0 255, DISABLED: 192 192 192 255, "
                   "DISABLEDBORDER: 64 64 64 255, HILITE: 128 128 255 255, HILITEBORDER: 0 0 128 255" % ACTIVE)
    close_top = m_bottom - BUTTON_HEIGHT
    close_btn = need(layout, "ButtonRulesClose")
    close_btn.set_prop("TEXT", '"%s"' % CLOSE_TEXT)
    close_btn.place(m_right - CLOSE_WIDTH, close_top, CLOSE_WIDTH, BUTTON_HEIGHT)

    # 4 quick rule preset buttons at the top of RulesModal
    for index, (pname, ptext) in enumerate(RULE_PRESET_BUTTONS):
        btn = layout.find(pname)
        if btn is None:
            btn = clone(close_btn, named(pname))
            drop_prop(btn, "TOOLTIPTEXT")
            modal.children.append(btn)
        btn.set_prop("TEXT", '"%s"' % ptext)
        btn.place(m_left + POPOVER_PADDING + index * (RULE_PRESET_WIDTH + RULE_PRESET_GAP), RULE_PRESET_TOP,
                  RULE_PRESET_WIDTH, RULE_PRESET_HEIGHT)

    # 3 categorized columns of advanced rules inside RulesModal
    m_label_h, m_box_h, m_gap = RULES_MODAL_ROW_LOOK
    for col_index, col_items in enumerate(spec["modal_cols"]):
        col_left = m_left + POPOVER_PADDING + col_index * (RULES_MODAL_COL_WIDTH + RULES_MODAL_COL_GAP)
        y = RULES_MODAL_COLS_TOP
        for item in col_items:
            if isinstance(item, tuple):
                lbl = need(layout, item[0])
                move_window(layout, lbl, modal)
                lbl.place(col_left, y, RULES_MODAL_COL_WIDTH, m_label_h)
                left_align(lbl)
                item = item[1]
            ctrl = need(layout, item)
            move_window(layout, ctrl, modal)
            ctrl.place(col_left, y + m_label_h, RULES_MODAL_COL_WIDTH, m_box_h)
            y += m_label_h + m_box_h + m_gap


def place_frame(layout, spec):
    """The panel on frame A's rect, its fill and edge the code's; the title and the header rule stay
    for the code to read and are hidden. Back bottom left, Play / Start the lit key bottom right."""
    container = need(layout, spec["container"])
    container.place(*FRAME)
    container.set_prop("ENABLEDDRAWDATA", draw_data((0, 0, 0, 0), (0, 0, 0, 0)))
    title = need(layout, spec["title"])
    title.place(*TITLE)
    left_align(title)
    hide(title)
    rule = need(layout, spec["rule"])
    rule.place(FRAME[0], RULE_TOP, FRAME[2], 0)
    rule.set_prop("ENABLEDDRAWDATA", draw_data((0, 0, 0, 0), (0, 0, 0, 0)))
    hide(rule)
    need(layout, "ButtonBack").place(INNER_LEFT, BUTTON_TOP, BACK_WIDTH, BUTTON_HEIGHT)
    need(layout, "ButtonStart").place(COLUMN_LEFT, BUTTON_TOP, INNER_RIGHT - COLUMN_LEFT, BUTTON_HEIGHT)


def add_tabs(layout, menu, container):
    """RULES and CHAT tabs: kept hidden on desktop (chat is always visible below the core rules),
    shown in the touch foot bar."""
    left = COLUMN_LEFT
    for name, text, width in TABS_LAYOUT:
        tab = layout.find(name)
        if tab is None:
            tab = clone(need(layout, "ButtonBack"), "%s.wnd:%s" % (menu, name))
            container.children.append(tab)
        tab.set_prop("TEXT", '"%s"' % text)
        drop_prop(tab, "TOOLTIPTEXT")
        tab.place(left, RULES_Y, width, TAB_HEIGHT)
        hide(tab)
        left += width + GAP


def place_chat(layout, listbox):
    """Always-visible chat under the core rules and active badges (y 724..952)."""
    entry_top = SEATS_BOTTOM - 6 - CHAT_ENTRY_HEIGHT
    need(layout, listbox).place(COLUMN_LEFT + 6, CHAT_TOP + 6, INNER_RIGHT - COLUMN_LEFT - 12,
                                entry_top - GAP - (CHAT_TOP + 6))
    need(layout, "TextEntryChat").place(COLUMN_LEFT + 6, entry_top,
                                        INNER_RIGHT - COLUMN_LEFT - SEND_WIDTH - 20, CHAT_ENTRY_HEIGHT)
    need(layout, "ButtonEmote").place(INNER_RIGHT - 6 - SEND_WIDTH, entry_top, SEND_WIDTH, CHAT_ENTRY_HEIGHT)
    need(layout, "ButtonEmote").put_prop("TEXT", '"GUI:RoomSend"')


def skirmish_panels(parent):
    """EA left the honours frame and the career stats panel unnamed; the stats panel is the one
    with children."""
    unnamed = [child for child in parent.children if not short(child)]
    info_frames = [child for child in unnamed if not child.children]
    stats_panels = [child for child in unnamed if child.children]
    if len(info_frames) != 1 or len(stats_panels) != 1:
        raise ValueError("expected one info frame and one stats panel in %s, found %d and %d"
                         % (short(parent), len(info_frames), len(stats_panels)))
    return info_frames[0], stats_panels[0]


def add_record_popover(layout, menu, container):
    """The honours frame, its list and the stats panel move into a hidden window of their own, last
    in the container so it draws over the seats, with a title and a close button; Record beside Back
    opens it. Once there, a second run finds them and moves nothing."""
    named = lambda name: "%s.wnd:%s" % (menu, name)
    back = need(layout, "ButtonBack")
    if layout.find("ButtonRecord") is None:
        record = clone(back, named("ButtonRecord"))
        record.put_prop("TEXT", '"%s"' % RECORD_TEXT)
        container.children.insert(container.children.index(back) + 1, record)
    popover = layout.find("RecordPopover")
    if popover is None:
        popover = plain_window(container, named("RecordPopover"), False, POPOVER_COLOR, POPOVER_BORDER)
        popover.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        info_frame, stats_panel = skirmish_panels(container)
        listbox = need(layout, "ListboxInfo")
        for window in (info_frame, listbox, stats_panel):
            container.children.remove(window)
        title = clone(need(layout, "StaticTextMapPreview"), named("StaticTextRecordTitle"))
        title.put_prop("TEXT", '"%s"' % RECORD_TEXT)
        close = clone(back, named("ButtonRecordClose"))
        close.put_prop("TEXT", '"%s"' % CLOSE_TEXT)
        popover.children = [title, info_frame, listbox, stats_panel, close]
        container.children.append(popover)
    if layout.find("RecordVeil") is None:
        # the menu code gives it the input that closes the record
        veil = plain_window(container, named("RecordVeil"), False, RECORD_VEIL, (0, 0, 0, 0))
        veil.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        container.children.insert(container.children.index(popover), veil)
    return popover


def place_record(layout, menu, container):
    """The battle honours and the career record, side by side in the popover over the seats, the
    veil under it over the whole room."""
    popover = add_record_popover(layout, menu, container)
    need(layout, "RecordVeil").place(*FRAME)
    popover.place(*POPOVER)
    popover.set_prop("ENABLEDDRAWDATA", draw_data(POPOVER_COLOR, POPOVER_BORDER))
    left, top, width, height = POPOVER
    right, bottom = left + width - POPOVER_PADDING, top + height - POPOVER_PADDING
    title = need(layout, "StaticTextRecordTitle")
    title.place(left + POPOVER_PADDING - TEXT_NUDGE, top + POPOVER_PADDING, width // 2, POPOVER_TITLE_HEIGHT)
    left_align(title)
    # a heading inside a panel is ACTIVE, as the options pages' are
    title.set_prop("TEXTCOLOR", "ENABLED: %d %d %d %d, ENABLEDBORDER: 0 0 0 255, DISABLED: 192 192 192 255, "
                   "DISABLEDBORDER: 64 64 64 255, HILITE: 128 128 255 255, HILITEBORDER: 0 0 128 255" % ACTIVE)
    close_top = bottom - BUTTON_HEIGHT
    need(layout, "ButtonRecordClose").place(right - CLOSE_WIDTH, close_top, CLOSE_WIDTH, BUTTON_HEIGHT)

    info_frame, stats_panel = skirmish_panels(popover)
    body_top = top + POPOVER_PADDING + POPOVER_TITLE_HEIGHT + GAP
    body_height = close_top - GAP - body_top
    stats_left = right - STATS_WIDTH
    honours_width = stats_left - 16 - left - POPOVER_PADDING
    for window in (info_frame, need(layout, "ListboxInfo")):
        window.place(left + POPOVER_PADDING, body_top, honours_width, body_height)
    stats_panel.place(stats_left, body_top, STATS_WIDTH, body_height)
    value_left = right - 16 - STAT_VALUE_WIDTH
    for row, (label_name, value_name) in enumerate(STAT_ROWS):
        row_top = body_top + 16 + row * STAT_PITCH
        label = need(layout, label_name)
        # the word ends 8 before its figure (it ended 10 before: the nudge came off its width too)
        label_left = stats_left + 16 - TEXT_NUDGE
        label.place(label_left, row_top, value_left - GAP - label_left, CONTROL_HEIGHT)
        left_align(label)
        need(layout, value_name).place(value_left, row_top, STAT_VALUE_WIDTH, CONTROL_HEIGHT)
    record = need(layout, "ButtonRecord")
    record.place(INNER_LEFT + KEY_PITCH, BUTTON_TOP, BUDDIES_WIDTH, BUTTON_HEIGHT)
    record.set_prop("TEXT", '"%s"' % RECORD_BUTTON_TEXT)


def drop_prop(window, key):
    at = window.prop_index(key)
    if at >= 0:
        end = at
        while ";" not in window.props[end]:
            end += 1
        del window.props[at:end + 1]


def place_presets(layout, menu, container):
    """The Presets button after Record and its popover, standing on the seats' foot over the Presets
    button's corner, last in the container so it draws over the seats; once there, a second run finds
    them and only places them and sets their art."""
    named = lambda name: "%s.wnd:%s" % (menu, name)
    record = need(layout, "ButtonRecord")
    if layout.find("ButtonPresets") is None:
        container.children.insert(container.children.index(record) + 1, clone(record, named("ButtonPresets")))
    popover = layout.find("PresetPopover")
    if popover is None:
        popover = plain_window(container, named("PresetPopover"), False, POPOVER_COLOR, POPOVER_BORDER)
        popover.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        popover.children = [clone(need(layout, "StaticTextRecordTitle"), named("StaticTextPresetTitle")),
                            clone(need(layout, "ListboxInfo"), named("ListboxPresets")),
                            clone(need(layout, "ButtonRecordClose"), named("ButtonPresetsClose"))]
        container.children.append(popover)

    # in the header now, drawn by the code as the PRESET field
    button = need(layout, "ButtonPresets")
    button.place(*PRESETS_RECT)
    button.set_prop("TEXT", '"%s"' % PRESET_BUTTON_TEXT)
    button.put_prop("TOOLTIPTEXT", '"%s"' % PRESET_TOOLTIP)
    close_top = style_preset_popover(layout, popover)
    # the custom slots' Load, Save and Clear, Close's twins, left to right ahead of it
    left = PRESET_POPOVER[0]
    for index, (name, text) in enumerate(PRESET_SLOT_BUTTONS):
        button = layout.find(name)
        if button is None:
            button = clone(need(layout, "ButtonPresetsClose"), named(name))
            popover.children.append(button)
        button.set_prop("TEXT", '"%s"' % text)
        button.place(left + POPOVER_PADDING + index * (PRESET_SLOT_BUTTON_WIDTH + GAP), close_top,
                     PRESET_SLOT_BUTTON_WIDTH, BUTTON_HEIGHT)


def place_network_presets(layout, menu, container, spec):
    """A network room's presets, the host's: a key in the foot left of Start, and the skirmish room's box
    over the room with its own veil, the list alone in it (the custom slots are the skirmish room's).
    Made once from Back, the map's caption and the chat list; a second run only places them."""
    named = lambda name: "%s.wnd:%s" % (menu, name)
    back = need(layout, "ButtonBack")
    if layout.find("ButtonPresets") is None:
        parent = layout.root.parent_of(back)
        parent.children.insert(parent.children.index(back) + 1, clone(back, named("ButtonPresets")))
    popover = layout.find("PresetPopover")
    if popover is None:
        popover = plain_window(container, named("PresetPopover"), False, POPOVER_COLOR, POPOVER_BORDER)
        popover.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        popover.children = [clone(need(layout, "StaticTextMapPreview"), named("StaticTextPresetTitle")),
                            clone(need(layout, spec["chat"]), named("ListboxPresets")),
                            clone(back, named("ButtonPresetsClose"))]
        for child in popover.children:
            unhide(child)
        container.children.append(popover)
    if layout.find("PresetVeil") is None:
        # the menu code gives it the input that closes the box
        veil = plain_window(container, named("PresetVeil"), False, RECORD_VEIL, (0, 0, 0, 0))
        veil.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
        container.children.insert(container.children.index(popover), veil)
    need(layout, "PresetVeil").place(*FRAME)
    need(layout, "ButtonPresetsClose").set_prop("TEXT", '"%s"' % CLOSE_TEXT)

    button = need(layout, "ButtonPresets")
    button.place(COLUMN_LEFT - 2 * GAP - BUDDIES_WIDTH, BUTTON_TOP, BUDDIES_WIDTH, BUTTON_HEIGHT)
    button.set_prop("TEXT", '"%s"' % PRESET_BUTTON_TEXT)
    button.put_prop("TOOLTIPTEXT", '"%s"' % PRESET_TOOLTIP)
    style_preset_popover(layout, popover)
    # the title as the skirmish room's box has it, from the record's: left, in the heading's ink
    title = need(layout, "StaticTextPresetTitle")
    left_align(title)
    title.set_prop("TEXTCOLOR", "ENABLED: %d %d %d %d, ENABLEDBORDER: 0 0 0 255, DISABLED: 192 192 192 255, "
                   "DISABLEDBORDER: 64 64 64 255, HILITE: 128 128 255 255, HILITEBORDER: 0 0 128 255" % ACTIVE)


def style_preset_popover(layout, popover):
    """The presets box over the room: its title, the list in a seat dropdown's open-list art and Close at
    its foot. The close key's top, for the keys beside it."""
    left, top, width, height = PRESET_POPOVER
    popover.place(left, top, width, height)
    popover.set_prop("ENABLEDDRAWDATA", draw_data(POPOVER_COLOR, POPOVER_BORDER))
    right, bottom = left + width - POPOVER_PADDING, top + height - POPOVER_PADDING
    title = need(layout, "StaticTextPresetTitle")
    title.place(left + POPOVER_PADDING - TEXT_NUDGE, top + POPOVER_PADDING, width // 2, POPOVER_TITLE_HEIGHT)
    title.set_prop("TEXT", '"%s"' % PRESET_TEXT)
    close_top = bottom - BUTTON_HEIGHT
    need(layout, "ButtonPresetsClose").place(right - CLOSE_WIDTH, close_top, CLOSE_WIDTH, BUTTON_HEIGHT)

    # the list in a seat dropdown's open-list art, lettering and scroll bar, one column of text
    art = need(layout, SEAT_SCROLL_ART)
    listbox = need(layout, "ListboxPresets")
    body_top = top + POPOVER_PADDING + POPOVER_TITLE_HEIGHT + GAP
    listbox.place(left + POPOVER_PADDING, body_top, width - 2 * POPOVER_PADDING, close_top - GAP - body_top)
    drop_prop(listbox, "TOOLTIPTEXT")
    for key in ("FONT", "HEADERTEMPLATE", "TEXTCOLOR"):
        listbox.set_prop(key, statement(art, key))
    for state in ("ENABLED", "DISABLED", "HILITE"):
        listbox.set_prop(state + "DRAWDATA", statement(art, "COMBOBOXLISTBOX%sDRAWDATA" % state))
        for part in ("UPBUTTON", "DOWNBUTTON", "SLIDER"):
            key = "LISTBOX%s%sDRAWDATA" % (state, part)
            listbox.put_prop(key, statement(art, key))
        listbox.put_prop("SLIDERTHUMB%sDRAWDATA" % state, statement(art, "SLIDERTHUMB%sDRAWDATA" % state))
    listbox.set_prop("LISTBOXDATA", PRESET_LIST_DATA)
    return close_top


def build(layout, menu):
    spec = ROOMS[menu]
    widen(layout)
    add_combo_column(layout, menu, PERSONA_PREFIX, "ComboBoxPlayerTemplate", PERSONA_TOOLTIP)
    add_handicap_column(layout, menu)
    add_seat_rows(layout, menu, spec)
    # the network rooms take their RULES and CHAT tabs back (add_tabs); the info tab is gone for good
    remove(layout, (TABS if "chat" not in spec else ("TabInfo",))
           + (RETIRED_PERSONA_HEADING, RETIRED_TURBO_BOX, RETIRED_HIDDEN_MAP_BOX))
    add_game_speed_row(layout, menu)
    add_combo_row(layout, menu, UNIT_LIMIT, UNIT_LIMIT_TEXT, UNIT_LIMIT_TOOLTIP)
    add_check_box(layout, menu, DAY_NIGHT)
    add_check_box(layout, menu, SUPPLY_REGROW, after=DAY_NIGHT[0])
    add_check_box(layout, menu, EXTREME_AI, after=SUPPLY_REGROW[0])
    add_check_box(layout, menu, AI_SURRENDER, after=EXTREME_AI[0])
    add_check_box(layout, menu, FEARLESS_AI, after=AI_SURRENDER[0])
    remove(layout, (RETIRED_UNIT_LIMIT_BOX, RETIRED_CAPTAIN_BOX, RETIRED_SMALL_MAP_BOX))
    add_direct_strike_rules(layout, menu)
    add_hidden_combo_row(layout, menu, AOD_LEVEL, AOD_LEVEL_TEXT, AOD_LEVEL_TOOLTIP)
    add_hidden_combo_row(layout, menu, KOTH_TARGET, KOTH_TARGET_TEXT, KOTH_TARGET_TOOLTIP)
    add_hidden_combo_row(layout, menu, KOTH_TIME, KOTH_TIME_TEXT, KOTH_TIME_TOOLTIP)
    container = need(layout, spec["container"])
    add_ruler(layout, menu, container)
    add_seat_windows(layout, menu, container, spec)
    place_frame(layout, spec)
    place_seats(layout, spec, "TextEntryPlayerName" if menu == "SkirmishGameOptionsMenu" else None)
    if "chat" not in spec:
        place_seat_scroll(layout, menu, container, spec)
    place_rules(layout, menu, container, spec)
    place_map(layout)
    if "chat" in spec:
        add_tabs(layout, menu, container)
        place_chat(layout, spec["chat"])
        place_network_presets(layout, menu, container, spec)
    else:
        place_record(layout, menu, container)
        place_presets(layout, menu, container)
    # keep RulesVeil and RulesModal last in container so they draw above Record/Preset/Chat
    for top_win in ("RulesVeil", "RulesModal"):
        win = need(layout, top_win)
        container.children.remove(win)
        container.children.append(win)
    if menu == "GameSpyGameOptionsMenu":
        need(layout, "ButtonCommunicator").place(INNER_LEFT + KEY_PITCH, BUTTON_TOP, BUDDIES_WIDTH,
                                                 BUTTON_HEIGHT)
    return layout


# ---------------------------------------------------------------------------
# the touch form
# ---------------------------------------------------------------------------

TOUCH_BOARD = (2400, 1080)
GUIUTIL = os.path.join(HERE, "..", "GameEngine", "Source", "GameNetwork", "GUIUtil.cpp")
LENS_TABLES = ("theRoomLensX", "theRoomLensSeatY", "theRoomLensColumnY", "theRoomLensPickerX", "theRoomLensPickerY")
DP = 1080.0 / 460.8
TOUCH_TARGET = int(round(48 * DP))         # 112, a key, a tab, a field
TOUCH_PRIMARY = int(round(64 * DP))        # 150, Start
TOUCH_INSET, TOUCH_RIGHT = 84, 2316        # the 36 dp side inset
TOUCH_GAP = 24
# the header row and the foot band, as GUIUtil.cpp's touch room draws them (its title from 344)
TOUCH_HEADER_TOP, TOUCH_FOOT_TOP, TOUCH_FOOT_BOTTOM = 14, 911, 1061
TOUCH_TAB_WIDTH = 300
TOUCH_COLUMN_LEFT = 1796                   # the right column, map to Start (GUIUtil.cpp's ROOM_TOUCH_COLUMN)
TOUCH_PAGE = (TOUCH_INSET, 166, 1772, 896)  # the rules and chat pages over the seat column (ROOM_TOUCH_PAGE_RIGHT)
# the seat sheet a touch row's tap opens (GUIUtil.cpp, openSeatSheet): the code draws it and lays the
# seat's own boxes out on it, so the file holds only the hidden window, last so it stands over the room
SEAT_SHEET = "SeatSheet"
TOUCH_SPOT = 2 * SPOT
TOUCH_PLACE = {
    "ButtonBack": (TOUCH_INSET, TOUCH_HEADER_TOP, 240, TOUCH_TARGET),
    "ButtonStart": (TOUCH_COLUMN_LEFT, TOUCH_FOOT_TOP, TOUCH_RIGHT - TOUCH_COLUMN_LEFT, TOUCH_PRIMARY),
    # FitLobbyRoomMap's touch places (GUIUtil.cpp's ROOM_TOUCH_MAP_* and ROOM_TOUCH_SELECT_MAP_TOP): the map at
    # most 520 by 550 with its name on a band across its foot, Select Map at 728.  The file keeps the two apart
    # (a square map's band at 643); the code lays the band over the picture
    "MapWindow": (TOUCH_COLUMN_LEFT, 166, TOUCH_RIGHT - TOUCH_COLUMN_LEFT, 477),
    "TextEntryMapDisplay": (TOUCH_COLUMN_LEFT, 643, TOUCH_RIGHT - TOUCH_COLUMN_LEFT, 43),
    "ButtonSelectMap": (TOUCH_COLUMN_LEFT, 728, TOUCH_RIGHT - TOUCH_COLUMN_LEFT, TOUCH_TARGET),
    "PageLobbySettings": (TOUCH_PAGE[0], TOUCH_PAGE[1], TOUCH_PAGE[2] - TOUCH_PAGE[0], TOUCH_PAGE[3] - TOUCH_PAGE[1]),
    # the skirmish room's presets key where the desktop header has it, 48 dp tall
    "ButtonPresets": (1851, TOUCH_HEADER_TOP, TOUCH_RIGHT - 1851, TOUCH_TARGET),
    "RecordVeil": (0, 0) + TOUCH_BOARD,
    "PresetVeil": (0, 0) + TOUCH_BOARD,
}
# the foot's tabs and second keys, left to right from the inset; PLAYERS is the touch room's own tab
TOUCH_SEATS_TAB = ("TabSeats", "GUI:RoomPlayersTab")
TOUCH_SKIRMISH_FOOT = (TOUCH_SEATS_TAB, ("TabLobbySettings", "GUI:RoomRules"), ("ButtonRecord", None))
# a network room's presets key (the host's) after the rest; the room code hides it from a joiner
TOUCH_NETWORK_FOOT = (TOUCH_SEATS_TAB, ("TabLobbySettings", None), ("TabChat", None), ("ButtonCommunicator", None),
                      ("ButtonPresets", None))
TOUCH_SEND_WIDTH = 300
TOUCH_BACK_TEXT = "GUI:Back"
# the record and presets boxes stay centred and grow half again; their keys rise to 48 dp
TOUCH_POPOVERS = ("RecordPopover", "PresetPopover")
TOUCH_POPOVER_SCALE = 1.5
POPOVER_CENTRE = (960, 540)
PRESSED = ("PUSHBUTTON", "CHECKBOX", "RADIOBUTTON", "ENTRYFIELD", "COMBOBOX")


def room_lens(path=GUIUTIL):
    """The room's lens out of GUIUtil.cpp: its knots across and down each column, the column's edge
    and the touch rules page's cells."""
    with open(path, "rb") as fp:
        text = fp.read().decode("latin-1")
    lens = {}
    for name in LENS_TABLES:
        body = re.search(r"%s\[\]\s*=\s*\{(.*?)\};" % name, text, re.S)
        if body is None:
            raise ValueError("GUIUtil.cpp has no %s table" % name)
        lens[name] = [(int(a), int(b)) for a, b in re.findall(r"\{\s*(-?\d+),\s*(-?\d+)\s*\}", body.group(1))]
    column = re.search(r"ROOM_LENS_COLUMN\s*=\s*(\d+)", text)
    if column is None:
        raise ValueError("GUIUtil.cpp has no ROOM_LENS_COLUMN")
    lens["column"] = int(column.group(1))
    for name, value in (("ROOM_TOUCH_COLUMN", TOUCH_COLUMN_LEFT), ("ROOM_TOUCH_PAGE_RIGHT", TOUCH_PAGE[2])):
        found = re.search(r"%s\s*=\s*(\d+)" % name, text)
        if found is None or int(found.group(1)) != value:
            raise ValueError("GUIUtil.cpp's %s is not this script's %d" % (name, value))
    for key in ("LEFT", "TOP", "CELL", "GAP", "BAND", "BOX"):
        value = re.search(r"RULE_TOUCH_%s\s*=\s*(\d+)" % key, text)
        if value is None:
            raise ValueError("GUIUtil.cpp has no RULE_TOUCH_%s" % key)
        lens["rule_" + key.lower()] = int(value.group(1))
    return lens


def lens_map(knots, value):
    """roomLensMap: straight between the knots, the last stretch carried on past them."""
    stretches = list(zip(knots, knots[1:]))
    for index, ((start, start_to), (end, end_to)) in enumerate(stretches):
        if value <= end or index == len(stretches) - 1:
            return start_to + (value - start) * (end_to - start_to) / (end - start) if end > start else start_to
    return value


def lens_rect(lens, left, top, right, bottom, across="theRoomLensX", seats_down="theRoomLensSeatY"):
    """LobbyLensRect on the touch board, the room's lens unless told the picker's: the right column's
    knots down from its edge, the seat column's left of it."""
    down = lens["theRoomLensColumnY"] if left >= lens["column"] else lens[seats_down]
    across = lens[across]
    return tuple(int(lens_map(knots, value) + 0.5)
                 for knots, value in ((across, left), (down, top), (across, right), (down, bottom)))


def touch_popover(popover):
    """Half as large again about the room's centre, the touch board's; its keys 48 dp from their foot,
    what stood on them ending a gap over them."""
    scale = TOUCH_POPOVER_SCALE
    centre = (TOUCH_BOARD[0] // 2, TOUCH_BOARD[1] // 2)
    for node in popover.walk():
        left, top, right, bottom = node.rect[:4]
        node.rect = tuple(int(round(centre[axis] + (value - POPOVER_CENTRE[axis]) * scale))
                          for axis, value in ((0, left), (1, top), (0, right), (1, bottom))) + TOUCH_BOARD
    keys = [child for child in popover.children if short(child).startswith("Button")]
    for key in keys:
        left, _top, right, bottom = key.rect[:4]
        key.rect = (left, bottom - TOUCH_TARGET, right, bottom) + TOUCH_BOARD
    keys_top = min(key.rect[1] for key in keys)
    for child in popover.children:
        left, top, right, bottom = child.rect[:4]
        if child not in keys and bottom > keys_top - TOUCH_GAP:
            child.rect = (left, top, right, keys_top - TOUCH_GAP) + TOUCH_BOARD


def touch_foot(layout, menu, container, foot):
    """The foot's tabs and keys, a tab cloned from Back where the desktop room has none; a key the room
    lacks leaves no gap."""
    index = -1
    for name, text in foot:
        window = layout.find(name)
        if window is None and not name.startswith("Tab"):
            continue
        index += 1
        if window is None:
            window = clone(need(layout, "ButtonBack"), "%s.wnd:%s" % (menu, name))
            drop_prop(window, "TOOLTIPTEXT")
            container.children.append(window)
        unhide(window)
        if text is not None:
            window.set_prop("TEXT", '"%s"' % text)
        window.place(TOUCH_INSET + index * (TOUCH_TAB_WIDTH + TOUCH_GAP), TOUCH_FOOT_TOP + (TOUCH_PRIMARY - TOUCH_TARGET) // 2,
                     TOUCH_TAB_WIDTH, TOUCH_TARGET)


def touch_rules(layout, lens, grid):
    """placeRuleTouch for every rule of the page: a combo's label in the band over its box, a check box
    the box alone under the band. Moves any modal rules back onto PageLobbySettings for the full touch page."""
    page = need(layout, "PageLobbySettings")
    pitch = lens["rule_band"] + lens["rule_box"] + lens["rule_gap"]
    for row, items in enumerate(grid):
        top = lens["rule_top"] + row * pitch
        col = 0
        for item in items:
            span = 2 if item == GAME_SPEED_DROPDOWN else 1
            left = lens["rule_left"] + col * (lens["rule_cell"] + lens["rule_gap"])
            width = span * lens["rule_cell"] + (span - 1) * lens["rule_gap"]
            if isinstance(item, tuple):
                lbl = need(layout, item[0])
                move_window(layout, lbl, page)
                lbl.place(left, top, width, lens["rule_band"])
                item = item[1]
            ctrl = need(layout, item)
            move_window(layout, ctrl, page)
            ctrl.place(left, top + lens["rule_band"], width, lens["rule_box"])
            col += span


def touch_chat(layout, listbox):
    """The chat on its page over the seats, the line to write in and SEND 48 dp at the page's foot."""
    left, top, right, bottom = TOUCH_PAGE
    entry_top = bottom - TOUCH_TARGET
    need(layout, listbox).place(left, top, right - left, entry_top - TOUCH_GAP - top)
    send_left = right - TOUCH_SEND_WIDTH
    need(layout, "TextEntryChat").place(left, entry_top, send_left - TOUCH_GAP - left, TOUCH_TARGET)
    need(layout, "ButtonEmote").place(send_left, entry_top, TOUCH_SEND_WIDTH, TOUCH_TARGET)


def touch_build(layout, menu, lens):
    """The touch master from the desktop one, in place."""
    spec = ROOMS[menu]
    popovers = [window for window in (layout.find(name) for name in TOUCH_POPOVERS) if window is not None]
    boxed = set(id(node) for popover in popovers for node in popover.walk())
    for node in layout.root.walk():
        if id(node) not in boxed:
            node.rect = lens_rect(lens, *node.rect[:4]) + TOUCH_BOARD
    layout.root.rect = (0, 0) + TOUCH_BOARD + TOUCH_BOARD
    for popover in popovers:
        touch_popover(popover)
    for name, rect in TOUCH_PLACE.items():
        window = layout.find(name)
        if window is not None:
            window.place(*rect)
    for spot in need(layout, "MapWindow").children:
        spot.place(TOUCH_COLUMN_LEFT, 166, TOUCH_SPOT, TOUCH_SPOT)
    container = need(layout, spec["container"])
    touch_foot(layout, menu, container, TOUCH_NETWORK_FOOT if "chat" in spec else TOUCH_SKIRMISH_FOOT)
    # the spec's BACK, top left; MAIN MENU filled the key edge to edge
    need(layout, "ButtonBack").set_prop("TEXT", '"%s"' % TOUCH_BACK_TEXT)
    touch_rules(layout, lens, spec["touch_rules"])
    # touch has a full-page RULES tab with all rules; hide desktop's More Rules button and modal
    for hidden_name in ("ButtonMoreRules", "RulesVeil", "RulesModal"):
        win = layout.find(hidden_name)
        if win is not None:
            hide(win)
    if "chat" in spec:
        touch_chat(layout, spec["chat"])
    sheet = layout.find(SEAT_SHEET)
    if sheet is None:
        sheet = plain_window(container, "%s.wnd:%s" % (menu, SEAT_SHEET), False, (0, 0, 0, 0), (0, 0, 0, 0))
        container.children.append(sheet)
    sheet.set_prop("STATUS", "ENABLED+HIDDEN+NOFOCUS")
    sheet.place(0, 0, TOUCH_BOARD[0], TOUCH_BOARD[1])
    return layout


def touch_text(desktop_text, menu, lens):
    return touch_build(wndlayout.parse(desktop_text), menu, lens).text()


def touch_problems(menu, desktop_text, lens):
    """The touch master: tracked, what touch_build writes, at 2400x1080, every window of the desktop one
    and the tabs, nothing on show overlapping, every key on show 48 dp both ways."""
    path = os.path.join(MENUS, menu + "Touch.wnd")
    if not os.path.exists(path):
        return ["%sTouch.wnd is not tracked under Data/Window/Menus" % menu]
    with open(path, "rb") as fp:
        tracked = fp.read().decode("latin-1")
    problems = []
    if touch_text(desktop_text, menu, lens).replace("\r\n", "\n") != tracked.replace("\r\n", "\n"):
        problems.append("%sTouch.wnd is not what lobbyroom_layout.py writes; regenerate it" % menu)
    layout = wndlayout.parse(tracked)
    desktop = wndlayout.parse(desktop_text)
    names = set(short(node) for node in desktop.root.walk() if short(node)) | {"TabSeats", "TabLobbySettings", SEAT_SHEET}
    problems.extend("%sTouch.wnd has no %s" % (menu, name) for name in sorted(names) if layout.find(name) is None)
    if any(tuple(node.rect[4:]) != TOUCH_BOARD for node in layout.root.walk()):
        problems.append("%sTouch.wnd has windows not authored at 2400x1080" % menu)
    container = layout.find(ROOMS[menu]["container"])
    if container is not None:
        problems.extend("%sTouch.wnd: %s" % (menu, problem) for problem in overlaps(container))
        for child in container.children:
            left, top, right, bottom = child.rect[:4]
            pressed = any(kind in (child.prop("WINDOWTYPE") or "") for kind in PRESSED)
            shown = "HIDDEN" not in (child.prop("STATUS") or "")
            if pressed and shown and not placed_by_code(child) and (right - left < TOUCH_TARGET or bottom - top < TOUCH_TARGET):
                problems.append("%sTouch.wnd: %s is %dx%d, under 48 dp" % (menu, short(child), right - left, bottom - top))
    return problems


# ---------------------------------------------------------------------------
# selfcheck
# ---------------------------------------------------------------------------

SEAT_CONTROLS = SEAT_ROW_PREFIXES + ("StaticTextPlayer", "GenericPing", "ButtonAccept", "TextEntryPlayerName")


def placed_by_code(window):
    """A seat row's window: the code places the rows on every update, so the file's place is a stand-in."""
    return short(window).startswith(SEAT_WINDOWS + SEAT_CONTROLS)


def overlaps(container):
    """Visible controls in one container drawn over each other. The seat rows are placed by the code
    on every update, so their file places are left out; the chat and the rules page swap places by
    their tabs."""
    visible = [(short(child), child.rect[:4]) for child in container.children
               if short(child) and "HIDDEN" not in (child.prop("STATUS") or "") and not placed_by_code(child)]
    swapping = {"PageLobbySettings", "ListboxChatWindowLanGame", "ListboxChatWindowGameSpyGameSetup",
                "TextEntryChat", "ButtonEmote"}
    found = []
    for index, (name, (left, top, right, bottom)) in enumerate(visible):
        for other, (other_left, other_top, other_right, other_bottom) in visible[index + 1:]:
            if name in swapping and other in swapping:
                continue
            if left < other_right and other_left < right and top < other_bottom and other_top < bottom:
                found.append("%s and %s overlap" % (name, other))
    return found


def selfcheck():
    problems = []
    lens = room_lens()
    for menu, spec in sorted(ROOMS.items()):
        path = os.path.join(MENUS, menu + ".wnd")
        with open(path, "rb") as fp:
            tracked = fp.read().decode("latin-1")
        layout = wndlayout.parse(tracked)
        names = list(NAMED) + [spec["container"], spec["title"]]
        for _heading, prefixes, _width in spec["columns"]:
            names += ["%s%d" % (prefix, seat) for prefix in prefixes for seat in range(seat_rows(spec))
                      if not (seat == 0 and prefix == "ComboBoxPlayer" and menu == "SkirmishGameOptionsMenu")]
        per_seat = NAMED_PER_SEAT + (NAMED_NETWORK_PER_SEAT if "chat" in spec else [])
        # a map has at most eight start spots, however many rows the room has
        names += ["%s%d" % (prefix, seat) for prefix in per_seat for seat in range(SEAT_COUNT)]
        names += ["%s%d" % (prefix, seat) for prefix in per_seat if prefix != "ButtonMapStartPosition"
                  for seat in range(SEAT_COUNT, seat_rows(spec))]
        if "chat" not in spec:
            names += NAMED_SKIRMISH
        else:
            names += NAMED_NETWORK
        for row in spec["rules"]:
            for item in row:
                names += list(item) if isinstance(item, tuple) else [item]
        if "chat" in spec:
            names += [name for name, _text, _width in TABS_LAYOUT] + ["TextEntryChat", "ButtonEmote", spec["chat"]]
        for name in names:
            if layout.find(name) is None:
                problems.append("%s.wnd has no %s" % (menu, name))
        unwanted = ("TabInfo",) if "chat" in spec else TABS
        for tab in unwanted:
            if layout.find(tab) is not None:
                problems.append("%s.wnd still has %s; the room has no such tab" % (menu, tab))
        if layout.find(RETIRED_TURBO_BOX) is not None:
            problems.append("%s.wnd still has %s; turbo is gone" % (menu, RETIRED_TURBO_BOX))
        if layout.find(RETIRED_HIDDEN_MAP_BOX) is not None:
            problems.append("%s.wnd still has %s; no room offers Hidden Map" % (menu, RETIRED_HIDDEN_MAP_BOX))
        if layout.find(RETIRED_UNIT_LIMIT_BOX) is not None:
            problems.append("%s.wnd still has %s; the unit limit combo replaced it" % (menu, RETIRED_UNIT_LIMIT_BOX))
        stale = [short(node) or "(unnamed)" for node in layout.root.walk() if tuple(node.rect[4:]) != WIDE]
        if stale:
            problems.append("%s.wnd: %d windows not authored at 1920x1080, %s first"
                            % (menu, len(stale), stale[0]))
        try:
            rebuilt = build(wndlayout.parse(tracked), menu).text()
            # WND writers use CRLF; Git checkouts may use LF. Compare all content, including final newlines.
            if rebuilt.replace("\r\n", "\n") != tracked.replace("\r\n", "\n"):
                problems.append("%s.wnd is not what lobbyroom_layout.py writes; regenerate it" % menu)
        except (KeyError, ValueError) as error:
            problems.append("%s.wnd no longer builds: %s" % (menu, error))
        container = layout.find(spec["container"])
        if container is not None:
            problems.extend("%s.wnd: %s" % (menu, problem) for problem in overlaps(container))
        problems.extend(touch_problems(menu, tracked, lens))

    for problem in problems:
        print("lobbyroom: %s" % problem)
    if problems:
        return 1
    print("lobbyroom: %d rooms on the 1920x1080 grid, their touch forms on 2400x1080" % len(ROOMS))
    return 0


def main(argv):
    if len(argv) == 2 and argv[1] == "selfcheck":
        return selfcheck()
    if len(argv) != 3:
        print(__doc__)
        return 2
    source, target = argv[1], argv[2]
    lens = room_lens()
    for menu in sorted(ROOMS):
        layout = wndlayout.load(os.path.join(source, menu + ".wnd"))
        out = os.path.join(target, menu + ".wnd")
        wndlayout.save(build(layout, menu), out)
        print("%s: %d windows" % (out, sum(1 for _ in layout.root.walk())))
        touch_out = os.path.join(target, menu + "Touch.wnd")
        with open(touch_out, "wb") as fp:
            fp.write(touch_text(layout.text(), menu, lens).encode("latin-1"))
        print("%s written" % touch_out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
