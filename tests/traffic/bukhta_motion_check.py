"""Check a fixed-clock Bukhta trace. Pass the private run's game directory."""
import argparse
from collections import defaultdict
from itertools import pairwise
from math import dist, hypot
from pathlib import Path


def rows(path):
    with path.open(encoding="utf8") as source:
        for line in source:
            # The diagnostic exits on the last body sample. Other streams can end mid-row.
            if not line.endswith("\n"):
                break
            yield line.split()


def check(folder, step_ms, seconds):
    names = {(int(t), ptr, model): name
             for t, ptr, model, name in rows(folder / "actor-tags.txt")}
    actors = defaultdict(dict)
    for _, tick, ptr, model, mode, *values in rows(folder / "hop.txt"):
        t = int(tick)
        name = names.get((t, ptr, model))
        if name:
            actors[name][t] = ((ptr, model), tuple(map(float, values[:3])),
                               tuple(map(float, values[3:])))

    road_steps = set()
    lane_offsets = []
    for row in rows(folder / "roadframe.txt"):
        tick, ptr, model, name = row[:4]
        road_steps.add((int(tick), name, ptr))
        if name == "$$$_GHOST_2542" and 2000 <= int(tick) * step_ms <= 7500 and int(row[11]) == 2:
            lane_offsets.append(float(row[14]))

    reversals = 0
    max_side = 0.0
    for name, samples in actors.items():
        previous_delta = None
        for (old_tick, old), (tick, new) in pairwise(samples.items()):
            if tick != old_tick + 1 or old[0] != new[0]:
                previous_delta = None
                continue
            delta = tuple(b - a for a, b in zip(old[1], new[1]))
            if previous_delta is not None:
                a, b = hypot(*previous_delta), hypot(*delta)
                dot = sum(x * y for x, y in zip(previous_delta, delta))
                ahead = sum(x * y for x, y in zip(previous_delta, old[2]))
                back = sum(x * y for x, y in zip(delta, old[2]))
                if min(a, b) > 0.001 and ahead > 0 > back and dot < -0.8 * a * b:
                    reversals += 1
            previous_delta = delta
            if tick > 4 and (tick - 1, name, old[0][0]) in road_steps:
                fx, fy = old[2][:2]
                side = abs(delta[0] * fy - delta[1] * fx) / hypot(fx, fy)
                max_side = max(max_side, side)

    print(f"Forward/backward reversals above 1 mm: {reversals}")
    print(f"Largest lateral road-driven body step: {max_side:.4f} m")
    print(f"Furthest offset during model 18's outside-lane request: {max(lane_offsets):.3f} m")
    passed = reversals == 0 and max_side < 0.1 and max(lane_offsets) > 6.0
    for lead, rear in [(2541, 2542), (2542, 2543)]:
        front = actors[f"$$$_GHOST_{lead}"]
        back = actors[f"$$$_GHOST_{rear}"]
        gaps = [dist(front[t][1], back[t][1])
                for t in range(10000 // step_ms, 15000 // step_ms + 1)]
        travel = dist(back[16000 // step_ms + 1][1], back[35000 // step_ms][1])
        print(f"{lead}/{rear} centre gap: {min(gaps):.3f}..{max(gaps):.3f} m, "
              f"later follower displacement: {travel:.3f} m")
        passed &= min(gaps) >= 18 and max(gaps) <= 25 and travel > 1
    return passed and set(actors["$$$_LIVE_0_0"]) == set(range(1, seconds * 1000 // step_ms + 1))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--step-ms", type=int, choices=(10, 20), default=10)
    parser.add_argument("--seconds", type=int, choices=(36, 66), default=36)
    args = parser.parse_args()
    raise SystemExit(0 if check(args.folder, args.step_ms, args.seconds) else 1)
