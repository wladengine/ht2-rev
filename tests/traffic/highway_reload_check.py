"""Compare the same return drive with and without reloading the slot while away."""
import argparse
from math import dist
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


def read(folder):
    snapshots = {(phase, int(tick), name): values
                 for phase, tick, name, *values in rows(folder / "roundtrip.txt")}
    bodies = {(phase, int(tick), name): int(loaded)
              for phase, tick, name, loaded in rows(folder / "stream-body.txt")}
    return snapshots, bodies


def check(write, reload):
    roles = {int(r[1]): r[2] for r in rows(write / "encounter.txt") if r[0] == "role"}
    if set(roles) != {0, 1, 2} or len(set(roles.values())) != 3:
        raise ValueError("Missing the three known highway vehicles")
    if (reload / "observed-names.txt").read_text().split() != [roles[i] for i in range(3)]:
        raise ValueError("The fresh process is observing different drivers")
    first, body = read(write)
    second, resumed = read(reload)
    ego = roles[0]
    if [body["stream", t, ego] for t in (1550, 2450, 3550)] != [1, 0, 1]:
        raise ValueError("Original observer did not leave and return to the vehicle")
    if resumed["stream", 100, ego] != 0 or resumed["stream", 1050, ego] != 1:
        raise ValueError("Reloaded observer did not stream the same vehicle back in")
    for folder in (write, reload):
        if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
            raise ValueError("Truncated return drive")
    player = next(n for (p, t, n), r in first.items() if p == "before" and r[0] == "1")
    ids = {(int(t), ptr): n for t, ptr, _, n in rows(write / "actor-tags.txt") if n == player}
    eye = {int(r[1]): tuple(map(float, r[5:8])) for r in rows(write / "hop.txt")
           if r[0] == "P" and (int(r[1]), r[2]) in ids}
    if dist(eye[1550], eye[2450]) < 400 or dist(eye[1550], eye[3550]) > 1:
        raise ValueError("Observer route did not go away and return")

    footprints = []
    for folder, start in ((write, 3550), (reload, 1050)):
        boxes = {}
        for r in rows(folder / "corners.txt"):
            if int(r[0]) == start and r[1] in roles.values():
                coords = list(map(float, r[2:10]))
                boxes[r[1]] = list(zip(coords[::2], coords[1::2]))
        if len(boxes) != 3:
            raise ValueError("Missing a returned body")
        for i in range(3):
            for j in range(i):
                if margin(boxes[roles[i]], boxes[roles[j]]) <= 0:
                    raise ValueError("Bodies overlapped on return")
        footprints.append(boxes)
    for r, n in roles.items():
        saved, original = first["before", 2500, n], first["stream", 3550, n]
        loaded, returned = second["loaded", 0, n], second["stream", 1050, n]
        if original[:6] != saved[:6] or loaded[:2] != saved[:2] or returned[:6] != original[:6]:
            raise ValueError(f"Identity, lane or road changed for role {r}")
        if loaded[3:9] != saved[3:9] or (r == 0 and loaded[2] != saved[2]):
            raise ValueError(f"Saved road position or unloaded lane lost for role {r}")
        if r == 0 and abs(float(returned[6]) - float(original[6])) > 1e-7:
            raise ValueError(f"Streaming moved a stationary driver along the road at return: {r}")
    def order(table, phase, tick):
        return sorted(roles, key=lambda i: tuple(float(table[phase, tick, roles[i]][j]) for j in (4, 8, 6)))
    if order(first, "stream", 3550) != order(second, "stream", 1050):
        raise ValueError("Vehicle order changed after reload")
    shifts = [max(dist(a, b) for a, b in zip(footprints[0][roles[i]], footprints[1][roles[i]])) for i in range(3)]
    if shifts[0] > .25:
        raise ValueError(f"Returning subject's footprint shifted by {shifts[0]:.3f} m")
    print(f"Observer travelled {dist(eye[1550], eye[2450]):.1f} m from its start, "
          f"restored lanes {[first['stream',3550,roles[i]][2] for i in range(3)]}, "
          f"maximum corner shifts {[round(x,3) for x in shifts]} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("write", type=Path)
    parser.add_argument("reload", type=Path)
    check(**vars(parser.parse_args()))
