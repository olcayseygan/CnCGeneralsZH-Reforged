"""
Todo 1102: on a flow route a unit reaching a building's corner turns hard there instead of running
on to the road past it.  Plays the game's flow field (pathlab.FLOW_FIELD_PATHS) round a corner and
measures each unit; the flowfield.FLOW_* switches are the candidate fixes.

    python corner.py                                  # the game, every scene, seeds 0-3
    python corner.py --set FLOW_PULL_CELLS=12 --seeds 4-11
    python corner.py --rows                           # the game and each candidate, side by side
    python corner.py --draw C:/zhr-proofs/flow1102    # before/after PNGs, game against --set

`turn` is a unit's largest heading change over 20 world units of driving, in degrees, averaged over
units, leaving out its first 3 cells and the last 6 before the goal; each scene has one corner on
the way, so that is the corner's turn.  `worst` is the largest in the set.  `gap` is
how close the body's centre came to the corner's vertex, in world units.  `time` is the tick the
last unit arrived, `len` the mean distance driven over the straight line to the goal, `stuck` the
units still moving or given up at the cap.  On street and exit, `mouth` is the heading change over
the last 3 cells before the road's mouth (the first 3 after it, leaving) and `off-axis` how far from
the road's middle line the unit crossed the mouth.  `wall` counts vehicles whose bounding circle
reached half its radius into a blocked cell.  `off-slot` is how far each unit ended from the spot
floodGroupGoals gave it, mean and largest, world units.  The table no longer prints `gap`.
"""

import argparse
import math
import os
import random
import sys
from concurrent.futures import ProcessPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flowfield
import pathlab
from pathlab import CELL, OBSTACLE, Grid, Simulation

TURN_TRAVEL = 20.0
SKIP_START = 3 * CELL
SKIP_GOAL = 8 * CELL                    # past kDirectApproachDist's kink onto the goal
MAX_TICKS = 1500
GROUP = "crusader:4,humvee:2,overlord:1,ranger:2"


def box(grid: Grid, x0: int, y0: int, x1: int, y1: int) -> None:
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            grid.set_kind(x, y, OBSTACLE)


def bordered(w: int, h: int) -> Grid:
    grid = Grid(w, h)
    for x in range(w):
        grid.block(x, 0)
        grid.block(x, h - 1)
    for y in range(h):
        grid.block(0, y)
        grid.block(w - 1, y)
    return grid


