"""The two phone layouts played the way each is meant to be, against a running game's -control port.

  one-finger  the PC layout (-touch pc): one finger does everything.  First a tapped barracks queues three
              entries more than the tray has cells, Flash-Bang Grenades last, and three taps on the last cell (the
              first in the key's margin) drain the queue's hidden tail, the upgrade first, until every entry has a
              cell.  A tap orders the selected humvee,
              a finger held still then drawn away pans the camera with the pressed ground kept under it, gives no
              order and keeps the selection.  Then the P3 keys: the vehicles' type key held takes every vehicle,
              the strip's first chip tapped twice its type across the map, ADD arms, locks and lets go (an armed
              ADD drops after one tap), CAM pushed up zooms, pushed aside turns, and two taps put both back.
  two-thumbs  the Android layout (-touch): two thumbs at once, as on a controller, the map never touched.
              First, while the dozer still stands idle, the left thumb's IDLE selects it and takes the
              camera there, and ALERT held takes the camera home to the command center.  The right thumb's SELECT takes the command center under the crosshair, STOP leaves it
              standing (alone and after a tap on UNITS), and a glide out of
              UNITS onto its wheel's dozer queues one; with three in its line, UNITS held out to CANCEL and its first item
              takes the last dozer back, the price refunded; then with a far barracks researching, CANCEL lifted
              on stays up and taps on its ring take every entry back, the upgrade too, the fan up after each;
              the left thumb holds the camera stick over while
              the right thumb presses MOVE, and the humvee drives to where the crosshair went; a
              small push on the stick pans slowly enough to aim; the stick takes the crosshair onto open ground, a glide through BUILD's fan picks the Cold
              Fusion Reactor and PLACE lays it there; SELECT tapped twice takes the type, three times the map,
              and held while the stick pans it keeps everything the circle passed over; on that mixed lot the
              selection chip at the top right keeps the portrait's type and takes the one more on the screen,
              a second tap the one far off; the main key on an
              enemy under the crosshair turns the selected humvee from the enemy beside it onto that one,
              on a civilian building rides a Ranger into it and on an enemy barracks sends a Black Lotus
              to capture it, CONTEXT's plate saying ENTER and TAKE (GİR and AL) before each press.  Then a humvee of ours far off comes under fire and a tap on ALERT takes the
              camera to it.  IDLE held opens its fan and its INFANTRY, VEHICLES and ARMY take the idle
              ones of each.  Last, CONTEXT snaps to a Ranger 12 dp off the crosshair and sends the selected
              humvee at it, where a stealthed Jarmen Kell leaves it dim.  Two taps on the stick open the big
              map, a tap on its middle takes the camera to the world's middle and a tap beside it closes it.
              At the end no key's nameplate the
              run drew stood wider than its key.
              TOUCH_DRILL_SHOTS=1 in the environment saves stills of the main key's face on the way.
  fan-price   the Android layout's prices alone: BUILD's fan rested on the Cold Fusion Reactor, its tag read for
              the price and its colour against the purse, then the first power POWERS offers aimed and its
              name's plate checked clear of the money (buy one with a -scenario purchase first).

Start the game first, for example
  generals.exe -touch pc -win -xres 1600 -yres 720 -quickstart -noshellmap -randommap 7 -autoskirmish 4
               -teams 2 -seed 1 -side 0 FactionAmerica -control 29751
then run  python touch_layout_drills.py one-finger 29751 1600 720  (or two-thumbs on a -touch game).
A sixth argument, pixels per dp, plays the screen as a tablet whose dp the device caps there (1.788 for a
2560x1600 one at density 2): the game is told the cap through the control port's insets command and the
keys are pressed where the capped layout puts them.
Each check prints PASS or FAIL; the exit code counts the failures.  The game is told to quit at the end.
"""
import math
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from control_client import Control  # noqa: E402

HUMVEE = "AmericaVehicleHumvee"
CONNECT_SECONDS = 180
SETTLE_SECONDS = 4.0
TAP_MS = 120
HOLD_SECONDS = 0.8
MOVE_SECONDS = 5.0
MOVED_UNITS = 20
HUMVEE_OFFSET = 60			# world units from the camera's point, clear of the command center
PAN_PIXELS = 250
PAN_STEPS = 10
PAN_SECONDS = 1.5
PAN_KEPT_UNITS = 25			# world units the ground under the finger's end may lie from where it went down
# the P3 keys in status's pcKeys, in TouchControls_pcDrillKeys' order
PC_CAM, PC_ADD, PC_VEHICLES, PC_CHIP = range(4)
TYPE_HOLD_MS = 900			# past TOUCH_LONG_PRESS_MS (500): the type key's hold, the desktop's right click
CAM_HOLD_SECONDS = 1.0
CAM_PUSH_PX = 60			# past CAM's 32 dp travel on a 720 line screen (50 px)
CAM_ZOOM_UNITS = 20			# the height a second's full push up takes off at the least
CAM_TURN_DEGREES = 15		# and the heading (status gives degrees) a second's full push aside turns at the least
# two taps put the height and heading back this near where they started: the default height is 310 where the
# quickstart camera starts at 300, so a reset lands 10 over the start
CAM_BACK_UNITS = 15
CAM_BACK_DEGREES = 1
STICK_SECONDS = 1.5
FINE_PUSH_DP = 15			# of the stick's 60 dp throw
# a 15 dp push pans about 7% of a 50 dp push's distance on the curve, 18% on a straight line
FINE_PAN_SHARE = 0.1
FAN_REST_SECONDS = 0.4
# BUILD's fan as a USA dozer's, by item where the game says each stands: out to BASE (the first category), on to
# the Cold Fusion Reactor (its first structure), the one a fresh base can afford with nothing standing before it
BUILD_PICKS = (0, 0)
FLICK_STEPS = 6
FLICK_SECONDS = 0.4
TYPE_UNIT = "AmericaTankCrusader"
TYPE_FAR = 1200				# world units toward the map's middle: off the screen at the default zoom
SWEEP_UNIT = "AmericaTankPaladin"
SWEEP_APART = 250			# world units from the Crusaders to the Paladins
SWEEP_GROW_SECONDS = 1.0	# SELECT held this long first, so the circle has grown round the whole first group
SWEEP_SECONDS = 2.5			# a full push up, about 600 units past both groups
ENEMY_SLOT = 2				# -autoskirmish 4 -teams 2: slots 2 and 3 are the other team
NEAR_ENEMY = 45				# world units from our humvee to the enemy it takes on by itself
FOCUS_PAN_SECONDS = 0.75	# a full push this long, about 250 units
FOCUS_REACH_SECONDS = 0.3	# about 100 units across, so the crosshair's enemy is inside our humvee's sight
FOCUS_SELECT_SECONDS = 1.2	# SELECT held this long: the full circle, 138 dp
FOCUS_DOWN = -68			# world y from the camera's point to the ground under the screen's middle (+y up the screen)
FOCUS_SEEN_SECONDS = 0.8	# from the crosshair's enemy spawning to its being seen and drawn
FOCUS_ENGAGE_SECONDS = 0.4	# from the near enemy spawning to our humvee firing on it
SHOTS = bool(os.environ.get("TOUCH_DRILL_SHOTS"))	# set: the game saves a still at the views worth checking
FALLBACK = bool(os.environ.get("TOUCH_DRILL_FALLBACK"))	# set: the build keeps the lit tag off, the title plate stands in
# the main key on a building: a Ranger rides into a civilian pub (GARRISON), a Black Lotus takes an enemy barracks
# (CAPTURE), each spawned on buildable ground found near the crosshair and panned under it
GARRISON_RIDER = "AmericaInfantryRanger"
GARRISON_BUILDING = "GermanPub01"
CAPTURER = "ChinaInfantryBlackLotus"
CAPTURE_BUILDING = "ChinaBarracks"
GARRISON_PLATE = ("ENTER", "GİR")		# GUI:TouchGarrison_Short in Patch.str and the Turkish Generals.str
CAPTURE_PLATE = ("TAKE", "AL")			# GUI:TouchCapture_Short
BUILDING_SEARCH = 500		# world units round the crosshair a spot for the building is looked for in
SPOT_STEP = 50				# world units between the rings of spots tried
ONTO_UNITS = 12				# the crosshair this near the building's middle counts as on it
TAKE_SECONDS = 25			# from the tap to the building's being ours, the walk and a Black Lotus's capture included
SELECT_FULL_SECONDS = 1.6	# SELECT held this long: past the tap and the 1.2 s the circle grows for
WALK_SECONDS = 8			# the most MOVE's walk to the crosshair is waited for
RIDER_APART = 50			# world units from the building's middle to the infantry, inside SELECT's full circle
ALERT_HOLD_MS = 700			# past the 450 ms hold that sends the camera home
AWAY_SECONDS = 1.5			# a full stick push this long, about 360 units: the camera well off what a key jumps to
JUMP_NEAR = 150				# world units: the camera this near what ALERT or IDLE jumped to counts as there
STICK_TAP_GAP = 0.2			# from one stick tap's lift to the next one's press, well inside MINIMAP_AGAIN_MS
ALERT_FAR = 900				# world units from the camera to the humvee whose fight ALERT goes to
HIT_SECONDS = 12			# the most waited for that humvee's first hit
MAP_MARGIN = 400			# world units inside the map's edge the crosshair is brought back to before a spawn under it
IDLE_ITEMS = ["worker", "infantry", "vehicles", "aircraft", "army"]	# IDLE's fan in its order, every kind there dim or not
IDLE_FAN_OPEN_SECONDS = 0.6	# IDLE held this long: past the tap, its fan up
# CONTEXT's aim assist (PHONE-HUD-PLAN.md, Android 8): an enemy this far right of the crosshair, inside the 20 dp snap
SNAP_OFF_DP = 12
KELL = "GLAInfantryJarmenKell"
STEALTH_SECONDS = 5			# Kell cloaks 2.5 s after he last fired or moved
WATCH_LEFT_DP = (100, 130, 160)	# the power plant looked for this far left of the crosshair, nearest first
KELL_CLEAR = 500			# world units from Kell's spot to the nearest of ours: past his reach and our sight
PANS_MOST = 5				# full pushes right looked for that spot in, AWAY_SECONDS each
HELD_FRAMES = 3		# logic frames a held step runs for the order: the order, and frames to act on it
WATCH_SLIDE = 25			# world units the power plant may slide from there to legal ground
WATCH_CLEAR = 55			# and no nearer the spot than this, its footprint clear of the crosshair
WATCH_BUILDING = "AmericaPowerPlant"	# sees the spot for us and takes no sniper's shot
FIRST_SCIENCE = "SCIENCE_SpyDrone"		# a rank 1, one point USA science: spends the point a general starts with
QUEUE_UNIT = "AmericaVehicleDozer"		# the command center's one unit, queued for UNITS' CANCEL
TRAY_BARRACKS = "AmericaBarracks"		# the PC tray's queue: six Rangers then a Missile Defender, past the tray's cells
TRAY_LAST = "AmericaInfantryMissileDefender"
TRAY_UPGRADE = "Upgrade_AmericaRangerFlashBangGrenade"	# researched at the barracks, the queue's upgrade on both layouts
TRAY_HEAD_UPGRADE = "Upgrade_InfantryCaptureBuilding"		# a long research at the queue's head, so nothing finishes mid-drill
# FORCE and ROUTE (PHONE-HUD-PLAN.md, critic gap 2): a unit on a route this near a point has passed through it
ROUTE_NEAR = 60
ROUTE_MARGIN = 25			# and this much nearer the first point than a straight drive to the second passes it
ROUTE_SECONDS = 30			# the most a humvee is watched driving its two points
ROUTE_POLL = 0.25
# the Android layout's dp: 1/460.8 of the height, capped by 1/819.2 of the width (TouchUI)
DP_PER_HEIGHT = 460.8
DP_PER_WIDTH = 819.2
dp_cap = 0.0				# the device's cap on a dp's pixels, 0 for none (the sixth argument)
screen = (0, 0)				# the game's width and height in pixels (the third and fourth)


