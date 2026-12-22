#!/usr/bin/env python3
"""Lay the online screens out on frame A's board, authored at 1920x1080.

EA's online screens (the login, the hub, Quick Match, the custom game lobby, the ladder and the two
popups) were drawn at 800x600 and stretched to the screen. This script writes the masters the menu
language stands on (docs/plans/MENU-REDESIGN.md, packages 9 to 11; the online family's design is
experiments/proofs/2026-11-24/screens/online-entry/README-online-entry.md and header.py in the
wrapper): the panel on frame A at 32,28 to 1888,1052, content from x 60 to 1860, the title row 46 to
94 and the header rule at 110 (both hidden here, UIStyle::onlineHeader draws them from the master's
title), five tabs on the row 126 to 162 (TabHome, TabQuickMatch, TabCustom, TabLadder, TabSkins,
which the code sizes to their words), content from 182, the foot rule at 962 and the keys at 976 to
1028, 300 wide and 16 apart. The login is a dialog on 340,241 to 1580,839 with the same head offset
from its corner and no tabs. The popups are boxes centred on the board, clear here: the code draws
their glass and frame A.

Package 9 (login, hub, Quick Match) authored the board and its own three screens; package 10 the
Custom games lobby (README-game-lists.md in screens/game-lists) and the Host Game and Join Game boxes,
PopupJoinGame a master of its own since; package 11 the ladder's and the skins page's keys and the
player card (README-online-self.md in screens/online-self). The ladder's rows, the skins page's units,
looks and filters are buttons the code makes, as many as the data asks for.

A window the design drops is kept HIDDEN while the callbacks still look it up, and goes (`drop`) once
nothing does; the windows this script adds are boxes the code draws in (Panel*, Card*), static
texts the code writes into, and the buttons and lists the design names (ButtonPlayVsAI,
ButtonMissions, ButtonSelectAllMaps, ButtonSelectNoMaps, the player card's TabQuickMatch
and TabAI, the two ComboBoxGameSpeed of Play vs AI and Quick Match). New gadgets are clones of a
gadget in the same file (the hub's combo, on a screen with none, of Quick Match's ComboBoxSide); the
code draws every line and frame (UIStyle's menu language), so the panels and the hub's and Quick
Match's boxes are clear here.

    python online_layout.py <retail Menus dir> <Menus dir out>

reads the seven layouts as WindowZH.big ships them (bigfile.py extract) and writes the masters
under Code/Data/Window/Menus/. Running it on its own output changes nothing, and

    python online_layout.py rebuild

does exactly that to the tracked masters, for a change to this script.

    python online_layout.py selfcheck

reads the tracked masters back and checks that every window the menu code looks up is there, that
the script reproduces each file byte for byte, that every window is authored at 1920x1080, that no
two visible gadgets overlap or leave the panel, that the online pages' keys stand on the foot row and
inside the content edges, and that every GUI:Online and GUI:QM label the script puts on a window is in
Patch.str. Run by CTest as online_layout_selfcheck. Layouts are not in the multiplayer INI checksum.
"""

import os
import sys

import wndlayout
import lobbyroom_layout as room
from wndlayout import clone

HERE = os.path.dirname(os.path.abspath(__file__))
MENUS = os.path.join(HERE, "..", "Data", "Window", "Menus")
PATCH_STR = os.path.join(HERE, "..", "Data", "Patch.str")

WIDE, OLD = room.WIDE, room.OLD

# Frame A's board (UIStyle.h MENU_* and ONLINE_*), every number at 1080: the panel as (left, top,
# width, height), the content edges 28 in from its sides
FRAME = (32, 28, 1856, 1024)
INSET, INSET_RIGHT = 60, 1860
TITLE_TOP, TITLE_HEIGHT = 46, 48       # the title row, from the panel's top 18 down
RULE_TOP = 110                         # the header rule, 82 under the panel's top
TOP, BOTTOM = 182, 946                 # content: 20 under the tabs, 16 over the foot rule
# the columns: main 1176 from 60, side 600 ending at 1860, 24 apart
MAIN, SIDE = (INSET, 1176), (1260, 600)

# the foot: keys 300 wide and 16 apart, leaving keys from the left, the rest ending at 1860
ROW_TOP, ROW_HEIGHT = 976, 52
KEY, KEY_GAP = 300, 16
BACK = (INSET, ROW_TOP, KEY, ROW_HEIGHT)
RIGHT = (INSET_RIGHT - KEY, ROW_TOP, KEY, ROW_HEIGHT)
SECOND_RIGHT = (INSET_RIGHT - 2 * KEY - KEY_GAP, ROW_TOP, KEY, ROW_HEIGHT)
THIRD_RIGHT = (INSET_RIGHT - 3 * KEY - 2 * KEY_GAP, ROW_TOP, KEY, ROW_HEIGHT)

# The login's dialog (README-online-entry.md, "Login"): the head keeps its offsets from the corner,
# content from 102 under its top (no tabs), the foot rule 90 over its foot
LOGIN = (340, 241, 1240, 598)
LOGIN_X0, LOGIN_X1 = LOGIN[0] + 28, LOGIN[0] + LOGIN[2] - 28        # 368 to 1552
LOGIN_TOP = LOGIN[1] + 102                                         # 343
LOGIN_ROW_TOP = LOGIN[1] + LOGIN[3] - 90 + 14                      # 763

# The page tabs, from x 60, 8 apart. The code sizes each to its words in 16 px bold capitals plus 28
# a side (UIStyle::onlinePageInit); these widths only stand them roughly where they will be.
TAB_TOP, TAB_HEIGHT, TAB_GAP = 126, 36, 8
TABS = [("TabHome", "GUI:OnlineTabHome", 108), ("TabQuickMatch", "GUI:OnlineTabQuickMatch", 176),
        ("TabCustom", "GUI:OnlineTabCustom", 196), ("TabLadder", "GUI:OnlineLadderButton", 124),
        ("TabSkins", "GUI:OnlineSkinsButton", 112)]

# the open tab is the disabled button, its label ACTIVE as the options screen's (optionsmenu_layout.py)
TAB_CAPTION_COLOR = ("ENABLED:  255 255 255 255, ENABLEDBORDER:  0 0 0 255, "
                     "DISABLED: 186 255 12 255, DISABLEDBORDER: 0 2 0 255, "
                     "HILITE:   186 255 12 255, HILITEBORDER:   0 2 0 255")
BODY_FONT = 'NAME: "Arial", SIZE: 10, BOLD: 0'

# UIStyle's tokens
FRAME_COLOR = room.FRAME_COLOR
CLEAR = (0, 0, 0, 0)
# the boxes the code draws in, clear
BOX_DRAWN = (CLEAR, CLEAR)

# the popups: the player card (README-online-self.md, "Player card": 1240 by 900, centred, the code draws its
# glass and frame A and shrinks it while the history waits); Host Game and Join Game are boxes of the message
# box's pattern, 760 wide and centred (README-game-lists.md: 454 and 320 high), fields 32 in, keys 220 by 48,
# 16 apart (UIStyle's BOX_KEY_GAP, the 8 px grid) at the foot's right, 20 over its foot
CARD = (340, 90, 1240, 900)
HOST_CARD = (580, 313, 760, 454)
JOIN_CARD = (580, 380, 760, 320)
BOX_X0, BOX_W = 612, 696
BOX_KEY_W, BOX_KEY_H, BOX_KEY_GAP = 220, 48, 16


def box_key(box, index):
    """A box's key: index 0 is the rightmost, Enter's."""
    left, top, width, height = box
    right = left + width - 32 - index * (BOX_KEY_W + BOX_KEY_GAP)
    return (right - BOX_KEY_W, top + height - 20 - BOX_KEY_H, BOX_KEY_W, BOX_KEY_H)


def text(name, template, rect, body=True, label=None):
    """A static text cloned from a label, so it keeps the label's colours: a fixed label, or empty for
    the code to write into."""
    puts = {"FONT": BODY_FONT, "HEADERTEMPLATE": '"[NONE]"'} if body else {}
    if label:
        puts["TEXT"] = '"%s"' % label
    return dict(name=name, template=template, rect=rect, puts=puts,
                drops=("TOOLTIPTEXT",) if label else ("TEXT", "TOOLTIPTEXT"), align=True, beside=False)


def button(name, template, rect, label, tooltip=None):
    puts = {"TEXT": '"%s"' % label}
    if tooltip:
        puts["TOOLTIPTEXT"] = '"%s"' % tooltip
    return dict(name=name, template=template, rect=rect, puts=puts, drops=() if tooltip else ("TOOLTIPTEXT",),
                align=False, beside=True)


def combo(name, rect, donor=None):
    """A shown combo box cloned from Quick Match's ComboBoxSide, last in home so its list drops over the
    gadgets under it. A screen without a combo of its own (the hub) takes the tracked Quick Match master's."""
    return dict(name=name, template="ComboBoxSide", donor=donor, rect=rect, puts={"STATUS": "ENABLED+IMAGE"},
                drops=("TOOLTIPTEXT",), align=False, beside=False)


def entry(name, rect):
    """A text field cloned from the custom games' chat line."""
    return dict(name=name, template="TextEntryChat", donor="WOLCustomLobby", rect=rect, puts={"STATUS": "ENABLED"},
                drops=("TEXT", "TOOLTIPTEXT"), align=False, beside=False)


