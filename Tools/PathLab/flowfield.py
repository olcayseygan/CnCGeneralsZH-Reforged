"""
The game's flow field, FlowFieldEngine of GameLogic/AI/FlowFieldPathfinder.cpp, on a PathLab grid.

Every ground move in the game is a flow route: createFlowFieldPath (AIPathfind.cpp:9489) hands the
unit a two-node path tagged with the field's goal, and Path::computePointOnPath asks
sampleDirection for the point to drive at instead of walking nodes.  This is that field and that
sample, number for number, for one locomotor class on the ground layer.

Left out: bridges (PathLab has none), the congestion stamp (no unit writes it here) and the
hierarchical corridor.  runCorridorDijkstra limits a field to the clusters findClusterCorridor
marked, padded two clusters (32 cells) every way round each cluster on the route, and treats the
cells outside as unreachable.  Sixteen smoothing passes carry a wall's push at most sixteen cells, so
within 16 cells of the route the corridor field and the whole-map field this builds are the same
numbers; the whole map is what the game falls back to (unrestrictedFallback) anyway.

The switches at the top are not in the game.  At their defaults the module is the game.
"""

import collections
import heapq
import math

# FlowFieldPathfinder.h / .cpp constants
CARDINAL_COST = 10                   # kCardinalCost
DIAGONAL_COST = 14                   # kDiagonalCost
UNREACHABLE = 0xFFFF                 # kUnreachableCost
MAX_VALID = 0xFFFE                   # kMaxValidCost
DIR_GOAL = 255                       # kDirGoal
CLUSTER = 16                         # kClusterSize
LOOKAHEAD_STEPS = 6                  # kLookaheadSteps
SNAP_MASK, SNAP_HALF = ~7, 4         # kSnapBlockMask, kSnapBlockHalf
CLEARANCE_WALL_MAX = 15              # kClearanceWallMax
CLEARANCE_PEAK = 16                  # kClearancePenaltyPeak
FLUID_PASSES = 16                    # smoothPotentialField's kFluidPasses
WALL_REFLECT_PUSH = 28               # kWallReflectPush
CELL = 10.0                          # PATHFIND_CELL_SIZE_F
DX = (0, 1, 0, -1, 1, 1, -1, -1)     # kDx
DY = (-1, 0, 1, 0, -1, 1, 1, -1)     # kDy

