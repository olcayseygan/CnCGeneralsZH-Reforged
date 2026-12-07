"""corner.py's turn metric on a game log: the largest heading change over TURN_TRAVEL world units of
driving, from a -tracemove run's MOVETRACE lines, skipping the first SKIP_START of travel and the last
SKIP_GOAL before the goal, the same skips corner.py takes.

    python movetrace_turn.py <DebugLogFile.txt> <goal x> <goal y>
"""
import math
import sys

import corner


def turn_of(trail: list[tuple[float, float, float]], goal: tuple[float, float]) -> tuple[float, float]:
    """The worst heading change in degrees and the driven length, for (x, y, heading radians) points."""
    travelled = [0.0]
    for a, b in zip(trail, trail[1:]):
        travelled.append(travelled[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    worst, ahead = 0.0, 0
    for i, (x, y, facing) in enumerate(trail):
        if travelled[i] < corner.SKIP_START or math.hypot(x - goal[0], y - goal[1]) < corner.SKIP_GOAL:
            continue
        ahead = max(ahead, i)
        while ahead < len(trail) and travelled[ahead] - travelled[i] < corner.TURN_TRAVEL:
            ahead += 1
        if ahead >= len(trail):
            break
        change = (trail[ahead][2] - facing + math.pi) % (2.0 * math.pi) - math.pi
        worst = max(worst, abs(change))
    return math.degrees(worst), travelled[-1]


def main() -> None:
    log_path, goal = sys.argv[1], (float(sys.argv[2]), float(sys.argv[3]))
    trail = []
    with open(log_path, encoding="latin-1") as log:
        for line in log:
            if line.startswith("MOVETRACE "):
                fields = line[len("MOVETRACE "):].split(",")
                trail.append((float(fields[2]), float(fields[3]), math.radians(float(fields[13]))))
    if not trail:
        sys.exit(f"no MOVETRACE line in {log_path}")
    worst, length = turn_of(trail, goal)
    straight = math.hypot(goal[0] - trail[0][0], goal[1] - trail[0][1])
    print(f"CORNER TURN: worst {worst:.1f} deg over {corner.TURN_TRAVEL:.0f} units, "
          f"driven {length:.0f} against {straight:.0f} straight ({length / max(straight, 1.0):.3f})")


if __name__ == "__main__":
    main()
