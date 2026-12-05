"""Compare paired and solo approaches to the T junction at node 811."""
import argparse
from math import dist, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


def read(folder, scenario):
    if (folder / "encounter-mode.txt").read_text().strip() != f"nov-join-{scenario}":
        raise ValueError(f"Unexpected encounter in {folder}")
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Missing end of recording")
    roles = {r[2]: int(r[1]) for r in rows(folder / "encounter.txt") if r[0] == "role"}
    expected = {0, 1} if scenario == "pair" else {int(scenario == "side")}
    seeds = {roles.get(r[1]) for r in rows(folder / "seed-body.txt") if r[0] == "250"}
    if seeds != expected:
        raise ValueError(f"Incorrect placement {seeds}")
    planned = {tuple(r[2:4]) for r in rows(folder / "encounter.txt") if r[0] == "placed"}
    routes = [("1090/865/0", "811/20/1"), ("810/864/1", "811/20/1")]
    if any(routes[i] not in planned for i in expected):
        raise ValueError("Actors were assigned a different junction or exit")
    boxes = {i: {} for i in expected}
    for r in rows(folder / "corners.txt"):
        tick, role = int(r[0]), roles.get(r[1])
        if role in boxes and tick >= 251:
            xy = list(map(float, r[2:10]))
            if not all(map(isfinite, xy)):
                raise ValueError(f"Invalid footprint at {tick}")
            boxes[role][tick] = list(zip(xy[::2], xy[1::2]))
    tracks, exits = {}, {}
    for role, by_tick in boxes.items():
        track = {t: tuple(sum(v) / 4 for v in zip(*box)) for t, box in by_tick.items()}
        exit_tick = next((t for t, (x, y) in track.items() if 339 < x < 355 and 1200 < y < 1235), None)
        if not exit_tick or any(t not in track for t in range(251, exit_tick + 1)):
            raise ValueError(f"Role {role} did not clear the exit on a continuous track")
        tracks[role], exits[role] = track, exit_tick
    if scenario == "pair":
        ids = {(int(t), ptr): roles[n] for t, ptr, _, n in rows(folder / "actor-tags.txt") if n in roles}
        for t, a, b, *_ in rows(folder / "impulses.txt"):
            tick = int(t)
            if 251 <= tick <= max(exits.values()) and {ids.get((tick, a)), ids.get((tick, b))} == {0, 1}:
                raise ValueError(f"Contact impulse at tick {tick}")
    return tracks, boxes, exits


def check_masked_player(pair, side):
    tags = {(int(t), ptr): n for t, ptr, _, n in rows(pair / "actor-tags.txt")}
    ranks = {}
    for tick, slot, ptr, awake, x, y, limit, _ in rows(pair / "junction-neighbours.txt"):
        t = int(tick)
        inside = 2 * float(x)**2 + float(y)**2 < float(limit)
        ranks.setdefault(t, {})[int(slot)] = (tags.get((t, ptr)), bool(int(awake)), inside)
    entry = next((t for t, neighbours in sorted(ranks.items())
                  if 0 in neighbours and not neighbours[0][1] and
                  any(slot > 0 and car == "$$$_LIVE_0_0" and awake and inside
                      for slot, (car, awake, inside) in neighbours.items())), None)
    if entry is None:
        raise ValueError("The player never entered wheel range behind another neighbour")
    for folder in (pair, side):
        modes = {int(r[0]): int(r[1]) for r in rows(folder / "junction-wheelmode.txt")}
        if modes.get(entry - 1) != 1 or any(modes.get(t) != 3 for t in range(entry, entry + 51)):
            raise ValueError(f"Player proximity lost detailed wheel control at {entry}")
    print(f"Detailed wheel control began in both encounters at {entry}")


def check(pair, main, side, mode, first_role=None, masked_player=False):
    tracks, boxes, exits = read(pair, "pair")
    solo = (read(main, "main")[2][0], read(side, "side")[2][1])
    end = max(exits.values())
    both = range(251, end + 1)
    if any(t not in b for b in boxes.values() for t in both):
        raise ValueError("Incomplete pair footprints")
    gap, closest = min((margin(boxes[0][t], boxes[1][t]), t) for t in both)
    if gap <= 0:
        raise ValueError(f"Bodies overlap by {-gap:.3f} m at tick {closest}")
    if masked_player:
        check_masked_player(pair, side)
    through_first = first_role == "main" if first_role else mode == "graph"
    first, second = (0, 1) if through_first else (1, 0)
    if exits[first] >= exits[second] or abs(exits[first] - solo[first]) > 2 or exits[second] <= solo[second]:
        raise ValueError(f"Incorrect priority or progress {exits}, solos {solo}")
    if mode == "graph" and dist(tracks[1][650], tracks[1][800]) > .1:
        raise ValueError("Side driver continued edging into the through lane")
    print(f"{mode}: main/side cleared at {exits[0]}/{exits[1]}, solos {solo}, "
          f"minimum footprint clearance {gap:.3f} m at {closest}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("graph", "wheels"))
    parser.add_argument("--first-role", choices=("main", "side"), help="expected first arrival for this observer placement")
    parser.add_argument("--masked-player", action="store_true", help="check the player in the second neighbour slot")
    for name in ("pair", "main", "side"):
        parser.add_argument(name, type=Path)
    check(**vars(parser.parse_args()))
