"""Check the 755 -> 754 narrowing with a free or occupied receiving lane at 10 ms."""
import argparse
from math import isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


TRUCK = "$$$_GHOST_2542"
CAR = "$$$_GHOST_2541"


def edge_clearance(box):
    # Clip the footprint to the 4 m half-width section, including the nose
    # crossing the change of width before the driver's road anchor reaches it.
    x_at_gate = [x for x, y in box if 3800 <= y <= 3830]
    for (x1, y1), (x2, y2) in zip(box, box[1:] + box[:1]):
        for gate in (3800, 3830):
            if min(y1, y2) < gate < max(y1, y2):
                x_at_gate.append(x1 + (x2 - x1) * (gate - y1) / (y2 - y1))
    if x_at_gate:
        return -1765.5 - max(x_at_gate)


def check(folder, busy):
    seeds = {r[1]: r for r in rows(folder / "seed-body.txt")}
    expected = {TRUCK: 1, CAR: 0} if busy else {TRUCK: 1}
    if set(seeds) != set(expected) or any(
            int(seeds[name][0]) != 12 or list(map(int, seeds[name][2:4])) != [lane, lane]
            for name, lane in expected.items()):
        raise ValueError("Wrong starting drivers or lanes")
    paths = {r[1]: r[2:5] for r in rows(folder / "encounter.txt") if r[0] == "placed"}
    if any(paths.get(name) != ["1067/755/0", "1072/754/0", "553/753/0"] for name in expected):
        raise ValueError("Wrong approach route")

    frames = {}
    for t, name, *coords in rows(folder / "corners.txt"):
        if name in expected and int(t) >= 14:
            v = list(map(float, coords))
            if len(v) != 10 or not all(map(isfinite, v)):
                raise ValueError("Invalid body footprint")
            frames.setdefault(int(t), {})[name] = list(zip(v[:8:2], v[1:8:2]))
    entered, cleared = {}, {}
    worst = float("inf")
    separation = float("inf")
    for t in range(14, max(frames) + 1):
        frame = frames[t]
        for name in expected:
            if name in cleared:
                continue
            box = frame[name]
            ys = [y for _, y in box]
            if t == 14 and max(ys) >= 3800:
                raise ValueError("Vehicle starts inside the narrowing")
            if max(ys) >= 3800:
                entered.setdefault(name, t)
            if min(ys) > 3810:
                cleared[name] = t
            room = edge_clearance(box)
            if room is not None:
                worst = min(worst, room)
        if busy and CAR in frame and TRUCK in frame:
            separation = min(separation, margin(frame[TRUCK], frame[CAR]))
        if len(cleared) == len(expected):
            break
    print(f"Front entry {entered}, rear passage {cleared}, minimum outer body clearance {worst:.3f} m")
    if busy:
        print(f"Minimum body separation {separation:.3f} m")
    if cleared.keys() != expected.keys() or not isfinite(worst) or worst < 0:
        raise ValueError("Incomplete passage or footprint beyond the edge")
    if busy:
        holds = [int(t) for t, merger, receiver, *_ in rows(folder / "merge-hold.txt")
                 if merger == TRUCK and receiver == CAR and 14 <= int(t) < entered[CAR]]
        if not holds:
            raise ValueError("No recorded yield to the receiving car")
        # Measure speed over 250 ms on the straight. Verify a substantial
        # slowdown upstream and a restart once the receiving car has gone by.
        centres = {t: sum(y for _, y in frame[TRUCK]) / 4 for t, frame in frames.items()
                   if TRUCK in frame and t <= cleared[TRUCK]}
        speeds = {t: (y - centres[t - 25]) / 0.25 for t, y in centres.items() if t - 25 in centres}
        before = [v for t, v in speeds.items() if 3765 < centres[t] < 3790 and t < entered[CAR]]
        after = [v for t, v in speeds.items() if entered[CAR] < t < entered[TRUCK]]
        if not before or min(before) < -0.01 or min(before) >= 1 or not after or max(after) < 4:
            raise ValueError("Missing approach braking or release")
        print(f"Lowest 250 ms approach speed {min(before):.2f} m/s")
    if busy and (entered[CAR] >= entered[TRUCK] or separation <= 0):
        raise ValueError("Lost receiving-lane priority or overlapping bodies")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("free", type=Path)
    parser.add_argument("busy", type=Path)
    args = parser.parse_args()
    check(args.free, False)
    check(args.busy, True)