def connect(port):
    deadline = time.time() + CONNECT_SECONDS
    while True:
        try:
            return Control(port, timeout=30.0)
        except OSError:
            if time.time() > deadline:
                raise
            time.sleep(1.0)


def humvee_at(control):
    reply = control.send("objects 0")
    for thing in reply.get("objects", []):
        if thing.get("template") == HUMVEE:
            return thing["x"], thing["y"]
    raise LookupError(f"slot 0 owns no {HUMVEE}: {str(reply)[:300]}")


def apart(first, second):
    return abs(first[0] - second[0]) + abs(first[1] - second[1])


def report(name, passed, detail):
    print(f"{'PASS' if passed else 'FAIL'} {name}: {detail}")
    return 0 if passed else 1


def selected(control):
    return control.send("status")["selected"]


def spawn_selected_humvee(control):
    look = control.send("status")["camera"]
    control.spawn(0, HUMVEE, 1, look[0] - HUMVEE_OFFSET, look[1] + HUMVEE_OFFSET)
    time.sleep(1.5)
    control.send("select all")
    return look


def one_finger(control, width, height):
    failures = 0
    # first, while the camera still looks at the base: the right side of the screen, clear of the humvee's ground
    failures += tray_tail_cancels(control, (width * 3 // 4, height // 3))
    spawn_selected_humvee(control)
    point = (width // 4, height // 4)		# open ground: the screen's middle is the command center

    start = humvee_at(control)
    control.send(f"touch hold 0 {point[0]} {point[1]} {TAP_MS}")
    time.sleep(MOVE_SECONDS)
    ordered = humvee_at(control)
    failures += report("tap orders", apart(start, ordered) > MOVED_UNITS, f"{start} -> {ordered}")
    # while the camera still looks at the base, the command center in the screen's middle
    failures += pc_force_and_route(control, width, height)
    ordered = humvee_at(control)		# where the route left it

    camera_before = control.send("status")["camera"]
    pressed_ground = ground(control, *point)
    control.send(f"touch down 0 {point[0]} {point[1]}")
    time.sleep(HOLD_SECONDS)
    for step in range(1, PAN_STEPS + 1):
        control.send(f"touch move 0 {point[0] - step * PAN_PIXELS // PAN_STEPS} {point[1]}")
        time.sleep(PAN_SECONDS / PAN_STEPS)
    under_finger = ground(control, point[0] - PAN_PIXELS, point[1])
    control.send("touch up 0")
    time.sleep(MOVE_SECONDS)
    camera_after = control.send("status")["camera"]
    panned = humvee_at(control)
    failures += report("hold and drag pans", apart(camera_before, camera_after) > MOVED_UNITS,
                       f"{camera_before} -> {camera_after}")
    failures += report("the pan keeps the ground under the finger",
                       pressed_ground is not None and under_finger is not None
                       and distance(pressed_ground, under_finger) < PAN_KEPT_UNITS,
                       f"pressed on {pressed_ground}, the finger's end over {under_finger}")
    failures += report("the pan gives no order", apart(ordered, panned) <= MOVED_UNITS, f"{ordered} -> {panned}")
    failures += report("the pan keeps the selection", selected(control) >= 1, f"{selected(control)} selected")
    failures += pc_packages(control, width, height)
    return failures


def pc_key(control, index):
    """A P3 key's middle from status's pcKeys (CAM, ADD, the vehicles' type key, the strip's first chip), None
    where it is not up."""
    box = control.send("status")["pcKeys"][index]
    return key_middle(box) if box[2] > box[0] else None


def pc_packages(control, width, height):
    """The old PC packages under one finger (PHONE-HUD-PLAN.md, design P3).  A second humvee beside the first, both
    on the screen (critic gap 15): the vehicles' type key held takes every vehicle of ours; the strip's first chip
    tapped twice takes every one of its type on the map; ADD tapped arms the Shift latch, again inside 400 ms locks
    it, again lets it go, and armed it drops after the next tap on the map.  CAM pushed up zooms in, pushed aside
    turns the camera, and two taps put both back; the height and heading come from status."""
    failures = 0
    first = humvee_at(control)
    control.spawn(0, HUMVEE, 1, first[0] + HUMVEE_OFFSET, first[1])
    time.sleep(1.5)
    humvees = len([t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE])

    before = selected(control)
    vehicles = pc_key(control, PC_VEHICLES)
    control.send(f"touch hold 0 {vehicles[0]} {vehicles[1]} {TYPE_HOLD_MS}")
    time.sleep(1.0)
    held = selected(control)
    failures += report("the vehicles key held takes every vehicle", held >= humvees and held > before,
                       f"{before} -> {held} selected, {humvees} humvees")

    chip = pc_key(control, PC_CHIP)
    shown = ""
    if chip is not None:
        tap(control, chip)
        time.sleep(0.15)
        tap(control, chip)
        time.sleep(1.0)
        status = control.send("status")
        shown = status.get("selectedTemplate", "")
        owned = len([t for t in control.send("objects 0")["objects"] if t["template"] == shown])
        twice = status["selected"]
    else:
        owned = twice = -1
    failures += report("the first chip tapped twice takes its type on the map", chip is not None and 0 < twice == owned,
                       f"{twice} selected of {owned} {shown}")

    add = pc_key(control, PC_ADD)
    latches = []
    for _ in range(3):
        if add is not None:
            tap(control, add)
        time.sleep(0.25)
        latches.append(control.send("status")["shiftLatch"])
    if add is not None:
        tap(control, add)
    time.sleep(0.6)
    armed = control.send("status")["shiftLatch"]
    tap(control, (width // 4, height // 4))
    time.sleep(0.6)
    dropped = control.send("status")["shiftLatch"]
    failures += report("ADD arms, locks and lets go, armed it drops after one tap",
                       add is not None and latches == [1, 2, 0] and armed == 1 and dropped == 0,
                       f"taps {latches}, armed {armed}, after a tap on the map {dropped}")

    cam = pc_key(control, PC_CAM)
    start = control.send("status")
    failures += cam_push(control, cam, (0, -cam[1]) if cam else None, "height", lambda a, b: b < a - CAM_ZOOM_UNITS,
                         "CAM pushed up zooms in")
    failures += cam_push(control, cam, (CAM_PUSH_PX, 0) if cam else None, "heading",
                         lambda a, b: abs(b - a) > CAM_TURN_DEGREES, "CAM pushed aside turns")
    if cam is not None:
        tap(control, cam)
        time.sleep(0.15)
        tap(control, cam)
    time.sleep(1.0)
    reset = control.send("status")
    failures += report("CAM tapped twice puts the height and the turn back",
                       cam is not None and abs(reset["height"] - start["height"]) < CAM_BACK_UNITS
                       and abs(reset["heading"] - start["heading"]) < CAM_BACK_DEGREES,
                       f"height {start['height']} -> {reset['height']}, heading {start['heading']} -> {reset['heading']}")
    return failures


def cam_push(control, cam, push, field, moved, name):
    """CAM held and pushed by `push` pixels for CAM_HOLD_SECONDS; whether status's `field` moved as `moved` says."""
    if cam is None:
        return report(name, False, "no CAM key")
    before = control.send("status")[field]
    control.send(f"touch down 0 {cam[0]} {cam[1]}")
    for step in range(1, PAN_STEPS + 1):
        control.send(f"touch move 0 {cam[0] + push[0] * step // PAN_STEPS} {cam[1] + push[1] * step // PAN_STEPS}")
        time.sleep(0.03)
    time.sleep(CAM_HOLD_SECONDS)
    control.send("touch up 0")
    time.sleep(0.5)
    after = control.send("status")[field]
    return report(name, moved(before, after), f"{field} {before} -> {after}")


def order_keys(control):
    """FORCE's and ROUTE's [x0, y0, x1, y1, shown, on] from status: the PC layout's keys, and on either layout the
    mode each puts on (force fire armed, waypoint mode)."""
    return control.send("status").get("orderKeys") or [[0, 0, 0, 0, 0, 0], [0, 0, 0, 0, 0, 0]]


KEY_NAMES = ("main", "select", "move", "produce", "context", "powers", "build", "stop", "rally", "stick", "team",
             "alert", "idle")		# TouchControls' Control order, as status's "keys" lists them


def layout_keys(control):
    """Every round key's centre where the game stands it on this screen, by name, from status: the layout moves
    with the screen's shape (İNŞA's slot on a 16:9 screen), so no drill keeps its own copy."""
    keys = control.send("status").get("keys") or []
    if len(keys) != len(KEY_NAMES):
        raise SystemExit(f"status lists {len(keys)} keys, {len(KEY_NAMES)} expected: an exe without the keys field")
    return {name: (spot[0], spot[1]) for name, spot in zip(KEY_NAMES, keys)}


def key_middle(rect):
    return (rect[0] + rect[2]) // 2, (rect[1] + rect[3]) // 2


def command_center(control):
    return next((t for t in control.send("objects 0")["objects"] if "CommandCenter" in t["template"]), None)


def unit_by_id(control, unit_id):
    return next((t for t in control.send("objects 0")["objects"] if t["id"] == unit_id), None)


class Trail:
    """The unit's positions, read between the drill's presses and every ROUTE_POLL seconds of its waits (a humvee
    reaches a point in about a second, and the port takes one connection)."""

    def __init__(self, control, unit_id):
        self.control, self.unit_id, self.points, self.moving = control, unit_id, [], True

    def sample(self):
        unit = unit_by_id(self.control, self.unit_id)
        if unit is not None:
            self.points.append((unit["x"], unit["y"]))
            self.moving = bool(unit.get("moving"))

    def wait(self, seconds):
        end = time.time() + seconds
        while time.time() < end:
            self.sample()
            time.sleep(min(ROUTE_POLL, max(0.0, end - time.time())))

    def follows(self, first, second):
        """Wait up to ROUTE_SECONDS for the unit to stand at `second`; how near it came to `first` on the way, and
        how far from `second` it ended."""
        deadline = time.time() + ROUTE_SECONDS
        while time.time() < deadline:
            self.wait(ROUTE_POLL)
            if self.points and distance(self.points[-1], second) < ROUTE_NEAR and not self.moving:
                break
        if not self.points or first is None or second is None:
            return float("inf"), float("inf")
        return min(distance(p, first) for p in self.points), distance(self.points[-1], second)


def off_the_line(start, end, point):
    """How far `point` lies from the straight line start to end, in world units."""
    dx, dy = end[0] - start[0], end[1] - start[1]
    length = max(1e-6, (dx * dx + dy * dy) ** 0.5)
    return abs(dx * (point[1] - start[1]) - dy * (point[0] - start[0])) / length


def went_by_route(start, first, second, near_first, end_off):
    """The unit went through `first` on its way to `second`: it came near the first point, far nearer than the
    straight drive to the second would have taken it (a queued step ends inside its arrival's reach, not on the
    point), and it ended at the second."""
    return (near_first < ROUTE_NEAR and near_first + ROUTE_MARGIN < off_the_line(start, second, first)
            and end_off < ROUTE_NEAR)


def pc_force_and_route(control, width, height):
    """The PC layout's FORCE and ROUTE over the radar's tower, one finger: both show with the humvee selected.  FORCE
    tapped arms force fire, and a tap on our own command center in the screen's middle sets the humvee on it, which
    only force fire does, the arm spent; then ROUTE tapped on, two taps on the map lay two points and the humvee
    drives through the first to the second, where without the route the second tap would have replaced the first;
    ROUTE tapped again puts it off."""
    failures = 0
    humvee = max((t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE), key=lambda t: t["id"])
    keys = order_keys(control)
    failures += report("PC FORCE and ROUTE show for a selected humvee", keys[0][4] == 1 and keys[1][4] == 1, f"{keys}")
    # the quit menu over the match: both keys go (shown is the test a tap on them passes too), and come back after
    control.send("key KEY_ESC")
    time.sleep(1.0)
    menu = order_keys(control)
    control.send("key KEY_ESC")
    time.sleep(1.0)
    back = order_keys(control)
    failures += report("PC FORCE and ROUTE stand aside for the quit menu",
                       menu[0][4] == 0 and menu[1][4] == 0 and back[0][4] == 1 and back[1][4] == 1,
                       f"menu up {menu}, closed {back}")
    center = command_center(control)
    force = key_middle(keys[0])
    control.send(f"touch hold 0 {force[0]} {force[1]} {TAP_MS}")
    time.sleep(0.5)
    armed = order_keys(control)[0][5]
    control.send(f"touch hold 0 {width // 2} {height // 2} {TAP_MS}")
    time.sleep(1.5)
    victim = (unit_by_id(control, humvee["id"]) or {}).get("victim", 0)
    spent = order_keys(control)[0][5]
    # a plain tap on open ground beside it calls the fire off, as a player would (not on the humvee itself, which
    # would only pick it, and not the port's stop, which changes the logic's selected group under the client)
    control.send(f"touch hold 0 {width * 5 // 16} {height // 5} {TAP_MS}")
    time.sleep(2.0)
    failures += report("PC FORCE then a tap fires on our own command center",
                       center is not None and armed == 1 and victim == center["id"] and spent == 0,
                       f"armed {armed}, victim {victim} (the command center {center and center['id']}), after {spent}")

    route = key_middle(keys[1])
    control.send(f"touch hold 0 {route[0]} {route[1]} {TAP_MS}")
    time.sleep(0.5)
    on = order_keys(control)[1][5]
    start = (unit_by_id(control, humvee["id"]) or humvee)
    start = (start["x"], start["y"])
    # the humvee stands where the plain tap sent it: straight up from it, then far right of it
    first_px, second_px = (width * 5 // 16, height // 12), (width * 9 // 16, height // 5)
    first, second = ground(control, *first_px), ground(control, *second_px)
    # watched from the first tap: a humvee reaches the first point in about a second.  The second tap past the
    # double click's time, so it is a tap of its own
    trail = Trail(control, humvee["id"])
    control.send(f"touch hold 0 {first_px[0]} {first_px[1]} {TAP_MS}")
    trail.wait(0.6)
    control.send(f"touch hold 0 {second_px[0]} {second_px[1]} {TAP_MS}")
    near_first, end_off = trail.follows(first, second)
    control.send(f"touch hold 0 {route[0]} {route[1]} {TAP_MS}")
    time.sleep(0.5)
    off = order_keys(control)[1][5]
    if first is None or second is None:
        return failures + report("PC ROUTE lays a path", False, f"no ground under {first_px} or {second_px}")
    return failures + report("PC ROUTE lays a path, the humvee through both points",
                             on == 1 and off == 0 and went_by_route(start, first, second, near_first, end_off),
                             f"on {on}, off {off}, came {near_first:.0f} from the first point "
                             f"({off_the_line(start, second, first):.0f} off the straight line), ended {end_off:.0f} from the second; "
                             f"{start} -> {first} -> {second}")


def context_force_and_route(control, stick, context_key, stop_key, main_key, alert_key, dp, width, height):
    """CONTEXT's FORCE and ROUTE, two thumbs.  With the humvee alone selected and our own command center under the
    crosshair, CONTEXT held ends its fan in FORCE, and lifting there sets the humvee on the command center, which
    only force fire does; STOP calls it off.  Then the stick takes the crosshair onto bare ground, where CONTEXT
    stays dim but its fan holds FORCE and ROUTE: ROUTE on, MAIN pressed, the stick on, MAIN again, ROUTE off, and the
    humvee drives through the first point to the second.  ALERT held takes the camera home after."""
    failures = 0
    middle = (width // 2, height // 2)
    control.send("select all")
    time.sleep(0.5)
    humvee = max((t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE), key=lambda t: t["id"])
    center = command_center(control)

    def lift_on_last(key):
        control.send(f"touch down 1 {key[0]} {key[1]}")
        time.sleep(IDLE_FAN_OPEN_SECONDS)
        items = control.send("status").get("fan", [])
        if items:
            slide(control, key, items[-1])
            time.sleep(FAN_REST_SECONDS)
        control.send("touch up 1")
        time.sleep(0.5)
        return len(items)

    items = lift_on_last(context_key)
    time.sleep(1.0)
    victim = (unit_by_id(control, humvee["id"]) or {}).get("victim", 0)
    tap(control, stop_key)
    time.sleep(0.5)
    failures += report("CONTEXT's FORCE fires on our own command center",
                       center is not None and victim == center["id"],
                       f"fan {items} items, victim {victim} (the command center {center and center['id']}), "
                       f"{selected(control)} selected")

    # onto bare ground: a full push left at a time until nothing stands exactly under the crosshair
    for _ in range(PANS_MOST):
        stick_pan(control, stick, (-round(50 * dp), 0), FOCUS_PAN_SECONDS)
        time.sleep(0.3)
        status = control.send("status")
        if not status.get("pick") and not status.get("aim") and ground(control, *middle):
            break
    status = control.send("status")
    start = unit_by_id(control, humvee["id"])
    start = (start["x"], start["y"]) if start else (0, 0)
    route_items = lift_on_last(context_key)
    on = order_keys(control)[1][5]
    first = ground(control, *middle)
    trail = Trail(control, humvee["id"])
    tap(control, main_key)
    trail.wait(0.4)
    stick_pan(control, stick, (0, -round(50 * dp)), FOCUS_REACH_SECONDS)
    second = ground(control, *middle)
    tap(control, main_key)
    near_first, end_off = trail.follows(first, second)
    # off the humvee, which now stands under the crosshair, onto ground again for ROUTE's second lift
    stick_pan(control, stick, (0, -round(50 * dp)), FOCUS_REACH_SECONDS)
    lift_on_last(context_key)
    off = order_keys(control)[1][5]
    if first is None or second is None:
        failures += report("CONTEXT's ROUTE lays a path", False, "no ground under the crosshair")
    else:
        failures += report("CONTEXT's ROUTE lays a path, MAIN's points one after the other",
                           not status.get("context") and route_items == 2 and on == 1 and off == 0
                           and went_by_route(start, first, second, near_first, end_off),
                           f"CONTEXT lit {status.get('context')}, fan {route_items} items, on {on}, off {off}, came "
                           f"{near_first:.0f} from the first point ({off_the_line(start, second, first):.0f} off the "
                           f"straight line), ended {end_off:.0f} from the second")
    control.send(f"touch hold 0 {alert_key[0]} {alert_key[1]} {ALERT_HOLD_MS}")
    time.sleep(ALERT_HOLD_MS / 1000 + 1.0)
    return failures


def line_of(control, building_id):
    """The building's queue as `objects 0` names it, and the money."""
    owned = control.send("objects 0")
    building = next((thing for thing in owned["objects"] if thing["id"] == building_id), None)
    return (building["queue"] if building else []), owned["money"]


def queue_cells(control, holding=True):
    """The tray's queue cells that show (and with `holding` hold an entry), by number: [(number, (x, y, w, h))],
    the rect the cameo's window has, which is smaller than its 48 dp key."""
    cells = []
    for window in control.send("uitree").get("windows", []):
        name = window.get("n", "")
        at = name.rfind("ButtonQueue")
        if at < 0 or (holding and not window.get("e")) or not name[at + len("ButtonQueue"):].isdigit():
            continue
        cells.append((int(name[at + len("ButtonQueue"):]), tuple(window["r"])))
    return sorted(cells)


def tray_tail_cancels(control, spot):
    """A barracks put down under `spot` and tapped, Capture Building, the tray's cell count of Rangers, a Missile
    Defender and Flash-Bang Grenades queued in it, three past the tray.  Its last cell stands for the tail: three taps on it take
    back the upgrade (a cancel of research), the Missile Defender and a Ranger, each time the tail's last entry and
    the next one standing there after, until the queue fits the tray and every entry has a cell of its own.  The
    first tap lands in the key's margin above the cameo, which is the key's and not the world's: that tap used to
    fall through and deselect the barracks."""
    name = "one finger drains the queue's hidden tail"
    ground = control.send(f"ground {spot[0]} {spot[1]}").get("ground")
    if not ground:
        return report(name, False, f"no ground under {spot}")
    spawned = control.spawn(0, TRAY_BARRACKS, 1, ground[0], ground[1])
    time.sleep(1.5)
    control.send(f"touch hold 0 {spot[0]} {spot[1]} {TAP_MS}")
    time.sleep(1.0)
    picked = control.send("status").get("selectedTemplate")
    barracks = next((thing for thing in control.send("objects 0")["objects"] if thing["template"] == TRAY_BARRACKS), None)
    if picked != TRAY_BARRACKS or barracks is None:
        return report(name, False, f"the tap selected {picked!r}, not the barracks ({str(spawned)[:120]})")
    # a long research at the head holds the line, so no Ranger walks out between the taps
    head = control.send(f"cmd 0 upgrade {barracks['id']} {TRAY_HEAD_UPGRADE}")
    time.sleep(0.5)
    tray = len(queue_cells(control, holding=False))		# an empty queue's tray is hidden, so counted now
    control.send(f"produce 0 {barracks['id']} {GARRISON_RIDER} {tray}")
    control.send(f"produce 0 {barracks['id']} {TRAY_LAST} 1")
    upgrade = control.send(f"cmd 0 upgrade {barracks['id']} {TRAY_UPGRADE}")
    time.sleep(1.0)
    expected = [TRAY_UPGRADE, TRAY_LAST, GARRISON_RIDER]
    steps = []
    passed = tray > 0
    for tap, took in enumerate(expected):
        cells = queue_cells(control)
        before, _ = line_of(control, barracks["id"])
        if not cells or len(before) <= tray or before[-1] != took:
            steps.append(f"tap {tap + 1}: {len(cells)} cells of {tray} for {before} ({str(head)[:80]}, {str(upgrade)[:80]})")
            passed = False
            break
        if SHOTS and tap == 0:
            control.send("screenshot")		# the tail cell's "+N" badge on the upgrade's cameo
            time.sleep(0.5)
        x, y, w, h = cells[-1][1]
        at =(x + w // 2, y - 3) if tap == 0 else (x + w // 2, y + h // 2)
        control.send(f"touch hold 0 {at[0]} {at[1]} {TAP_MS}")
        time.sleep(1.0)
        after, _ = line_of(control, barracks["id"])
        # the head may have finished on its own between the reads; the tail is what the tap owes
        ok = after in (before[:-1], before[1:-1])
        passed = passed and ok
        steps.append(f"{len(before)}->{len(after)} took {before[-1]}{'' if ok else ' FAILED'}")
    after, _ = line_of(control, barracks["id"])
    shown = queue_cells(control)
    picked = control.send("status").get("selectedTemplate")
    fits = len(after) <= tray and len(shown) == len(after)
    return report(name, passed and fits and picked == TRAY_BARRACKS,
                  f"{tray} cells, {', '.join(steps)}, then {len(after)} entries on {len(shown)} cells, {picked} still selected")


def slide(control, start, goal):
    """Thumb 1, already down at `start`, slid onto `goal` in FLICK_STEPS moves."""
    for step in range(1, FLICK_STEPS + 1):
        control.send(f"touch move 1 {start[0] + (goal[0] - start[0]) * step // FLICK_STEPS} "
                     f"{start[1] + (goal[1] - start[1]) * step // FLICK_STEPS}")
        time.sleep(FLICK_SECONDS / FLICK_STEPS)


def units_fan_cancels(control, produce_key):
    """Two more dozers queued in the selected command center, three in its line.  UNITS held opens its fan, whose
    last item is CANCEL; the thumb goes out onto it and on to CANCEL's first item, the line's last dozer, and lets
    go there.  The line is one shorter and the dozer's price is back: a dozer finishing on its own would shorten
    the line too, but would pay nothing."""
    name = "right thumb UNITS CANCEL takes the last entry back"
    center = next((thing for thing in control.send("objects 0")["objects"] if "CommandCenter" in thing["template"]), None)
    if center is None:
        return report(name, False, "no command center")
    control.send(f"produce 0 {center['id']} {QUEUE_UNIT} 2")
    time.sleep(1.0)
    before, money_before = line_of(control, center["id"])
    control.send(f"touch down 1 {produce_key[0]} {produce_key[1]}")
    time.sleep(IDLE_FAN_OPEN_SECONDS)
    first = control.send("status").get("fan", [])
    second = []
    if first:
        slide(control, produce_key, first[-1])
        time.sleep(FAN_REST_SECONDS)
        second = control.send("status").get("fanTwo", [])
        if second:
            slide(control, first[-1], second[0])
            time.sleep(FAN_REST_SECONDS)
    control.send("touch up 1")
    time.sleep(1.0)
    after, money_after = line_of(control, center["id"])
    return report(name, len(before) >= 2 and len(after) == len(before) - 1 and money_after > money_before,
                  f"fan {len(first)} items, CANCEL {len(second)}, line {len(before)} -> {len(after)}, "
                  f"money {money_before} -> {money_after}")


def every_entry(control):
    """Every entry in every line of slot 0, and the money."""
    owned = control.send("objects 0")
    return [entry for thing in owned["objects"] for entry in thing.get("queue", [])], owned["money"]


def units_fan_taps_cancel(control, produce_key, look):
    """A barracks far off researches Flash-Bang Grenades beside the command center's dozers.  UNITS held, the thumb
    out onto CANCEL and lifted there: CANCEL's ring stays up.  Then taps on its first item, one after another,
    each taking an entry back with the fan still up, until no line holds anything; the upgrade goes with the
    rest, its price back.  The barracks is sold after."""
    name = "right thumb taps in CANCEL's ring take every entry back, the upgrade too"
    barracks = None
    # spawn refuses a structure where a player could not build one: round the base until one stands
    for x, y in ((-350, -350), (350, -350), (-350, 350), (350, 350), (0, -450), (-450, 0), (450, 0), (0, 450)):
        control.spawn(0, TRAY_BARRACKS, 1, look[0] + x, look[1] + y)
        time.sleep(0.5)
        barracks = next((thing for thing in control.send("objects 0")["objects"] if thing["template"] == TRAY_BARRACKS), None)
        if barracks is not None:
            break
    if barracks is None:
        return report(name, False, f"no ground for a barracks round {look}")
    researching = control.send(f"cmd 0 upgrade {barracks['id']} {TRAY_UPGRADE}")
    time.sleep(1.0)
    before, money_before = every_entry(control)
    control.send(f"touch down 1 {produce_key[0]} {produce_key[1]}")
    time.sleep(IDLE_FAN_OPEN_SECONDS)
    first = control.send("status").get("fan", [])
    if first:
        slide(control, produce_key, first[-1])
        time.sleep(FAN_REST_SECONDS)
    control.send("touch up 1")
    time.sleep(0.5)
    if SHOTS:
        control.send("screenshot")		# CANCEL open on its own, its ring of entries
        time.sleep(0.5)
    taps, stayed = [], True
    for _ in range(len(before) + 2):
        ring = control.send("status").get("fanTwo", [])
        if not ring:
            break
        held, _ = every_entry(control)
        control.send(f"touch hold 1 {ring[0][0]} {ring[0][1]} {TAP_MS}")
        time.sleep(0.8)
        left, _ = every_entry(control)
        status = control.send("status")
        taps.append(f"{len(held)}->{len(left)}")
        # the fan stays up after every cancel but the last, which empties CANCEL itself
        if (left and not status.get("fan")) or len(left) >= len(held):
            stayed = False
    after, money_after = every_entry(control)
    if control.send("status").get("fan"):
        control.send(f"touch hold 1 {produce_key[0]} {produce_key[1]} {TAP_MS}")		# its own key closes it
    control.send(f"cmd 0 sell {barracks['id']}")
    time.sleep(0.5)
    return report(name, TRAY_UPGRADE in before and not after and len(taps) >= 2 and stayed and money_after > money_before,
                  f"{len(first)} first items, {before} -> {after}, taps {' '.join(taps)}, each took one with the fan up: {stayed}, "
                  f"money {money_before} -> {money_after} ({str(researching)[:80]})")


def two_thumbs(control, width, height):
    failures = 0
    dp = min(height / DP_PER_HEIGHT, width / DP_PER_WIDTH)
    if dp_cap > 0:
        dp = min(dp, dp_cap)
    keys = layout_keys(control)
    stick, select_key, move_key, produce_key = keys["stick"], keys["select"], keys["move"], keys["produce"]
    stop_key, build_key, main_key, context_key = keys["stop"], keys["build"], keys["main"], keys["context"]
    alert_key, idle_key = keys["alert"], keys["idle"]

    # first, while the match's dozer still stands idle (the UNITS and BUILD steps below give it work)
    failures += idle_then_home(control, stick, idle_key, alert_key, dp)

    look = control.send("status")["camera"]
    control.spawn(0, HUMVEE, 1, look[0] - HUMVEE_OFFSET, look[1] + HUMVEE_OFFSET)
    time.sleep(1.5)
    # the command center still under the crosshair; the camera comes home after
    failures += context_force_and_route(control, stick, context_key, stop_key, main_key, alert_key, dp, width, height)
    control.send(f"touch hold 1 {select_key[0]} {select_key[1]} {TAP_MS}")
    time.sleep(1.0)
    failures += report("right thumb SELECT takes the crosshair's", selected(control) >= 1, f"{selected(control)} selected")

    # STOP never sells: not with the command center selected, nor after UNITS selected every factory beside it
    for name, before in (("STOP never sells the selected building", None), ("STOP never sells after UNITS", produce_key)):
        if before:
            control.send(f"touch hold 1 {before[0]} {before[1]} {TAP_MS}")
            time.sleep(0.5)
        money_before = control.send("objects 0")["money"]
        control.send(f"touch hold 1 {stop_key[0]} {stop_key[1]} {TAP_MS}")
        time.sleep(1.0)
        owned = control.send("objects 0")
        centers = [thing["template"] for thing in owned["objects"] if "CommandCenter" in thing["template"]]
        # a sale pays out only at its end, but marks the building unselectable at once, so the selection tells first
        still = selected(control)
        failures += report(name, bool(centers) and owned["money"] <= money_before and still >= 1,
                           f"money {money_before} -> {owned['money']}, {centers}, {still} still selected")

    # the command center is selected: UNITS opens its wheel, one glide out onto its one unit and a lift queues it
    # (the wheel's item stands in its slot, not toward the crosshair as the round fan's did)
    money_before = control.send("objects 0")["money"]
    fan_glide(control, produce_key, (0, 0))
    time.sleep(1.0)
    money_after = control.send("objects 0")["money"]
    failures += report("right thumb UNITS flick queues a unit", money_after < money_before, f"money {money_before} -> {money_after}")
    failures += units_fan_cancels(control, produce_key)
    failures += units_fan_taps_cancel(control, produce_key, look)
    control.send("select all")

    start = humvee_at(control)
    camera_before = control.send("status")["camera"]
    control.send(f"touch down 0 {stick[0]} {stick[1]}")
    control.send(f"touch move 0 {stick[0] + round(50 * dp)} {stick[1]}")
    time.sleep(STICK_SECONDS)
    camera_held = control.send("status")["camera"]
    failures += report("left thumb's stick pans", apart(camera_before, camera_held) > MOVED_UNITS,
                       f"{camera_before} -> {camera_held}")
    control.send(f"touch hold 1 {move_key[0]} {move_key[1]} {TAP_MS}")
    time.sleep(1.0)
    control.send("touch up 0")
    time.sleep(MOVE_SECONDS)
    end = humvee_at(control)
    failures += report("right thumb MOVE while the left holds", apart(start, end) > MOVED_UNITS, f"{start} -> {end}")

    # the stick's curve: a small push aims, panning far less than the big push above did in the same time
    fine_before = control.send("status")["camera"]
    control.send(f"touch down 0 {stick[0]} {stick[1]}")
    control.send(f"touch move 0 {stick[0] - round(FINE_PUSH_DP * dp)} {stick[1]}")
    time.sleep(STICK_SECONDS)
    fine_after = control.send("status")["camera"]
    control.send("touch up 0")
    fine, full = apart(fine_before, fine_after), apart(camera_before, camera_held)
    failures += report("a small stick push pans slowly", fine < full * FINE_PAN_SHARE,
                       f"{fine:.0f} against {full:.0f} for the {FINE_PUSH_DP} and 50 dp pushes")

    # the crosshair onto open ground clear of the humvee, then BUILD's fan out to a structure and PLACE lays it there
    control.send(f"touch down 0 {stick[0]} {stick[1]}")
    control.send(f"touch move 0 {stick[0]} {stick[1] - round(50 * dp)}")
    time.sleep(STICK_SECONDS)
    control.send("touch up 0")
    money_before = control.send("objects 0")["money"]
    priced = []
    fan_glide(control, build_key, BUILD_PICKS, before_up=lambda lit: priced.append(fan_price(control, lit, dp, money_before)))
    failures += report(*priced[0])
    time.sleep(0.5)
    # with the ghost up the arc is BUILD, CANCEL and PLACE only: MOVE's spot neither orders nor drops the ghost
    parked = humvee_at(control)
    control.send(f"touch hold 1 {move_key[0]} {move_key[1]} {TAP_MS}")
    time.sleep(2.0)
    stayed = humvee_at(control)
    failures += report("MOVE is dead while placing", apart(parked, stayed) <= MOVED_UNITS, f"{parked} -> {stayed}")
    control.send(f"touch hold 1 {main_key[0]} {main_key[1]} {TAP_MS}")
    time.sleep(1.5)
    owned = control.send("objects 0")
    rising = [thing["template"] for thing in owned["objects"] if thing.get("underConstruction")]
    failures += report("right thumb BUILD flick and PLACE lay a structure", bool(rising),
                       f"money {money_before} -> {owned['money']}, rising {rising}")

    failures += select_taps_and_sweep(control, stick, select_key, dp)
    failures += chip_takes_the_type(control, stick, width, dp)
    failures += main_focus_fires(control, stick, select_key, main_key, dp)
    # clear of that fight, onto fresh ground for the buildings
    stick_pan(control, stick, (0, round(50 * dp)), STICK_SECONDS)
    basis = pan_basis(control, stick, dp)
    keys = (select_key, move_key, main_key)
    failures += main_takes_building(control, stick, keys, dp, basis, "MAIN on a civilian building garrisons it",
                                    GARRISON_RIDER, GARRISON_BUILDING, "civilian", GARRISON_PLATE)
    failures += main_takes_building(control, stick, keys, dp, basis, "MAIN on an enemy building captures it",
                                    CAPTURER, CAPTURE_BUILDING, str(ENEMY_SLOT), CAPTURE_PLATE)
    failures += alert_goes_to_the_fight(control, alert_key)
    failures += idle_fan_picks(control, idle_key)
    failures += context_snaps(control, stick, select_key, context_key, alert_key, dp, width, height)
    failures += points_key(control, width, height)
    failures += stick_opens_big_map(control, width, height)
    # every nameplate the run drew, in every state it passed through (CANCEL while placing, CONTEXT's ATTACK,
    # ENTER and TAKE, the language's long words), stood within its key's width.  The words are fitted to the key
    # before the plate is measured, so this proves the fitting's measure agrees with the plate's; an exe without
    # the field fails rather than passing on nothing
    # A side's own Android keys are glyph only (the look the owner picked), so a run on a side's art draws no plate:
    # INT_MIN, which passes as "none drawn"; a run on the shared art still has to have measured some
    over = control.send("status").get("plateOver")
    failures += report("no nameplate wider than its key", over is not None and over <= 0,
                       ("no plate drawn: the side's keys are glyph only" if over == -(2 ** 31) else f"widest {over} px past its key")
                       if over is not None else "status has no plateOver")
    return failures


def meets(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def fan_price(control, lit_at, dp, purse):
    """With the thumb resting on BUILD's Cold Fusion Reactor: the lit item's price stands on its tag beside it, red
    exactly when it costs more than `purse` (nothing is on its way to a site here), no title plate at the top, and
    the tag clear of the money's plate.  A build whose tag is kept off (FALLBACK) draws the title plate instead,
    which has to stand right of the money and clear of it.  A (name, passed, detail) for report."""
    if SHOTS:
        control.send("screenshot")		# the lit item's tag, name and price, beside the item and the money clear
        time.sleep(0.5)
    status = control.send("status")
    tag, title, money = status.get("litTag"), status.get("title"), status.get("money")
    short, cost = status.get("litShort"), status.get("litCost", 0)
    if tag is None or money is None:
        return "the lit item's price", False, "no fan up"
    if FALLBACK:
        passed = any(title) and not any(tag) and not meets(title, money) and title[0] >= money[2]
        return "the fallback title stands right of the money", passed, f"title {title}, money {money}"
    near = any(tag) and max(tag[0] - lit_at[0], lit_at[0] - tag[2], tag[1] - lit_at[1], lit_at[1] - tag[3]) <= 60 * dp
    passed = near and not any(title) and not meets(tag, money) and cost > 0 and short == (cost > purse)
    return ("the lit item's price stands by it, the money uncovered", passed,
            f"tag {tag}, title {title}, money {money}, item at {lit_at}, ${cost} {'red' if short else 'white'} on ${purse}")


def aimed_title(control, powers_key, stop_key):
    """POWERS held into its fan, the thumb onto its first power and lifted: the power is aimed, its name on the
    title plate at the top right of the money and clear of it.  STOP then puts the aim away."""
    control.send(f"touch down 1 {powers_key[0]} {powers_key[1]}")
    time.sleep(IDLE_FAN_OPEN_SECONDS)
    items = control.send("status").get("fan", [])
    if not items:
        control.send("touch up 1")
        return report("an aimed power's name stands right of the money", False, "POWERS opened no fan")
    item = items[0]
    for step in range(1, FLICK_STEPS + 1):
        control.send(f"touch move 1 {powers_key[0] + (item[0] - powers_key[0]) * step // FLICK_STEPS} "
                     f"{powers_key[1] + (item[1] - powers_key[1]) * step // FLICK_STEPS}")
        time.sleep(FLICK_SECONDS / FLICK_STEPS)
    time.sleep(FAN_REST_SECONDS)
    control.send(f"touch up 1 {item[0]} {item[1]}")
    time.sleep(0.5)
    if SHOTS:
        control.send("screenshot")		# the aimed power's name on the title plate
        time.sleep(0.5)
    status = control.send("status")
    title, money = status.get("title") or [0, 0, 0, 0], status.get("money") or [0, 0, 0, 0]
    control.send(f"touch hold 1 {stop_key[0]} {stop_key[1]} {TAP_MS}")
    time.sleep(0.5)
    return report("an aimed power's name stands right of the money", any(title) and not meets(title, money) and title[0] >= money[2],
                  f"title {title}, money {money}, power at {item}")


def fan_price_drill(control, width, height):
    """BUILD's fan rested on the Cold Fusion Reactor, then a power aimed: what fan_price and aimed_title check.  A
    game started with -startingcash 500 shows the price red; one with an A-10 strike bought (a -scenario purchase)
    has a power to aim; TOUCH_DRILL_FALLBACK=1 for a build that keeps the lit tag off and draws the title."""
    dp = min(height / DP_PER_HEIGHT, width / DP_PER_WIDTH)
    if dp_cap > 0:
        dp = min(dp, dp_cap)
    keys = layout_keys(control)
    stick, build_key, powers_key, stop_key = keys["stick"], keys["build"], keys["powers"], keys["stop"]
    stick_pan(control, stick, (0, -round(50 * dp)))
    purse = control.send("objects 0")["money"]
    priced = []
    fan_glide(control, build_key, BUILD_PICKS, before_up=lambda lit: priced.append(fan_price(control, lit, dp, purse)))
    failures = report(*priced[0])
    time.sleep(0.5)
    control.send(f"touch hold 1 {stop_key[0]} {stop_key[1]} {TAP_MS}")		# the ghost put away
    time.sleep(0.5)
    return failures + aimed_title(control, powers_key, stop_key)


def idle_fan_pick(control, idle_key, place):
    """IDLE held into its fan, the thumb slid onto item `place` where the game says it stands, then lifted.  The
    status after, or None when the fan never showed its five items."""
    control.send(f"touch down 1 {idle_key[0]} {idle_key[1]}")
    time.sleep(IDLE_FAN_OPEN_SECONDS)
    items = control.send("status").get("fan", [])
    if len(items) != len(IDLE_ITEMS):
        control.send("touch up 1")
        return None
    goal = items[place]
    for step in range(1, FLICK_STEPS + 1):
        control.send(f"touch move 1 {idle_key[0] + (goal[0] - idle_key[0]) * step // FLICK_STEPS} "
                     f"{idle_key[1] + (goal[1] - idle_key[1]) * step // FLICK_STEPS}")
        time.sleep(FLICK_SECONDS / FLICK_STEPS)
    time.sleep(FAN_REST_SECONDS)
    control.send("touch up 1")
    time.sleep(1.0)
    return control.send("status")


def idle_fan_picks(control, idle_key):
    """IDLE's fan, every kind meaning idle: INFANTRY takes one idle infantry, VEHICLES one idle vehicle, ARMY every
    idle fighting unit at once.  Two fresh Rangers stand idle by the camera; the drill's Crusaders, Paladins and
    humvees stand idle where they were left."""
    failures = 0
    look = control.send("status")["camera"]
    control.spawn(0, "AmericaInfantryRanger", 2, look[0] + 30, look[1] - 30)
    time.sleep(1.5)
    owned = control.send("objects 0")["objects"]
    infantry = {t["template"] for t in owned if "Infantry" in t["template"]}
    vehicles = {t["template"] for t in owned if t["kind"] == "unit" and "Infantry" not in t["template"]}
    units = sum(1 for t in owned if t["kind"] == "unit")
    for place, kinds in ((IDLE_ITEMS.index("infantry"), infantry), (IDLE_ITEMS.index("vehicles"), vehicles)):
        status = idle_fan_pick(control, idle_key, place)
        picked = status["selected"] if status else 0
        which = status.get("selectedTemplate", "") if status else "no fan"
        failures += report(f"left thumb IDLE fan {IDLE_ITEMS[place].upper()} takes one", picked == 1 and which in kinds,
                           f"{picked} selected ({which})")
    status = idle_fan_pick(control, idle_key, IDLE_ITEMS.index("army"))
    picked = status["selected"] if status else 0
    failures += report("left thumb IDLE fan ARMY takes the idle army", 3 <= picked <= units,
                       f"{picked} selected of {units} units, two idle Rangers and an idle vehicle at the least"
                       + ("" if status else ", no fan"))
    return failures


def distance(first, second):
    return math.hypot(first[0] - second[0], first[1] - second[1])


def camera_from(control, things):
    """How far the camera's point is from the nearest of `things`, inf with none."""
    look = control.send("status")["camera"]
    return min((distance(look, (t["x"], t["y"])) for t in things), default=float("inf"))


def idle_then_home(control, stick, idle_key, alert_key, dp):
    """IDLE tapped with the camera panned off the base selects the idle dozer and goes to it; ALERT held with the
    camera panned off again goes home to the command center, where the steps after this one want it."""
    failures = 0
    owned = control.send("objects 0")["objects"]
    dozers = [t for t in owned if t["kind"] == "builder"]
    centers = [t for t in owned if "CommandCenter" in t["template"]]
    stick_pan(control, stick, (round(50 * dp), 0), AWAY_SECONDS)
    before = camera_from(control, dozers)
    tap(control, idle_key)
    time.sleep(1.0)
    status = control.send("status")
    picked, which, after = status["selected"], status.get("selectedTemplate", ""), camera_from(control, dozers)
    failures += report("left thumb IDLE finds the dozer",
                       picked == 1 and which in {t["template"] for t in dozers} and before > JUMP_NEAR >= after,
                       f"{picked} selected ({which}) of {len(dozers)} dozers, "
                       f"the camera {before:.0f} -> {after:.0f} units from one")
    stick_pan(control, stick, (round(50 * dp), 0), AWAY_SECONDS)
    before = camera_from(control, centers)
    control.send(f"touch hold 0 {alert_key[0]} {alert_key[1]} {ALERT_HOLD_MS}")
    time.sleep(ALERT_HOLD_MS / 1000 + 1.0)
    after = camera_from(control, centers)
    failures += report("left thumb ALERT held goes home", before > JUMP_NEAR >= after,
                       f"the camera {before:.0f} -> {after:.0f} units from the command center")
    return failures


def alert_goes_to_the_fight(control, alert_key):
    """A humvee of ours ALERT_FAR toward the map's middle, an enemy one beside it; once ours is hit, a tap on ALERT
    takes the camera to it, the spacebar's job."""
    look = control.send("status")["camera"]
    world = control.send("mapinfo")
    middle = (world["x0"] + world["width"] / 2, world["y0"] + world["height"] / 2)
    towards = (middle[0] - look[0], middle[1] - look[1])
    length = max(1.0, math.hypot(*towards))
    spot = (look[0] + towards[0] * ALERT_FAR / length, look[1] + towards[1] * ALERT_FAR / length)
    known = {t["id"] for t in control.send("objects 0")["objects"]}
    spawn_beside(control, 0, HUMVEE, spot, 60)		# round the spot while it is water (1280x720)
    time.sleep(0.5)
    ours = [t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE and t["id"] not in known]
    if not ours:
        return report("left thumb ALERT jumps to the attack", False, f"no humvee stood at {spot}")
    # beside ours, round it while the spot is refused (on 1600x720 the first one fell in water and nothing fired)
    if not spawn_beside(control, ENEMY_SLOT, HUMVEE, (ours[0]["x"], ours[0]["y"]), 40):
        return report("left thumb ALERT jumps to the attack", False, f"no enemy humvee stood beside ours at {spot}")
    hit = None
    deadline = time.time() + HIT_SECONDS
    while hit is None and time.time() < deadline:
        time.sleep(0.5)
        now = [t for t in control.send("objects 0")["objects"] if t["id"] == ours[0]["id"]]
        if not now or now[0]["health"] < ours[0]["health"]:
            hit = now[0] if now else ours[0]
    if hit is None:
        return report("left thumb ALERT jumps to the attack", False, f"the humvee at {spot} was never hit")
    before = distance(control.send("status")["camera"], (hit["x"], hit["y"]))
    tap(control, alert_key)
    time.sleep(1.0)
    after = distance(control.send("status")["camera"], (hit["x"], hit["y"]))
    return report("left thumb ALERT jumps to the attack", before > JUMP_NEAR >= after,
                  f"the camera {before:.0f} -> {after:.0f} units from the humvee under fire")


def count_of(control, slot, template):
    return len([t for t in control.send(f"objects {slot}")["objects"] if t["template"] == template])


def spawn_beside(control, slot, template, spot, reach):
    """One `template` for `slot` at `spot`, else `reach` units round it an eighth of a turn at a time, then twice as
    far: the spawn guard refuses water, cliffs and the map's rim.  True once one stood."""
    had = count_of(control, slot, template)
    tries = [(0.0, 0.0)] + [(scale * reach * math.cos(turn * math.pi / 4), scale * reach * math.sin(turn * math.pi / 4))
                            for scale in (1, 2) for turn in range(8)]
    for dx, dy in tries:
        control.spawn(slot, template, 1, spot[0] + dx, spot[1] + dy)
        time.sleep(0.5)
        if count_of(control, slot, template) > had:
            return True
    return False


def middle_ground(control):
    """The ground under the screen's middle pixel, where the crosshair stands, from the game itself; the camera's
    point when the middle is off the terrain.  The camera's point can lie off the map (1600x720 near the map's rim:
    every spawn at it was refused as OFF_MAP), so a unit meant for the crosshair goes here."""
    found = ground(control, screen[0] // 2, screen[1] // 2)
    if found:
        return found[0], found[1]
    return crosshair_ground(control)


def back_onto_the_map(control, stick, dp):
    """The stick takes the crosshair MAP_MARGIN inside the map's edge when it stands nearer or past it.  SELECT's
    sweep ends past the map's foot on 1600x720 (seed 1, random map 7), where every spawn for the crosshair was refused
    as OFF_MAP; the steps after it put units under the crosshair."""
    world = control.send("mapinfo")
    # the spawn guard reads the pathfinder's cells (OFF_MAP past them), which can end short of the playable extent
    low = (world["x0"] + MAP_MARGIN, world["y0"] + MAP_MARGIN)
    high = (min(world["x0"] + world["width"], world["cols"] * world["cell"]) - MAP_MARGIN,
            min(world["y0"] + world["height"], world["rows"] * world["cell"]) - MAP_MARGIN)
    under = middle_ground(control)
    goal = (min(max(under[0], low[0]), high[0]), min(max(under[1], low[1]), high[1]))
    # pan_basis would push past the edge the camera already leans on and measure nothing there, so this steers by
    # the camera's own frame (heading 0 here: +x right, +y up the screen), a short full push at a time
    full = round(50 * dp)
    for _ in range(12):
        want = (goal[0] - under[0], goal[1] - under[1])
        if abs(want[0]) < 1 and abs(want[1]) < 1:
            break
        push = (full if want[0] >= 1 else -full if want[0] <= -1 else 0, -full if want[1] >= 1 else full if want[1] <= -1 else 0)
        stick_pan(control, stick, push, FOCUS_REACH_SECONDS)
        under = middle_ground(control)
        goal = (min(max(under[0], low[0]), high[0]), min(max(under[1], low[1]), high[1]))


def crosshair_ground(control):
    """The ground under the screen's middle, as main_focus_fires found it: FOCUS_DOWN from the camera's point."""
    look = control.send("status")["camera"]
    return look[0], look[1] + FOCUS_DOWN


def pan_basis(control, stick, dp):
    """World units a second the camera goes under a full push right and a full push up, measured here."""
    full = round(50 * dp)
    basis = []
    for push in ((full, 0), (0, -full)):
        before = control.send("status")["camera"]
        stick_pan(control, stick, push, FOCUS_REACH_SECONDS)
        after = control.send("status")["camera"]
        basis.append(((after[0] - before[0]) / FOCUS_REACH_SECONDS, (after[1] - before[1]) / FOCUS_REACH_SECONDS))
    return basis


def pan_onto(control, stick, dp, basis, goal):
    """The stick steers the crosshair onto `goal`, a push right then one up at a time, until it is ONTO_UNITS away;
    returns how far it ended."""
    full = round(50 * dp)
    (rx, ry), (ux, uy) = basis
    det = rx * uy - ry * ux
    for _ in range(8):
        here = crosshair_ground(control)
        want = (goal[0] - here[0], goal[1] - here[1])
        off = (want[0] ** 2 + want[1] ** 2) ** 0.5
        if off < ONTO_UNITS or abs(det) < 1e-6:
            return off
        right = (want[0] * uy - want[1] * ux) / det
        up = (rx * want[1] - ry * want[0]) / det
        if abs(right) > 0.01:
            stick_pan(control, stick, (full if right > 0 else -full, 0), abs(right))
        if abs(up) > 0.01:
            stick_pan(control, stick, (0, -full if up > 0 else full), abs(up))
    here = crosshair_ground(control)
    return ((goal[0] - here[0]) ** 2 + (goal[1] - here[1]) ** 2) ** 0.5


def main_takes_building(control, stick, keys, dp, basis, name, rider, building, owner, plate_words):
    """The main key with one infantry selected and a building under the crosshair gives the selection's right click
    on it: a Ranger rides into a civilian building, a Black Lotus captures an enemy's.  Either way the building
    ends up ours, which `objects 0` shows.  Before the press CONTEXT's plate says the state's short word, one of
    `plate_words` (English and Turkish)."""
    select_key, move_key, main_key = keys
    aim = crosshair_ground(control)
    seat = -1 if owner == "civilian" else int(owner)
    known = {t["id"] for t in control.send(f"objects {seat}")["objects"]}
    placed = []
    # spawn refuses a structure where a player could not build one, so try outward from the crosshair until one stands
    for ring in range(0, BUILDING_SEARCH, SPOT_STEP):
        for turn in range(max(1, ring * 6 // SPOT_STEP)):
            angle = 2 * math.pi * turn / max(1, ring * 6 // SPOT_STEP)
            spot = {"x": aim[0] + ring * math.cos(angle), "y": aim[1] + ring * math.sin(angle)}
            control.send(f"spawn {owner} {building} 1 {spot['x']:.0f} {spot['y']:.0f}")
            time.sleep(0.2)
            # near the spot: the enemy's AI may finish a building of the same name anywhere meanwhile
            placed = [t for t in control.send(f"objects {seat}")["objects"] if t["template"] == building
                      and t["id"] not in known and apart((spot["x"], spot["y"]), (t["x"], t["y"])) < 40]
            if placed:
                break
        if placed:
            break
    if not placed:
        return report(name, False, f"no ground for a {building} within {BUILDING_SEARCH} of {aim}")
    spot = {"x": placed[0]["x"], "y": placed[0]["y"]}
    # the infantry beside it, inside sight so the building is seen and drawn
    walkers = []
    for x, y in ((RIDER_APART, 0), (-RIDER_APART, 0), (0, -RIDER_APART), (0, RIDER_APART)):
        control.spawn(0, rider, 1, spot["x"] + x, spot["y"] + y)
        time.sleep(0.3)
        walkers = [t for t in control.send("objects 0")["objects"] if t["template"] == rider]
        if walkers:
            break
    if not walkers:
        return report(name, False, f"no ground for a {rider} beside the {building}")
    time.sleep(1.0)
    # SELECT held over it, as a player picks: the selection then reaches the orders as a group (a script's pick
    # does not).  FOCUS_DOWN is only roughly the crosshair's ground away from where it was measured: here it put
    # the crosshair well up the screen from the unit, outside a tap's circle and at the edge of the full one.
    # So the full circle sweeps down across it, which keeps everything it passed
    pan_onto(control, stick, dp, basis, (walkers[0]["x"], walkers[0]["y"]))
    control.send(f"touch down 1 {select_key[0]} {select_key[1]}")
    time.sleep(SELECT_FULL_SECONDS)
    stick_pan(control, stick, (0, round(50 * dp)), FOCUS_REACH_SECONDS)
    control.send("touch up 1")
    time.sleep(0.5)
    picked = selected(control)
    # MOVE says where the crosshair's ground really is: the unit walks there, and the miss is the estimate's error
    # (about 70 units up the screen at the barracks, which put the crosshair on the ground behind it)
    guess = crosshair_ground(control)
    tap(control, move_key)
    time.sleep(1.0)
    for _ in range(int(WALK_SECONDS)):
        walking = [t for t in control.send("objects 0")["objects"] if t["id"] == walkers[0]["id"]]
        if not walking or not walking[0].get("moving"):
            break
        time.sleep(1.0)
    error = (walking[0]["x"] - guess[0], walking[0]["y"] - guess[1]) if walking else (0.0, 0.0)
    off = pan_onto(control, stick, dp, basis, (spot["x"] - error[0], spot["y"] - error[1]))
    time.sleep(0.3)
    if SHOTS:
        control.send("screenshot")		# the main key's face on the building: GARRISON or CAPTURE
        time.sleep(0.5)
    plate = control.send("status").get("contextPlate")
    failures = report(f"CONTEXT's plate says {'/'.join(plate_words)} on the {building}", plate in plate_words,
                      f"it says {plate!r}")
    tap(control, main_key)
    ours = False
    deadline = time.time() + TAKE_SECONDS
    while not ours and time.time() < deadline:
        time.sleep(1.0)
        ours = any(t["id"] == placed[0]["id"] for t in control.send("objects 0")["objects"])
    return failures + report(name, picked == 1 and ours,
                  f"{picked} {rider} picked, the crosshair {off:.0f} units from the {building}'s middle after a "
                  f"({error[0]:.0f},{error[1]:.0f}) correction, ours: {ours}")


def main_focus_fires(control, stick, select_key, main_key, dp):
    """The main key on an enemy under the crosshair attacks that one with the selection, where an attack move
    would take the nearest.  A humvee of ours picked by SELECT, the camera pushed a little away from it, an enemy
    humvee right beside ours, which our humvee takes on by itself, then a second at the crosshair inside our sight.
    Ours and the target stand on the ground the game finds under the screen's middle (the camera's point can lie off
    the map), and SELECT is held rather than tapped."""
    if SHOTS:
        control.send("screenshot")		# the main key's face over the civilian building the sweep ends on: ATTACK
        time.sleep(0.5)
    back_onto_the_map(control, stick, dp)
    # off that building onto open ground, so the humvee stands where it is put
    stick_pan(control, stick, (round(50 * dp), 0), FOCUS_PAN_SECONDS)
    look = control.send("status")["camera"]
    under = middle_ground(control)
    spawn_beside(control, 0, HUMVEE, under, 30)
    time.sleep(1.0)
    ours = min((t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE),
               key=lambda t: apart(under, (t["x"], t["y"])))
    control.send(f"touch down 1 {select_key[0]} {select_key[1]}")
    time.sleep(FOCUS_SELECT_SECONDS)
    control.send("touch up 1")
    time.sleep(0.5)
    picked = selected(control)
    stick_pan(control, stick, (round(50 * dp), 0), FOCUS_REACH_SECONDS)
    there = control.send("status")["camera"]
    if SHOTS:
        control.send("screenshot")		# the main key's face on open ground: ATTACK, no ring
        time.sleep(0.5)
    # the near enemy first, so our humvee has taken it on before the other comes into sight; then the crosshair's,
    # pressed soon after it is seen, before the fight draws it off (a structure would stay put, but the ground here
    # is too steep for one)
    away = (there[0] - look[0], there[1] - look[1])
    reach = max(1.0, (away[0] ** 2 + away[1] ** 2) ** 0.5)
    near = (ours["x"] + away[0] * NEAR_ENEMY / reach, ours["y"] + away[1] * NEAR_ENEMY / reach)
    spawn_beside(control, ENEMY_SLOT, HUMVEE, near, 15)
    time.sleep(FOCUS_ENGAGE_SECONDS)
    aim = middle_ground(control)
    control.spawn(ENEMY_SLOT, HUMVEE, 1, aim[0], aim[1])
    time.sleep(FOCUS_SEEN_SECONDS)
    enemies = [t for t in control.send(f"objects {ENEMY_SLOT}")["objects"] if t["template"] == HUMVEE]
    close = min(enemies, key=lambda t: apart(near, (t["x"], t["y"])))
    far = [t["id"] for t in enemies if t["id"] != close["id"] and apart(aim, (t["x"], t["y"])) < 150]
    before = next((t.get("victim", 0) for t in control.send("objects 0")["objects"] if t["id"] == ours["id"]), 0)
    if SHOTS:
        control.send("screenshot")		# the main key's face on an enemy: ATTACK and the red ring
    tap(control, main_key)
    time.sleep(1.0)
    after = next((t.get("victim", 0) for t in control.send("objects 0")["objects"] if t["id"] == ours["id"]), 0)
    passed = picked == 1 and before == close["id"] and after in far
    return report("MAIN on an enemy attacks that one", passed,
                  f"{picked} selected, {reach:.0f} units away, victim {before} -> {after} "
                  f"(the crosshair's {far}, the nearer {close['id']})")


def ground(control, x, y):
    """The world point under screen pixel (x, y), None off the terrain."""
    reply = control.send(f"ground {x} {y}")
    return reply["ground"][:2] if reply.get("ok") else None


def victims(control):
    """Each unit of ours by id, with what it is attacking (0 for nothing)."""
    return {t["id"]: t.get("victim", 0) for t in control.send("objects 0")["objects"]}


def context_snaps(control, stick, select_key, context_key, alert_key, dp, width, height):
    """CONTEXT's aim assist: an enemy SNAP_OFF_DP right of the crosshair, nothing exactly under it.  A stealthed Jarmen
    Kell there leaves CONTEXT dim and aims at nothing; a Ranger there lights it, and a tap sends the selected humvee
    at that Ranger.  The humvee is picked near home, then left out of sight and out of Kell's reach (the enemy's AI
    snipes its driver otherwise), so it can only go for the Ranger because the tap named it; a power plant of ours
    lets the spot be seen.  Run last, so Kell and the Ranger are in no later step's way."""
    failures = 0
    name = "CONTEXT stays dim over a stealthed Jarmen Kell beside the crosshair"
    middle = (width // 2, height // 2)
    control.send(f"touch hold 0 {alert_key[0]} {alert_key[1]} {ALERT_HOLD_MS}")
    time.sleep(ALERT_HOLD_MS / 1000 + 1.0)
    stick_pan(control, stick, (round(50 * dp), 0), AWAY_SECONDS)
    # spawn refuses water and cliffs, so outward from the crosshair until the humvee stands; SELECT held over it
    known = {t["id"] for t in control.send("objects 0")["objects"]}
    aim = ground(control, *middle)
    ours = []
    for ring in range(0, BUILDING_SEARCH, SPOT_STEP):
        for turn in range(max(1, ring * 6 // SPOT_STEP)):
            angle = 2 * math.pi * turn / max(1, ring * 6 // SPOT_STEP)
            control.spawn(0, HUMVEE, 1, aim[0] + ring * math.cos(angle), aim[1] + ring * math.sin(angle))
            time.sleep(0.2)
            ours = [t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE and t["id"] not in known]
            if ours:
                break
        if ours:
            break
    if not ours:
        return report(name, False, f"no ground for a humvee within {BUILDING_SEARCH} of {aim}")
    home = (ours[0]["x"], ours[0]["y"])
    time.sleep(1.0)
    control.send(f"touch down 1 {select_key[0]} {select_key[1]}")
    time.sleep(FOCUS_SELECT_SECONDS)
    control.send("touch up 1")
    time.sleep(0.5)
    picked = selected(control)
    # Kell fires on whatever of ours he reaches, and firing uncloaks him, so his spot has nothing of ours within
    # KELL_CLEAR: from home left, down, up, then right, a full push at a time until the camera finds one where he
    # stands (spawn refuses water and cliffs) or stops
    known = {t["id"] for t in control.send(f"objects {ENEMY_SLOT}")["objects"]}
    spot, nearest, full, kell = None, 0.0, round(50 * dp), []
    for push in ((-full, 0), (0, full), (0, -full), (full, 0)):
        control.send(f"touch hold 0 {alert_key[0]} {alert_key[1]} {ALERT_HOLD_MS}")
        time.sleep(ALERT_HOLD_MS / 1000 + 1.0)
        last = control.send("status")["camera"]
        for _ in range(PANS_MOST):
            stick_pan(control, stick, push, AWAY_SECONDS)
            here = control.send("status")["camera"]
            if apart(here, last) < MOVED_UNITS:
                break		# the map's edge
            last = here
            near = ground(control, middle[0] + round(SNAP_OFF_DP * dp), middle[1])
            nearest = min(distance(near, (t["x"], t["y"])) for t in control.send("objects 0")["objects"]) if near else 0.0
            if nearest < KELL_CLEAR:
                continue
            control.spawn(ENEMY_SLOT, KELL, 1, near[0], near[1])
            time.sleep(0.3)
            kell = [t["id"] for t in control.send(f"objects {ENEMY_SLOT}")["objects"]
                    if t["template"] == KELL and t["id"] not in known]
            if kell:
                spot = near
                break
        if spot:
            break
    if not spot:
        return report(name, False, f"no ground for Kell {KELL_CLEAR} units clear of everything of ours")
    # the power plant beside the spot but never over it or the crosshair, where it would be the exact pick
    site = {}
    for left in WATCH_LEFT_DP:
        aside = ground(control, middle[0] - round(left * dp), middle[1])
        if aside is None:
            continue
        site = control.send(f"buildspot 0 {WATCH_BUILDING} {aside[0]:.0f} {aside[1]:.0f} {WATCH_SLIDE}")
        if site.get("ok") and distance(spot, (site["x"], site["y"])) >= WATCH_CLEAR:
            control.spawn(0, WATCH_BUILDING, 1, site["x"], site["y"])
            break
        site = {}
    time.sleep(STEALTH_SECONDS)
    status = control.send("status")
    failures += report(name, picked >= 1 and kell and not status["context"] and status["aim"] not in kell,
                       f"{picked} selected, Kell {kell}, aim {status['aim']}, lit {status['context']}, "
                       f"power plant {bool(site)}, the humvee {distance(home, spot):.0f} units behind, the nearest of ours "
                       f"{nearest:.0f} before the plant")
    known = {t["id"] for t in control.send(f"objects {ENEMY_SLOT}")["objects"]}
    # the logic held from here: the enemy's AI sends a fresh Ranger scouting at once, off the spot in a fifth of a second
    control.send("step 1")
    control.spawn(ENEMY_SLOT, GARRISON_RIDER, 1, spot[0], spot[1])
    control.send("step 1")
    time.sleep(0.5)		# drawing passes go on while the logic is held, and the aim is found in them
    rangers = [t["id"] for t in control.send(f"objects {ENEMY_SLOT}")["objects"]
               if t["template"] == GARRISON_RIDER and t["id"] not in known]
    status = control.send("status")
    before = victims(control)
    failures += report(f"CONTEXT lights on a Ranger {SNAP_OFF_DP} dp off the crosshair",
                       rangers and status["context"] and status["aim"] == rangers[0] and status["pick"] != rangers[0],
                       f"Ranger {rangers}, aim {status['aim']} (the exact pick {status['pick']}), lit {status['context']}")
    if SHOTS:
        control.send("screenshot")		# CONTEXT's ATTACK mark on the snapped Ranger, the crosshair brighter
        time.sleep(0.5)
    tap(control, context_key)
    time.sleep(0.5)		# the order waits on the touch frame tick, then on the next logic frame
    control.send(f"step {HELD_FRAMES}")
    after = victims(control)
    control.send("step release")
    # none of ours on the Ranger before the tap, the selection on it after: out of sight, only the order could name it
    went = [unit for unit, victim in after.items() if rangers and victim == rangers[0] and before.get(unit) != victim]
    failures += report("CONTEXT's attack carries the snapped Ranger",
                       rangers and went and not any(victim in rangers for victim in before.values()),
                       f"{len(went)} of {picked} selected sent at the Ranger {rangers}")
    return failures


def stick_pan(control, stick, push, seconds=STICK_SECONDS):
    """The left thumb pushes the stick by `push` pixels for `seconds`, then lets go."""
    control.send(f"touch down 0 {stick[0]} {stick[1]}")
    control.send(f"touch move 0 {stick[0] + push[0]} {stick[1] + push[1]}")
    time.sleep(seconds)
    control.send("touch up 0")
    time.sleep(0.3)


def tap(control, key):
    control.send(f"touch hold 1 {key[0]} {key[1]} {TAP_MS}")


def local_points(control):
    return next(player for player in control.send("status")["players"] if player["slot"] == 0)["points"]


def type_console(control, text):
    """A console line typed the way a player types it: the key above Tab, the letters, Enter, the key again."""
    control.send("key KEY_TICK")
    for letter in text:
        control.send("key KEY_SPACE" if letter == " " else "key KEY_" + letter.upper())
    control.send("key KEY_ENTER")
    control.send("key KEY_TICK")


def points_key(control, width, height):
    """The points key at the top right draws its state (PHONE-HUD-PLAN.md, Android 11): no badge with no point,
    a gold badge saying 1 on the key's top right corner once the console's points cheat grants one.  Stills of both, and of the
    POWERS fan with PROMOTE's rank star in it, with TOUCH_DRILL_SHOTS=1."""
    dp = min(height / DP_PER_HEIGHT, width / DP_PER_WIDTH)
    if dp_cap > 0:
        dp = min(dp, dp_cap)
    failures = 0
    # a general starts with his first point: the Spy Drone spends it, so the key is seen with none
    if local_points(control) > 0:
        control.send(f"purchase 0 {FIRST_SCIENCE}")
        deadline = time.time() + 5.0
        while local_points(control) > 0 and time.time() < deadline:
            time.sleep(0.2)
        time.sleep(0.5)
    before = local_points(control)
    status = control.send("status")
    if SHOTS:
        control.send("screenshot")			# the points key with no point: dim stars, no badge
        time.sleep(0.5)
    failures += report("no point, no badge", before == 0 and status.get("pointsShown") == 0 and not any(status.get("pointsBadge") or [1]),
                       f"points {before}, shown {status.get('pointsShown')}, badge {status.get('pointsBadge')}")
    type_console(control, "points 1")
    deadline = time.time() + 5.0
    while local_points(control) == before and time.time() < deadline:
        time.sleep(0.2)
    time.sleep(0.5)
    after = local_points(control)
    if SHOTS:
        control.send("screenshot")			# the points key with the point: gold stars, the gold badge
        time.sleep(0.5)
    status = control.send("status")
    key, badge = status.get("pointsKey") or [0, 0, 0, 0], status.get("pointsBadge") or [0, 0, 0, 0]
    # the side's gold badge is seated on the rank key's top right corner, over its rim (review 19-2), so its middle is
    # on the key, in its right half, and the whole badge on the screen
    mid = key_middle(badge)
    inside = any(badge) and key[0] <= mid[0] <= key[2] and key[1] <= mid[1] <= key[3] and 2 * mid[0] >= key[0] + key[2] \
        and badge[0] >= 0 and badge[1] >= 0 and badge[2] <= width and badge[3] <= height
    failures += report("a point waiting draws its count on the key", after == before + 1 and status.get("pointsShown") == after and inside,
                       f"points {before} -> {after}, shown {status.get('pointsShown')}, badge {badge} in key {key}")
    if SHOTS:
        powers_key = layout_keys(control)["powers"]
        control.send(f"touch down 1 {powers_key[0]} {powers_key[1]}")
        time.sleep(IDLE_FAN_OPEN_SECONDS)
        control.send("screenshot")			# the POWERS fan, PROMOTE last with the rank star and its count
        time.sleep(0.5)
        control.send(f"touch up 1 {powers_key[0]} {powers_key[1]}")
        time.sleep(0.5)
    return failures


def stick_opens_big_map(control, width, height):
    """Two taps on the stick open the big map (PHONE-HUD-PLAN.md, Android 13): a tap on the map's middle then takes
    the camera to the world's middle, and a tap at the screen's left edge, off the map, closes it, so the stick
    pans again rather than closing it."""
    dp = min(height / DP_PER_HEIGHT, width / DP_PER_WIDTH)
    if dp_cap > 0:
        dp = min(dp, dp_cap)
    stick = layout_keys(control)["stick"]
    world = control.send("mapinfo")
    middle = (world["x0"] + world["width"] / 2, world["y0"] + world["height"] / 2)
    if distance(control.send("status")["camera"], middle) <= 2 * JUMP_NEAR:
        stick_pan(control, stick, (round(50 * dp), 0), AWAY_SECONDS)
    before = distance(control.send("status")["camera"], middle)
    for _ in range(2):
        control.send(f"touch hold 0 {stick[0]} {stick[1]} {TAP_MS}")
        time.sleep(TAP_MS / 1000 + STICK_TAP_GAP)
    control.send(f"touch hold 1 {width // 2} {height // 2} {TAP_MS}")
    time.sleep(1.0)
    after = distance(control.send("status")["camera"], middle)
    failures = report("two stick taps open the big map", before > JUMP_NEAR >= after,
                      f"the camera {before:.0f} -> {after:.0f} units from the map's middle after a tap on the big map's")
    control.send(f"touch hold 1 2 {height // 2} {TAP_MS}")
    time.sleep(0.5)
    still = control.send("status")["camera"]
    stick_pan(control, stick, (round(50 * dp), 0))
    panned = control.send("status")["camera"]
    failures += report("a tap off the big map closes it", apart(still, panned) > MOVED_UNITS,
                       f"the stick then pans {still} -> {panned}")
    return failures


def select_taps_and_sweep(control, stick, select_key, dp):
    """SELECT tapped twice takes the picked one's type on the screen, three times the map; held while the stick
    pans it keeps everything the circle passed over.  Crusaders and Paladins, so the humvee from before stays out of
    the count, on ground panned down clear of the base, between it and the new structure."""
    failures = 0
    full = round(50 * dp)
    before = control.send("status")["camera"]
    stick_pan(control, stick, (0, full))
    look = control.send("status")["camera"]
    # the world direction a push up pans, which the camera's heading turns
    upward = (before[0] - look[0], before[1] - look[1])
    reach = max(1.0, (upward[0] ** 2 + upward[1] ** 2) ** 0.5)
    upward = (upward[0] / reach, upward[1] / reach)
    # the crosshair on bare ground: the first tap picks nothing, the second takes every unit but the dozers
    tap(control, select_key)
    time.sleep(0.25)
    picked = selected(control)
    tap(control, select_key)
    time.sleep(0.5)
    army = selected(control)
    units = sum(1 for t in control.send("objects 0")["objects"] if t["kind"] == "unit")
    failures += report("SELECT on bare ground twice takes the army", picked == 0 and army == units > 0,
                       f"{picked} -> {army} selected of {units} units")
    world = control.send("mapinfo")
    middle = (world["x0"] + world["width"] / 2, world["y0"] + world["height"] / 2)
    towards = (middle[0] - look[0], middle[1] - look[1])
    length = max(1.0, (towards[0] ** 2 + towards[1] ** 2) ** 0.5)
    far = (look[0] + towards[0] * TYPE_FAR / length, look[1] + towards[1] * TYPE_FAR / length)
    for x, y in ((look[0], look[1]), (look[0] + 40, look[1]), (look[0], look[1] + 40), far):
        control.spawn(0, TYPE_UNIT, 1, x, y)
    time.sleep(1.5)
    tap(control, select_key)
    time.sleep(0.25)
    first = selected(control)
    tap(control, select_key)
    time.sleep(0.25)
    second = selected(control)
    tap(control, select_key)
    time.sleep(1.0)
    third = selected(control)
    failures += report("SELECT twice takes the type, three times the map", (first, second, third) == (1, 3, 4),
                       f"{first} -> {second} -> {third} selected")

    # the crosshair still on the three Crusaders, two Paladins SWEEP_APART up the screen from them; the camera pans
    # up past both under a held SELECT, so neither group is in the circle by the time it lets go
    for side in (-20, 20):
        control.spawn(0, SWEEP_UNIT, 1, look[0] + upward[0] * SWEEP_APART - upward[1] * side,
                      look[1] + upward[1] * SWEEP_APART + upward[0] * side)
    time.sleep(1.5)
    owned = control.send("objects 0")["objects"]
    near = [t for t in owned if t["template"] == TYPE_UNIT and apart(look, (t["x"], t["y"])) < SWEEP_APART / 2]
    paladins = [t for t in owned if t["template"] == SWEEP_UNIT]
    control.send(f"touch down 1 {select_key[0]} {select_key[1]}")
    time.sleep(SWEEP_GROW_SECONDS)
    stick_pan(control, stick, (0, -full), SWEEP_SECONDS)
    control.send("touch up 1")
    time.sleep(1.0)
    swept = selected(control)
    after = control.send("status")["camera"]
    failures += report("SELECT held sweeps what the circle passed",
                       len(near) == 3 and paladins and swept == len(near) + len(paladins),
                       f"{swept} selected of {len(near)} Crusaders and {len(paladins)} Paladins passed, "
                       f"the camera {look} -> {after}")
    return failures


def chip_takes_the_type(control, stick, width, dp):
    """The selection chip at the top right (PHONE-HUD-PLAN.md, critic gap 11): on the mixed Crusaders and Paladins
    the sweep left, a tap keeps only the portrait's type, on the screen; a second tap soon after takes it across the
    map.  The chip's middle: 36 + 4 dp safe side, the 48 dp options key and 8 dp gap, then half its 128 dp.
    One more of the type unselected under the crosshair and one far off: the first tap must take the near one and
    leave the far one, or the screen step fell back to the map (it does when nothing new of the type is on screen)."""
    chip = (round(width - 160 * dp), round(29 * dp))
    back_onto_the_map(control, stick, dp)
    before = control.send("status")
    shown = before.get("selectedTemplate", "")
    look = before["camera"]
    world = control.send("mapinfo")
    towards = (world["x0"] + world["width"] / 2 - look[0], world["y0"] + world["height"] / 2 - look[1])
    length = max(1.0, (towards[0] ** 2 + towards[1] ** 2) ** 0.5)
    # the near one beside the ground under the crosshair, further round it while that is refused.  The camera's point
    # served before and lies off the map on 1600x720 (seed 1, random map 7), where every spot round it was refused
    # as OFF_MAP.  The detail line says how many the near spawn added, so a failure shows whether it was the setup
    had = len([t for t in control.send("objects 0")["objects"] if t["template"] == shown])
    near = had
    under = middle_ground(control)
    for dx, dy in ((-60, -60), (60, -60), (-60, 60), (60, 60), (-180, 0), (180, 0), (0, 160), (0, -160), (-260, 0), (260, 0)):
        control.spawn(0, shown, 1, under[0] + dx, under[1] + dy)
        time.sleep(1.0)
        near = len([t for t in control.send("objects 0")["objects"] if t["template"] == shown])
        if near > had:
            break
    # the far one further on when a cliff refuses it (1280x720's camera puts TYPE_FAR on one)
    # and round the camera a quarter turn at a time when the way to the map's middle is blocked at every reach (on
    # 1600x720 all three refused it, so the map step had nothing more to take than the screen step)
    owned = []
    for turn in range(4):
        way = [(towards[0], towards[1]), (-towards[1], towards[0]), (-towards[0], -towards[1]), (towards[1], -towards[0])][turn]
        for reach in (TYPE_FAR, TYPE_FAR * 1.3, TYPE_FAR * 1.6):
            control.spawn(0, shown, 1, look[0] + way[0] * reach / length, look[1] + way[1] * reach / length)
            time.sleep(1.0)
            owned = [t for t in control.send("objects 0")["objects"] if t["template"] == shown]
            if len(owned) > near:
                break
        if len(owned) > near:
            break
    # the second tap inside SELECT_MATCHING_AGAIN_MS (500 ms) of the first
    tap(control, chip)
    time.sleep(0.25)
    once = control.send("status")
    tap(control, chip)
    time.sleep(1.0)
    twice = control.send("status")
    narrowed = once["selected"] < before["selected"] and once.get("selectedTemplate") == shown
    return report("the selection chip takes the portrait's type on the screen, twice the map",
                  narrowed and 0 < once["selected"] < len(owned) == twice["selected"]
                  and twice.get("selectedTemplate") == shown,
                  f"{before['selected']} mixed -> {once['selected']} -> {twice['selected']} of {len(owned)} {shown} "
                  f"({had} before the spawns, {near} after the near one)")


def fan_glide(control, key, picks, before_up=None):
    """One thumb down on `key` until its fan is up, onto first-level item picks[0] where status says it stands,
    resting there, then onto the second level's picks[1]; `before_up(lit)` with the item it rests on, then up."""
    control.send(f"touch down 1 {key[0]} {key[1]}")
    time.sleep(IDLE_FAN_OPEN_SECONDS)
    here = key
    for level, pick in zip(("fan", "fanTwo"), picks):
        items = control.send("status").get(level, [])
        if len(items) <= pick:
            break
        slide(control, here, items[pick])
        time.sleep(FAN_REST_SECONDS)
        here = tuple(items[pick])
    if before_up:
        before_up(here)
    control.send("touch up 1")


def glide(control, key, path, rest=0.0, before_up=None):
    """One thumb down on `key`, through each point of `path` in FLICK_STEPS moves, resting `rest` seconds at each
    (a unit rested on in UNITS queues one more every 250 ms), then `before_up()` if given, then up."""
    control.send(f"touch down 1 {key[0]} {key[1]}")
    here = key
    for point in path:
        for step in range(1, FLICK_STEPS + 1):
            x = here[0] + (point[0] - here[0]) * step // FLICK_STEPS
            y = here[1] + (point[1] - here[1]) * step // FLICK_STEPS
            control.send(f"touch move 1 {x} {y}")
            time.sleep(FLICK_SECONDS / FLICK_STEPS)
        time.sleep(rest)
        here = point
    if before_up:
        before_up()
    control.send("touch up 1")


DRILLS = {"one-finger": one_finger, "two-thumbs": two_thumbs, "fan-price": fan_price_drill, "points-key": points_key,
          "big-map": stick_opens_big_map}


def main(argv):
    global dp_cap, screen
    if len(argv) not in (5, 6) or argv[1] not in DRILLS:
        print(__doc__)
        return 2
    drill, port, width, height = argv[1], int(argv[2]), int(argv[3]), int(argv[4])
    screen = (width, height)
    dp_cap = float(argv[5]) if len(argv) == 6 else 0.0
    control = connect(port)
    while not control.send("status").get("inGame"):
        time.sleep(1.0)
    if dp_cap > 0:
        control.send(f"insets 0 0 0 0 {dp_cap}")
    time.sleep(SETTLE_SECONDS)
    try:
        return DRILLS[drill](control, width, height)
    finally:
        control.send("quit")


if __name__ == "__main__":
    sys.exit(main(sys.argv))
