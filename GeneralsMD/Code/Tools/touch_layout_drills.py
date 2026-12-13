"""The two phone layouts played the way each is meant to be, against a running game's -control port.

  one-finger  the PC layout (-touch pc): one finger does everything.  A tap orders the selected humvee,
              a finger held still then drawn away pans the camera, gives no order and keeps the selection.
  two-thumbs  the Android layout (-touch): two thumbs at once, as on a controller, the map never touched.
              The right thumb's SELECT takes the command center under the crosshair, STOP leaves it
              standing (alone and after a tap on UNITS), and a flick out of
              UNITS queues a dozer from it; the left thumb holds the camera stick over while
              the right thumb presses MOVE, and the humvee drives to where the crosshair went; a
              small push on the stick pans slowly enough to aim; the stick takes the crosshair onto open ground, a glide through BUILD's fan picks the Cold
              Fusion Reactor and PLACE lays it there; SELECT tapped twice takes the type, three times the map,
              and held while the stick pans it keeps everything the circle passed over; the main key on an
              enemy under the crosshair turns the selected humvee from the enemy beside it onto that one.
              TOUCH_DRILL_SHOTS=1 in the environment saves stills of the main key's face on the way.

Start the game first, for example
  generals.exe -touch pc -win -xres 1600 -yres 720 -quickstart -noshellmap -randommap 7 -autoskirmish 4
               -teams 2 -seed 1 -side 0 FactionAmerica -control 29751
then run  python touch_layout_drills.py one-finger 29751 1600 720  (or two-thumbs on a -touch game).
Each check prints PASS or FAIL; the exit code counts the failures.  The game is told to quit at the end.
"""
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
STICK_SECONDS = 1.5
FINE_PUSH_DP = 15			# of the stick's 60 dp throw
# a 15 dp push pans about 7% of a 50 dp push's distance on the curve, 18% on a straight line
FINE_PAN_SHARE = 0.1
FAN_RING_DP = 132			# RADIAL_RING: from a key's centre to its fan's items
FAN_REST_SECONDS = 0.4
# BUILD's fan as a USA dozer's stands on a 20:9 and a 16:9 screen, in dp from the key: out to BASE, on to the
# Cold Fusion Reactor, the one structure a fresh base can afford with nothing standing before it
BUILD_PATH_DP = [(20, 129), (-23, 234)]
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
# the Android layout's dp: 1/460.8 of the height, capped by 1/819.2 of the width (TouchUI)
DP_PER_HEIGHT = 460.8
DP_PER_WIDTH = 819.2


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
    spawn_selected_humvee(control)
    point = (width // 4, height // 4)		# open ground: the screen's middle is the command center

    start = humvee_at(control)
    control.send(f"touch hold 0 {point[0]} {point[1]} {TAP_MS}")
    time.sleep(MOVE_SECONDS)
    ordered = humvee_at(control)
    failures += report("tap orders", apart(start, ordered) > MOVED_UNITS, f"{start} -> {ordered}")

    camera_before = control.send("status")["camera"]
    control.send(f"touch down 0 {point[0]} {point[1]}")
    time.sleep(HOLD_SECONDS)
    for step in range(1, PAN_STEPS + 1):
        control.send(f"touch move 0 {point[0] - step * PAN_PIXELS // PAN_STEPS} {point[1]}")
        time.sleep(PAN_SECONDS / PAN_STEPS)
    control.send("touch up 0")
    time.sleep(MOVE_SECONDS)
    camera_after = control.send("status")["camera"]
    panned = humvee_at(control)
    failures += report("hold and drag pans", apart(camera_before, camera_after) > MOVED_UNITS,
                       f"{camera_before} -> {camera_after}")
    failures += report("the pan gives no order", apart(ordered, panned) <= MOVED_UNITS, f"{ordered} -> {panned}")
    failures += report("the pan keeps the selection", selected(control) >= 1, f"{selected(control)} selected")
    return failures


def two_thumbs(control, width, height):
    failures = 0
    dp = min(height / DP_PER_HEIGHT, width / DP_PER_WIDTH)
    stick = (round((36 + 8 + 60) * dp), round(height - (18 + 48 + 8 + 60) * dp))
    select_key = (round(width - 202 * dp), round(height - 62 * dp))
    move_key = (round(width - 166 * dp), round(height - 182 * dp))
    produce_key = (round(width - 166 * dp), round(height - 262 * dp))
    stop_key = (round(width - 76 * dp), round(height - 262 * dp))
    build_key = (round(width - 166 * dp), round(height - 342 * dp))
    main_key = (round(width - (36 + 12 + 54) * dp), round(height - (18 + 8 + 54) * dp))

    look = control.send("status")["camera"]
    control.spawn(0, HUMVEE, 1, look[0] - HUMVEE_OFFSET, look[1] + HUMVEE_OFFSET)
    time.sleep(1.5)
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

    # the command center is selected: UNITS opens its fan, a flick toward the crosshair picks its one unit
    crosshair = (width // 2, height // 2)
    money_before = control.send("objects 0")["money"]
    flick(control, produce_key, crosshair, FAN_RING_DP * dp)
    time.sleep(1.0)
    money_after = control.send("objects 0")["money"]
    failures += report("right thumb UNITS flick queues a unit", money_after < money_before, f"money {money_before} -> {money_after}")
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
    path = [(round(build_key[0] + x * dp), round(build_key[1] + y * dp)) for x, y in BUILD_PATH_DP]
    glide(control, build_key, path, rest=FAN_REST_SECONDS)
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
    failures += main_focus_fires(control, stick, select_key, main_key, dp)
    return failures


def main_focus_fires(control, stick, select_key, main_key, dp):
    """The main key on an enemy under the crosshair attacks that one with the selection, where an attack move
    would take the nearest.  A humvee of ours picked by SELECT, the camera pushed a little away from it, an enemy
    humvee right beside ours, which our humvee takes on by itself, then a second at the crosshair inside our sight.  The camera's point (status) lies about 70 units up the screen from the ground under the
    screen's middle here, so the target is put that far down and SELECT is held rather than tapped."""
    if SHOTS:
        control.send("screenshot")		# the main key's face over the civilian building the sweep ends on: ATTACK
        time.sleep(0.5)
    # off that building onto open ground, so the humvee stands where it is put
    stick_pan(control, stick, (round(50 * dp), 0), FOCUS_PAN_SECONDS)
    look = control.send("status")["camera"]
    control.spawn(0, HUMVEE, 1, look[0], look[1])
    time.sleep(1.5)
    ours = min((t for t in control.send("objects 0")["objects"] if t["template"] == HUMVEE),
               key=lambda t: apart(look, (t["x"], t["y"])))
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
    control.spawn(ENEMY_SLOT, HUMVEE, 1, near[0], near[1])
    time.sleep(FOCUS_ENGAGE_SECONDS)
    control.spawn(ENEMY_SLOT, HUMVEE, 1, there[0], there[1] + FOCUS_DOWN)
    time.sleep(FOCUS_SEEN_SECONDS)
    enemies = [t for t in control.send(f"objects {ENEMY_SLOT}")["objects"] if t["template"] == HUMVEE]
    close = min(enemies, key=lambda t: apart(near, (t["x"], t["y"])))
    far = [t["id"] for t in enemies if t["id"] != close["id"] and apart(there, (t["x"], t["y"])) < 150]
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


def stick_pan(control, stick, push, seconds=STICK_SECONDS):
    """The left thumb pushes the stick by `push` pixels for `seconds`, then lets go."""
    control.send(f"touch down 0 {stick[0]} {stick[1]}")
    control.send(f"touch move 0 {stick[0] + push[0]} {stick[1] + push[1]}")
    time.sleep(seconds)
    control.send("touch up 0")
    time.sleep(0.3)


def tap(control, key):
    control.send(f"touch hold 1 {key[0]} {key[1]} {TAP_MS}")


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


def flick(control, key, toward, reach):
    """One thumb from `key` straight toward `toward` for `reach` pixels, then up."""
    across = (toward[0] - key[0], toward[1] - key[1])
    length = (across[0] ** 2 + across[1] ** 2) ** 0.5
    glide(control, key, [(round(key[0] + across[0] * reach / length), round(key[1] + across[1] * reach / length))])


def glide(control, key, path, rest=0.0):
    """One thumb down on `key`, through each point of `path` in FLICK_STEPS moves, resting `rest` seconds at each
    (a unit rested on in UNITS queues one more every 250 ms), then up."""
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
    control.send("touch up 1")


DRILLS = {"one-finger": one_finger, "two-thumbs": two_thumbs}


def main(argv):
    if len(argv) != 5 or argv[1] not in DRILLS:
        print(__doc__)
        return 2
    drill, port, width, height = argv[1], int(argv[2]), int(argv[3]), int(argv[4])
    control = connect(port)
    while not control.send("status").get("inGame"):
        time.sleep(1.0)
    time.sleep(SETTLE_SECONDS)
    try:
        return DRILLS[drill](control, width, height)
    finally:
        control.send("quit")


if __name__ == "__main__":
    sys.exit(main(sys.argv))
