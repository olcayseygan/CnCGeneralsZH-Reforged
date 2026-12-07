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
# FLOW_AHEAD_CELLS: read the gradient at the cell this far down the chain instead of the unit's own,
# and blend it in half and half, so the turn starts before the unit reaches the corner.
FLOW_AHEAD_CELLS: int = 0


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
                if not fm.infantry and clear[n] < CLEARANCE_WALL_MAX:
                    step += penalty[clear[n]]
                if corner is not None and corner[n] <= FLOW_CORNER_CELLS:
                    step += FLOW_CORNER_COST * (FLOW_CORNER_CELLS + 1 - corner[n]) // FLOW_CORNER_CELLS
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
                        cells.append((i, opens))
        for _ in range(FLUID_PASSES):
            for i, opens in cells:
                wall = integ[i] + WALL_REFLECT_PUSH
                total = 0
                for o in opens:
                    total += integ[i + o] if o else wall
                avg = (total + 2) >> 2
                integ[i] = 1 if avg < 1 else (MAX_VALID if avg > MAX_VALID else avg)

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
        """sampleDirection's central difference, a shut or unreached side reading as the cell."""
        fm, w = self.fm, self.fm.w
        integ = self.integration
        i = y * w + x
        c = integ[i]

        def side(nx: int, ny: int) -> int:
            if fm.passable(nx, ny) and integ[ny * w + nx] < UNREACHABLE:
                return integ[ny * w + nx]
            return c
        gx = float(side(x - 1, y) - side(x + 1, y))
        gy = float(side(x, y - 1) - side(x, y + 1))
        g = math.hypot(gx, gy)
        if g <= 0.01:
            return None
        return gx / g, gy / g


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


def sample_direction(fm: FlowMap, pos: tuple[float, float], goal: tuple[float, float],
                     anchor: tuple[int, int]) -> Sample:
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
    steps = max(LOOKAHEAD_STEPS, FLOW_PULL_CELLS, FLOW_AHEAD_CELLS)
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
    if fm.clearance[start] >= 10:
        g = field.gradient(ux, uy)
        if g is not None and FLOW_AHEAD_CELLS and len(chain) >= FLOW_AHEAD_CELLS:
            # switch: half the gradient where the chain will be, so the turn starts early
            ahead = field.gradient(*chain[FLOW_AHEAD_CELLS - 1])
            if ahead is not None:
                bx, by = g[0] + ahead[0], g[1] + ahead[1]
                bl = math.hypot(bx, by)
                if bl > 0.01:
                    g = (bx / bl, by / bl)
        if g is not None and (ch_len < 0.01 or g[0] * dir_x + g[1] * dir_y >= 0.5):
            dir_x, dir_y = g
    if dir_x != 0.0 or dir_y != 0.0:
        look = CELL * 5.0
        base_x, base_y = pos[0] + dir_x * look, pos[1] + dir_y * look
        bx = max(0, min(w - 1, floor_cell(base_x)))
        by = max(0, min(h - 1, floor_cell(base_y)))
        if not fm.passable(bx, by):
            base_x, base_y = (best[0] + 0.5) * CELL, (best[1] + 0.5) * CELL
        cand_x, cand_y = base_x, base_y
        if dist_rem > CELL * 5.0:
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
