"""Check simultaneous traffic in a silent 10 ms Bukhta encounter recording."""
import argparse
from itertools import combinations, product
from math import hypot, isfinite
from pathlib import Path

from bukhta_motion_check import rows


def margin(a, b):
    """Signed separating-axis margin for two projected rectangular footprints."""
    gaps = []
    for box in (a, b):
        for p, q in zip(box[:2], box[1:3]):
            x, y = q[1] - p[1], p[0] - q[0]
            length = hypot(x, y)
            if length < 0.1:
                raise ValueError("Degenerate body footprint")
            u = [x * px + y * py for px, py in a]
            v = [x * px + y * py for px, py in b]
            gaps.append(max(min(u) - max(v), min(v) - max(u)) / length)
    return max(gaps)


def check(folder, scenario):
    moving = scenario == "moving"
    south = ("2538", "2539") if moving else ()
    north = ("2541", "2542") if moving else ("2540", "2541", "2542")
    names = {"$$$_GHOST_" + i: i for i in south + north}
    seeds = {r[1]: r for r in rows(folder / "seed-body.txt")}
    if set(seeds) != set(names) or any(int(r[0]) != 12 for r in seeds.values()):
        raise ValueError("Missing simultaneous placement")
    for n, r in seeds.items():
        lane = 0 if moving else north.index(names[n])
        if int(r[2]) != lane or (not moving and (float(r[4]) != 24 or int(r[3]) != 0)):
            raise ValueError("Wrong initial lanes or turn command")
    paths = {r[1]: [int(h.split("/")[1]) for h in r[2:]] for r in rows(folder / "encounter.txt")
             if r[0] == "placed"}
    for n, i in names.items():
        expected = [741, 740, -1] if i in south else ([755, 754] if moving else []) + [753, 752, 751, 750]
        if paths.get(n, [])[:len(expected)] != expected:
            raise ValueError(f"Wrong route for {i}")

    ids = {(int(t), ptr): names[n] for t, ptr, _, n in rows(folder / "actor-tags.txt") if n in names}
    tracks = {i: {} for i in names.values()}
    last = 0
    for _, tick, ptr, _, _, x, y, _, _, fy, _ in rows(folder / "hop.txt"):
        last = int(tick)
        i = ids.get((last, ptr))
        if i and last >= 14:
            tracks[i][last] = tuple(map(float, (x, y, fy)))
    if last != 13500:
        raise ValueError("Incomplete 135 s recording")
    exits = {}
    for i, track in tracks.items():
        direction = -1 if i in south else 1
        gate, left, right = (3785, -1785, -1760) if i in south else (3945, -1730, -1704)
        for t in range(15, last + 1):
            if t not in track or t-1 not in track:
                raise ValueError(f"Lost body {i} at {t} before exit")
            x, y, _ = track[t]
            if direction * (track[t-1][1] - gate) < 0 <= direction * (y - gate) and left < x < right:
                exits[i] = t
                break
        if i not in exits:
            raise ValueError(f"Driver {i} failed to cross its exit")
    print("Exit ticks", sorted(exits.items(), key=lambda item: item[1]))
    if moving:
        moved = set()
        for s, n in product(south, north):
            for t in range(24, min(exits[s], exits[n]) + 1):
                a, b = tracks[s], tracks[n]
                if a[t-1][1] >= b[t-1][1] and a[t][1] < b[t][1]:
                    if a[t][2] > -0.55 or b[t][2] < 0.55:
                        raise ValueError(f"Misoriented encounter {s}/{n} at {t}")
                    moving_pair = a[t-10][1] - a[t][1] > 0.12 and b[t][1] - b[t-10][1] > 0.12
                    if moving_pair:
                        moved.update((s, n))
                    print("Opposing pass", s, n, t, "both moving" if moving_pair else "one slow or stopped")
                    break
            else:
                raise ValueError(f"Missing opposing pass {s}/{n}")

        if moved != set(south + north):
            raise ValueError("Each driver must meet at least one moving opponent while advancing")

    frames = {}
    for tick, name, *coords in rows(folder / "corners.txt"):
        i, t = names.get(name), int(tick)
        if i and 14 <= t <= exits[i]:
            v = list(map(float, coords))
            if len(v) != 10 or not all(map(isfinite, v)):
                raise ValueError("Invalid footprint")
            frames.setdefault(t, {})[i] = (list(zip(v[:8:2], v[1:8:2])), v[8], v[9])
    worst = (float("inf"),)
    for t in range(14, max(exits.values()) + 1):
        frame = frames.get(t, {})
        if set(frame) != {i for i in exits if t <= exits[i]}:
            raise ValueError(f"Missing footprint at {t}")
        for a, b in combinations(sorted(frame), 2):
            pa, za, ha = frame[a]
            pb, zb, hb = frame[b]
            if max(za, zb) <= min(ha, hb):
                worst = min(worst, (margin(pa, pb), t, a, b))
    hits = set()
    for tick, a, b, _, _ in rows(folder / "impulses.txt"):
        t = int(tick)
        a, b = ids.get((t, a)), ids.get((t, b))
        if a and b and a != b and 14 <= t <= min(exits[a], exits[b]):
            hits.add((t, *sorted((a, b))))
    print("Smallest footprint margin (m, tick, drivers)", worst)
    print("Pair contact ticks", len(hits), "first", min(hits) if hits else None)
    yields = set()
    for t, _, a, b, _, proposed, allowed in rows(folder / "giveway.txt"):
        if a in names and b in names and 14 <= int(t) <= min(exits[names[a]], exits[names[b]]):
            if float(allowed) < float(proposed):
                yields.add((names[a], names[b]))
    print("Road-following concessions (follower, leader)", sorted(yields))
    if moving and (exits[south[1]] <= exits[south[0]] or exits[north[1]] <= exits[north[0]]
                   or (north[1], north[0]) not in yields):
        raise ValueError("Lost queue order or missing inbound following")

    if not moving:
        # All three bodies must actually advance on the same bend together.
        if not any(all(3850 < tracks[i][t][1] < 3880 and tracks[i][t][1] - tracks[i][t-10][1] > 0.12
                       for i in north) for t in range(24, min(exits.values()))):
            raise ValueError("Three moving bodies never shared the bend")
        holds = set()
        for tick, a, b, *_ in rows(folder / "merge-hold.txt"):
            if a in names and b in names and 14 <= int(tick) < min(exits[names[a]], exits[names[b]]):
                holds.add((names[a], names[b]))
        print("Road merge holds (driver, neighbour)", sorted(holds))
    if worst[0] < -0.02 or hits:
        return False
    if not moving:
        sides = set()
        for tick, a, b, _ in rows(folder / "side-pair.txt"):
            if a in names and b in names and 14 <= int(tick) < min(exits[names[a]], exits[names[b]]):
                sides.add((names[a], names[b]))
        print("Physical lane holds (driver, neighbour)", sorted(sides))
        if ("2541", "2542") not in sides:
            raise ValueError("Middle driver never held its lane alongside the outer driver")
    return True


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("scenario", choices=("moving", "three"))
    args = parser.parse_args()
    try:
        ok = check(args.folder, args.scenario)
    except (ValueError, OSError) as error:
        parser.exit(2, f"Encounter check failed: {error}\n")
    raise SystemExit(0 if ok else 1)
