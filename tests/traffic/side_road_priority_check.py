"""Check two ordinary graph drivers at a side entrance against their solo controls."""
import argparse
from math import dist, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


# Rear-clearance lines are 15 m beyond each junction on the shared exit.
# The height ranges cover the surveyed road ribbon and loaded body ride heights.
ENTRANCES = {
    "diagonal": (("899/442/0", "898/204/1"), "901/441/0", -2500, -885, 1, (8, 12)),
    "south": (("808/21/0", "804/839/0"), "805/838/0", 348, 735, -1, (2, 7)),
}


def read(folder, layout, order, scenario):
    if (folder / "encounter-mode.txt").read_text().strip() != f"nov-{layout}-{order}-{scenario}":
        raise ValueError("Different encounter or starting order")
    routes, exit_hop, gate_x, gate_y, direction, heights = ENTRANCES[layout]
    roles = {r[2]: int(r[1]) for r in rows(folder / "encounter.txt") if r[0] == "role" and r[-1] == "racer=0"}
    expected = {0, 1} if scenario == "pair" else {int(scenario == "side")}
    if order == "queue":
        expected.add(2)
    placed = {roles.get(r[1]) for r in rows(folder / "seed-body.txt") if r[0] == "250"}
    if placed != expected:
        raise ValueError(f"Missing ordinary driver at placement {placed}")
    plans = {tuple(r[2:4]) for r in rows(folder / "encounter.txt") if r[0] == "placed"}
    if any((routes[i], exit_hop) not in plans for i in expected if i < 2):
        raise ValueError("Wrong approach or exit route")
    graph = {i: set() for i in expected}
    for r in rows(folder / "roadframe.txt"):
        if roles.get(r[3]) in expected:
            graph[roles[r[3]]].add(int(r[0]))
    tracks, exits = {i: {} for i in expected}, {}
    for r in rows(folder / "corners.txt"):
        tick, role = int(r[0]), roles.get(r[1])
        if role not in expected or tick < 251:
            continue
        values = list(map(float, r[2:12]))
        if len(values) != 10 or not all(map(isfinite, values)):
            raise ValueError(f"Invalid body outline at {tick}")
        box = list(zip(values[:8:2], values[1:8:2]))
        tracks[role][tick] = box
        if role not in exits:
            if not heights[0] <= values[8] <= heights[1]:
                raise ValueError(f"Body off the road surface at {tick}")
            if all(direction*(y - gate_y) > 0 and abs(x - gate_x) < 25 for x, y in box):
                exits[role] = tick
    if set(exits) != expected or not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError(f"Driver did not clear the shared exit {exits}")
    for role, last in exits.items():
        window = set(range(251, last + 1))
        if not window <= graph[role] or not window <= tracks[role].keys():
            raise ValueError(f"Discontinuous road-controlled approach by {role}")
    return roles, tracks, exits


def check(pair, main, side, layout, order):
    roles, boxes, exits = read(pair, layout, order, "pair")
    if order == "queue":
        return check_queue(pair, main, side, layout, roles, boxes, exits)
    solo = (read(main, layout, order, "main")[2][0], read(side, layout, order, "side")[2][1])
    end = max(exits.values())
    if any(t not in b for b in boxes.values() for t in range(251, end + 1)):
        raise ValueError("Incomplete pair outlines")
    gap, closest = min((margin(boxes[0][t], boxes[1][t]), t) for t in range(251, end + 1))
    if gap <= 0:
        raise ValueError(f"Body overlap at {closest}, margin {gap:.3f} m")
    ids = {(int(t), p): roles[n] for t, p, _, n in rows(pair / "actor-tags.txt") if n in roles}
    for t, a, b, *_ in rows(pair / "impulses.txt"):
        tick = int(t)
        if 251 <= tick <= end and {ids.get((tick, a)), ids.get((tick, b))} == {0, 1}:
            raise ValueError(f"Pair impulse at {tick}")
    if order == "balanced":
        if abs(exits[0] - solo[0]) > 2 or exits[1] <= max(exits[0], solo[1]):
            raise ValueError(f"The side driver failed to yield and clear {exits}, solos {solo}")
    elif exits[1] >= exits[0] or any(abs(exits[i] - solo[i]) > 2 for i in (0, 1)):
        raise ValueError(f"An already committed side driver or clear through driver was held {exits}, solos {solo}")
    print(f"{layout} {order}: main/side rear cleared at {exits[0]}/{exits[1]}, solos {solo}, "
          f"least pair clearance {gap:.3f} m at {closest}")


def check_queue(pair, main, side, layout, roles, boxes, exits):
    if layout != "south":
        raise ValueError("The queued exit fixture uses node 805")
    solos = (read(main, layout, "queue", "main")[2], read(side, layout, "queue", "side")[2])
    if not 1000 < exits[2] < exits[0] < exits[1] or abs(exits[0] - solos[0][0]) > 2:
        raise ValueError(f"Wrong release or priority order {exits}, controls {solos}")
    if exits[1] <= solos[1][1] or any(abs(e[2] - exits[2]) > 2 for e in solos):
        raise ValueError("The queued side driver or the releasing leader changed order")

    def centre(role, tick):
        points = boxes[role][tick]
        return tuple(sum(p[i] for p in points) / len(points) for i in (0, 1))

    for role in boxes:
        if any(dist(centre(role, t), centre(role, 999)) > 0.05 for t in range(900, 1001)):
            raise ValueError(f"Driver {role} moved during the measured standstill")
    end = max(exits.values())
    gaps = {}
    for a, b in ((0, 1), (0, 2), (1, 2)):
        gaps[a, b] = min(margin(boxes[a][t], boxes[b][t]) for t in range(251, end + 1))
        if gaps[a, b] <= 0:
            raise ValueError(f"Queue overlap between drivers {a} and {b}")
    ids = {(int(t), p): roles[n] for t, p, _, n in rows(pair / "actor-tags.txt") if n in roles}
    for t, a, b, *_ in rows(pair / "impulses.txt"):
        tick = int(t)
        pair_roles = {ids.get((tick, a)), ids.get((tick, b))}
        if 251 <= tick <= end and None not in pair_roles and len(pair_roles) == 2:
            raise ValueError(f"Queue contact at {tick}")
    print(f"Queued exit: leader/main/side cleared at {exits[2]}/{exits[0]}/{exits[1]}, "
          f"minimum clearances {gaps[0, 1]:.3f}/{gaps[0, 2]:.3f}/{gaps[1, 2]:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("layout", choices=ENTRANCES)
    parser.add_argument("order", choices=("balanced", "side-first", "queue"))
    for name in ("pair", "main", "side"):
        parser.add_argument(name, type=Path)
    check(**vars(parser.parse_args()))