# ---- switches for todo 1102 (a unit turning hard at a building's corner); defaults are the game
# FLOW_CORNER_COST: extra step cost in the potential for a cell within FLOW_CORNER_CELLS of a
# convex wall corner, so the field's descent swings wide of the corner instead of grazing it.
FLOW_CORNER_COST: int = 0
FLOW_CORNER_CELLS: int = 3
# FLOW_PULL_CELLS: walk the descent chain this many cells instead of kLookaheadSteps and steer at
# the farthest chain cell a body-wide line reaches (string pulling), ahead of the gradient rule.
FLOW_PULL_CELLS: int = 0
# FLOW_PULL_WIDTH: the clearance (5 a cell) every cell on that line must have, so the cut keeps the
# hull off the corner.
FLOW_PULL_WIDTH: int = 10
# FLOW_MEDIAL_PEAK: extra step cost for a vehicle by how far a cell sits off the middle of its open
# ground, (local max clearance - clearance) / local max, the max taken over FLOW_MEDIAL_RADIUS cells
# each way.  The middle of a road and of a square both cost nothing, so the route keeps to the middle
# and comes to a road mouth along the road's own axis instead of along a building face.
FLOW_MEDIAL_PEAK: int = 0  # the game runs 10 since #1102; 0 keeps the field before it for the bench
FLOW_MEDIAL_RADIUS: int = 8
# Both shaping terms (medial, look-ahead) fade out round the goal: nothing within FLOW_FADE_NEAR cells
# of it, whole from FLOW_FADE_FULL, so a goal beside a wall or in an alcove is reached as the game
# reaches it.
FLOW_FADE_NEAR: int = 8
FLOW_FADE_FULL: int = 16
# FLOW_MOUTH_CELLS: from open ground (clearance over FLOW_MOUTH_CLEAR), walk the chain this far; when
# it enters a passage (clearance at or under FLOW_MOUTH_CLEAR) steer at the chain cell
# FLOW_MOUTH_DEPTH cells inside it as soon as a body-wide line reaches it.
FLOW_MOUTH_CELLS: int = 0
FLOW_MOUTH_CLEAR: int = 20
FLOW_MOUTH_DEPTH: int = 4
# FLOW_FUNNEL_CELLS: walk the descent chain this far, widen each step into a portal across the open
# ground (up to FLOW_FUNNEL_SCAN cells each way), pull those ends in by the body's radius plus
# FLOW_FUNNEL_MARGIN (FLOW_FUNNEL_INSIDE more on the inside of the bend), run the simple stupid
# funnel, and steer at the point five cells along the taut line.
FLOW_FUNNEL_CELLS: int = 0
FLOW_FUNNEL_SCAN: int = 3          # wider portals cross on a staircase chain and fold the funnel
FLOW_FUNNEL_MARGIN: float = 5.0
FLOW_FUNNEL_INSIDE: float = 0.0
# FLOW_AHEAD_CELLS: read the gradient at the cell this far down the chain instead of the unit's own,
# and blend it in half and half, so the turn starts before the unit reaches the corner.
FLOW_AHEAD_CELLS: int = 0
# FLOW_ROADS: a vehicle's step onto a road cell costs FLOW_ROAD_NUM / FLOW_ROAD_DEN of its open-ground
# price (at least 1), wall band included, and a road cell pays no medial charge.  Infantry fields are
# untouched.  The game runs it at one half (kRoadStepNum / kRoadStepDen); the old A*'s
# roadAdjustedStep was two thirds.  PATHLAB_ROAD_SPEED in pathlab.py is the driving half.
# FLOW_ROAD_WALL 0 also drops the wall band on a road cell before the discount.
# FLOW_GRAD: how sampleDirection reads the slope.  0 the central difference at the unit's cell (the
# game before the weave fix), 1 that difference blended between the four cell centres round the unit
# by where it stands, 2 a 3x3 Sobel at the unit's cell, 3 the Sobel blended the same way, 4 upwind
# (only the downhill side of each axis), 5 upwind blended, 6 no slope at all (the chain alone), 7 the
# chain alone on a road cell, 8 the mean slope over the unit's cell and its chain, 9 half slope half
# chain line, 10 follow the blended slope five one-cell steps and aim at the end (the game since the
# weave fix, kStreamSteps), 11 the same over eight steps, 12 mode 10 for vehicles only.  0 stays the
# default so the bench compares against the field before it.
FLOW_GRAD: int = 0
# FLOW_WALL_PUSH 0 drops the sideways push off a wall within 2.5 cells of the steering point.
FLOW_WALL_PUSH: int = 1
# FLOW_SMOOTH_ROAD 1: smoothing a road cell reads a side off the road as the cell itself, so the dearer
# ground beside the road does not lift the road's edges into a valley that pulls a unit to its middle.
FLOW_SMOOTH_ROAD: int = 0
FLOW_ROADS: bool = False
FLOW_ROAD_NUM: int = 1
FLOW_ROAD_DEN: int = 2
FLOW_ROAD_WALL: int = 1
# FLOW_SMOOTH_FLOOR: a smoothing pass never sets a cell at or below its lowest open side, so the
# average cannot dig a hollow that buildDirectionsForClusters reads as a second goal.  The road
# discount dug them on Tournament Urban: a Crusader circled one for the rest of the run.  The game
# lifts them since #1102 (smoothPotentialField); off keeps the field before it for the bench.
FLOW_SMOOTH_FLOOR: bool = False
LIFT_WORK_PER_CELL = 32


def octile(ax: int, ay: int, bx: int, by: int) -> int:
    dx, dy = abs(ax - bx), abs(ay - by)
    return max(dx, dy) * CARDINAL_COST + min(dx, dy) * (DIAGONAL_COST - CARDINAL_COST)