def scene(name: str, seed: int):
    """The grid, the spawn cell, the goal and the corner vertex the scene is about.  The seed moves
       the spawn by up to four cells and the goal by up to two."""
    rng = random.Random(seed)
    jx, jy = rng.randint(0, 4), rng.randint(0, 4)
    gx, gy = rng.randint(-2, 2), rng.randint(-2, 2)
    if name == "block":
        # one building on open ground: round its foot to the far side
        grid = bordered(64, 56)
        box(grid, 22, 14, 37, 33)
        return grid, (4 + jx, 38 + jy), (54 + gx, 14 + gy), (38 * CELL, 34 * CELL)
    if name in ("street", "exit"):
        # along the street south of a block, then north into the six-cell road beside it; `exit`
        # is the way back, out of the road and west along the street
        grid = bordered(72, 62)
        box(grid, 20, 1, 37, 37)
        box(grid, 44, 1, 70, 41)
        if name == "exit":
            return grid, (39 + jx // 2, 3 + jy), (8 + gx, 46 + gy), (38 * CELL, 38 * CELL)
        return grid, (4 + jx, 44 + jy), (41 + gx // 2, 3), (38 * CELL, 38 * CELL)
    if name in ("face", "alcove"):
        # goals at the wall: 1.5 cells off the block's south face, or deep in a 4-cell alcove cut
        # into it; the group runs `face` as a pile spreading along the wall
        grid = bordered(64, 56)
        box(grid, 22, 14, 37, 33)
        if name == "alcove":
            for y in range(28, 34):
                for x in range(28, 32):
                    grid.set_kind(x, y, 0)
            return grid, (6 + jx, 44 + jy), (29 + gx // 2, 29), None
        return grid, (48 + jx, 44 + jy), (30 + gx, 35), None
    if name == "road":
        # a block between spawn and goal with room round both sides; the south way runs on a road
        # strip 2 to 5 cells off the face, the north way on open ground the same distance off
        grid = bordered(72, 62)
        box(grid, 26, 14, 46, 46)
        for y in range(48, 52):
            for x in range(4, 68):
                grid.road[y * grid.width + x] = 1
        return grid, (6 + jx, 28 + jy), (64 + gx, 30 + gy), None
    if name.startswith("map:"):
        # a retail map: from the doc's Urban plaza exit to the road east of it
        grid = pathlab.game_map_grid(name[4:])
        return grid, (110 + jx, 156 + jy), (205 + gx, 158 + gy), None
    raise ValueError(name)


# the road's mouth in street and exit: the line y = 380 between x 380 and 440, axis x 410; -1 the
# unit crosses it going north (in), +1 going south (out)
MOUTHS = {"street": (380.0, 410.0, 380.0, 440.0, -1), "exit": (380.0, 410.0, 380.0, 440.0, 1)}
MOUTH_TRAVEL = 3 * CELL


def mouth_measure(name: str, trail, s) -> tuple[float, float] | None:
    """The heading change over the last 3 cells of driving before the mouth (in) or the first 3
       after it (out), degrees, and how far off the road's axis the unit crossed, world units."""
    if name not in MOUTHS:
        return None
    line, axis, lo, hi, way = MOUTHS[name]
    for i in range(1, len(trail)):
        (ax, ay, _), (bx, by, _) = trail[i - 1], trail[i]
        crossed = (ay >= line > by) if way < 0 else (ay < line <= by)
        if crossed and lo <= bx <= hi:
            if way < 0:
                j = i
                while j > 0 and s[i] - s[j] < MOUTH_TRAVEL:
                    j -= 1
                a, b = trail[j][2], trail[i][2]
            else:
                j = i
                while j < len(trail) - 1 and s[j] - s[i] < MOUTH_TRAVEL:
                    j += 1
                a, b = trail[i][2], trail[j][2]
            return math.degrees(abs(pathlab.normalize_angle(b - a))), abs(bx - axis)
    return None


def wall_overlap(grid: Grid, trail, radius: float) -> bool:
    """Whether the body's circle ever reached into a cell nobody can enter (every fourth tick)."""
    reach = int(radius // CELL) + 1
    for x, y, _ in trail[::4]:
        cx, cy = int(x // CELL), int(y // CELL)
        for j in range(cy - reach, cy + reach + 1):
            for i in range(cx - reach, cx + reach + 1):
                if grid.passable(i, j):
                    continue
                nx = min(max(x, i * CELL), (i + 1) * CELL)
                ny = min(max(y, j * CELL), (j + 1) * CELL)
                if (x - nx) ** 2 + (y - ny) ** 2 < (radius * 0.5) ** 2:
                    return True
    return False


def run(name: str, seed: int, group: str, settings: dict, keep: bool = False) -> dict:
    for key, value in settings.items():
        setattr(flowfield, key, value)
    pathlab.FLOW_FIELD_PATHS = True
    flowfield.FUNNEL_STATS[:] = [0, 0]
    grid, spawn, goal_cell, vertex = scene(name, seed)
    kinds = pathlab.parse_group(group, pathlab.game_kinds())
    units = pathlab.spawn_block(grid, kinds, *spawn)
    sim = Simulation(grid, units)
    goal = pathlab.cell_pos(*goal_cell, True)
    sim.group_move(units, goal)
    slots = {u.id: u.goal for u in units}           # floodGroupGoals' spot for each member
    trails = {u.id: [(u.x, u.y, u.facing)] for u in units}
    arrived = {}
    tick = 0
    while tick < MAX_TICKS and not sim.is_settled:
        sim.step()
        tick += 1
        for u in units:
            trails[u.id].append((u.x, u.y, u.facing))
            if u.id not in arrived and not u.moving and u.arrived:
                arrived[u.id] = tick
    turns, gaps, lengths = [], [], []
    mouth_turns, mouth_lats, scrapes, road_shares = [], [], 0, []
    for u in units:
        trail = trails[u.id]
        s = [0.0]
        for a, b in zip(trail, trail[1:]):
            s.append(s[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        best, j = 0.0, 0
        for i, (x, y, f) in enumerate(trail):
            # the route, not the first turn off the spawn facing nor the shuffle into a goal slot
            if s[i] < SKIP_START or math.hypot(x - goal[0], y - goal[1]) < SKIP_GOAL:
                continue
            j = max(j, i)
            while j < len(trail) and s[j] - s[i] < TURN_TRAVEL:
                j += 1
            if j >= len(trail):
                break
            best = max(best, abs(pathlab.normalize_angle(trail[j][2] - f)))
        turns.append(math.degrees(best))
        if vertex is not None:
            gaps.append(min(math.hypot(x - vertex[0], y - vertex[1]) for x, y, _ in trail))
        straight = math.hypot(goal[0] - trail[0][0], goal[1] - trail[0][1])
        lengths.append(s[-1] / max(straight, 1.0))
        if not u.is_infantry:
            on_road = sum(s[i + 1] - s[i] for i, (x, y, _) in enumerate(trail[:-1])
                          if grid.road[int(y // CELL) * grid.width + int(x // CELL)])
            road_shares.append(on_road / max(s[-1], 1.0))
        if not u.is_infantry and wall_overlap(grid, trail, u.radius):
            scrapes += 1
        m = mouth_measure(name, trail, s)
        if m is not None:
            mouth_turns.append(m[0])
            mouth_lats.append(m[1])
    out = {"turn": sum(turns) / len(turns), "worst": max(turns), "gap": sum(gaps) / len(gaps) if gaps else None,
           "mturn": mouth_turns, "mlat": mouth_lats, "scrape": scrapes,
           "time": max(arrived.values()) if arrived else MAX_TICKS, "len": sum(lengths) / len(lengths),
           "stuck": sum(1 for u in units if u.moving or u.gave_up),
           "funnel": tuple(flowfield.FUNNEL_STATS), "road": road_shares,
           "arrive": [math.hypot(u.x - slots[u.id][0], u.y - slots[u.id][1]) for u in units if slots[u.id]]}
    if keep:
        out["trails"] = trails
        out["grid"] = grid
        out["goal"] = goal
        out["infantry"] = {u.id: u.is_infantry for u in units}
    return out


def _job(args):
    return run(*args)


def table(scenes, seeds, group, settings, jobs) -> dict:
    tasks = [(name, seed, group, settings) for name in scenes for seed in seeds]
    with ProcessPoolExecutor(jobs) as ex:
        results = list(ex.map(_job, tasks))
    rows = {}
    for (name, _, _, _), r in zip(tasks, results):
        rows.setdefault(name, []).append(r)
    return rows


def summary(rows: dict) -> dict:
    all_r = [r for rs in rows.values() for r in rs]
    n = len(all_r)
    gaps = [r["gap"] for r in all_r if r["gap"] is not None]
    return {"turn": sum(r["turn"] for r in all_r) / n, "worst": max(r["worst"] for r in all_r),
            "gap": sum(gaps) / len(gaps) if gaps else 0.0, "time": sum(r["time"] for r in all_r) / n,
            "len": sum(r["len"] for r in all_r) / n, "stuck": sum(r["stuck"] for r in all_r),
            "mturn": mean([v for r in all_r for v in r["mturn"]]),
            "mlat": mean([v for r in all_r for v in r["mlat"]]),
            "scrape": sum(r["scrape"] for r in all_r),
            "road": mean([v for r in all_r for v in r["road"]]),
            "arrive": mean([v for r in all_r for v in r["arrive"]]),
            "arrive_max": max(v for r in all_r for v in r["arrive"]),
            "cells": sum(r["funnel"][1] for r in all_r) / max(1, sum(r["funnel"][0] for r in all_r))}


def mean(values: list) -> float:
    return sum(values) / len(values) if values else float("nan")


def fmt(label: str, s: dict) -> str:
    return (f"{label:<30} turn {s['turn']:5.1f} worst {s['worst']:5.1f} mouth {s['mturn']:5.1f} "
            f"off-axis {s['mlat']:5.1f}  time {s['time']:5.0f}  len {s['len']:.3f}  stuck {s['stuck']}  "
            f"wall {s['scrape']}  off-slot {s['arrive']:.1f}/{s['arrive_max']:.0f}  road {s['road']:.2f}"
            + (f"  cells/sample {s['cells']:.0f}" if s["cells"] else ""))


def parse_settings(items) -> dict:
    out = {}
    for item in items or []:
        key, value = item.split("=")
        out[key] = int(value)
    return out


def parse_seeds(text: str) -> list[int]:
    if "-" in text:
        a, b = text.split("-")
        return list(range(int(a), int(b) + 1))
    return [int(v) for v in text.split(",")]


CANDIDATES = (
    ("game", {}),
    ("corner cost 40 within 3", {"FLOW_CORNER_COST": 40, "FLOW_CORNER_CELLS": 3}),
    ("corner cost 80 within 4", {"FLOW_CORNER_COST": 80, "FLOW_CORNER_CELLS": 4}),
    ("corner cost 80 within 6", {"FLOW_CORNER_COST": 80, "FLOW_CORNER_CELLS": 6}),
    ("smoothing 48 passes", {"FLUID_PASSES": 48}),
    ("ahead 4", {"FLOW_AHEAD_CELLS": 4}),
    ("ahead 6", {"FLOW_AHEAD_CELLS": 6}),
    ("pull 12, width 10", {"FLOW_PULL_CELLS": 12, "FLOW_PULL_WIDTH": 10}),
    ("pull 16, width 10", {"FLOW_PULL_CELLS": 16, "FLOW_PULL_WIDTH": 10}),
    ("pull 12, width 15", {"FLOW_PULL_CELLS": 12, "FLOW_PULL_WIDTH": 15}),
    ("medial 30", {"FLOW_MEDIAL_PEAK": 30}),
    ("medial 30 + ahead 4", {"FLOW_MEDIAL_PEAK": 30, "FLOW_AHEAD_CELLS": 4}),
    # the game's default since #1102 (kMedialPeak, kGradientAheadSteps); "game" above is the field before it
    ("medial 10 + ahead 4", {"FLOW_MEDIAL_PEAK": 10, "FLOW_AHEAD_CELLS": 4}),
    ("mouth 16", {"FLOW_MOUTH_CELLS": 16}),
    ("funnel 32", {"FLOW_FUNNEL_CELLS": 32}),
    ("funnel 32 inside 20", {"FLOW_FUNNEL_CELLS": 32, "FLOW_FUNNEL_INSIDE": 20}),
)


def draw(path: str, name: str, seed: int, group: str, rows: list[tuple[str, dict]]) -> None:
    """One PNG per setting: the cells, every unit's trail, the goal."""
    os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
    import pygame
    os.makedirs(path, exist_ok=True)
    for label, settings in rows:
        r = run(name, seed, group, settings, keep=True)
        grid = r["grid"]
        scale = 8
        surf = pygame.Surface((grid.width * scale, grid.height * scale + 24))
        surf.fill((24, 26, 30))
        for y in range(grid.height):
            for x in range(grid.width):
                if not grid.passable(x, y):
                    surf.fill((88, 76, 64), (x * scale, y * scale, scale, scale))
        for uid, trail in r["trails"].items():
            colour = (150, 220, 140) if r["infantry"][uid] else (120, 190, 255)
            pts = [(x / CELL * scale, y / CELL * scale) for x, y, _ in trail]
            if len(pts) > 1:
                pygame.draw.lines(surf, colour, False, pts, 2)
        gx, gy = r["goal"]
        pygame.draw.circle(surf, (255, 214, 110), (gx / CELL * scale, gy / CELL * scale), 6, 2)
        pygame.font.init()
        font = pygame.font.SysFont("consolas", 14)
        text = f"{label}: turn {r['turn']:.0f} deg, time {r['time']}, stuck {r['stuck']}"
        surf.blit(font.render(text, True, (200, 205, 215)), (6, grid.height * scale + 4))
        out = os.path.join(path, f"{name.replace(':', '_').replace(' ', '_')}-s{seed}-{label.split(',')[0].replace(' ', '_')}.png")
        pygame.image.save(surf, out)
        print(out)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--scenes", default="block,street")
    ap.add_argument("--seeds", default="0-3")
    ap.add_argument("--group", default=GROUP)
    ap.add_argument("--set", action="append")
    ap.add_argument("--rows", action="store_true")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--draw", default="")
    args = ap.parse_args()
    scenes = args.scenes.split(",")
    seeds = parse_seeds(args.seeds)
    settings = parse_settings(args.set)
    if args.draw:
        for name in scenes:
            draw(args.draw, name, seeds[0], args.group, [("game", {}), ("fix", settings)])
        return
    print(f"scenes {args.scenes}  seeds {args.seeds}  group {args.group}")
    for label, extra in (CANDIDATES if args.rows else (("setting", settings),)):
        rows = table(scenes, seeds, args.group, extra, args.jobs)
        print(fmt(label, summary(rows)))
        for name, rs in rows.items():
            print(fmt(f"  {name}", summary({name: rs})))


if __name__ == "__main__":
    main()