def chat_log(name, rect):
    """A chat log cloned from the custom games'."""
    return dict(name=name, template="ListboxChat", donor="WOLCustomLobby", rect=rect, puts={}, drops=(), align=False,
                beside=False)


# Per screen, in the order build() applies them:
#   names     an unnamed window EA left, named so it can be found again: (name, (how, what))
#   reparent  a window moved under another, keeping its name: (name, new parent)
#   drop      windows that go, with everything still in them
#   tab_row   the tabs' (left, top, width, height), each that wide, where they are not under the header
#   stage     a live scene stands behind the page: the root has no veil over it
#   frame     the panel's rect, FRAME unless given (the login's dialog)
#   panel     the window drawn as the panel (clear: the code draws frame A); home, where added windows
#             go (None: the root)
#   boxes     plain windows at the front of home, painted box_fill (clear by default), the code draws
#             inside them
#   framed    existing windows given a fill and an edge: (name, rect, fill, edge)
#   adds      gadgets cloned from one in the same file: a button or list appended beside it, a text
#             to home
#   above     a window moved to draw (and take clicks) over a sibling: (name, sibling); a later
#             sibling draws over an earlier one
#   place     every visible window's rectangle, (left, top, width, height) at 1080
#   labels    a kept gadget's new label: (name, string key)
#   hide      what the design drops, kept for the lookups
#   keys      the push buttons that stand on the foot row, checked by selfcheck

# The login (README-online-entry.md): the server column 368 to 928, the sign-in column 976 to 1552, both
# from 343; the section head over a lit rule, then a label 16 under it and its entry 48 high
LOGIN_SERVER = (LOGIN_X0, LOGIN_TOP, 560, 400)
LOGIN_SIGN_X, LOGIN_SIGN_W = 976, LOGIN_X1 - 976
LOGIN_SIGN_IN = (LOGIN_SIGN_X, LOGIN_TOP, LOGIN_SIGN_W, 400)
LOGIN_FIELDS = LOGIN_TOP + 26          # under the section head and its rule
LOGIN_HALF = (LOGIN_SIGN_W - 16) // 2

# The home (README-online.md, "Home"): two columns beside the unit's stage, panes the code draws in from 130 to
# 1028. The left one 360 wide, my card, the friends and the party; the right one 400 wide, the cards over the keys
# and PLAY.
# The tabs and MAIN MENU stand on the title row. OnlineHome.cpp moves it all to the live screen's own sides.
HOME_RIGHT = 1460
HOME_TAB_ROW = (440, 50, 184, 38)
HOME_MAIN_MENU = (1690, 50, 170, 38)
HOME_MY_CARD = (INSET, 130, 360, 192)
HOME_FRIENDS = (INSET, 334, 360, 518)
HOME_PARTY = (INSET, 864, 360, 164)
HOME_CARDS = (HOME_RIGHT, 130, 400, 698)
# the unit between them: its name and figures over the stage's foot, and the panel CHANGE UNIT opens over all of the
# stage, its box as tall as the units need from the foot up (WOLWelcomeMenu.cpp, which stands the name's field in it)
HOME_UNIT = (440, 690, 1000, 274)
HOME_UNIT_PANEL = (440, 130, 1000, 838)
HOME_UNIT_NAME = (456, 912, 360, 40)
# the chat line at the foot, and what opens over it: a log for each channel beside the people it reaches
HOME_CHAT = (440, 980, 1000, 48)
HOME_CHAT_FIELD = (560, 980, 880, 48)
HOME_CHAT_PANEL = (440, 610, 1000, 362)
HOME_CHAT_LOG = (456, 662, 712, 298)
HOME_PLAY = (HOME_RIGHT, 948, 400, 80)
# what has no place in the design yet, plain keys between the cards and PLAY: Play vs AI with its team size
# (shown only on a server that takes Team vs AI) and its speed, and the missions
HOME_VS_AI = (HOME_RIGHT, 836, 188, 44)
HOME_VS_AI_TEAM = (1660, 836, 92, 44)
HOME_VS_AI_SPEED = (1764, 836, 96, 44)
HOME_MISSIONS = (HOME_RIGHT, 892, 188, 44)
# Rejoin, at the foot of the first card: that card is the match still running while the server offers one
# (WOLWelcomeMenu.cpp), and the key shows only then
HOME_REJOIN = (HOME_RIGHT + 16, 286, 368, 44)
# Quick Match: the army box to 744, the colour box from 768, the picks box at the side, all to 946
QM_ARMY = (MAIN[0], TOP, MAIN[1], 744 - TOP)
QM_COLOUR = (MAIN[0], 768, MAIN[1], BOTTOM - 768)
QM_PICKS = (SIDE[0], TOP, SIDE[1], BOTTOM - TOP)
QM_SEARCH = (MAIN[0], TOP, MAIN[1], BOTTOM - TOP)
# Custom games (README-game-lists.md, "Rects at 1920x1080"): the left column 60 to 1310 holds the games (the
# head from 184, the column words at 220, rows of 40 from 250, eight of them, the list 4 px in from its top
# as the listbox draws, its scroll bar ending 1310, the lock legend under it), the room tabs and the chat with
# its entry and SEND; the right column 1334 to 1860 the picked game over the players (the head, the column
# words at 599, rows of 34 from 618). LobbyUtils.cpp's GAME_COLUMN_EDGES are the columns inside the list.
LOBBY_LEFT_W, LOBBY_RIGHT_X = 1310 - INSET, 1334
LOBBY_RIGHT_W = INSET_RIGHT - LOBBY_RIGHT_X
LOBBY_GAMES = (INSET, TOP, LOBBY_LEFT_W, 602 - TOP)
LOBBY_LIST = (INSET, 246, LOBBY_LEFT_W, 8 * 40 + 8)
LOBBY_TABS = (INSET, 606, LOBBY_LEFT_W, 30)
# the 8 px grid, as the LAN lobby's: the chat log ends 8 over the entry, the entry 8 before SEND, the players'
# rows 32 over the foot's keys (WOLLobbyMenu.cpp placeSideColumn keeps the same foot)
LOBBY_CHAT = (INSET, 644, LOBBY_LEFT_W, 900 - 644)
SEND_W = 120
LOBBY_ENTRY = (INSET, 908, LOBBY_LEFT_W - SEND_W - 8, 44)
LOBBY_SEND = (1310 - SEND_W, 908, SEND_W, 44)
LOBBY_PICKED = (LOBBY_RIGHT_X, TOP, LOBBY_RIGHT_W, 548 - TOP)
LOBBY_PLAYERS = (LOBBY_RIGHT_X, 558, LOBBY_RIGHT_W, BOTTOM - 558)
LOBBY_PLAYERS_FOOT = 944
LOBBY_PLAYER_LIST = (LOBBY_RIGHT_X, 618, LOBBY_RIGHT_W, LOBBY_PLAYERS_FOOT - 618)


# The match speed picked before a Quick Match, a combo in the picks box's last row (README-online-entry.md "Your
# picks": the portrait 300 from 246, six rows of 52 from 566)
QM_SPEED = (SIDE[0] + SIDE[1] - 24 - 120, 566 + 5 * 52 + 10, 120, 32)


# The player card's two tabs under its head, 164 to 198 down from its top and 28 in; the code sizes each to
# its words (16 px bold capitals plus 22 a side, 8 apart, PopupPlayerInfo.cpp), these stand them roughly there.
# Its foot: CLOSE 220 wide at the right (Enter's, lit), PROFILE 380 wide 16 before it (UIStyle's BOX_KEY_GAP, the
# 8 px grid; ADD FRIEND is made in code 16 before that), 48 high, 20 over the foot
CARD_X0, CARD_X1, CARD_Y1 = CARD[0] + 28, CARD[0] + CARD[2] - 28, CARD[1] + CARD[3]
CARD_KEY_GAP = BOX_KEY_GAP
CARD_TABS = [(CARD_X0, CARD[1] + 164, 200, 34), (CARD_X0 + 208, CARD[1] + 164, 120, 34)]
CARD_CLOSE = (CARD_X1 - 220, CARD_Y1 - 68, 220, 48)
CARD_PROFILE = (CARD_X1 - 220 - CARD_KEY_GAP - 380, CARD_Y1 - 68, 380, 48)

# The ladder's and the skins page's keys (README-online-self.md): Previous and Next at the foot's right, Save
# where Next stands (the skins page shows it, the ladder hides it), Jump to my page in Your place, the
# platform's one key under the look's name
LADDER_JUMP = (1344, 448, 492, 48)         # top on the table's seventh row (256 + 6 x 32), no near-miss edge
SKINS_ACTION = (1364, 860, 472, 52)        # 64 over the foot's keys, the 8 px grid


def card_tab(name, label, rect):
    return dict(name=name, template="ButtonClose", rect=rect,
                puts={"TEXT": '"%s"' % label, "FONT": BODY_FONT, "HEADERTEMPLATE": '"[NONE]"',
                      "TEXTCOLOR": TAB_CAPTION_COLOR},
                drops=("TOOLTIPTEXT",), align=False, beside=True)


