#!/usr/bin/env python3
"""What online_layout.py and lanlobby_layout.py share: finding, placing and clearing a master's windows.

The rooms themselves have no script any more.  A desktop's skirmish and LAN rooms are drawn by the code
(SoloSkirmish.cpp, RoomPanel.cpp), and the phone's masters, SkirmishGameOptionsMenuTouch.wnd,
LanGameOptionsMenuTouch.wnd and their two map pickers, are edited by hand.
"""

from wndlayout import clone

WIDE = (1920, 1080)
OLD = (800, 600)

# The ruler frame an earlier grid drew the room in (MappedImage MainMenuRuler); frame A is drawn by
# the code now, so the window stays only so a second run finds it, hidden and imageless.
RULER_WINDOW = "RulerFrame"
FRAME_COLOR = (47, 55, 168, 255)
VEIL = (2, 4, 12, 120)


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


def widen(layout):
    """Every rectangle still at 800x600 moves to where the stretch drew it on a 1920x1080 screen."""
    sx, sy = WIDE[0] / OLD[0], WIDE[1] / OLD[1]
    for node in layout.root.walk():
        left, top, right, bottom, cw, ch = node.rect
        if (cw, ch) == OLD:
            node.rect = (round(left * sx), round(top * sy), round(right * sx), round(bottom * sy)) + WIDE
    # EA's LAN root stops a pixel short; the loader only spreads a root that covers its whole
    # resolution over a wider screen, so it is made exact
    node = layout.root
    node.rect = (0, 0) + WIDE + WIDE
    # EA's root draws the shell's ruler art, a 4:3 frame of its own: spread over a wide screen behind
    # the fitted panel it left a second outline and a stray title line. A plain veil darkens the
    # shell map instead, and the ruler comes back as a fitted window of its own (add_ruler).
    node.set_prop("STATUS", "ENABLED+NOFOCUS")
    node.set_prop("ENABLEDDRAWDATA", draw_data(VEIL, (0, 0, 0, 0)))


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