class FlowMap:
    """FlowFieldEngine's per-class cost and clearance rows (syncCellsFromMap): a PathLab grid has only
       CLEAR cells a ground unit can enter, so every class costs 1 there and is blocked elsewhere.
       The clearance is Pathfinder::buildClearance, the 5/7 chamfer the grid already keeps."""

    def __init__(self, grid, infantry: bool = False) -> None:
        self.grid = grid
        self.w, self.h = grid.width, grid.height
        self.open = [k == 0 for k in grid.kind]
        clearance = grid.clearance
        self.clearance = [clearance[i] if self.open[i] else 0 for i in range(self.w * self.h)]
        self.infantry = infantry
        self.road = grid.road if FLOW_ROADS and not infantry else None
        self.fields: dict[tuple[int, int], "Field"] = {}
        self._corner: list[int] | None = None

    def passable(self, x: int, y: int) -> bool:
        """isGroundPassable."""
        return 0 <= x < self.w and 0 <= y < self.h and self.open[y * self.w + x]

    def line_clear(self, x0: int, y0: int, x1: int, y1: int, width: int = 0) -> bool:
        """isGroundLineClear: Bresenham, a diagonal step needing both side cells.  `width` > 0 (a
           switch, not the game) also asks every cell on the line for that much clearance."""
        dx, dy = abs(x1 - x0), abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx - dy
        cx, cy = x0, y0
        while cx != x1 or cy != y1:
            e2 = err << 1
            step_x, step_y = e2 > -dy, e2 < dx
            if step_x and step_y:
                if not self.passable(cx + sx, cy) or not self.passable(cx, cy + sy):
                    return False
            if step_x:
                err -= dy
                cx += sx
            if step_y:
                err += dx
                cy += sy
            if not self.passable(cx, cy):
                return False
            if width and self.clearance[cy * self.w + cx] < width:
                return False
        return True

    def nearest_passable(self, tx: int, ty: int, max_radius: int) -> tuple[int, int] | None:
        """findNearestPassableCell without `toward`: the first ring with an open cell, nearest first."""
        cx = max(0, min(self.w - 1, tx))
        cy = max(0, min(self.h - 1, ty))
        if self.passable(cx, cy):
            return cx, cy
        for r in range(1, max_radius + 1):
            best, best_d = None, 1 << 30
            for dy in range(-r, r + 1):
                for dx in range(-r, r + 1):
                    if abs(dx) != r and abs(dy) != r:
                        continue
                    if self.passable(cx + dx, cy + dy) and dx * dx + dy * dy < best_d:
                        best, best_d = (cx + dx, cy + dy), dx * dx + dy * dy
            if best is not None:
                return best
        return None

    def anchor(self, gx: int, gy: int) -> tuple[int, int]:
        """quantizeGoalCell: the middle of the goal's 8 by 8 block when it is open and in sight, so
           every order into one block shares one field."""
        ax = min(self.w - 1, (gx & SNAP_MASK) + SNAP_HALF)
        ay = min(self.h - 1, (gy & SNAP_MASK) + SNAP_HALF)
        if self.passable(ax, ay) and self.line_clear(gx, gy, ax, ay):
            return ax, ay
        return gx, gy

    def field(self, ax: int, ay: int) -> "Field":
        """findOrAllocateField, never evicted."""
        key = (ax, ay)
        if key not in self.fields:
            self.fields[key] = Field(self, ax, ay)
        return self.fields[key]

    def local_max_clearance(self, radius: int) -> list[int]:
        """The largest clearance within `radius` cells each way (a square, two separable passes)."""
        w, h, c = self.w, self.h, self.clearance
        rows = [0] * (w * h)
        for y in range(h):
            base = y * w
            for x in range(w):
                rows[base + x] = max(c[base + max(0, x - radius):base + min(w, x + radius + 1)])
        out = [0] * (w * h)
        for x in range(w):
            col = rows[x::w]
            for y in range(h):
                out[y * w + x] = max(col[max(0, y - radius):min(h, y + radius + 1)])
        return out

    @property
    def corner(self) -> list[int]:
        """FLOW_CORNER_COST's ring."""
        if self._corner is None:
            self._corner = self.corner_distance(FLOW_CORNER_CELLS + 1)
        return self._corner

    def corner_distance(self, cap: int) -> list[int]:
        """Chebyshev distance in cells to the nearest convex corner of a blocked area (a blocked cell
           with two open orthogonal sides that meet), `cap` where none is nearer."""
        w, h = self.w, self.h
        dist = [cap] * (w * h)
        for y in range(h):
            for x in range(w):
                if self.open[y * w + x]:
                    continue
                sides = [self.passable(x + DX[d], y + DY[d]) for d in range(4)]
                if not any(sides[d] and sides[(d + 1) % 4] for d in range(4)):
                    continue
                for j in range(max(0, y - cap + 1), min(h, y + cap)):
                    for i in range(max(0, x - cap + 1), min(w, x + cap)):
                        d = max(abs(i - x), abs(j - y))
                        if d < dist[j * w + i]:
                            dist[j * w + i] = d
        return dist


