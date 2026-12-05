"""Compare the physical side approach to node 805 with a parked tanker and with it moved clear."""
import argparse
from itertools import product
from math import dist
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


def bounds(row):
    m = list(map(float, row[4:16]))
    limits = list(map(float, row[16:22]))
    corners = [tuple(m[9+j] + sum(p[i] * m[3*i+j] for i in range(3)) for j in range(3))
               for p in product(limits[:2], limits[2:4], limits[4:6])]
    return [(min(p[j] for p in corners), max(p[j] for p in corners)) for j in range(3)]


def read(folder, roles, scenario):
    if (folder / "encounter-mode.txt").read_text().strip() != "nov-south-balanced-" + scenario:
        raise ValueError("Wrong node-805 approach")
    names = {r[2]: int(r[1]) for r in rows(folder / "encounter.txt")
             if r[0] == "role" and r[-1] == "racer=0" and int(r[1]) in roles}
    seeds = {names.get(r[1]) for r in rows(folder / "seed-body.txt") if r[0] == "250"}
    if seeds != set(roles):
        raise ValueError("Different ordinary drivers at placement")
    controls = {(int(r[0]), int(r[1])): float(r[7]) for r in rows(folder / "junction-controls.txt")}
    if any(not 7.95 <= controls[251, role] <= 8.05 for role in roles):
        raise ValueError("Wheel launches do not start at the same speed")
    boxes = {role: {} for role in roles}
    exits = {}
    for r in rows(folder / "corners.txt"):
        t, role = int(r[0]), names.get(r[1])
        if role not in boxes or t < 251 or t > 1100:
            continue
        x = list(map(float, r[2:10]))
        b = list(zip(x[::2], x[1::2]))
        if role not in exits:
            if not 2 <= float(r[10]) <= 7 or (t, role) not in controls:
                raise ValueError(f"No road-supported wheel update for {role} at {t}")
            if all(y < 735 and abs(px-348) < 25 for px, y in b):
                exits[role] = t
        boxes[role][t] = b
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Incomplete simulation")
    return names, boxes, exits


def check(held, main, side, pair):
    _, stopped, passed = read(held, [1], "side")
    if passed:
        raise ValueError("The supposedly blocked vehicle cleared the exit")
    box = stopped[1][600]
    if any(dist(a, b) > .10 for t in range(600, 1101) for a, b in zip(box, stopped[1][t])):
        raise ValueError("The stopped vehicle kept advancing")
    own, parked = list(rows(held / "junction-parked.txt"))
    if own[:3] != ["0", "100002", "4"] or parked[:3] != ["1", "101030", "41"]:
        raise ValueError("The obstacle was not the parked tanker")
    car, trailer = bounds(own), bounds(parked)
    lateral = trailer[1][0] - car[1][1]
    forward = trailer[0][0] - car[0][1]
    if not (0 <= lateral < .25 and 5 < forward < 8 and car[2][1] > trailer[2][0]):
        raise ValueError("The car and the parked tanker do not form the measured obstruction")
    solo = (read(main, [0], "main")[2][0], read(side, [1], "side")[2][1])
    names, outlines, exits = read(pair, [0, 1], "pair")
    if set(exits) != {0, 1}:
        raise ValueError("A driver stayed blocked with the tanker clear")
    last = max(exits.values())
    gap = min(margin(outlines[0][t], outlines[1][t]) for t in range(251, last+1))
    ids = {(int(t), p): names[n] for t, p, _, n in rows(pair / "actor-tags.txt") if n in names}
    if gap <= 0 or any(251 <= int(t) <= last and {ids.get((int(t), a)), ids.get((int(t), b))} == {0, 1}
                       for t, a, b, *_ in rows(pair / "impulses.txt")):
        raise ValueError("Body overlap or a pair impulse at the junction")
    print(f"Parked trailer: straight-path side clearance {lateral:.3f} m, standstill distance {forward:.3f} m. "
          f"Clear approach: through/side {exits[0]}/{exits[1]}, solos {solo}, least clearance {gap:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("held", "main", "side", "pair"):
        parser.add_argument(arg, type=Path)
    check(**vars(parser.parse_args()))
