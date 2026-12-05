"""Check five physical road drivers braking and pulling away on road 143."""
import argparse
from math import dist, hypot, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


def check(folder):
    direction = (folder / "encounter-mode.txt").read_text().strip().removeprefix("nov-mountain-")
    if direction not in ("up", "down"):
        raise ValueError("Unknown grade fixture")
    if not any(r[:2] == ["P", "2100"] for r in rows(folder / "hop.txt")):
        raise ValueError("Truncated replay")
    roles = {r[2]: int(r[1]) for r in rows(folder / "encounter.txt") if r[0] == "role" and r[3] == "8"}
    if set(roles.values()) != set(range(5)) or len(roles) != 5:
        raise ValueError("Expected five distinct ordinary drivers")
    inputs = list(rows(folder / "encounter-input.txt"))
    if len(inputs) != 5 or any(r[1:3] != ["143", "3"] or int(r[4]) != (direction == "down") for r in inputs):
        raise ValueError("Unexpected road or travel direction")
    window = range(351, 1251)
    tracks = [{} for _ in roles]
    boxes = [{} for _ in roles]
    for row in rows(folder / "grade-tyres.txt"):
        tick, role = int(row[0]), roles.get(row[1])
        if role is None or tick not in window:
            continue
        values = tuple(map(float, row[4:13]))
        if row[3] != "1" or len(values) != 9 or not all(map(isfinite, values)):
            raise ValueError(f"Invalid physical driver at {tick}")
        tracks[role][tick] = values
    for r in rows(folder / "corners.txt"):
        tick, role = int(r[0]), roles.get(r[1])
        if role is not None and tick in window:
            v = list(map(float, r[2:10]))
            if not all(map(isfinite, v)):
                raise ValueError("Invalid footprint")
            boxes[role][tick] = list(zip(v[::2], v[1::2]))
    if any(set(track) != set(window) for track in tracks + boxes):
        raise ValueError("Incomplete body track during braking or restart")
    ids = {(int(t), ptr): roles[n] for t, ptr, _, n in rows(folder / "actor-tags.txt") if n in roles}
    for t, a, b, *_ in rows(folder / "impulses.txt"):
        tick = int(t)
        if tick in window and ((tick, a) in ids or (tick, b) in ids):
            raise ValueError(f"Traffic body contacted another car at {tick}")
    leader_states = {int(row[0]): int(row[2]) for row in rows(folder / "grade-controls.txt")
                     if roles.get(row[1]) == 0 and 800 <= int(row[0]) < 1050}
    if set(leader_states) != set(range(800, 1050)):
        raise ValueError("Missing head-of-queue control states during the stop")
    reverse = next((tick for tick, state in leader_states.items() if state == 2), None)
    if reverse is not None:
        raise ValueError(f"Leader selected reverse under the held service brake at {reverse}")
    stops, travel, grades, restarts, creep = [], [], [], [], []
    for role, track in enumerate(tracks):
        initial = track[351]
        fx, fy, fz = initial[6:]
        grade = fz / hypot(fx, fy)
        if (not 5.8 < initial[0] < 6.2 or (grade if direction == "up" else -grade) < .07):
            raise ValueError(f"Incorrect initial velocity or grade for {role}")
        grades.append(grade * 100)
        stopped = next((t for t in range(352, 775) if all(track[k][0] < .25 for k in range(t, t+25))), None)
        if stopped is None:
            raise ValueError(f"Driver {role} did not stop")
        stops.append(stopped)
        travel.append(dist(initial[3:6], track[stopped][3:6]))
        # Some native wheel models creep at about 0.10 m/s under full service
        # brake on this grade. Measure drift independently from pedal input.
        drift = max(dist(track[t][3:6], track[800][3:6]) for t in range(800, 1050))
        creep.append(drift)
        for t in range(800, 1050):
            if track[t][0] > .25 or drift > .30 or track[t][1] > .01:
                raise ValueError(f"Driver {role} moved during the hold at tick {t}")
        heading = track[1050][6:]
        start = track[1050][3:6]
        def progress(t):
            return sum((v - p) * h for v, p, h in zip(track[t][3:6], start, heading))
        restart = next((t for t in range(1051, 1251) if progress(t) > .1), None)
        if restart is None or progress(1250) < 1 or min(map(progress, range(1050, 1251))) < -.15:
            raise ValueError(f"Driver {role} did not restart forward")
        restarts.append(restart)
    if any(tracks[0][t][2] < .99 or tracks[0][t][1] > .01 for t in range(351, 1050)):
        raise ValueError("Missing service brake input at the head of the queue")
    minimum = min(margin(a[t], b[t]) for a, b in zip(boxes, boxes[1:]) for t in window)
    if minimum <= 0:
        raise ValueError(f"Body overlap {minimum:.3f} m")
    print(f"{direction}: grades {min(grades):.1f}..{max(grades):.1f}%, stops {stops}, "
          f"leader stopping distance {travel[0]:.2f} m, restarted {restarts}, "
          f"maximum drift in 2.49 s {max(creep):.3f} m, minimum footprint margin {minimum:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", nargs="+", type=Path)
    for path in parser.parse_args().folders:
        check(path)