SCREENS = {
    "GameSpyLoginProfile": dict(
        frame=LOGIN,
        panel="GadgetParent", home="GadgetParent", title="StaticTextTitle", title_text="GUI:OnlineLabel", rule="Line",
        tabs=False,
        labels={"ButtonLogin": "GUI:OnlineSignIn", "ButtonTOS": "GUI:OnlineForgotPassword"},
        # the field's label is written by the code (WOLLoginMenu.cpp, GUI:OnlineLoginName in 14 px capitals
        # across the 576 wide column), not a one-line box of the master's font
        untext=["StaticTextEmail"],
        names=[("PanelSignIn", ("parent", "ButtonLogin"))],
        # EA's sign-in box is a box here, and the gadgets it held stand in the panel beside it: a gadget
        # placed outside its parent takes no click
        reparent=[("Line", "GadgetParent"), ("ButtonBack", "GadgetParent"), ("StaticTextEmail", "GadgetParent"),
                  ("StaticTextPassword", "GadgetParent"), ("TextEntryPassword", "GadgetParent"),
                  ("CheckBoxRememberInfo", "GadgetParent"), ("ButtonLogin", "GadgetParent"),
                  ("ButtonCreateAccount", "GadgetParent"), ("ButtonTOS", "GadgetParent")],
        # the account field's list drops over the fields under it, and EA's terms popup over all of them
        above=[("ComboBoxEmail", "StaticTextStatus"), ("ParentTOS", "ComboBoxEmail")],
        boxes=[("PanelServer", LOGIN_SERVER, False)],
        framed=[("PanelSignIn", LOGIN_SIGN_IN, CLEAR, CLEAR)],
        # the server column (heads, the server and its ping, the counts, the notice, the launcher line) and
        # the sign-in head are drawn in code; the message of the day is a text under the counts
        adds=[text("StaticTextServer", "StaticTextPassword", (LOGIN_X0, LOGIN_FIELDS + 12, 560, 34), body=False),
              text("StaticTextMOTD", "StaticTextPassword", (LOGIN_X0, LOGIN_FIELDS + 162, 560, 70)),
              text("StaticTextSignIn", "StaticTextPassword", (LOGIN_SIGN_X, LOGIN_TOP, LOGIN_SIGN_W, 20), body=False,
                   label="GUI:OnlineLoginHeading"),
              # 8 under the two half keys, so more than the grid's 64 under Sign In, its sibling
              text("StaticTextStatus", "StaticTextPassword", (LOGIN_SIGN_X, LOGIN_FIELDS + 356, LOGIN_SIGN_W, 22))],
        # a label 8 over its field, 16 between a field and the next label, the keep check 8 under the password
        place={"StaticTextEmail": (LOGIN_SIGN_X, LOGIN_FIELDS + 16, LOGIN_SIGN_W, 18),
               "ComboBoxEmail": (LOGIN_SIGN_X, LOGIN_FIELDS + 42, LOGIN_SIGN_W, 48),
               "StaticTextPassword": (LOGIN_SIGN_X, LOGIN_FIELDS + 106, LOGIN_SIGN_W, 18),
               "TextEntryPassword": (LOGIN_SIGN_X, LOGIN_FIELDS + 132, LOGIN_SIGN_W, 48),
               "CheckBoxRememberInfo": (LOGIN_SIGN_X, LOGIN_FIELDS + 188, LOGIN_SIGN_W, 32),
               "ButtonLogin": (LOGIN_SIGN_X, LOGIN_FIELDS + 236, LOGIN_SIGN_W, ROW_HEIGHT),
               "ButtonCreateAccount": (LOGIN_SIGN_X, LOGIN_FIELDS + 304, LOGIN_HALF, 44),
               "ButtonTOS": (LOGIN_X1 - LOGIN_HALF, LOGIN_FIELDS + 304, LOGIN_HALF, 44),
               "ButtonBack": (LOGIN_X0, LOGIN_ROW_TOP, KEY, ROW_HEIGHT)},
        aligned=["StaticTextEmail", "StaticTextPassword"],
        keys=["ButtonBack"],
        hide=["ParentESRB", "ComboBoxLoginName", "StaticTextLoginName", "WinAge", "StaticTextServer",
              "StaticTextSignIn"]),

    "WOLWelcomeMenu": dict(
        panel="GadgetParent", home="GadgetParent", title="StaticTextTitle", title_text="GUI:OnlineLabel",
        rule="HeaderRule", tabs=True, tab_row=HOME_TAB_ROW, stage=True,
        labels={"ButtonQuickMatch": "GUI:OnlineHubPlay"},
        # my card is a push button the code draws whole
        untext=["ButtonMyInfo"],
        names=[("HeaderRule", ("thin", "GadgetParent")), ("ButtonHolder", ("parent", "ButtonOptions"))],
        # every window straight on the panel: OnlineHome.cpp moves the panel's own children
        reparent=[("ButtonBack", "GadgetParent"), ("ButtonMyInfo", "GadgetParent"), ("ButtonQuickMatch", "GadgetParent"),
                  ("ButtonPlayVsAI", "GadgetParent"), ("ButtonRejoin", "GadgetParent")],
        drop=["ButtonHolder", "PlayerInfoParent", "InfoListbox", "ListboxRecent", "CardPlayVsAI", "CardQuickMatch",
              "CardCustom", "CardRecent", "CardMOTD"],
        boxes=[("CardFriends", HOME_FRIENDS, False), ("CardParty", HOME_PARTY, False),
               ("CardRight", HOME_CARDS, False), ("CardUnit", HOME_UNIT, False), ("PanelUnit", HOME_UNIT_PANEL, True),
               ("CardChat", HOME_CHAT, False), ("PanelChat", HOME_CHAT_PANEL, True)],
        framed=[],
        adds=[button("ButtonPlayVsAI", "ButtonQuickMatch", HOME_VS_AI, "GUI:OnlineHubVsAITitle"),
              button("ButtonMissions", "ButtonQuickMatch", HOME_MISSIONS, "GUI:OnlineHubMissions"),
              button("ButtonRejoin", "ButtonQuickMatch", HOME_REJOIN, "GUI:OnlineRejoin"),
              combo("ComboBoxTeamSize", HOME_VS_AI_TEAM, donor="WOLQuickMatchMenu"),
              combo("ComboBoxGameSpeed", HOME_VS_AI_SPEED, donor="WOLQuickMatchMenu"),
              entry("EntryUnitName", HOME_UNIT_NAME), entry("EntryChat", HOME_CHAT_FIELD),
              chat_log("ListboxParty", HOME_CHAT_LOG), chat_log("ListboxGeneral", HOME_CHAT_LOG)],
        place={"ButtonQuickMatch": HOME_PLAY, "ButtonBack": HOME_MAIN_MENU, "ButtonMyInfo": HOME_MY_CARD},
        aligned=[],
        hide=["ButtonRejoin", "EntryUnitName", "ListboxParty", "ListboxGeneral"]),

    "WOLQuickMatchMenu": dict(
        panel="SubParent", home="SubParent", title="StaticTextTitle", title_text="GUI:OnlineTabQuickMatch",
        rule="Line", tabs=True,
        labels={"ButtonStart": "GUI:QMSearch", "ButtonStop": "GUI:QMStop"},
        names=[],
        reparent=[("ListBoxMapSelect", "SubParent")],
        boxes=[("PanelArmy", QM_ARMY, False), ("PanelColor", QM_COLOUR, False), ("PanelMaps", QM_PICKS, False),
               ("PanelSearch", QM_SEARCH, True), ("PanelPicks", QM_PICKS, True)],
        framed=[],
        # EA's own tooltips for these two, which its ZH layout had dropped with the buttons; ranked maps are
        # generated, so they and the map list stay hidden
        adds=[button("ButtonSelectAllMaps", "ButtonBack", (1284, 880, 238, 40), "GUI:QMAll", "TOOLTIP:SelectAll"),
              button("ButtonSelectNoMaps", "ButtonBack", (1534, 880, 238, 40), "GUI:QMNone", "TOOLTIP:SelectNone"),
              combo("ComboBoxGameSpeed", QM_SPEED)],
        place={"ListBoxMapSelect": (1284, 334, 552, 480), "ButtonBack": BACK, "ButtonWiden": SECOND_RIGHT,
               "ButtonStart": RIGHT, "ButtonStop": RIGHT},
        aligned=[],
        keys=["ButtonBack", "ButtonWiden", "ButtonStart", "ButtonStop"],
        # Stop shares Search's place and shows while a search runs
        hide=["ButtonStop", "ListBoxMapSelect", "ButtonSelectAllMaps", "ButtonSelectNoMaps", "ButtonOptions",
              "ButtonBuddies", "ListboxQuickMatch", "StaticTextMatchingProgress", "ParentOptions", "ParentStats",
              "ComboBoxLadder", "ComboBoxMaxDisconnects", "ComboBoxMaxPing", "ComboBoxNumPlayers", "ComboBoxSide",
              "ComboBoxColor"]),

    "WOLCustomLobby": dict(
        panel="GadgetParent", home="GadgetParent", title="StaticTextTitle", title_text="GUI:OnlineTabCustom",
        rule="HeaderRule", tabs=True,
        labels={"ButtonJoin": "GUI:OnlineLobbyJoin", "ButtonHost": "GUI:OnlineLobbyHost", "ButtonEmote": "GUI:RoomSend"},
        names=[],
        reparent=[],
        boxes=[("PanelGames", LOBBY_GAMES, False), ("PanelPicked", LOBBY_PICKED, False),
               ("PanelPlayers", LOBBY_PLAYERS, False)],
        framed=[],
        # Host Game asks the three modes (AskGameMode); the Mods key an earlier layout added stays, hidden, for
        # anything that still looks it up
        adds=[button("ButtonMods", "ButtonHost", THIRD_RIGHT, "GUI:Mods", "TOOLTIP:Mods")],
        # ListboxGamesLarge is the game list: ZH dropped the small one (LobbyUtils.cpp GrabWindowInfo); the
        # hidden room combo keeps the strip the room tabs are drawn in; ButtonEmote is SEND
        place={"ParentGameListLarge": LOBBY_GAMES, "ListboxGamesLarge": LOBBY_LIST,
               "ComboBoxGroupRooms": LOBBY_TABS, "ListboxChat": LOBBY_CHAT, "TextEntryChat": LOBBY_ENTRY,
               "ButtonEmote": LOBBY_SEND, "ListboxPlayers": LOBBY_PLAYER_LIST,
               "ButtonBack": BACK, "ButtonJoin": SECOND_RIGHT, "ButtonHost": RIGHT},
        aligned=[],
        keys=["ButtonBack", "ButtonJoin", "ButtonHost"],
        hide=["ButtonGameListToggle", "SliderChatAdjust", "ButtonBuddy", "ButtonMods", "ParentSortButtons",
              "ComboBoxGroupRooms"]),

    # the ladder and the skins page are drawn in code over this layout's panel (WOLLadderScreen.cpp)
    "WOLLadderScreen": dict(
        panel="WindowLadder", home=None, title="StaticTextTitle", title_text="GUI:OnlineLadderButton",
        rule="HeaderRule", tabs=True,
        names=[], boxes=[], framed=[],
        adds=[button("ButtonPrev", "ButtonBack", SECOND_RIGHT, "GUI:OnlineLadderPrev"),
              button("ButtonNext", "ButtonBack", RIGHT, "GUI:OnlineLadderNext"),
              button("ButtonSave", "ButtonBack", RIGHT, "GUI:OnlineSkinsSave"),
              button("ButtonJump", "ButtonBack", LADDER_JUMP, "GUI:OnlineLadderJump"),
              button("ButtonAction", "ButtonBack", SKINS_ACTION, "GUI:OnlineSkinsWear")],
        # EA's Back came before the panel, which drew over it once it covered the screen
        above=[("ButtonBack", "WindowLadder")],
        place={"ButtonBack": BACK},
        aligned=[],
        keys=["ButtonBack", "ButtonPrev", "ButtonNext", "ButtonSave"],
        # the master opens as the ladder; the skins page swaps the keys over (WOLLadderScreen.cpp)
        hide=["ButtonSave", "ButtonAction"]),

    # the card's head, figures, boxes and last matches are drawn in code over PopupParentOld
    # (PopupPlayerInfo.cpp), so EA's nick, rank picture and rating line go with its statistics
    "PopupPlayerInfo": dict(
        panel=None, home="PopupParentOld", title=None, rule=None, tabs=False,
        labels={"ButtonCommunicator": "GUI:OnlineCardProfile"},
        names=[("StaticTextBattleHonors", ("text", "GUI:BattleHonors"))],
        reparent=[], boxes=[],
        framed=[("PopupParentOld", CARD, CLEAR, CLEAR)],
        adds=[card_tab("TabQuickMatch", "GUI:OnlineTabQuickMatch", CARD_TABS[0]),
              card_tab("TabAI", "GUI:OnlineCardTabAI", CARD_TABS[1])],
        place={"PopupParent": CARD, "ButtonClose": CARD_CLOSE, "ButtonCommunicator": CARD_PROFILE},
        aligned=[],
        hide=["PlayerInfoParent", "ListboxInfo", "StaticTextBattleHonors", "CheckBoxAsianText",
              "CheckBoxNonAsianText", "ButtonDeleteAccount", "ButtonSetLocale", "StaticTextPlayerStatisticsLabel",
              "Line"]),

    # Host Game, a box of the message box's pattern (README-game-lists.md, "lists-host-popup"): the code draws
    # the shell, the title with the mode it answered, the field labels and the armies' line; the fields and
    # keys stand here. Use Stats is a GameSpy box an online game never asks (PopupHostGame.cpp hides it)
    "PopupHostGame": dict(
        panel=None, home="ParentHostPopUp", title=None, rule=None, tabs=False,
        names=[("StaticTextGameName", ("text", "GUI:GameName")), ("StaticTextPassword", ("text", "GUI:Password"))],
        reparent=[], boxes=[],
        framed=[("ParentHostPopUp", HOST_CARD, CLEAR, CLEAR)],
        adds=[],
        place={"StaticTextGameName": (BOX_X0, 416, BOX_W, 26), "TextEntryGameName": (BOX_X0, 445, BOX_W, 48),
               "StaticTextPassword": (BOX_X0, 512, BOX_W, 26), "TextEntryGamePassword": (BOX_X0, 541, BOX_W, 48),
               "CheckBoxLimitArmies": (BOX_X0, 620, BOX_W, 28), "CheckBoxUseStats": (BOX_X0, 620, BOX_W, 28),
               "ButtonCancel": box_key(HOST_CARD, 1), "ButtonCreateGame": box_key(HOST_CARD, 0)},
        aligned=[],
        hide=["StaticTextGameName", "StaticTextPassword", "CheckBoxUseStats"]),

    # Join Game, for a password game (README-game-lists.md, "lists-join-password"): EA's popup had no join key,
    # Enter in the field joined; JOIN is Cancel cloned. The title, the game's name and the label are the code's
    "PopupJoinGame": dict(
        panel=None, home="ParentJoinPopUp", title=None, rule=None, tabs=False,
        names=[("StaticTextGameLabel", ("text", "GUI:GameName")), ("StaticTextPassword", ("text", "GUI:Password"))],
        reparent=[], boxes=[],
        framed=[("ParentJoinPopUp", JOIN_CARD, CLEAR, CLEAR)],
        adds=[button("ButtonJoin", "ButtonCancel", box_key(JOIN_CARD, 0), "GUI:OnlineLobbyJoin")],
        place={"TextEntryGamePassword": (BOX_X0, JOIN_CARD[1] + 140, BOX_W, 48), "ButtonCancel": box_key(JOIN_CARD, 1),
               "StaticTextGameName": (BOX_X0, JOIN_CARD[1] + 46, BOX_W, 26),
               "StaticTextGameLabel": (BOX_X0, JOIN_CARD[1] + 110, BOX_W, 26),
               "StaticTextPassword": (BOX_X0, JOIN_CARD[1] + 110, BOX_W, 26)},
        labels={"ButtonCancel": "GUI:Cancel"},
        aligned=[],
        hide=["StaticTextGameName", "StaticTextGameLabel", "StaticTextPassword"]),
}

