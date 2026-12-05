"""Compare a real slot write during a node-811 turn with a fresh physical replay."""
import argparse
from math import dist, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


def samples(folder, names):
    frames = {name: {} for name in names}
    boxes = {name: {} for name in names}
    for r in rows(folder / "wheel-slot.txt"):
        if r[1] in frames:
            values = tuple(map(float, r[19:25]))
            if not all(map(isfinite, values)):
                raise ValueError("Nonfinite wheel sample")
            frames[r[1]][int(r[0])] = (tuple(map(int, r[2:6])), values[:3], values[3:])
    for r in rows(folder / "corners.txt"):
        if r[1] in boxes:
            xy = tuple(map(float, r[2:10]))
            if len(xy) != 8 or not all(map(isfinite, xy)):
                raise ValueError("Invalid body outline")
            boxes[r[1]][int(r[0])] = list(zip(xy[::2], xy[1::2]))
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Missing final simulation update")
    return frames, boxes


def passage(folder, boxes, names, start):
    exits = {}
    for name in names:
        exits[name] = next(t for t, box in boxes[name].items() if t >= start and
                           all(y < 1235 and abs(x - 348) < 20 for x, y in box))
    end = max(exits.values())
    gap = min(margin(boxes[names[0]][t], boxes[names[1]][t]) for t in range(start, end + 1))
    ids = {(int(t), ptr): name for t, ptr, _, name in rows(folder / "actor-tags.txt") if name in boxes}
    for t, a, b, *_ in rows(folder / "impulses.txt"):
        tick = int(t)
        if start <= tick <= end and {ids.get((tick, a)), ids.get((tick, b))} == set(names):
            raise ValueError(f"Pair collision at {tick}")
    return [exits[n] - start for n in names], gap


def check(write, read):
    if write.resolve() == read.resolve():
        raise ValueError("Two independent processes are required")
    roles = sorted((int(r[1]), r[2]) for r in rows(write / "encounter.txt") if r[0] == "role")
    names = [n for role, n in roles if role in (0, 1)]
    if len(set(names)) != 2 or (read / "observed-names.txt").read_text().split()[:2] != names:
        raise ValueError("Different drivers after loading")
    saved = 600
    active = {r[2] for r in rows(write / "stream-body.txt") if r[:2] == ["before", str(saved)] and r[3] == "1"}
    if any(n not in active for n in names):
        raise ValueError("One of the cars was already streamed out at save time")
    continuous, full_boxes = samples(write, names)
    resumed, new_boxes = samples(read, names)
    beginning = min(resumed[names[0]])
    if beginning != min(resumed[names[1]]) or not 1 <= beginning <= 5:
        raise ValueError("Unexpected startup sequence")
    for i, n in enumerate(names):
        state, pose, vel = continuous[n][saved]
        init_state, init_pose, _ = resumed[n][beginning]
        moving_state, _, moving_vel = resumed[n][beginning + 1]
        if (state[0], state[1], state[3]) != ((23, 4)[i], 1, (2, 1)[i]) or dist(vel, (0, 0, 0)) < 5:
            raise ValueError(f"Invalid saved physical approach for {n}")
        if moving_state != state or init_state[0] != state[0] or dist(pose, init_pose) > .05:
            raise ValueError(f"Wrong model, control mode, lane or initial pose for {n}")
        if dist(vel, moving_vel) > .25:
            raise ValueError(f"Velocity reset at first wheel integration for {n}")
        peak = max(dist(continuous[n][saved + t][1], resumed[n][beginning + t][1]) for t in range(101))
        if peak > .5:
            raise ValueError(f"First-second trajectory differs by {peak:.3f} m for {n}")
        print(f"{n}: loaded in lane {state[3]}, initial velocity error {dist(vel, moving_vel):.3f} m/s, "
              f"maximum first-second position difference {peak:.3f} m")
    a, gap = passage(write, full_boxes, names, saved)
    b, new_gap = passage(read, new_boxes, names, beginning)
    if not (a[1] < a[0] and b[1] < b[0] and min(gap, new_gap) > 1 and
            all(abs(x - y) <= 15 for x, y in zip(a, b))):
        raise ValueError(f"Passage after reload differs: {a}/{b}, clearances {gap:.3f}/{new_gap:.3f}")
    print(f"Through/side clearance after {a} and {b} ticks, least pair margin {gap:.3f}/{new_gap:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("write", type=Path)
    parser.add_argument("read", type=Path)
    check(**vars(parser.parse_args()))
