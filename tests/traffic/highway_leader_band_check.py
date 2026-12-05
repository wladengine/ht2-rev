"""Check the road-340 candidate in a replay starting the new rule at tick 4339."""
import argparse
from pathlib import Path
from bukhta_motion_check import rows
from bukhta_junction_check import margin


def check(original, corrected, cutin):
    actors = ("$$$_GHOST_2546", "$$$_AI_27")
    def frame(folder, tick):
        data = {r[3]: r[4:] for r in rows(folder / "roadframe.txt")
                if int(r[0]) == tick and r[3] in actors}
        return [data[name] for name in actors]

    before = frame(original, 4339)
    if frame(corrected, 4339) != before or [int(r[7]) for r in before] != [2, 0]:
        raise ValueError("The two inputs must start the decision with identical road frames in lanes 2 and 0")
    for folder, expected in ((original, 0.065500946), (corrected, 0.2)):
        moves = {int(r[0]): float(r[3]) for r in rows(folder / "moving-step.txt")
                 if r[1] == actors[0] and r[0] in ("4338", "4339")}
        if abs(moves[4338] - .2) > 1e-6 or abs(moves[4339] - expected) > 1e-6:
            raise ValueError(f"Unexpected accepted travel at the first brake: {moves}")
    poses = {}
    for r in rows(corrected / "roadframe.txt"):
        if 4339 <= int(r[0]) <= 4600 and r[3] in actors:
            poses[int(r[0]), r[3]] = (int(r[4], 16), int(r[11]), float(r[14]))
    for tick in range(4339, 4601):
        a, b = [poses[tick, name] for name in actors]
        if a[:2] != (340, 2) or b[:2] != (340, 0) or a[2] - b[2] < 6.6:
            raise ValueError(f"Paths converged at {tick}: {a}, {b}")
    print("Matched first decision, travel 0.06550 -> 0.20000 m; separate lanes for 262 updates")
    # In the injected encounter the second vehicle starts ahead and traverses
    # both lanes. Require a response to that named body and continuous outlines.
    incoming = next(r for r in rows(cutin / "long-neighbour.txt") if r[1] == actors[1])
    tick = int(incoming[0]) + 2500
    if not (4339 < tick < 4600 and float(incoming[3]) > 0 and 0 < float(incoming[8]) < 20):
        raise ValueError(f"Unexpected cut-in speed candidate: {incoming}")
    steps = {int(r[0]): float(r[3]) for r in rows(cutin / "moving-step.txt") if r[1] == actors[0]}
    if abs(steps[tick] - float(incoming[8]) * .01) > 1e-6:
        raise ValueError("Follower did not apply the lower speed")
    if float(frame(cutin, 4800)[1][10]) < 8.3:
        raise ValueError("The incoming vehicle never reached the follower's lane")
    boxes = {}
    for r in rows(cutin / "corners.txt"):
        if r[1] in actors and 4340 <= int(r[0]) <= 4800:
            v = list(map(float, r[2:10]))
            boxes[int(r[0]), r[1]] = list(zip(v[::2], v[1::2]))
    gap = min(margin(boxes[t, actors[0]], boxes[t, actors[1]]) for t in range(4340, 4801))
    if gap <= 0:
        raise ValueError(f"Overlapping vehicle outlines: {gap}")
    print(f"Cut-in: follower responded at {tick}, minimum projected clearance {gap:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("corrected", type=Path)
    parser.add_argument("cutin", type=Path)
    check(**vars(parser.parse_args()))