# Every window the callbacks look up that the retail layout has (WOLLoginMenu.cpp, WOLWelcomeMenu.cpp,
# WOLQuickMatchMenu.cpp, WOLLobbyMenu.cpp, LobbyUtils.cpp, WOLLadderScreen.cpp, PopupPlayerInfo.cpp,
# PopupHostGame.cpp, and PopulatePlayerInfoWindows over the hub and Quick Match). Names the code asks
# for that EA's ZH layouts never had (TextEntryLoginName, ButtonLadder, ListboxGames and the rest)
# stay absent, as they were.
STATS = ["StaticTextGamesPlayedValue", "StaticTextWinsValue", "StaticTextLossesValue", "StaticTextDisconnectsValue",
         "StaticTextBestStreakValue", "StaticTextStreak", "StaticTextStreakValue", "StaticTextWinPercentValue",
         "ProgressBarRank", "WinRank", "FactionImage", "StaticTextRank"]
ARMIES = ["USA", "AmericaSuperWeaponGeneral", "AmericaLaserGeneral", "AmericaAirForceGeneral", "China",
          "ChinaTankGeneral", "ChinaInfantryGeneral", "ChinaNukeGeneral", "GLA", "GLAToxinGeneral",
          "GLADemolitionGeneral", "GLAStealthGeneral"]
