"""Check real carriageway crossings in a silent 10 ms highway recording."""
import argparse
from itertools import groupby
from math import dist, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows


ROADS = {"p-out": (340, 1), "p-in": (219, 0), "n-out": (779, 1), "n-in": (779, 0)}


def check(folder):
    case = (folder / "encounter-mode.txt").read_text().strip().split("-")
    road, direction = ROADS["-".join(case[1:3])]
    situation = case[3]
    actors = {int(r[1]): r[2] for r in rows(folder / "encounter.txt") if r[0] == "role"}
    ego = actors[0]
    other = actors[1 if situation == "slow" else 2] if situation != "free" else None
    tracks = {name: {} for name in (ego, other)}
    for r in rows(folder / "roadframe.txt"):
        t, name = int(r[0]), r[3]
        if t < 251 or name not in tracks or int(r[4], 16) != road or int(r[9], 16) != direction:
            continue
        lateral, width = float(r[14]), float(r[21])
        if width <= 0 or not all(map(isfinite, map(float, r[12:22]))):
            raise ValueError(f"Invalid road frame at {t}")
        if name == ego and abs(lateral - float(r[12])) > 0.0151:
            raise ValueError(f"Crossing exceeded 1.5 m/s at {t}")
        tracks[name][t] = (int(lateral / width), *map(float, r[17:21]))

    track = tracks[ego]
    if not set(range(251, 2252)).issubset(track):
        raise ValueError("Truncated ego road trajectory")
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Recorder did not reach the end of the replay")
    crossings = [(next(samples)[0], lane) for lane, samples in
                 groupby(track.items(), key=lambda sample: sample[1][0])]
    expected = [2, 1, 2] if situation == "slow" else [1, 2]
    if [lane for _, lane in crossings] != expected:
        raise ValueError(f"Expected {expected}, observed {crossings}")
    # Require uninterrupted observation of the entire pass. During the
    # subsequent drive the recorder can lose a car that streams out. Verify
    # the missing updates against the independent body registry.
    if not set(range(251, crossings[-1][0] + 51)).issubset(track):
        raise ValueError("Incomplete track across the manoeuvre")
    missing = set(range(2252, max(track))) - track.keys()
    if missing:
        if any(n == ego and int(t) in missing for t, _, _, n in rows(folder / "actor-tags.txt")):
            raise ValueError("Missing road frames for a resident subject")
    if not other:
        print(f"Road {road}/{direction}: entered free right lane on update {crossings[1][0]}")
        return

    # Signed centre separation measured from the drawn road-body anchors.
    # Require the neighbour to be alongside during the encounter, in its own
    # lane, and clear on the correct side when the subject returns right.
    side = tracks[other]
    gaps = {}
    for t in track.keys() & side.keys():
        lane, rx, ry, x, y = track[t]
        other_lane, _, _, ox, oy = side[t]
        gaps[t] = (ox - x) * -ry + (oy - y) * rx
        if abs(gaps[t]) < 5 and (lane != 1 or other_lane != 2):
            raise ValueError(f"Shared passing lane at {t}")
    if not any(abs(d) < 0.25 for d in gaps.values()):
        raise ValueError("The cars never passed each other")
    returned = crossings[-1][0]
    gap = gaps[returned]
    if (gap if situation == "rear" else -gap) < 20:
        raise ValueError(f"Unsafe right-lane return at {returned}: centre gap {gap:.2f} m")

    # Compare consecutive positions across updates as well as the movement
    # within the scripted neighbour's single call to the real route step.
    target_step = 0.18 if situation == "rear" else 0.04
    previous = None
    measured = 0
    for r in rows(folder / "partner.txt"):
        t = int(r[0])
        if r[2] != other or not (260 <= t <= returned):
            continue
        begin, end = tuple(map(float, r[3:6])), tuple(map(float, r[6:9]))
        if abs(dist(begin, end) - target_step) > 0.002:
            raise ValueError(f"Wrong neighbour speed at {t}")
        if previous and dist(previous, begin) > 0.02:
            raise ValueError(f"Neighbour moved twice at {t}")
        previous = end
        measured += 1
    if measured != returned - 259:
        raise ValueError("Missing prescribed neighbour samples")

    bodies = {ego: {}, other: {}}
    for r in rows(folder / "corners.txt"):
        t, name = int(r[0]), r[1]
        if name in bodies and t in gaps and abs(gaps[t]) < 15:
            xy = tuple(map(float, r[2:10]))
            bodies[name][t] = list(zip(xy[::2], xy[1::2]))
    alongside = {t for t, d in gaps.items() if abs(d) < 15}
    if not alongside or any(alongside - body.keys() for body in bodies.values()):
        raise ValueError("Missing body footprint during pass")
    clearance = min(margin(bodies[ego][t], bodies[other][t]) for t in alongside)
    if clearance <= 0:
        raise ValueError("Passing bodies overlap")
    print(f"Road {road}/{direction}: {crossings}, return gap {gap:.2f} m, "
          f"minimum passing separation {clearance:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", nargs="+", type=Path)
    for folder in parser.parse_args().folders:
        check(folder)