class Field:
    """One CachedField: integration (the potential) and the 8-way direction per cell."""

    def __init__(self, fm: FlowMap, gx: int, gy: int) -> None:
        self.fm = fm
        self.gx, self.gy = gx, gy
        self.goal = gy * fm.w + gx
        self.integration = [UNREACHABLE] * (fm.w * fm.h)
        self.direction = [DIR_GOAL] * (fm.w * fm.h)
        self.dijkstra()
        self.smooth()
        self.build_directions()

    def dijkstra(self) -> None:
        """runCorridorDijkstra, unrestricted: one source at the goal, 10 and 14 a step times the cell's
           cost, a diagonal only past two open side cells, and a vehicle's step into a cell of
           clearance under 15 dearer by 16 (15 - clearance)^2 / 225.  The C++ settles from Dial
           buckets; a heap settles to the same costs."""
        fm = self.fm
        w, h, open_, clear = fm.w, fm.h, fm.open, fm.clearance
        integ = self.integration
        penalty = [(CLEARANCE_PEAK * (CLEARANCE_WALL_MAX - c) ** 2) // (CLEARANCE_WALL_MAX ** 2)
                   for c in range(CLEARANCE_WALL_MAX)]
        corner = fm.corner if FLOW_CORNER_COST else None
        road = fm.road
        medial = None
        if FLOW_MEDIAL_PEAK and not fm.infantry:
            top = fm.local_max_clearance(FLOW_MEDIAL_RADIUS)
            medial = [FLOW_MEDIAL_PEAK * (top[i] - clear[i]) // top[i] if top[i] else 0
                      for i in range(w * h)]
        integ[self.goal] = 0
        heap = [(0, self.goal)]
        while heap:
            cost, node = heapq.heappop(heap)
            if cost > integ[node]:
                continue
            x, y = node % w, node // w
            for d in range(8):
                nx, ny = x + DX[d], y + DY[d]
                if nx < 0 or nx >= w or ny < 0 or ny >= h:
                    continue
                diag = d >= 4
                if diag and (not open_[node + DX[d]] or not open_[node + DY[d] * w]):
                    continue
                n = ny * w + nx
                if not open_[n]:
                    continue
                step = DIAGONAL_COST if diag else CARDINAL_COST
                on_road = road is not None and road[n]
                if not fm.infantry and clear[n] < CLEARANCE_WALL_MAX and (FLOW_ROAD_WALL or not on_road):
                    step += penalty[clear[n]]
                if corner is not None and corner[n] <= FLOW_CORNER_CELLS:
                    step += FLOW_CORNER_COST * (FLOW_CORNER_CELLS + 1 - corner[n]) // FLOW_CORNER_CELLS
                if on_road:
                    step = max(1, step * FLOW_ROAD_NUM // FLOW_ROAD_DEN)
                elif medial is not None and medial[n]:
                    far = max(abs(nx - self.gx), abs(ny - self.gy)) - FLOW_FADE_NEAR
                    if far > 0:
                        step += medial[n] * min(far, FLOW_FADE_FULL - FLOW_FADE_NEAR) // (
                            FLOW_FADE_FULL - FLOW_FADE_NEAR)
                cand = min(cost + step, MAX_VALID)
                if cand < integ[n]:
                    integ[n] = cand
                    heapq.heappush(heap, (cand, n))

    def smooth(self) -> None:
        """smoothPotentialField: sixteen Gauss-Seidel passes of the four-side average over every
           reachable cell but the goal, a side that is shut reading as this cell plus 28, rounded,
           at least 1.  The cells are visited in the C++ order, cluster by cluster."""
        fm = self.fm
        w, h = fm.w, fm.h
        integ = self.integration
        cells: list[tuple[int, tuple[int, ...]]] = []
        side = (-w, 1, w, -1)
        for cy in range((h + CLUSTER - 1) // CLUSTER):
            for cx in range((w + CLUSTER - 1) // CLUSTER):
                for y in range(cy * CLUSTER, min(h, cy * CLUSTER + CLUSTER)):
                    for x in range(cx * CLUSTER, min(w, cx * CLUSTER + CLUSTER)):
                        i = y * w + x
                        if i == self.goal or integ[i] == UNREACHABLE:
                            continue
                        opens = tuple(side[d] if fm.passable(x + DX[d], y + DY[d])
                                      and integ[i + side[d]] < UNREACHABLE else 0 for d in range(4))
                        if FLOW_SMOOTH_ROAD and fm.road is not None and fm.road[i]:
                            # a road cell's side off the road reads as the cell itself
                            opens = tuple(None if o and not fm.road[i + o] else o for o in opens)
                        cells.append((i, opens))
        for _ in range(FLUID_PASSES):
            for i, opens in cells:
                wall = integ[i] + WALL_REFLECT_PUSH
                total = 0
                lowest = MAX_VALID
                for o in opens:
                    total += integ[i] if o is None else (integ[i + o] if o else wall)
                    if o and integ[i + o] < lowest:
                        lowest = integ[i + o]
                avg = (total + 2) >> 2
                integ[i] = 1 if avg < 1 else (MAX_VALID if avg > MAX_VALID else avg)
        if not FLOW_SMOOTH_FLOOR:
            return
        # lift every cell to one above its lowest neighbour, a first-in first-out queue seeded in the
        # sweep's order; a lift can sink a neighbour under its own lowest, so they go on the queue too.
        # The neighbours are build_directions' eight with its corner rule: with the four sides alone a
        # pocket whose way down was a diagonal rose toward MAX_VALID and ran the game out of memory.
        # The queue is capped at LIFT_WORK_PER_CELL entries a cell, as smoothPotentialField does.
        smoothed = {i for i, _ in cells}
        open_ = fm.open
        budget = len(cells) * LIFT_WORK_PER_CELL
        queue = collections.deque(i for i, _ in cells)
        queued = len(queue)
        while queue:
            i = queue.popleft()
            x, y = i % w, i // w
            near = []
            for d in range(8):
                nx, ny = x + DX[d], y + DY[d]
                if nx < 0 or nx >= w or ny < 0 or ny >= h:
                    continue
                if d >= 4 and (not open_[i + DX[d]] or not open_[i + DY[d] * w]):
                    continue
                near.append(ny * w + nx)
            lowest = min((integ[n] for n in near), default=MAX_VALID)
            if integ[i] > lowest or lowest >= MAX_VALID:
                continue
            integ[i] = lowest + 1
            for n in near:
                if n in smoothed and queued < budget:
                    queue.append(n)
                    queued += 1

    def build_directions(self) -> None:
        """buildDirectionsForClusters: the neighbour of lowest potential, strictly below this cell's,
           the first of equals in kDx order, a diagonal only past two open side cells."""
        fm = self.fm
        w, h, open_ = fm.w, fm.h, fm.open
        integ, direction = self.integration, self.direction
        for y in range(h):
            for x in range(w):
                i = y * w + x
                if i == self.goal or integ[i] == UNREACHABLE:
                    direction[i] = DIR_GOAL
                    continue
                best, best_dir = integ[i], DIR_GOAL
                for d in range(8):
                    nx, ny = x + DX[d], y + DY[d]
                    if nx < 0 or nx >= w or ny < 0 or ny >= h:
                        continue
                    if d >= 4 and (not open_[i + DX[d]] or not open_[i + DY[d] * w]):
                        continue
                    c = integ[ny * w + nx]
                    if c < best:
                        best, best_dir = c, d
                direction[i] = best_dir

    def gradient(self, x: int, y: int) -> tuple[float, float] | None:
        """sampleDirection's slope at a cell, as a unit vector."""
        gx, gy = self.slope(x, y)
        g = math.hypot(gx, gy)
        if g <= 0.01:
            return None
        return gx / g, gy / g

    def slope(self, x: int, y: int) -> tuple[float, float]:
        """The raw downhill vector at a cell: the central difference, or with FLOW_GRAD 2 and 3 a Sobel
           over the eight neighbours; a shut or unreached cell reads as this one."""
        fm, w = self.fm, self.fm.w
        integ = self.integration
        c = integ[y * w + x]

        def side(nx: int, ny: int) -> int:
            if fm.passable(nx, ny) and integ[ny * w + nx] < UNREACHABLE:
                return integ[ny * w + nx]
            return c
        if FLOW_GRAD >= 4:
            # upwind: along each axis only the side that goes down, the steeper one when both do, so
            # a cell on a valley floor or beside a dearer one is not pulled sideways
            l, r, u, d = side(x - 1, y), side(x + 1, y), side(x, y - 1), side(x, y + 1)
            dl, dr, du, dd = c - l, c - r, c - u, c - d
            gx = float(dr) if dr > 0 and dr >= dl else (float(-dl) if dl > 0 else 0.0)
            gy = float(dd) if dd > 0 and dd >= du else (float(-du) if du > 0 else 0.0)
            return gx, gy
        if FLOW_GRAD >= 2:
            ul, u, ur = side(x - 1, y - 1), side(x, y - 1), side(x + 1, y - 1)
            l, r = side(x - 1, y), side(x + 1, y)
            dl, d, dr = side(x - 1, y + 1), side(x, y + 1), side(x + 1, y + 1)
            return float((ul + 2 * l + dl) - (ur + 2 * r + dr)), float((ul + 2 * u + ur) - (dl + 2 * d + dr))
        return float(side(x - 1, y) - side(x + 1, y)), float(side(x, y - 1) - side(x, y + 1))

    def gradient_at(self, px: float, py: float) -> tuple[float, float] | None:
        """FLOW_GRAD 1 and 3: the slope blended between the four cell centres round a world point."""
        fm, w = self.fm, self.fm.w
        fx, fy = px / CELL - 0.5, py / CELL - 0.5
        x0, y0 = math.floor(fx), math.floor(fy)
        tx, ty = fx - x0, fy - y0
        sx = sy = 0.0
        for cx, cy, wt in ((x0, y0, (1 - tx) * (1 - ty)), (x0 + 1, y0, tx * (1 - ty)),
                           (x0, y0 + 1, (1 - tx) * ty), (x0 + 1, y0 + 1, tx * ty)):
            if wt <= 0.0 or not fm.passable(cx, cy) or self.integration[cy * w + cx] >= UNREACHABLE:
                continue
            gx, gy = self.slope(cx, cy)
            sx += wt * gx
            sy += wt * gy
        g = math.hypot(sx, sy)
        if g <= 0.01:
            return None
        return sx / g, sy / g


class Sample:
    __slots__ = ("valid", "at_goal", "steer", "dist", "chain", "best")

    def __init__(self) -> None:
        self.valid = False
        self.at_goal = False
        self.steer = (0.0, 0.0)
        self.dist = 0.0
        self.chain: list[tuple[int, int]] = []
        self.best: tuple[int, int] | None = None


def floor_cell(v: float) -> int:
    return int(math.floor(v / CELL))


FUNNEL_STATS = [0, 0]          # samples, cells walked (chain plus portal scans)


def cardinal_chain(start: tuple[int, int], chain: list[tuple[int, int]]) -> list[tuple[int, int]]:
    """The chain with each diagonal step split in two through its x side cell (open: the direction
       rule took the diagonal only past two open side cells)."""
    out = [start]
    for c in chain:
        px, py = out[-1]
        if c[0] != px and c[1] != py:
            out.append((c[0], py))
        out.append(c)
    return out


def triarea2(a, b, c) -> float:
    return (c[0] - a[0]) * (b[1] - a[1]) - (b[0] - a[0]) * (c[1] - a[1])


def funnel_line(fm: FlowMap, pos: tuple[float, float], cells: list[tuple[int, int]], end: tuple[float, float],
                radius: float) -> list[tuple[float, float]]:
    """Portals across the open ground at every step of `cells`, pulled in by the body, then the simple
       stupid funnel (Mononen) from `pos` to `end`."""
    w = fm.w
    portals = [(pos, pos)]
    n = len(cells)
    walked = n
    for i in range(n - 1):
        (ax, ay), (bx, by) = cells[i], cells[i + 1]
        dx, dy = bx - ax, by - ay
        px, py = -dy, dx                                        # one side across the step
        # the shared edge's two ends, then grown each way while both rows stay open
        if dx:
            ex = (max(ax, bx)) * CELL
            lo, hi = (ex, ay * CELL), (ex, (ay + 1) * CELL)
        else:
            ey = (max(ay, by)) * CELL
            lo, hi = (ax * CELL, ey), ((ax + 1) * CELL, ey)
        grow = []
        for sign in (1, -1):
            k = 0
            while k < FLOW_FUNNEL_SCAN:
                sx, sy = sign * px * (k + 1), sign * py * (k + 1)
                walked += 2
                if not (fm.passable(ax + sx, ay + sy) and fm.passable(bx + sx, by + sy)):
                    break
                k += 1
            grow.append(k * CELL)
        # which end lies on the +perp side
        plus, minus = (hi, lo) if (hi[0] - lo[0]) * px + (hi[1] - lo[1]) * py > 0 else (lo, hi)
        plus = (plus[0] + px * grow[0], plus[1] + py * grow[0])
        minus = (minus[0] - px * grow[1], minus[1] - py * grow[1])
        # the bend's inside: the side the chain turns toward over four cells either way
        a0 = cells[max(0, i - 4)]
        a2 = cells[min(n - 1, i + 5)]
        turn = (bx - a0[0]) * (a2[1] - by) - (by - a0[1]) * (a2[0] - bx)
        # an end the scan ran out at is open ground, not a corner: no pull there
        off_plus = 0.0 if grow[0] >= FLOW_FUNNEL_SCAN * CELL else radius + FLOW_FUNNEL_MARGIN
        off_minus = 0.0 if grow[1] >= FLOW_FUNNEL_SCAN * CELL else radius + FLOW_FUNNEL_MARGIN
        if FLOW_FUNNEL_INSIDE and turn:
            # a wall end on the inside of the bend is pulled in further; which side is inside is
            # the sign of the chain's cross product, checked against the corner trace below
            if turn > 0 and off_plus:
                off_plus += FLOW_FUNNEL_INSIDE
            elif turn < 0 and off_minus:
                off_minus += FLOW_FUNNEL_INSIDE
        span = math.hypot(plus[0] - minus[0], plus[1] - minus[1])
        if span <= off_plus + off_minus:
            t = off_minus / (off_plus + off_minus) if off_plus + off_minus else 0.5
            mid = (minus[0] + (plus[0] - minus[0]) * t, minus[1] + (plus[1] - minus[1]) * t)
            plus = minus = mid
        else:
            ux_, uy_ = (plus[0] - minus[0]) / span, (plus[1] - minus[1]) / span
            plus = (plus[0] - ux_ * off_plus, plus[1] - uy_ * off_plus)
            minus = (minus[0] + ux_ * off_minus, minus[1] + uy_ * off_minus)
        portals.append((plus, minus))
    portals.append((end, end))
    FUNNEL_STATS[0] += 1
    FUNNEL_STATS[1] += walked
    # the simple stupid funnel; `left` is the +perp end
    pts = [pos]
    apex = left = right = pos
    ai = li = ri = 0
    i = 1
    while i < len(portals):
        pl, pr = portals[i]
        if triarea2(apex, right, pr) <= 0.0:
            if apex == right or triarea2(apex, left, pr) > 0.0:
                right, ri = pr, i
            else:
                pts.append(left)
                apex, ai = left, li
                left = right = apex
                li = ri = ai
                i = ai + 1
                continue
        if triarea2(apex, left, pl) >= 0.0:
            if apex == left or triarea2(apex, right, pl) < 0.0:
                left, li = pl, i
            else:
                pts.append(right)
                apex, ai = right, ri
                left = right = apex
                li = ri = ai
                i = ai + 1
                continue
        i += 1
    if pts[-1] != end:
        pts.append(end)
    return pts


def point_along(pts: list[tuple[float, float]], dist: float) -> tuple[float, float]:
    for a, b in zip(pts, pts[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        if seg >= dist and seg > 0:
            return a[0] + (b[0] - a[0]) * dist / seg, a[1] + (b[1] - a[1]) * dist / seg
        dist -= seg
    return pts[-1]


def sample_direction(fm: FlowMap, pos: tuple[float, float], goal: tuple[float, float],
                     anchor: tuple[int, int], radius: float = 0.0) -> Sample:
    """FlowFieldEngine::sampleDirection on the ground layer (FlowFieldPathfinder.cpp:2313)."""
    res = Sample()
    res.steer = goal
    w, h = fm.w, fm.h
    dxg, dyg = goal[0] - pos[0], goal[1] - pos[1]
    dist_goal_sq = dxg * dxg + dyg * dyg
    snap = CELL * 1.5                                       # kDirectGoalSnapDist
    if dist_goal_sq <= snap * snap:
        res.valid = True
        res.at_goal = dist_goal_sq <= (CELL * 0.5) ** 2
        res.dist = math.sqrt(dist_goal_sq)
        return res
    ux = max(0, min(w - 1, floor_cell(pos[0])))
    uy = max(0, min(h - 1, floor_cell(pos[1])))
    direct = CELL * 4.0                                     # kDirectApproachDist
    if dist_goal_sq <= direct * direct:
        egx = max(0, min(w - 1, floor_cell(goal[0])))
        egy = max(0, min(h - 1, floor_cell(goal[1])))
        if fm.line_clear(ux, uy, egx, egy):
            res.valid = True
            res.dist = math.sqrt(dist_goal_sq)
            return res
    field = fm.field(*anchor)
    integ = field.integration
    start = uy * w + ux
    if integ[start] == UNREACHABLE:
        near = fm.nearest_passable(ux, uy, 2)
        if near is not None:
            ux, uy = near
            start = uy * w + ux
        if integ[start] == UNREACHABLE:
            return res
    steps = max(LOOKAHEAD_STEPS, FLOW_PULL_CELLS, FLOW_AHEAD_CELLS, FLOW_MOUTH_CELLS, FLOW_FUNNEL_CELLS)
    chain: list[tuple[int, int]] = []
    hit_goal = False
    cx, cy, node = ux, uy, start
    for _ in range(steps):
        d = field.direction[node]
        if d == DIR_GOAL:
            hit_goal = True
            break
        cx, cy = cx + DX[d], cy + DY[d]
        node = cy * w + cx
        chain.append((cx, cy))
    res.chain = chain
    game_chain = chain[:LOOKAHEAD_STEPS]
    if hit_goal and len(chain) > LOOKAHEAD_STEPS:
        hit_goal = False                                    # the game's six steps did not reach it
    best = (ux, uy)
    if game_chain:
        best = game_chain[0]
        for k in range(len(game_chain) - 1, 0, -1):
            if fm.line_clear(ux, uy, *game_chain[k]):
                best = game_chain[k]
                break
    res.valid = True
    res.best = best
    if hit_goal and fm.line_clear(ux, uy, *anchor):
        res.dist = math.sqrt(dist_goal_sq)
        return res
    dist_rem = integ[start] * (CELL / CARDINAL_COST)

    if FLOW_FUNNEL_CELLS and len(chain) > LOOKAHEAD_STEPS and dist_rem > FLOW_FADE_FULL * CELL:
        # switch: the taut line through the chain's corridor, five cells along it
        last = chain[-1]
        end = goal if not chain or field.direction[last[1] * w + last[0]] == DIR_GOAL else \
            ((last[0] + 0.5) * CELL, (last[1] + 0.5) * CELL)
        pts = funnel_line(fm, pos, cardinal_chain((ux, uy), chain), end, radius)
        res.steer = point_along(pts, CELL * 5.0)
        res.dist = dist_rem
        res.chain = pts
        return res

    if (FLOW_MOUTH_CELLS and chain and fm.clearance[start] > FLOW_MOUTH_CLEAR
            and dist_rem > FLOW_FADE_FULL * CELL):
        # switch: aim into the passage the chain enters, once the hull can see that far in
        for k, (cx, cy) in enumerate(chain):
            if fm.clearance[cy * w + cx] <= FLOW_MOUTH_CLEAR:
                k = min(k + FLOW_MOUTH_DEPTH, len(chain) - 1)
                if fm.line_clear(ux, uy, *chain[k], width=FLOW_PULL_WIDTH):
                    res.steer = ((chain[k][0] + 0.5) * CELL, (chain[k][1] + 0.5) * CELL)
                    res.dist = dist_rem
                    res.best = chain[k]
                    return res
                break

    if FLOW_PULL_CELLS and chain:
        # switch: the farthest chain cell a body-wide line reaches, steered at directly
        for k in range(len(chain) - 1, -1, -1):
            if fm.line_clear(ux, uy, *chain[k], width=FLOW_PULL_WIDTH):
                if k >= 1:
                    px, py = (chain[k][0] + 0.5) * CELL, (chain[k][1] + 0.5) * CELL
                    res.steer = (px, py)
                    res.dist = dist_rem
                    res.best = chain[k]
                    return res
                break

    dir_x = dir_y = 0.0
    ch_x, ch_y = float(best[0] - ux), float(best[1] - uy)
    ch_len = math.hypot(ch_x, ch_y)
    if ch_len > 0.01:
        dir_x, dir_y = ch_x / ch_len, ch_y / ch_len
    if fm.clearance[start] >= 10 and FLOW_GRAD != 6 and not (FLOW_GRAD == 7 and fm.road is not None and fm.road[start]):
        g = field.gradient_at(*pos) if FLOW_GRAD in (1, 3, 5) else field.gradient(ux, uy)
        if (g is not None and FLOW_AHEAD_CELLS and len(chain) >= FLOW_AHEAD_CELLS
                and dist_rem > FLOW_FADE_FULL * CELL):
            # switch: half the gradient where the chain will be, so the turn starts early
            ahead = field.gradient(*chain[FLOW_AHEAD_CELLS - 1])
            if ahead is not None:
                bx, by = g[0] + ahead[0], g[1] + ahead[1]
                bl = math.hypot(bx, by)
                if bl > 0.01:
                    g = (bx / bl, by / bl)
        if (FLOW_GRAD in (10, 11) or (FLOW_GRAD == 12 and not fm.infantry)) and g is not None:
            # switch: follow the blended slope in one-cell steps and aim at where that ends up
            px, py = pos
            steps = 5 if FLOW_GRAD == 10 else 8
            for _ in range(steps):
                a = field.gradient_at(px, py)
                if a is None:
                    break
                nx, ny = px + a[0] * CELL, py + a[1] * CELL
                if not fm.passable(floor_cell(nx), floor_cell(ny)):
                    break
                px, py = nx, ny
            sx, sy = px - pos[0], py - pos[1]
            sl = math.hypot(sx, sy)
            if sl > 0.01 and fm.line_clear(ux, uy, floor_cell(px), floor_cell(py)):
                g = (sx / sl, sy / sl)
        if FLOW_GRAD == 8 and g is not None:
            # switch: the mean of the slope at the unit and at every chain cell
            sx, sy, n = g[0], g[1], 1
            for c in chain:
                a = field.gradient(*c)
                if a is not None:
                    sx, sy, n = sx + a[0], sy + a[1], n + 1
            sl = math.hypot(sx, sy)
            g = (sx / sl, sy / sl) if sl > 0.01 else None
        if g is not None and (ch_len < 0.01 or g[0] * dir_x + g[1] * dir_y >= 0.5):
            if FLOW_GRAD == 9 and ch_len >= 0.01:
                # switch: half the slope, half the line to the chain cell
                bx, by = g[0] + dir_x, g[1] + dir_y
                bl = math.hypot(bx, by)
                g = (bx / bl, by / bl)
            dir_x, dir_y = g
    if dir_x != 0.0 or dir_y != 0.0:
        look = CELL * 5.0
        base_x, base_y = pos[0] + dir_x * look, pos[1] + dir_y * look
        bx = max(0, min(w - 1, floor_cell(base_x)))
        by = max(0, min(h - 1, floor_cell(base_y)))
        if not fm.passable(bx, by):
            base_x, base_y = (best[0] + 0.5) * CELL, (best[1] + 0.5) * CELL
        cand_x, cand_y = base_x, base_y
        if dist_rem > CELL * 5.0 and FLOW_WALL_PUSH:
            perp_x, perp_y = -dir_y, dir_x
            probe, margin = 3, CELL * 2.5

            def span(sign: float) -> float:
                for s in range(1, probe + 1):
                    px = floor_cell(base_x + sign * perp_x * s * CELL)
                    py = floor_cell(base_y + sign * perp_y * s * CELL)
                    if not fm.passable(px, py):
                        return (s - 1) * CELL
                return (probe + 1) * CELL
            left, right = span(1.0), span(-1.0)
            push = 0.0
            if left < margin <= right:
                push = -(margin - left)
            elif right < margin <= left:
                push = margin - right
            if push != 0.0:
                sx, sy = base_x + perp_x * push, base_y + perp_y * push
                sgx = max(0, min(w - 1, floor_cell(sx)))
                sgy = max(0, min(h - 1, floor_cell(sy)))
                if fm.line_clear(ux, uy, sgx, sgy):
                    cand_x, cand_y = sx, sy
        cgx = max(0, min(w - 1, floor_cell(cand_x)))
        cgy = max(0, min(h - 1, floor_cell(cand_y)))
        if fm.line_clear(ux, uy, cgx, cgy):
            res.steer = (cand_x, cand_y)
            res.dist = dist_rem
            return res
    res.steer = ((best[0] + 0.5) * CELL, (best[1] + 0.5) * CELL)
    res.dist = dist_rem
    return res