LOOKUPS = {
    "GameSpyLoginProfile": ["WOLLoginMenuParent", "GadgetParent", "ButtonBack", "ButtonCreateAccount", "ButtonLogin",
                            "ButtonTOS", "ButtonTOSOK", "CheckBoxRememberInfo", "ComboBoxEmail", "ComboBoxLoginName",
                            "ListboxTOS", "ParentESRB", "ParentTOS", "StaticTextESRBTop", "StaticTextEmail",
                            "StaticTextLoginName", "StaticTextPassword", "StaticTextTitle", "TextEntryDay",
                            "TextEntryMonth", "TextEntryPassword", "TextEntryYear", "WinAge"],
    "WOLWelcomeMenu": ["WOLWelcomeMenuParent", "GadgetParent", "ButtonBack", "ButtonMyInfo", "ButtonQuickMatch",
                       "StaticTextTitle"],
    "WOLQuickMatchMenu": ["WOLQuickMatchMenuParent", "ButtonBack", "ButtonBuddies", "ButtonOptions", "ButtonStart",
                          "ButtonStop", "ButtonWiden", "ComboBoxColor", "ComboBoxLadder", "ComboBoxMaxDisconnects",
                          "ComboBoxMaxPing", "ComboBoxNumPlayers", "ComboBoxSide", "ListBoxMapSelect",
                          "ListboxQuickMatch", "ParentOptions", "ParentStats", "StaticTextAllowableMaps",
                          "StaticTextLadder", "StaticTextMatchingProgress", "StaticTextMaxDisconnects",
                          "StaticTextMaxPing", "StaticTextNumPlayers", "StaticTextTitle"] + STATS,
    "WOLCustomLobby": ["WOLLobbyMenuParent", "GadgetParent", "ButtonBack", "ButtonBuddy", "ButtonEmote",
                       "ButtonGameListToggle", "ButtonHost", "ButtonMods", "ButtonJoin", "ButtonRefresh", "ComboBoxGroupRooms",
                       "ListboxChat", "ListboxPlayers", "SliderChatAdjust", "TextEntryChat", "ParentGameListLarge",
                       "ListboxGamesLarge", "ButtonSortAlpha", "ButtonSortPing", "ButtonSortBuddies",
                       "WindowSortAlpha", "WindowSortPing", "WindowSortBuddies"],
    "WOLLadderScreen": ["LadderParent", "ButtonBack", "WindowLadder"],
    "PopupPlayerInfo": ["PopupParent", "ButtonClose", "ButtonCommunicator", "ListboxInfo", "ButtonSetLocale",
                        "ButtonDeleteAccount", "CheckBoxAsianText", "CheckBoxNonAsianText",
                        "StaticTextPlayerStatisticsLabel", "StaticTextTotalKillsValue", "StaticTextTotalDeathsValue",
                        "StaticTextTotalBuiltValue", "StaticTextBuildingsKilledValue", "StaticTextBuildingsLostValue",
                        "StaticTextBuildingsBuiltValue", "StaticTextInProgress"] + STATS,
    "PopupHostGame": ["ParentHostPopUp", "ButtonCancel", "ButtonCreateGame", "CheckBoxAllowObservers",
                      "CheckBoxLimitArmies", "CheckBoxUseStats", "TextEntryGameDescription", "TextEntryGameName",
                      "TextEntryGamePassword"],
    "PopupJoinGame": ["ParentJoinPopUp", "TextEntryGamePassword", "StaticTextGameName", "ButtonCancel", "ButtonJoin"],
}
# the hub's title and Back lend their lettering to the two pages that have neither
KIT = "WOLWelcomeMenu"


# ---------------------------------------------------------------------------
# small edits
# ---------------------------------------------------------------------------

def named(menu, name):
    return "%s.wnd:%s" % (menu, name)


def flags(window):
    return window.prop("STATUS").split("=", 1)[1].strip().rstrip(";").strip()


def hide(window):
    if "HIDDEN" not in flags(window).split("+"):
        window.set_prop("STATUS", flags(window) + "+HIDDEN")


def hidden(window):
    return "HIDDEN" in flags(window).split("+")


def drop_prop(window, key):
    start = window.prop_index(key)
    if start >= 0:
        end = start
        while ";" not in window.props[end]:
            end += 1
        del window.props[start:end + 1]


def paint(window, fill, edge):
    window.set_prop("ENABLEDDRAWDATA", room.draw_data(fill, edge))


def pick(layout, how, what):
    """An unnamed window by where EA left it: the parent of a named one, the label carrying a text, or
    the one pixel rule in a container."""
    if how == "parent":
        return layout.root.parent_of(room.need(layout, what))
    for node in layout.root.walk():
        if room.short(node) or node.children:
            continue
        if how == "text" and node.prop("TEXT") == 'TEXT = "%s";' % what:
            return node
        if how == "thin" and layout.root.parent_of(node) is room.need(layout, what) and node.rect[3] - node.rect[1] <= 2:
            return node
    raise KeyError("no unnamed window for %s %s" % (how, what))


def scale_old(layout):
    """A popup's rectangles move to where the stretch drew them on a 1920x1080 screen, its root too:
    room.widen would spread a popup's root over the whole screen."""
    sx, sy = WIDE[0] / OLD[0], WIDE[1] / OLD[1]
    for node in layout.root.walk():
        left, top, right, bottom, cw, ch = node.rect
        if (cw, ch) == OLD:
            node.rect = (round(left * sx), round(top * sy), round(right * sx), round(bottom * sy)) + WIDE


# ---------------------------------------------------------------------------
# the build
# ---------------------------------------------------------------------------

def add_tabs(layout, menu, home, row=None):
    template = room.need(layout, "ButtonBack")
    left, top, fixed, height = row or (INSET, TAB_TOP, None, TAB_HEIGHT)
    for name, label, width in TABS:
        width = fixed or width
        tab = layout.find(name)
        if tab is None:
            tab = clone(template, named(menu, name))
            home.children.append(tab)
        tab.place(left, top, width, height)
        tab.put_prop("TEXT", '"%s"' % label)
        drop_prop(tab, "TOOLTIPTEXT")
        tab.put_prop("FONT", BODY_FONT)
        tab.put_prop("HEADERTEMPLATE", '"[NONE]"')
        tab.put_prop("TEXTCOLOR", TAB_CAPTION_COLOR)
        left += width + TAB_GAP


def frame_of(spec):
    return spec.get("frame", FRAME)


def add_header(layout, menu, spec, home, kit):
    """The title and its rule, at their offsets from the panel's top left, hidden: UIStyle::onlineHeader
    draws both and reads the title's words from here."""
    left, top, width, _height = frame_of(spec)
    dy = top - FRAME[1]
    title = layout.find(spec["title"])
    if title is None:
        title = clone(room.need(kit, "StaticTextTitle"), named(menu, spec["title"]))
        title.rect = title.rect[:4] + WIDE   # the kit can be the retail file, still at 800x600
        home.children.append(title)
    title.place(left + 28, TITLE_TOP + dy, 640, TITLE_HEIGHT)
    room.left_align(title)
    if spec["title_text"]:
        title.put_prop("TEXT", '"%s"' % spec["title_text"])
    hide(title)
    rule = layout.find(spec["rule"])
    if rule is None:
        rule = room.plain_window(room.need(layout, spec["panel"]), named(menu, spec["rule"]), False, CLEAR, FRAME_COLOR)
        home.children.append(rule)
    rule.place(left, RULE_TOP + dy, width, 0)
    paint(rule, CLEAR, CLEAR)
    hide(rule)


def add_gadgets(layout, menu, home, adds):
    """Gadgets cloned from one in the same file (or a donor master): a button or list beside its
    template, a text to home; a second run finds them by name and only places them again."""
    for add in adds:
        window = layout.find(add["name"])
        if window is None:
            donor = wndlayout.load(os.path.join(MENUS, add["donor"] + ".wnd")) if add.get("donor") else layout
            template = room.need(donor, add["template"])
            window = clone(template, named(menu, add["name"]))
            window.children = []
            (layout.root.parent_of(template) if add["beside"] else home).children.append(window)
        window.place(*add["rect"])
        for key, statement in sorted(add["puts"].items()):
            window.put_prop(key, statement)
        for key in add["drops"]:
            drop_prop(window, key)
        if add["align"]:
            room.left_align(window)


def build(layout, menu, kit):
    spec = SCREENS[menu]
    screen = spec["panel"] is not None
    if screen:
        room.widen(layout)
    else:
        scale_old(layout)

    dropped = spec.get("drop", [])
    for name, (how, what) in spec["names"]:
        if layout.find(name) is None and (name not in dropped or layout.find(what) is not None):
            pick(layout, how, what).name = named(menu, name)
    for name, parent_name in spec.get("reparent", []):
        window, parent = layout.find(name), room.need(layout, parent_name)
        # a gadget this script adds is not in the retail file yet
        if window is not None and window not in parent.children:
            layout.root.parent_of(window).children.remove(window)
            parent.children.append(window)
    for name in dropped:
        window = layout.find(name)
        if window is not None:
            layout.root.parent_of(window).children.remove(window)

    home = room.need(layout, spec["home"]) if spec["home"] else layout.root
    if screen:
        panel = room.need(layout, spec["panel"])
        room.add_ruler(layout, menu, panel)
        panel.place(*frame_of(spec))
        paint(panel, CLEAR, CLEAR)		# glass and frame A are the code's (UIStyle::onlineHeader)
        if spec.get("stage"):
            paint(layout.root, CLEAR, CLEAR)		# no veil over the live scene; homeHead darkens where words stand
        add_header(layout, menu, spec, home, kit)
        if spec["tabs"]:
            add_tabs(layout, menu, home, spec.get("tab_row"))
        if menu == "WOLLadderScreen":
            # EA set this Back in Times New Roman; the room's buttons are the Generals face
            back, model = room.need(layout, "ButtonBack"), room.need(kit, "ButtonBack")
            for key in ("FONT", "HEADERTEMPLATE"):
                back.put_prop(key, model.prop(key).split("=", 1)[1].strip().rstrip(";"))

    fresh = []
    fill, edge = spec.get("box_fill", BOX_DRAWN)
    for name, rect, starts_hidden in spec["boxes"]:
        box = layout.find(name)
        if box is None:
            box = room.plain_window(room.need(layout, spec["panel"]), named(menu, name), False, fill, edge)
            fresh.append(box)
        box.place(*rect)
        paint(box, fill, edge)
        if starts_hidden:
            hide(box)
    home.children[0:0] = fresh
    for name, rect, fill, edge in spec["framed"]:
        window = room.need(layout, name)
        window.place(*rect)
        paint(window, fill, edge)

    add_gadgets(layout, menu, home, spec["adds"])
    for name, below in spec.get("above", []):
        window, under = room.need(layout, name), room.need(layout, below)
        siblings = layout.root.parent_of(window).children
        if siblings.index(window) < siblings.index(under):
            siblings.remove(window)
            siblings.insert(siblings.index(under) + 1, window)

    for name, rect in spec["place"].items():
        room.need(layout, name).place(*rect)
    for name in spec["aligned"]:
        room.left_align(room.need(layout, name))
    for name, label in sorted(spec.get("labels", {}).items()):
        room.need(layout, name).put_prop("TEXT", '"%s"' % label)
    for name in spec.get("untext", []):
        drop_prop(room.need(layout, name), "TEXT")
    if "Line" in spec["place"]:
        paint(room.need(layout, "Line"), CLEAR, FRAME_COLOR)
    for name in spec["hide"]:
        hide(room.need(layout, name))
    return layout


