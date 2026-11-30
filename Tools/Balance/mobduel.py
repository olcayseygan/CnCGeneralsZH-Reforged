"""Six Angry Mobs against an equal-money army of each of their counters, the money each side keeps the answer.

duel.py fields one template a side and counts whole units, which a mob is not: the nexus is an
invulnerable 800-dollar marker and the fight is its ten 50-health members, which bud out five at once
and the rest one every five seconds, and come back thirty seconds after they die. So both sides wait
until the mobs are full (ATTACK_FRAME), and a mob's money is its living members at 80 dollars each.
A Humvee "with infantry" is three Humvees each carrying four Rangers; the three loads are the Ranger,
the Laser General's and the Air Force General's Ranger, the same soldier under three names, so each
enter order finds its own men and the Humvee spawned last (the object list is newest first).

Rows are duel.py's, so duel_report.py's arithmetic reads them: each pair both ways round per seed.

    python mobduel.py <exe name in Run> <tag> [opponent regex] [--seeds N]
    python mobduel.py --report <tag>
    python mobduel.py <exe name in Run> <tag> --open [--seeds N]

--open plays Scenarios/mobopen.txt's fight (three mobs sent at fifteen Rangers before the mobs are
full) once per seed and prints the Rangers killed and the mob's men left, the numbers source 4ba36151
was argued with.
"""

import argparse
import json
import re
import sys

import duel
import duel_report
import siege
import unitmatrix

BUDGET = 4800
SEEDS = 5
ATTACK_FRAME = 900          # five members at once, one more every 150 frames: six mobs measured full at 840
# the mob's price as the balance file has it (EA's is 800), and its money per living member of ten
PRICE = int(unitmatrix.GameData(unitmatrix.game_files()).things["glainfantryangrymobnexus"].cost)
MEMBER = PRICE // 10
MOB = [("GLAInfantryAngryMob*", MEMBER), ("GLAInfantryAngryMobNexus", -MEMBER)]


def plain(template: str, count: int, price: int, faction: str) -> dict:
    return {"faction": faction, "price": price,
            "spawn": [(template, count, 0)], "enter": [], "orders": [template], "tally": [(template, price)]}


ARMIES = {
    "AngryMob": {"faction": "FactionGLA", "price": PRICE, "spawn": [("GLAInfantryAngryMobNexus", round(BUDGET / PRICE), 0)],
                 "enter": [], "orders": ["GLAInfantryAngryMobNexus"], "tally": MOB},
    "Ranger": plain("AmericaInfantryRanger", 21, 225, "FactionAmerica"),
    "RedGuard": plain("ChinaInfantryRedguard", 32, 150, "FactionChina"),     # 300 buys two
    "Rebel": plain("GLAInfantryRebel", 32, 150, "FactionGLA"),
    "GattlingTank": plain("ChinaTankGattling", 6, 800, "FactionChina"),
    "DragonTank": plain("ChinaTankDragon", 6, 800, "FactionChina"),
    "ToxinTractor": plain("GLAVehicleToxinTruck", 8, 600, "FactionGLA"),
    "HumveeRangers": {"faction": "FactionAmerica", "price": 1600,
                      "spawn": [(t, n, i) for i, ranger in enumerate(("AmericaInfantryRanger", "Lazr_AmericaInfantryRanger",
                                                                       "AirF_AmericaInfantryRanger"))
                                for t, n in (("AmericaVehicleHumvee", 1), (ranger, 4))],
                      "enter": [("AmericaInfantryRanger", 0), ("Lazr_AmericaInfantryRanger", 1), ("AirF_AmericaInfantryRanger", 2)],
                      "orders": ["AmericaVehicleHumvee"],
                      "tally": [("AmericaVehicleHumvee", 700), ("AmericaInfantryRanger", 225),
                                ("Lazr_AmericaInfantryRanger", 225), ("AirF_AmericaInfantryRanger", 225)]},
}


def packed(count: int, spread: int) -> int:
    """The spawn's square grid kept within 55 of its centre: 21 Rangers at duel.py's spread of 35 reached
    the cliff cells east of the west spot on seed 5."""
    columns = next(c for c in range(1, 99) if c * c >= count)
    return spread if columns == 1 else min(spread, int(110 / (columns - 1)))


def army_lines(name: str, slot: int, at: tuple, spread: int, enemy_at: tuple) -> list:
    army = ARMIES[name]
    lines = []
    # each Humvee load spawns ten frames after the last and boards five frames later, so "first
    # matching Humvee" is its own; the next one stands 25 further back, since the cliff cells about
    # (1045,855) lie between the spots
    step = [-25 if e > a else 25 for a, e in zip(at, enemy_at)]
    for template, count, wave in army["spawn"]:
        lines.append("%d spawn %d %s %d %d %d %d" % (30 + 10 * wave, slot, template, count,
                                                     at[0] + step[0] * wave, at[1] + step[1] * wave, packed(count, spread)))
    for template, wave in army["enter"]:
        lines.append("%d enter %d %s %d AmericaVehicleHumvee" % (35 + 10 * wave, slot, template, slot))
    for template in army["orders"]:
        lines.append("%d attackmove %d %s %d %d" % (ATTACK_FRAME, slot, template, *enemy_at))
    for frame in range(ATTACK_FRAME, duel.TALLY_FRAME + 1, duel.TALLY_EVERY):
        lines += ["%d tally %d %s" % (frame, slot, selector) for selector, _ in army["tally"]]
    return lines


