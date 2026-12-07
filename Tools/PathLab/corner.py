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
units still moving or given up at the cap.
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
    if name.startswith("map:"):
        # a retail map: from the doc's Urban plaza exit to the road east of it
        grid = pathlab.game_map_grid(name[4:])
        return grid, (110 + jx, 156 + jy), (205 + gx, 158 + gy), None
    raise ValueError(name)


def run(name: str, seed: int, group: str, settings: dict, keep: bool = False) -> dict:
    for key, value in settings.items():
        setattr(flowfield, key, value)
    pathlab.FLOW_FIELD_PATHS = True
    grid, spawn, goal_cell, vertex = scene(name, seed)
    kinds = pathlab.parse_group(group, pathlab.game_kinds())
    units = pathlab.spawn_block(grid, kinds, *spawn)
    sim = Simulation(grid, units)
    goal = pathlab.cell_pos(*goal_cell, True)
    sim.group_move(units, goal)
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
    out = {"turn": sum(turns) / len(turns), "worst": max(turns), "gap": sum(gaps) / len(gaps) if gaps else None,
           "time": max(arrived.values()) if arrived else MAX_TICKS, "len": sum(lengths) / len(lengths),
           "stuck": sum(1 for u in units if u.moving or u.gave_up)}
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
            "len": sum(r["len"] for r in all_r) / n, "stuck": sum(r["stuck"] for r in all_r)}


def fmt(label: str, s: dict) -> str:
    return (f"{label:<34} turn {s['turn']:6.1f}  worst {s['worst']:6.1f}  gap {s['gap']:5.1f}  "
            f"time {s['time']:6.0f}  len {s['len']:.3f}  stuck {s['stuck']}")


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