# ---------------------------------------------------------------------------
# the touch forms
# ---------------------------------------------------------------------------
# The phone's masters (the wrapper's docs/plans/ANDROID-TOUCH-MENUS.md): <Menu>Touch.wnd beside each master,
# loaded in its place while TheGlobalData->m_touchControls is on (TouchUI_layoutName). Each is the desktop
# master with what a finger presses re-sized, so every name, box and code-drawn part stays where the code
# looks for it; still the board at 1920x1080, fitted at one scale, where a dp is 1080 / 460.8 = 2.34 units.
# The foot's keys: 48 dp high, the screen's main key 64 dp by 200 dp at the right, 8 dp apart, their feet on
# the desktop's 1028; content ends 8 dp over them (896, or 858 over the main key's column). Fields and the
# keys inside a page are 48 dp high. The tabs are sized by the code (UIStyle::onlinePageInit) and hit at
# 48 dp by the window system, and lists get their 56 dp rows and drag there too.
DP = 1080.0 / 460.8
TARGET = int(round(48 * DP))                           # 112
PRIMARY_H, PRIMARY_W = int(round(64 * DP)), 470        # 150 high, 200 dp (469) wide
GAP = 20                                               # 8 dp on the board's 4 px grid
T_FOOT = ROW_TOP + ROW_HEIGHT                          # 1028, the desktop key row's foot
T_KEY_TOP, T_PRIMARY_TOP = T_FOOT - TARGET, T_FOOT - PRIMARY_H      # 916, 878
T_BOTTOM, T_SIDE_BOTTOM = T_KEY_TOP - GAP, T_PRIMARY_TOP - GAP      # 896, 858


def tkey(kind, index=0):
    """A key on the touch foot: "left" from 60, "right" from 1860, "beside" leftward from the main
    key, "primary" the main key at the right."""
    if kind == "primary":
        return (INSET_RIGHT - PRIMARY_W, T_PRIMARY_TOP, PRIMARY_W, PRIMARY_H)
    if kind == "left":
        return (INSET + index * (KEY + GAP), T_KEY_TOP, KEY, TARGET)
    right = INSET_RIGHT - index * (KEY + GAP) - (PRIMARY_W + GAP if kind == "beside" else 0)
    return (right - KEY, T_KEY_TOP, KEY, TARGET)


def tbox_key(box, index, width=300):
    """A popup's key at 48 dp: index 0 the rightmost, 32 in from the side and 20 over the foot."""
    left, top, box_width, height = box
    right = left + box_width - 32 - index * (width + 16)
    return (right - width, top + height - 20 - TARGET, width, TARGET)


# The login takes frame A's whole panel in this master: BACK at the content's top left, the server a narrow column
# 60 to 640 under it from 262, the sign-in column 680 to 1860 from 130. The game moves every shown window onto the
# full-screen sheet over the safe area when the screen opens (WOLLoginMenu.cpp placeLoginSheet, the owner's rule that
# an opened panel fills the safe area), so these rects only keep the names and sizes the selfcheck holds.
T_LOGIN_SIGN_X, T_LOGIN_SIGN_W = 680, INSET_RIGHT - 680
T_LOGIN_SERVER_W = 640 - INSET
T_LOGIN_FIELDS = 130 + 36
T_LOGIN_BACK = (INSET, 130, KEY, TARGET)
T_LOGIN_SERVER_TOP = 130 + TARGET + GAP                # 262
T_LOGIN_SERVER_FIELDS = T_LOGIN_SERVER_TOP + 36
# the home without its live stage: my card 576 wide, OnlineHome.cpp's HOME_TOUCH_SCALE of the desktop's 360, over
# the party and a card for the unit no stage shows; the friends in the middle, their rows a finger tall; the right
# column 640 of 400, its keys under it at 48 dp; MAIN MENU, the chat line and PLAY on the foot. What opens takes the
# whole body, over the glow of the cards' lit edges too
T_HOME_MY_CARD = (INSET, 130, 576, 307)
T_HOME_PARTY = (INSET, 449, 576, 262)
T_HOME_UNIT = (INSET, 723, 576, 173)
T_HOME_PANEL = (INSET - 8, 122, INSET_RIGHT - INSET + 16, 914)
T_HOME_CHAT = (INSET + KEY + GAP, T_KEY_TOP, 1200 - INSET - KEY - GAP, TARGET)
T_HOME_PLAY = (1220, 880, INSET_RIGHT - 1220, 148)
T_HOME_FRIENDS = (656, 130, 544, 766)
T_HOME_CARDS = (1220, 130, INSET_RIGHT - 1220, 490)
T_HOME_VS_AI = (1220, 632, 300, TARGET)
T_HOME_VS_AI_TEAM = (1536, 632, 150, TARGET)
T_HOME_VS_AI_SPEED = (1702, 632, INSET_RIGHT - 1702, TARGET)
T_HOME_MISSIONS = (1220, 756, 300, TARGET)
T_HOME_REJOIN = (1246, 380, 589, TARGET)
# Quick Match: the army box to 722 (Random and three rows of four cards, WOLQuickMatchMenu.cpp's touch
# armyCardRect), the picks box at the side to 870 (its sixth row sits on the main key's top). The colour box
# holds Random and the thirteen colours as two rows of seven 48 dp squares, 8 apart and 16 in, under its head
# (colorBoxRect): too tall for the main column under the army, so while picking (BACK and Search alone on the
# foot) it stands between them, from the army's foot down to the foot's; Widen takes that place only while
# searching, when the box is hidden
T_QM_ARMY = (MAIN[0], TOP, MAIN[1], 722 - TOP)
QM_SWATCHES = 7
# a swatch is 48 dp as the game rounds it (TouchUI_dp: 112.5 up to 113), not TARGET's 112 a half pixel short
QM_SWATCH = int(48 * DP + 0.5)
T_QM_COLOUR_W = QM_SWATCHES * QM_SWATCH + (QM_SWATCHES - 1) * 8 + 2 * 16      # 871
T_QM_COLOUR = (MAIN[0] + MAIN[1] - T_QM_COLOUR_W, 730, T_QM_COLOUR_W, T_FOOT - 730)
T_QM_PICKS = (SIDE[0], TOP, SIDE[1], 870 - TOP)
T_QM_SEARCH = (MAIN[0], TOP, MAIN[1], T_BOTTOM - TOP)
# the maps box while picking: the vetoes' list, the Speed row around its combo (drawMapsPanel follows the
# combo), All and None at 48 dp on the box's foot, all over the main key
T_QM_SPEED = (SIDE[0] + SIDE[1] - 24 - 120, 692, 120, 32)
T_QM_MAP_LIST = (SIDE[0] + 24, 324, SIDE[1] - 48, 672 - 324)
T_QM_MAPS_KEY_W = (SIDE[1] - 48 - 16) // 2
T_QM_ALL = (SIDE[0] + 24, 870 - 16 - TARGET, T_QM_MAPS_KEY_W, TARGET)
T_QM_NONE = (SIDE[0] + SIDE[1] - 24 - T_QM_MAPS_KEY_W, 870 - 16 - TARGET, T_QM_MAPS_KEY_W, TARGET)
# the custom lobby's chat over a 48 dp entry and SEND; the players end over the main key (WOLLobbyMenu.cpp)
T_LOBBY_CHAT = (INSET, 644, LOBBY_LEFT_W, 776 - 644)
T_LOBBY_ENTRY = (INSET, 784, LOBBY_LEFT_W - SEND_W - 8, TARGET)
T_LOBBY_SEND = (1310 - SEND_W, 784, SEND_W, TARGET)
T_LOBBY_PLAYERS = (LOBBY_RIGHT_X, 558, LOBBY_RIGHT_W, T_SIDE_BOTTOM - 558)
# Host Game and Join Game are full-screen sheets on a phone (TouchBox::sheetOn, the owner's 2026-12-04 decision):
# the box takes the safe area, at 1920x1080 with its 36 dp sides 84 to 1836; BACK and the title in the 64 dp bar,
# the body 24 dp in from 140 and from 169 under the bar, the main key 64 by 200 dp at the key row's right, 16 dp
# over the foot. In the body, from its top in dp: the question's line (0 to 28, drawn), each field 48 dp under its
# label (label middle 16 over the field): Host's name at 64, password at 152, the armies' box at 216 with its line
# at 280; Join's password at 64. Fields are at most 560 dp wide. BACK is Cancel, so ButtonCancel is hidden.
# PopupHostGame.cpp and PopupJoinGame.cpp lay the same out on any screen (LobbySheetRow, TouchBox::sheetKey).
def dp(value):
    """A length in dp at 1080 as the game rounds it (TouchUI_dp: half up)."""
    return int(value * DP + 0.5)


