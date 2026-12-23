#!/usr/bin/env python3
"""Lay the phone's LAN lobby out on frame A's board, authored at 1920x1080.

A desktop has the offline game's LAN page instead (SoloLan.cpp), whose master holds its parent window alone. This is
LanLobbyMenuTouch.wnd (the wrapper's docs/plans/ANDROID-TOUCH-MENUS.md): the panel on frame A at 32,28 to 1888,1052 and
what a finger presses at 48 dp, 1080 / 460.8 board units a dp. The title row at 40 to 152 holds BACK at its left and the
name field with CLEAR at its right; LanLobbyMenu.cpp draws the title 24 after BACK, the rule at 166, GAMES at 180 with its
column words at 238 and their rule at 260 over the list; two games' rows of 56 dp, the chat's head at 548 over its log and
a 48 dp entry, the picked game to 596 with the players under it to 858; the foot's keys 48 dp high and wide enough for
DIRECT CONNECT whole, JOIN GAME the 64 by 200 dp main key at the right, 8 dp apart. The code draws every line, head, row
and the picked game (LanLobbyMenu.cpp, GameInfoWindow.cpp, LobbyUtils.cpp); EA's labels stay, hidden and named, so nothing
they held is lost.

    python lanlobby_layout.py rebuild

places the tracked master's windows again after a change here; running it twice changes nothing, and

    python lanlobby_layout.py selfcheck

reads the master back: it carries every window LanLobbyMenu.cpp looks up, the script reproduces it byte for byte, every
window is at 1920x1080, no two visible gadgets overlap or leave the panel, each pressed one is 48 dp both ways, and the
foot's keys stand on the touch foot. Run by CTest as lanlobby_layout_selfcheck.
"""

import os
import sys

import wndlayout
import lobbyroom_layout as room


HERE = os.path.dirname(os.path.abspath(__file__))
MASTER = os.path.join(HERE, "..", "Data", "Window", "Menus", "LanLobbyMenuTouch.wnd")

# frame A's board, every number at 1080
FRAME = (32, 28, 1856, 1024)
X0, X1 = 60, 1860
LEFT_RIGHT, RIGHT_LEFT = 1310, 1334
FOOT = 1028

DP = 1080.0 / 460.8
TARGET = int(round(48 * DP))                       # 112
PRIMARY_H, PRIMARY_W, GAP = int(round(64 * DP)), 470, 20
KEY_TOP, PRIMARY_TOP = FOOT - TARGET, FOOT - PRIMARY_H
KEY, BACK, SEND = 420, 240, 200


def key(kind, index=0):
    if kind == "primary":
        return (X1 - PRIMARY_W, PRIMARY_TOP, PRIMARY_W, PRIMARY_H)
    if kind == "left":
        return (X0 + index * (KEY + GAP), KEY_TOP, KEY, TARGET)
    right = X1 - PRIMARY_W - GAP - index * (KEY + GAP)
    return (right - KEY, KEY_TOP, KEY, TARGET)


PLACE = {
    "GadgetParent": FRAME, "ButtonBack": (X0, 40, BACK, TARGET),
    "TextEntryPlayerName": (1358, 40, 300, TARGET), "ButtonClear": (1678, 40, X1 - 1678, TARGET),
    "ListboxGames": (X0, 264, LEFT_RIGHT - X0, 270), "StaticTextGameInfo": (RIGHT_LEFT, 180, X1 - RIGHT_LEFT, 416),
    "ListboxPlayers": (RIGHT_LEFT, 640, X1 - RIGHT_LEFT, PRIMARY_TOP - GAP - 640),
    "ListboxChatWindowLanLobby": (X0, 582, LEFT_RIGHT - X0, 776 - 582),
    "TextEntryChat": (X0, 784, LEFT_RIGHT - X0 - SEND - 8, TARGET), "ButtonEmote": (LEFT_RIGHT - SEND, 784, SEND, TARGET),
}
KEYS = {"ButtonDirectConnect": ("left", 0), "ButtonHost": ("beside", 0), "ButtonJoin": ("primary",), "ButtonMods": ("beside", 1)}
LABELS = {"ButtonBack": "GUI:Back", "ButtonHost": "GUI:CreateGame", "ButtonJoin": "GUI:LobbyJoinGame",
          "ButtonEmote": "GUI:RoomSend", "ButtonClear": "GUI:Clear"}
LOOKUPS = ["LanLobbyMenuParent"] + sorted(PLACE) + sorted(KEYS)
PRESSED = ("PUSHBUTTON", "CHECKBOX", "RADIOBUTTON", "ENTRYFIELD", "COMBOBOX")


def build(layout):
    for name, rect in PLACE.items():
        room.need(layout, name).place(*rect)
    for name, where in KEYS.items():
        room.need(layout, name).place(*key(*where))
    for name, label in sorted(LABELS.items()):
        room.need(layout, name).put_prop("TEXT", '"%s"' % label)
    return layout


def visible_gadgets(window, gone=False):
    gone = gone or "HIDDEN" in (window.prop("STATUS") or "")
    if not gone and window.prop("WINDOWTYPE") != "WINDOWTYPE = USER;":
        yield window
    for child in window.children:
        for node in visible_gadgets(child, gone):
            yield node


def meets(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def selfcheck():
    problems = []
    with open(MASTER, "rb") as fp:
        tracked = fp.read().decode("latin-1")
    layout = wndlayout.parse(tracked)
    missing = [name for name in LOOKUPS if layout.find(name) is None]
    if missing:
        print("  the master has no %s" % ", ".join(missing))
        return 1
    if build(wndlayout.parse(tracked)).text().replace("\r\n", "\n") != tracked.replace("\r\n", "\n"):
        problems.append("the master is not what lanlobby_layout.py writes; run it with rebuild")
    if any(tuple(node.rect[4:]) != room.WIDE for node in layout.root.walk()):
        problems.append("the master has windows not authored at 1920x1080")
    gadgets = list(visible_gadgets(layout.root))
    for index, a in enumerate(gadgets):
        for b in gadgets[index + 1:]:
            if meets(a.rect, b.rect):
                problems.append("%s and %s overlap" % (room.short(a), room.short(b)))
    left, top, width, height = FRAME
    for node in gadgets:
        l, t, r, b = node.rect[:4]
        name = room.short(node) or "(unnamed)"
        if l < left or t < top or r > left + width or b > top + height:
            problems.append("%s runs out of the panel" % name)
        kind = node.prop("WINDOWTYPE").split("=", 1)[1].strip().rstrip(";").strip()
        if kind in PRESSED and (r - l < TARGET or b - t < TARGET):
            problems.append("%s is %dx%d, under 48 dp" % (name, r - l, b - t))
    for problem in problems:
        print("  %s" % problem)
    if problems:
        print("%d problem(s)" % len(problems))
        return 1
    print("lan lobby: %d windows checked, %d gadgets shown" % (len(LOOKUPS), len(gadgets)))
    return 0


def main(argv):
    if argv[1:] == ["selfcheck"]:
        return selfcheck()
    if argv[1:] == ["rebuild"]:
        wndlayout.save(build(wndlayout.load(MASTER)), MASTER)
        print("%s rebuilt" % MASTER)
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