def money(name: str, tallies: dict, frame: int, slot: int):
    values = [tallies.get((frame, slot, selector)) for selector, _ in ARMIES[name]["tally"]]
    if None in values:
        return None
    return sum(alive * price for alive, (_, price) in zip(values, ARMIES[name]["tally"]))


def run_one(exe: str, tag: str, index: int, left: str, right: str, swapped: bool, seed: int) -> dict:
    west, east, spread = duel.layout(seed)
    left_at, right_at = (east, west) if swapped else (west, east)
    lines = army_lines(left, 0, left_at, spread, right_at) + army_lines(right, 1, right_at, spread, left_at)
    text = siege.launch(exe, "mb%s%04d" % (tag, index), lines, duel.MAX_FRAMES, seed,
                        sides=(ARMIES[left]["faction"], ARMIES[right]["faction"]))
    tallies = {(int(m.group(1)), int(m.group(2)), m.group(3)): int(m.group(4)) for m in siege.TALLY.finditer(text or "")}
    frames = sorted({frame for frame, _, _ in tallies})
    worth = {frame: (money(left, tallies, frame, 0), money(right, tallies, frame, 1)) for frame in frames}
    common = [frame for frame in frames if None not in worth[frame]]
    end = next((frame for frame in common if 0 in worth[frame]), common[-1] if common else None)
    start = worth.get(ATTACK_FRAME, (None, None))
    return {"left": left, "right": right, "swapped": swapped, "seed": seed, "endFrame": end, "timedOut": text is None,
            "leftAt": left_at, "rightAt": right_at, "spread": spread,
            "leftSpent": start[0], "rightSpent": start[1],
            # a mob replaces its dead thirty seconds on, which can leave it above what it fielded; it
            # keeps at most its whole army, or the share runs past a wipe without loss
            "leftLeft": min(worth[end][0], start[0] or 0) if end else None,
            "rightLeft": min(worth[end][1], start[1] or 0) if end else None}


def open_fight(exe: str, tag: str, seeds: int) -> None:
    """mobopen.txt with a tally at its end, once per seed."""
    lines = ["30 spawn 0 GLAInfantryAngryMobNexus 3 700 550 60", "30 spawn 1 AmericaInfantryRanger 15 1000 1150 40",
             "120 attackmove 0 GLAInfantryAngryMobNexus 1000 1150",
             "1650 tally 0 GLAInfantryAngryMob*", "1650 tally 0 GLAInfantryAngryMobNexus", "1650 tally 1 AmericaInfantryRanger"]
    jobs = [(seed,) for seed in range(1, seeds + 1)]
    killed = men = 0
    for seed, text in siege.run_all(lambda seed: (seed, siege.launch(exe, "mo%s%02d" % (tag, seed), lines, 1800, seed,
                                                                      sides=("FactionGLA", "FactionAmerica"))), jobs):
        t = {m.group(3): int(m.group(4)) for m in siege.TALLY.finditer(text or "")}
        k, n = 15 - t["AmericaInfantryRanger"], t["GLAInfantryAngryMob*"] - t["GLAInfantryAngryMobNexus"]
        killed, men = killed + k, men + n
        print("seed %d: Rangers killed %d of 15, mob men left %d" % (seed, k, n), flush=True)
    print("total over %d seeds: Rangers killed %d of %d, mob men left %d" % (seeds, killed, 15 * seeds, men))


def report(tag: str) -> None:
    for name, army in ARMIES.items():
        duel.UNITS[name] = army["price"]
    for (left, right), p in sorted(duel_report.pairs(tag).items(), key=lambda item: -item[1]["share"]):
        print("%-10s vs %-14s share %.2f  se %s  %s%s" % (left, right, p["share"], "%.2f" % p["se"] if p["se"] is not None else "-",
                                                         ("beats" if p["share"] > 0.5 else "loses to") if p["clear"] else "draws",
                                                         "  ground decided" if p["flipped"] else ""))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("exe", nargs="?", help="exe name in Run, a copy so a rebuild does not pull it away")
    parser.add_argument("tag")
    parser.add_argument("opponent", nargs="?", default=".", help="regex over the opponent army's name")
    parser.add_argument("--seeds", type=int, default=SEEDS)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--open", action="store_true")
    if "--report" in sys.argv:
        report(sys.argv[-1])
        return 0
    args = parser.parse_args()
    if args.open:
        open_fight(args.exe, args.tag, args.seeds)
        return 0
    jobs = [("AngryMob", other, swapped, seed) for other in ARMIES if other != "AngryMob" and re.search(args.opponent, other)
            for swapped in (False, True) for seed in range(1, args.seeds + 1)]
    results = []
    siege.OUT_DIR.mkdir(exist_ok=True)
    try:
        for row in siege.run_all(lambda index, *job: run_one(args.exe, args.tag, index, *job),
                                 [(index, *job) for index, job in enumerate(jobs)]):
            results.append(row)
            print("%-9s %s/%s  vs  %-14s %s/%s  seed %d%s%s" % (row["left"], row["leftLeft"], row["leftSpent"], row["right"],
                                                              row["rightLeft"], row["rightSpent"], row["seed"],
                                                              "  swapped" if row["swapped"] else "",
                                                              "  TIMED OUT" if row["timedOut"] else ""), flush=True)
    finally:
        (siege.OUT_DIR / ("duel_" + args.tag + ".json")).write_text(json.dumps(results, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