T_SHEET_INSET = dp(36)                                              # 84
T_SHEET = (T_SHEET_INSET, 0, 1920 - 2 * T_SHEET_INSET, 1080)
T_SHEET_BODY_X, T_SHEET_BODY_Y = T_SHEET_INSET + dp(24), dp(64) + dp(8)      # 140, 169
T_SHEET_KEY = (1920 - T_SHEET_INSET - dp(8) - dp(200), 1080 - dp(16) - dp(64), dp(200), dp(64))  # 1348, 892


def sheet_row(top_dp, height_dp=48, widest_dp=560):
    body_w = 1920 - 2 * T_SHEET_BODY_X
    return (T_SHEET_BODY_X, T_SHEET_BODY_Y + dp(top_dp), min(body_w, dp(widest_dp)), dp(height_dp))


def sheet_label(top_dp):
    """a field's label row (hidden: the code draws the label), 14 dp over the field"""
    return sheet_row(top_dp - 30, 14)

# Per screen: place (rects), keys (the foot's: name -> tkey args), adds (touch-only gadgets), labels (a kept
# gadget's touch label: name -> string key), hide,
# frame (the panel the selfcheck holds gadgets in), small (gadgets the code sizes, or a value in a code-drawn
# row, allowed under 48 dp), foot (FALSE for a popup with no foot row)
TOUCH = {
    "GameSpyLoginProfile": dict(
        frame=FRAME,
        place={"GadgetParent": FRAME,
               "PanelServer": (INSET, T_LOGIN_SERVER_TOP, T_LOGIN_SERVER_W, T_BOTTOM - T_LOGIN_SERVER_TOP),
               "PanelSignIn": (T_LOGIN_SIGN_X, 130, T_LOGIN_SIGN_W, 700),
               "StaticTextSignIn": (T_LOGIN_SIGN_X, 130, T_LOGIN_SIGN_W, 20),
               "StaticTextServer": (INSET, T_LOGIN_SERVER_FIELDS + 12, T_LOGIN_SERVER_W, 34),
               "StaticTextMOTD": (INSET, T_LOGIN_SERVER_FIELDS + 162, T_LOGIN_SERVER_W, 70),
               "StaticTextEmail": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 16, T_LOGIN_SIGN_W, 34),
               "ComboBoxEmail": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 58, T_LOGIN_SIGN_W, TARGET),
               "StaticTextPassword": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 186, T_LOGIN_SIGN_W, 34),
               "TextEntryPassword": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 228, T_LOGIN_SIGN_W, TARGET),
               # the whole row takes the tap, its words included
               "CheckBoxRememberInfo": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 356, T_LOGIN_SIGN_W, TARGET),
               "StaticTextStatus": (T_LOGIN_SIGN_X, T_LOGIN_FIELDS + 484, T_LOGIN_SIGN_W, 34),
               "ButtonBack": T_LOGIN_BACK,
               # create an account and the forgotten password are the sign-in's second keys, at the left
               "ButtonCreateAccount": (INSET, T_KEY_TOP, 420, TARGET),
               "ButtonTOS": (INSET + 420 + GAP, T_KEY_TOP, 420, TARGET)},
        labels={"ButtonBack": "GUI:Back"},
        keys={"ButtonLogin": ("primary",)},
        secondary=["ButtonCreateAccount", "ButtonTOS"]),

    "WOLWelcomeMenu": dict(
        place={"ButtonMyInfo": T_HOME_MY_CARD, "CardFriends": T_HOME_FRIENDS, "CardParty": T_HOME_PARTY,
               "CardRight": T_HOME_CARDS,
               "ButtonPlayVsAI": T_HOME_VS_AI, "ComboBoxTeamSize": T_HOME_VS_AI_TEAM,
               "ComboBoxGameSpeed": T_HOME_VS_AI_SPEED, "ButtonMissions": T_HOME_MISSIONS,
               "ButtonRejoin": T_HOME_REJOIN, "CardUnit": T_HOME_UNIT, "PanelUnit": T_HOME_PANEL,
               "CardChat": T_HOME_CHAT, "EntryChat": T_HOME_CHAT, "PanelChat": T_HOME_PANEL,
               "ButtonQuickMatch": T_HOME_PLAY},
        keys={"ButtonBack": ("left",)}),

    "WOLQuickMatchMenu": dict(
        place={"PanelArmy": T_QM_ARMY, "PanelColor": T_QM_COLOUR, "PanelMaps": T_QM_PICKS,
               "PanelPicks": T_QM_PICKS, "PanelSearch": T_QM_SEARCH, "ComboBoxGameSpeed": T_QM_SPEED,
               "ListBoxMapSelect": T_QM_MAP_LIST, "ButtonSelectAllMaps": T_QM_ALL, "ButtonSelectNoMaps": T_QM_NONE},
        keys={"ButtonBack": ("left",), "ButtonWiden": ("beside", 0), "ButtonStart": ("primary",),
              "ButtonStop": ("primary",)},
        # the speed is the picks box's last row's value
        small=["ComboBoxGameSpeed"]),

    "WOLCustomLobby": dict(
        place={"ListboxChat": T_LOBBY_CHAT, "TextEntryChat": T_LOBBY_ENTRY, "ButtonEmote": T_LOBBY_SEND,
               "PanelPlayers": T_LOBBY_PLAYERS,
               "ListboxPlayers": (LOBBY_RIGHT_X, 618, LOBBY_RIGHT_W, T_SIDE_BOTTOM - 618)},
        # a player's choices (card, friend, ignore) without a long press: "..." opens them for the picked player
        adds=[button("ButtonPlayerMore", "ButtonBack", tkey("left", 1), "GUI:TouchMore")],
        keys={"ButtonBack": ("left",), "ButtonPlayerMore": ("left", 1), "ButtonHost": ("beside", 0),
              "ButtonJoin": ("primary",)}),

    "WOLLadderScreen": dict(
        place={"ButtonAction": (1364, T_BOTTOM - TARGET, 472, TARGET)},
        keys={"ButtonBack": ("left",), "ButtonPrev": ("right", 1), "ButtonNext": ("right", 0),
              "ButtonSave": ("right", 0)},
        # Jump to my page stands in a 48 high row of the code's Your place box; the window system hits it at 48 dp
        small=["ButtonJump"]),

    "PopupPlayerInfo": dict(
        place={"ButtonClose": tbox_key(CARD, 0),
               "ButtonCommunicator": (tbox_key(CARD, 0)[0] - CARD_KEY_GAP - 380, tbox_key(CARD, 0)[1], 380, TARGET)},
        keys={}, foot=False,
        # the card's two tabs are sized to their words by PopupPlayerInfo.cpp
        small=["TabQuickMatch", "TabAI"]),

    "PopupHostGame": dict(
        place={"ParentHostPopUp": T_SHEET,
               "StaticTextGameName": sheet_label(64), "TextEntryGameName": sheet_row(64),
               "StaticTextPassword": sheet_label(152), "TextEntryGamePassword": sheet_row(152),
               "CheckBoxLimitArmies": sheet_row(216), "CheckBoxUseStats": sheet_row(216),
               "ButtonCancel": T_SHEET_KEY, "ButtonCreateGame": T_SHEET_KEY},
        hide=["ButtonCancel"], keys={}, foot=False),

    "PopupJoinGame": dict(
        place={"ParentJoinPopUp": T_SHEET,
               "StaticTextGameName": sheet_row(0, 28), "StaticTextGameLabel": sheet_label(64),
               "StaticTextPassword": sheet_label(64), "TextEntryGamePassword": sheet_row(64),
               "ButtonCancel": T_SHEET_KEY, "ButtonJoin": T_SHEET_KEY},
        hide=["ButtonCancel"], keys={}, foot=False),
}
# what a finger presses: every shown one at least 48 dp both ways
PRESSED = ("PUSHBUTTON", "CHECKBOX", "RADIOBUTTON", "ENTRYFIELD", "COMBOBOX")


def touch_build(layout, menu):
    """The touch form of a desktop master already built: its windows re-sized for a finger."""
    spec, desk = TOUCH[menu], SCREENS[menu]
    home = room.need(layout, desk["home"]) if desk["home"] else layout.root
    add_gadgets(layout, menu, home, spec.get("adds", []))
    for name, rect in spec["place"].items():
        room.need(layout, name).place(*rect)
    for name, label in sorted(spec.get("labels", {}).items()):
        room.need(layout, name).put_prop("TEXT", '"%s"' % label)
    for name, where in spec["keys"].items():
        room.need(layout, name).place(*tkey(*where))
    for name in spec.get("hide", []):
        hide(room.need(layout, name))
    return layout


def touch_name(menu):
    return menu + "Touch"


def touch_frame(menu, layout):
    spec, desk = TOUCH[menu], SCREENS[menu]
    if "frame" in spec:
        frame = spec["frame"]
    elif desk["panel"] is not None:
        frame = frame_of(desk)
    else:
        return layout.root.rect[:4]
    return (frame[0], frame[1], frame[0] + frame[2], frame[1] + frame[3])


