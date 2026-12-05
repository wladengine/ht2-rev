"""Check the Mack and 8 t tanker through road 732 and its 3 m exit connector."""
import argparse
from collections import defaultdict
from math import ceil, dist, floor, hypot, isfinite
from pathlib import Path

from bukhta_motion_check import rows


DRIVER = "$$$_GHOST_2543"
EXIT_Y = 3803.5


def road_cells(path):
    """Index quadrilaterals of the measured road ribbon in 8 m squares."""
    sections = defaultdict(list)
    for edge, obj, seg, index, x, y, vx, vy, width in rows(path):
        x, y, vx, vy, width = map(float, (x, y, vx, vy, width))
        scale = width * 0.5 / hypot(vx, vy)
        key = (int(edge), int(obj), int(seg))
        if int(index) != len(sections[key]) or not all(map(isfinite, (x, y, scale))):
            raise ValueError("Invalid road sample")
        sections[key].append(((x - vy * scale, y + vx * scale),
                              (x + vy * scale, y - vx * scale)))
    if {key[0] for key in sections} != {732, 754, 753}:
        raise ValueError("Missing approach, connector or outgoing road")
    bins = defaultdict(list)
    for section in sections.values():
        if len(section) != 65:
            raise ValueError("Incomplete road cross sections")
        for (a, b), (c, d) in zip(section, section[1:]):
            quad = a, b, d, c
            xs, ys = zip(*quad)
            for ix in range(floor(min(xs) / 8), floor(max(xs) / 8) + 1):
                for iy in range(floor(min(ys) / 8), floor(max(ys) / 8) + 1):
                    bins[ix, iy].append(quad)
    return bins


def on_road(bins, x, y):
    for quad in bins[floor(x / 8), floor(y / 8)]:
        cross = [(b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])
                 for a, b in zip(quad, quad[1:] + quad[:1])]
        if min(cross) >= -0.0001 or max(cross) <= 0.0001:
            return True
    return False


def crossing(samples, bins, start, label):
    for expected, (tick, corners) in enumerate(samples, start):
        if tick != expected or not all(isfinite(v) for point in corners for v in point):
            raise ValueError(f"Missing update or invalid {label} footprint at {expected}")
        if tick == start and max(y for _, y in corners) > 3700:
            raise ValueError(f"{label} did not start before the bend")
        for a, b in zip(corners, corners[1:] + corners[:1]):
            count = ceil(dist(a, b) / 0.5)
            if not count:
                raise ValueError(f"Degenerate {label} footprint")
            for j in range(count):
                x = a[0] + (b[0] - a[0]) * j / count
                y = a[1] + (b[1] - a[1]) * j / count
                if not on_road(bins, x, y):
                    raise ValueError(f"{label} outside the pavement at tick {tick}, ({x:.3f}, {y:.3f})")
        if min(y for _, y in corners) > EXIT_Y:
            return tick
    raise ValueError(f"{label} did not clear road 754")


def footprint(values):
    xy = tuple(map(float, values))
    return list(zip(xy[::2], xy[1::2]))


def check(folder, ribbon):
    bins = road_cells(ribbon or folder / "bend-ribbon.txt")
    rig = list(rows(folder / "brake-rig.txt"))
    if not any(r[:4] == ["check", "29", "41", "0"] for r in rig):
        raise ValueError("Native coupling checks did not accept the Mack and tanker")
    tractor, tank = next(r[1:3] for r in rig if r[0] == "native")
    trailer = []
    for r in rows(folder / "tail-box.txt"):
        if r[1:3] != [tractor, tank] or float(r[3]) != 8000.0:
            raise ValueError("Coupling or load changed")
        trailer.append((int(r[0]), footprint(r[4:12])))
    if not trailer:
        raise ValueError("No articulated body observations")
    start = trailer[0][0]
    cab = ((int(r[0]), footprint(r[2:10])) for r in rows(folder / "corners.txt")
           if r[1] == DRIVER and int(r[0]) >= start)
    nose_exit = crossing(cab, bins, start, "tractor")
    tail_exit = crossing(trailer, bins, start, "tanker")
    if tail_exit <= nose_exit:
        raise ValueError("Rear body did not follow the tractor through the connector")
    pins = [(int(r[0]), dist(tuple(map(float, r[2:5])), tuple(map(float, r[5:8]))))
            for r in rows(folder / "saddle.txt") if start <= int(r[0]) <= tail_exit]
    if [t for t, _ in pins] != list(range(start, tail_exit + 1)) or any(
            not isfinite(gap) or gap > 0.5 for _, gap in pins):
        raise ValueError("Missing joint update or separated kingpin")
    print(f"Tractor cleared at {nose_exit}, tanker at {tail_exit}, "
          f"maximum 3D saddle separation {max(gap for _, gap in pins):.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--ribbon", type=Path, help="Same road survey for an earlier recorder")
    args = parser.parse_args()
    check(args.folder, args.ribbon)
