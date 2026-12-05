"""Verify waiting, passing and returning with two moving highway neighbours."""
import argparse
from itertools import groupby
from math import dist
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows
from highway_lane_check import ROADS


def check(folder, accelerating_rear=False, resident_pass=False):
    mode = (folder / "encounter-mode.txt").read_text().strip()
    road, direction = ROADS[mode.removeprefix("nov-").removesuffix("-gap")]
    roles = {r[2]: int(r[1]) for r in rows(folder / "encounter.txt") if r[0] == "role"}
    if set(roles.values()) != {0, 1, 2}:
        raise ValueError("Missing highway encounter roles")
    ego = {}
    for r in rows(folder / "roadframe.txt"):
        tick = int(r[0])
        if (roles.get(r[3]) == 0 and tick >= 251 and
                int(r[4], 16) == road and int(r[9], 16) == direction):
            before, lateral, width = (float(r[i]) for i in (12, 14, 21))
            if width <= 0 or abs(lateral - before) > .0151:
                raise ValueError(f"Invalid lateral movement at {tick}")
            ego[tick] = (int(lateral / width), *map(float, r[15:19]))
    changes = [(next(g)[0], lane) for lane, g in
               groupby(ego.items(), lambda pair: pair[1][0])]
    if [lane for _, lane in changes] != [2, 1, 2]:
        raise ValueError(f"Unexpected lane sequence {changes}")
    start, out, back = (tick for tick, _ in changes)
    if start != 251 or not set(range(start, back + 51)).issubset(ego):
        raise ValueError("Incomplete passing trajectory")
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Truncated encounter")

    neighbours = {1: {}, 2: {}}
    ended_at = {}
    # A streamed-out neighbour still has a route position. Its loaded body
    # is checked separately wherever its bounds have been recorded.
    for r in rows(folder / "partner.txt"):
        tick, role = int(r[0]), int(r[1])
        if not start <= tick <= back or role not in neighbours:
            continue
        if roles.get(r[2]) != role:
            raise ValueError("Neighbour identity changed")
        before, after = tuple(map(float, r[3:6])), tuple(map(float, r[6:9]))
        rear_speed = min(18., max(10., 10. + .04 * (tick - 290))) if accelerating_rear else 18.
        expected_travel = .04 if role == 1 else .01 * rear_speed
        if abs(dist(before, after) - expected_travel) > .002:
            raise ValueError(f"Unexpected neighbour speed at {tick}")
        if role in ended_at and dist(ended_at[role], before) > .02:
            raise ValueError(f"Neighbour jumped between updates at {tick}")
        ended_at[role] = after
        _, x, y, rx, ry = ego[tick]
        neighbours[role][tick] = (after[0] - x) * -ry + (after[1] - y) * rx
    needed = set(range(start, back + 1))
    if any(set(track) != needed for track in neighbours.values()):
        raise ValueError("Missing neighbour positions")
    leader, rear = neighbours[1], neighbours[2]
    rear_pass = next((t for t in needed if rear[t] >= 0 and t > start and rear[t-1] < 0), None)
    ego_pass = next((t for t in needed if leader[t] <= 0 and t > start and leader[t-1] > 0), None)
    if (rear_pass is None or ego_pass is None or not start < rear_pass < out < ego_pass < back
            or rear[out] < 20 or leader[back] > -20):
        raise ValueError(f"Unsafe order or clearance at lane change {changes}")

    boxes = {0: {}, 1: {}, 2: {}}
    for r in rows(folder / "corners.txt"):
        tick, role = int(r[0]), roles.get(r[1])
        if role is not None and start <= tick <= back:
            xy = list(map(float, r[2:10]))
            boxes[role][tick] = list(zip(xy[::2], xy[1::2]))
    margins = []
    for role, other in neighbours.items():
        if resident_pass:
            crossing = ego_pass if role == 1 else rear_pass
            for t in range(crossing - 2, crossing + 3):
                if t not in boxes[0] or t not in boxes[role]:
                    raise ValueError(f"Missing physical footprint at the pass with role {role}, update {t}")
        beside = [t for t, gap in other.items() if abs(gap) < 15 and t in boxes[role]]
        if not beside or min(abs(other[t]) for t in beside) > 3:
            raise ValueError(f"Missing loaded body near pass for role {role}")
        clearance = min(margin(boxes[0][t], boxes[role][t]) for t in beside)
        if clearance <= 0:
            raise ValueError(f"Body overlap with role {role}")
        margins.append(round(clearance, 3))
    print(f"Road {road}/{direction}, rear passed at {rear_pass}, moved left at {out}, "
          f"passed leader at {ego_pass}, returned at {back}, body margins {margins} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    parser.add_argument("--resident-pass", action="store_true", help="require both bodies at each crossing")
    args = parser.parse_args()
    for folder in args.folders:
        check(folder, resident_pass=args.resident_pass)
