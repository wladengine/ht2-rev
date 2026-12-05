"""Check the service-station merge in the private fixed-clock Bukhta recorder."""
import argparse
from collections import defaultdict
from math import dist
from pathlib import Path

from bukhta_motion_check import rows


def check(folder, step_ms):
    subject = "$$$_GHOST_2545"
    frames = {int(a[0]): a for a in rows(folder / "roadframe.txt") if a[3] == subject}
    request = next(t for t, a in frames.items() if int(a[4], 16) == 753 and
                   int(a[8], 16) == 1 and a[11] == "0" and t - 1 in frames
                   and frames[t - 1][11] == "1")
    agents = defaultdict(dict)
    for a in rows(folder / "lane-agents.txt"):
        agents[int(a[0])][a[1]] = a
    tags = {(int(t), ptr, model): name
            for t, ptr, model, name in rows(folder / "actor-tags.txt")}
    bodies = defaultdict(dict)
    for _, t, ptr, model, _, *values in rows(folder / "hop.txt"):
        tick = int(t)
        name = tags.get((tick, ptr, model))
        if name:
            bodies[tick][name] = tuple(map(float, values))

    def road_point(t):
        return tuple(map(float, agents[t][subject][12:15]))

    start = road_point(request)
    wait_lane = agents[request][subject][4]
    cross = next((t for t in sorted(agents) if t >= request and
                  subject in agents[t] and agents[t][subject][4] == "0"), None)
    print(f"Requested lane 0 at update {request}, occupied lane {wait_lane}")
    if cross is None:
        print("Did not enter the receiving lane")
        return False
    restart = next((t for t in range(request + 1, cross + 1)
                    if dist(start, road_point(t)) > 0.00001), None)
    if restart is None:
        return False

    def neighbours(t):
        # The logged control-entry body at t+1 sees the placement made at t.
        pose = bodies[t + 1][subject]
        front, rear = [], []
        for name, agent in agents[t].items():
            if (name == subject or agent[4:6] != ["0", "753"]
                    or agent[10] != agents[t][subject][10] or name not in bodies[t + 1]):
                continue
            xyz = bodies[t + 1][name][:3]
            along = sum((b - a) * h for a, b, h in zip(pose[:3], xyz, pose[3:]))
            (front if along > 0 else rear).append((dist(pose[:3], xyz), name))
        return min(front), min(rear)

    before, behind = neighbours(cross)
    wait_pose = bodies[request + 1][subject][:3]
    drift = max(dist(wait_pose, bodies[t][subject][:3])
                for t in range(request + 1, restart + 1))
    # The recorder logs the rear driver's proposed step immediately before the
    # courtesy cap. Count only decisions where this cap actually reduces it.
    courtesy_file = folder / "courtesy.txt"
    yields = []
    if courtesy_file.exists():
        for tick, name, distance, step, spacing in rows(courtesy_file):
            tick = int(tick)
            cap = max(0.0, float(distance) - float(spacing)) * step_ms / 500
            if (request <= tick < cross and name == "$$$_GHOST_2544"
                    and cap < float(step) - 1e-8):
                yields.append(tick)
    after = cross + 500 // step_ms
    progress = dist(road_point(cross), road_point(after))
    history = [road_point(t) for t in range(restart, cross + 1)]
    pauses = sum(dist(a, b) < 0.000001 for a, b in zip(history, history[1:]))
    print(f"Restart {restart}, crossed {cross}, stationary updates during crossing {pauses}")
    print(f"Body displacement while waiting: {drift:.6f} m")
    print(f"Updates where the receiving follower left space: {len(yields)}")
    print(f"At crossing: front {before[1]} {before[0]:.3f} m, rear {behind[1]} {behind[0]:.3f} m")
    print(f"Road displacement in the following half-second: {progress:.3f} m")
    return (wait_lane == "1" and (restart - request) * step_ms > 500
            and all(agents[t][subject][4] == "1" for t in range(request, cross))
            and before[1] == "$$$_GHOST_2543" and behind[1] == "$$$_GHOST_2544"
            and drift < 0.001 and bool(yields) and before[0] >= 18 and behind[0] >= 18
            and pauses == 0 and progress > 0.1
            and all(agents[t][subject][4] == "0" for t in range(cross, after + 1)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--step-ms", type=int, choices=(10, 20), default=10)
    args = parser.parse_args()
    raise SystemExit(0 if check(args.folder, args.step_ms) else 1)