def touch_selfcheck(menu, desktop_text, known):
    """The touch master: every name the desktop master has, what touch_build writes, at 1920x1080, nothing
    overlapping or out of the panel, each pressed gadget 48 dp both ways, the foot's keys on their rows."""
    spec, problems = TOUCH[menu], []
    path = os.path.join(MENUS, touch_name(menu) + ".wnd")
    if not os.path.exists(path):
        return ["%s.wnd is not tracked" % touch_name(menu)]
    with open(path, "rb") as fp:
        tracked = fp.read().decode("latin-1")
    lf = tracked.replace("\r\n", "\n")
    layout = wndlayout.parse(tracked)
    desktop = wndlayout.parse(desktop_text)
    for node in desktop.root.walk():
        name = room.short(node)
        if name and layout.find(name) is None:
            problems.append("has no %s" % name)
    for add in spec.get("adds", []):
        if layout.find(add["name"]) is None:
            problems.append("has no %s" % add["name"])
    stale = [room.short(node) or "(unnamed)" for node in layout.root.walk() if tuple(node.rect[4:]) != WIDE]
    if stale:
        problems.append("%d windows not authored at 1920x1080, %s first" % (len(stale), stale[0]))
    try:
        if touch_build(wndlayout.parse(desktop_text), menu).text().replace("\r\n", "\n") != lf:
            problems.append("is not what online_layout.py writes from %s.wnd; regenerate it" % menu)
    except (KeyError, ValueError) as error:
        problems.append("no longer builds: %s" % error)
    gadgets = list(visible_gadgets(layout.root))
    problems.extend(overlaps(gadgets))
    left, top, right, bottom = touch_frame(menu, layout)
    small = set(spec.get("small", [])) | set(name for name, _label, _width in TABS)
    for node in gadgets:
        l, t, r, b = node.rect[:4]
        name = room.short(node) or "(unnamed)"
        if l < left or t < top or r > right or b > bottom:
            problems.append("%s runs out of the panel" % name)
        kind = node.prop("WINDOWTYPE").split("=", 1)[1].strip().rstrip(";").strip()
        if kind in PRESSED and name not in small and (r - l < TARGET or b - t < TARGET):
            problems.append("%s is %dx%d, under 48 dp" % (name, r - l, b - t))
    for name, where in spec["keys"].items():
        l, t, r, b = room.need(layout, name).rect[:4]
        if (l, t, r - l, b - t) != tkey(*where):
            problems.append("%s is not on the touch foot" % name)
    for name in spec.get("secondary", []):
        l, t, r, b = room.need(layout, name).rect[:4]
        if t != T_KEY_TOP or b != T_FOOT:
            problems.append("%s is not on the touch foot" % name)
    for add in spec.get("adds", []):
        for key, statement in add["puts"].items():
            label = statement.strip('"')
            if key in ("TEXT", "TOOLTIPTEXT") and label.split(":")[1].startswith(("Online", "QM")) and label not in known:
                problems.append("%s is not in Patch.str" % label)
    return problems


# ---------------------------------------------------------------------------
# selfcheck
# ---------------------------------------------------------------------------

def new_names(spec):
    names = [name for name, _how in spec["names"] if name not in spec.get("drop", [])]
    names += [name for name, _rect, _hidden in spec["boxes"]]
    names += [add["name"] for add in spec["adds"]]
    if spec["panel"] is not None:
        names += [room.RULER_WINDOW, spec["title"], spec["rule"]]
    if spec["tabs"]:
        names += [name for name, _label, _width in TABS]
    return names


def labels(spec):
    """The labels this script puts on windows, as string keys."""
    keys = [label for _name, label, _width in TABS] if spec["tabs"] else []
    keys += [spec.get("title_text")] if spec.get("title_text") else []
    keys += list(spec.get("labels", {}).values())
    for add in spec["adds"]:
        keys += [statement.strip('"') for key, statement in add["puts"].items() if key in ("TEXT", "TOOLTIPTEXT")]
    return keys


def visible_gadgets(window, hidden_above=False):
    """Every gadget that draws: not a plain USER window, nor under a hidden one."""
    gone = hidden_above or hidden(window)
    if not gone and window.prop("WINDOWTYPE") != "WINDOWTYPE = USER;":
        yield window
    for child in window.children:
        for node in visible_gadgets(child, gone):
            yield node


def overlaps(gadgets):
    found = []
    boxes = [(room.short(node) or "(unnamed)", node.rect[:4]) for node in gadgets]
    for index, (name, (left, top, right, bottom)) in enumerate(boxes):
        for other, (other_left, other_top, other_right, other_bottom) in boxes[index + 1:]:
            if left < other_right and other_left < right and top < other_bottom and other_top < bottom:
                found.append("%s and %s overlap" % (name, other))
    return found


def patch_keys():
    with open(PATCH_STR, "rb") as fp:
        return set(line.strip() for line in fp.read().decode("utf-8", "replace").splitlines())


def selfcheck():
    problems = []
    known = patch_keys()
    kit_path = os.path.join(MENUS, KIT + ".wnd")
    kit = wndlayout.load(kit_path) if os.path.exists(kit_path) else None
    for menu, spec in sorted(SCREENS.items()):
        path = os.path.join(MENUS, menu + ".wnd")
        if not os.path.exists(path):
            problems.append("%s.wnd is not tracked" % menu)
            continue
        with open(path, "rb") as fp:
            tracked = fp.read().decode("latin-1")
        layout = wndlayout.parse(tracked)
        # WND writers use CRLF; Git checkouts may use LF. Compare all content, including final newlines.
        lf = tracked.replace("\r\n", "\n")
        if layout.text().replace("\r\n", "\n") != lf:
            problems.append("%s.wnd does not round trip through wndlayout.py" % menu)
        for name in LOOKUPS[menu] + new_names(spec):
            if layout.find(name) is None:
                problems.append("%s.wnd has no %s" % (menu, name))
        stale = [room.short(node) or "(unnamed)" for node in layout.root.walk() if tuple(node.rect[4:]) != WIDE]
        if stale:
            problems.append("%s.wnd: %d windows not authored at 1920x1080, %s first" % (menu, len(stale), stale[0]))
        try:
            if build(wndlayout.parse(tracked), menu, kit).text().replace("\r\n", "\n") != lf:
                problems.append("%s.wnd is not what online_layout.py writes; regenerate it" % menu)
        except (KeyError, ValueError) as error:
            problems.append("%s.wnd no longer builds: %s" % (menu, error))
        gadgets = list(visible_gadgets(layout.root))
        problems.extend("%s.wnd: %s" % (menu, problem) for problem in overlaps(gadgets))
        if spec["panel"] is not None:
            frame = frame_of(spec)
            left, top, right, bottom = frame[0], frame[1], frame[0] + frame[2], frame[1] + frame[3]
        else:
            left, top, right, bottom = layout.root.rect[:4]
        for node in gadgets:
            l, t, r, b = node.rect[:4]
            if l < left or t < top or r > right or b > bottom:
                problems.append("%s.wnd: %s runs out of the panel" % (menu, room.short(node) or "(unnamed)"))
        problems.extend("%s.wnd: %s" % (menu, problem) for problem in key_row(layout, spec))
        for key in labels(spec):
            if key.split(":")[1].startswith(("Online", "QM")) and key not in known:
                problems.append("%s.wnd: %s is not in Patch.str" % (menu, key))
        if menu in TOUCH:
            problems.extend("%s.wnd: %s" % (touch_name(menu), problem) for problem in touch_selfcheck(menu, tracked, known))

    for problem in problems:
        print("online: %s" % problem)
    if problems:
        return 1
    print("online: %d layouts on frame A's board, %d touch forms" % (len(SCREENS), len(TOUCH)))
    return 0


def save_touch(layout_path, menu, target):
    """The touch form written beside the master, built from the master as it stands on disk."""
    out = os.path.join(target, touch_name(menu) + ".wnd")
    wndlayout.save(touch_build(wndlayout.load(layout_path), menu), out)
    return out


def key_row(layout, spec):
    """The foot's keys: 300 by 52 on the row 14 under the foot rule, inside the content edges, on the
    16 px pitch from the left or from the right edge."""
    left, top, width, height = frame_of(spec)
    x0, x1, row = left + 28, left + width - 28, top + height - 90 + 14
    found = []
    for name in spec.get("keys", []):
        l, t, r, b = room.need(layout, name).rect[:4]
        pitch = KEY + KEY_GAP
        if (r - l, b - t) != (KEY, ROW_HEIGHT) or t != row:
            found.append("%s is not a key on the foot row" % name)
        elif l < x0 or r > x1 or ((l - x0) % pitch and (x1 - r) % pitch):
            found.append("%s is off the keys' pitch" % name)
    return found


def main(argv):
    if len(argv) == 2 and argv[1] == "selfcheck":
        return selfcheck()
    if len(argv) == 2 and argv[1] == "rebuild":
        kit = wndlayout.load(os.path.join(MENUS, KIT + ".wnd"))
        for menu in sorted(SCREENS):
            path = os.path.join(MENUS, menu + ".wnd")
            wndlayout.save(build(wndlayout.load(path), menu, kit), path)
            print("%s rebuilt" % path)
            if menu in TOUCH:
                print("%s rebuilt" % save_touch(path, menu, MENUS))
        return 0
    if len(argv) != 3:
        print(__doc__)
        return 2
    source, target = argv[1], argv[2]
    kit = wndlayout.load(os.path.join(source, KIT + ".wnd"))
    for menu in sorted(SCREENS):
        layout = build(wndlayout.load(os.path.join(source, menu + ".wnd")), menu, kit)
        out = os.path.join(target, menu + ".wnd")
        wndlayout.save(layout, out)
        print("%s: %d windows" % (out, sum(1 for _ in layout.root.walk())))
        if menu in TOUCH:
            print("%s written" % save_touch(out, menu, target))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
