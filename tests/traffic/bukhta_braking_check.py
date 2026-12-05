"""Compare same-lane braking on the straight Bukhta approach (10 ms recorder)."""
import argparse
from math import isfinite
from pathlib import Path

from bukhta_motion_check import rows


def limits(words):
    xy = list(map(float, words))
    if len(xy) != 8 or not all(map(isfinite, xy)):
        raise ValueError("Invalid footprint")
    return min(xy[::2]), max(xy[::2]), min(xy[1::2]), max(xy[1::2])


def measure(folder, case):
    leader, model = {"car": ("2540", "Avensis"), "truck": ("2542", "ScaniaR"),
                     "rig": ("2543", "Mack")}[case]
    front, back = "$$$_GHOST_" + leader, "$$$_GHOST_2539"
    loaded = {r[0]: r for r in rows(folder / "brake-load.txt")}
    if loaded[front][2] != model or loaded[back][2] != "Avensis":
        raise ValueError("Unexpected lead or following vehicle")
    if case == "truck" and float(loaded[front][3]) != 8000:
        raise ValueError("The truck did not accept the load")
    seeds = {r[1]: r for r in rows(folder / "seed-body.txt")}
    placed = int(seeds[front][0])
    if any(r[2:4] != ["0", "0"] or int(r[0]) != placed for r in (seeds[front], seeds[back])):
        raise ValueError("Drivers must start together with a lane-0 order")
    release = placed + 1088
    begin, end = placed + 2, release + 250
    boxes = {front: {}, back: {}}
    for tick, name, *coords in rows(folder / "corners.txt"):
        tick = int(tick)
        if name in boxes and begin <= tick <= end:
            boxes[name][tick] = limits(coords[:8])
    leading = boxes[front]
    ptrs = {(int(t), n): ptr for t, ptr, _, n in rows(folder / "actor-tags.txt")
            if n in boxes and begin <= int(t) <= end}
    tail = {}
    if case == "rig":
        attached = next(r for r in rows(folder / "brake-rig.txt") if r[0] == "attached")
        if attached[2] != attached[3] or float(attached[4]) != 8000:
            raise ValueError("Missing coupled 8 t payload")
        for t, tractor, trailer, kg, *coords in rows(folder / "tail-box.txt"):
            tick = int(t)
            if begin <= tick <= end:
                if (tractor, trailer) != tuple(attached[1:3]) or float(kg) != 8000 or tractor != ptrs[tick, front]:
                    raise ValueError(f"Changed rig at {tick}")
                tail[tick] = limits(coords)
        leading = tail

    follower = boxes[back]
    gaps = {}
    for t in range(begin, end + 1):
        a, b = leading[t], follower[t]
        if min(a[1], b[1]) <= max(a[0], b[0]):
            raise ValueError(f"Vehicles no longer share the lane at {t}")
        gaps[t] = a[2] - b[3]  # The straight's northbound tangent is +Y.
    if abs(gaps[begin] - 26.27) > .25:
        raise ValueError("Initial bumper gap differs from the paired scenario")
    # Check the actual lead trajectory, independent of the scripted speed request.
    lead_y = lambda t: leading[t][2]
    if not .34 < lead_y(begin + 20) - lead_y(begin + 10) < .46:
        raise ValueError("Leader was not moving before braking")
    stop = placed + 215
    if max(abs(lead_y(t) - lead_y(stop)) for t in range(stop, release + 1)) > .003:
        raise ValueError("Leader moved through the hold")
    if not 9.8 < lead_y(end) - lead_y(release) < 10.1:
        raise ValueError("Leader failed to pull away at the prescribed speed")
    gaps_at_rest = [gaps[t] for t in range(release - 100, release + 1)]
    if max(gaps_at_rest) - min(gaps_at_rest) > .003:
        raise ValueError("Follower failed to stop behind the leader")
    nose = lambda t: follower[t][3]
    restart = next((t for t in range(release + 1, end + 1) if nose(t) - nose(release) >= .10), None)
    if restart is None:
        raise ValueError(f"Follower did not restart behind {model}")
    braking = max((2 * nose(t) - nose(t - 10) - nose(t + 10)) / .1**2
                  for t in range(placed + 108, placed + 308))
    for tick, a, b, *_ in rows(folder / "impulses.txt"):
        t = int(tick)
        if begin <= t <= end:
            leaders = {ptrs[t, front]}
            if case == "rig":
                leaders.add(attached[2])
            if ptrs[t, back] in (a, b) and leaders.intersection((a, b)):
                raise ValueError(f"Follower contact at {t}")
    result = (min(gaps_at_rest), min(gaps.values()), (restart-release)*.01, nose(end)-nose(release), braking)
    print(f"{model}: rest {result[0]:.3f} m, minimum {result[1]:.3f} m, "
          f"0.1 m after {result[2]:.2f} s, travel in 2.5 s {result[3]:.3f} m, "
          f"peak deceleration during braking (100 ms speed averages) {result[4]:.2f} m/s²")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("car", "truck", "rig"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    results = [measure(getattr(args, case), case) for case in ("car", "truck", "rig")]
    reference = results[0][0]
    # In these matched straight approaches the accepted car trace loses at
    # most 1.064 m/s between consecutive 100 ms averages in the brake phase.
    # A mask driven directly by unfiltered road velocity lost 6.84 m/s.
    passed = 14.9 <= reference <= 15.2 and all(
        abs(rest - reference) <= .15 and closest >= 14.8 and restart < .8
        and travel > 5 and braking <= 12.0
        for rest, closest, restart, travel, braking in results)
    raise SystemExit(0 if passed else 1)
