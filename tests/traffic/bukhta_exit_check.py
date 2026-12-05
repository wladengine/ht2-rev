"""Check the queue on the approach to the pinned Bukhta exit in a private fixed-clock trace."""
import argparse
from math import dist
from pathlib import Path

from bukhta_motion_check import rows


def check(folder, opposing):
    fixture = list(rows(folder / "depot.txt"))
    starts = {r[2]: r for r in fixture if r[0] == "start"}
    names = {r[3] for r in starts.values()}
    expected = {"$$$_GHOST_2540", "$$$_GHOST_2539"} if opposing else {"$$$_GHOST_2540"}
    if names != expected:
        raise ValueError("Wrong pinned vehicles")
    release = min(int(r[1]) for r in starts.values()) + 3000
    released = {r[2] for r in fixture if r[0] == "release" and int(r[1]) == release}
    if released != set(starts):
        raise ValueError("Missing release")
    pinned = {ptr: 0 for ptr in starts}
    last_tick = 0
    for _, t, ptr, _, _, x, y, _, _, heading_y, _ in rows(folder / "hop.txt"):
        t = int(t)
        last_tick = max(t, last_tick)
        if ptr in starts and int(starts[ptr][1]) < t < release:
            origin = tuple(map(float, starts[ptr][-2:]))
            if dist((float(x), float(y)), origin) > 0.15 or float(heading_y) * (-1 if opposing else 1) < 0.9:
                raise ValueError("Obstacle moved or faced the wrong way during hold")
            pinned[ptr] += 1
    if last_tick != 18000 or any(n != release - int(starts[p][1]) - 1 for p, n in pinned.items()):
        raise ValueError("Incomplete hold or 180 s replay")

    cohort = {f"$$$_GHOST_{n}" for n in range(2539, 2547)}
    entrance = {}
    exits = {}
    for r in rows(folder / "lane-agents.txt"):
        t, name = int(r[0]), r[1]
        if name not in cohort:
            continue
        x, y = map(float, r[-3:-1])
        if t == release and 750 <= int(r[5]) <= 753 and -1775 < x < -1705 and 3820 < y < 3945:
            entrance[name] = y
        if -1726 < x < -1708 and 3945 <= y < 3960:
            exits.setdefault(name, t)
    if set(entrance) != cohort:
        raise ValueError("Approach cohort missing at release")
    print("Crossing updates:", {name[-4:]: exits.get(name) for name in sorted(cohort)})
    if set(exits) != cohort or min(exits.values()) <= release:
        return False

    # Resolve body pointers at each impulse so that re-use after streaming cannot alias identities.
    encounters = {}
    impulses = folder / "pair-impulses.txt"
    if impulses.exists():
        for t, a, b, x, y in rows(impulses):
            if int(t) <= max(exits.values()) and -1775 < float(x) < -1705 and 3830 < float(y) < 3945:
                encounters.setdefault(int(t), []).append((a, b))
    tags = {}
    for t, ptr, _, name in rows(folder / "actor-tags.txt"):
        if int(t) in encounters and name in cohort:
            tags[int(t), ptr] = name
    pair_hits = {(t, tags[t, a], tags[t, b]) for t, pairs in encounters.items() for a, b in pairs
                 if (t, a) in tags and (t, b) in tags and tags[t, a] != tags[t, b]}
    print(f"Last exit {(max(exits.values()) - release) / 100:.2f} s after release, "
          f"cohort contact updates in the approach: {len({t for t, _, _ in pair_hits})}")
    return not pair_hits


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--opposing", action="store_true")
    args = parser.parse_args()
    try:
        passed = check(args.folder, args.opposing)
    except (OSError, ValueError) as exc:
        parser.exit(2, f"Insufficient fixture coverage: {exc}\n")
    raise SystemExit(0 if passed else 1)
