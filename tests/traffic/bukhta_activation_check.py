"""Check a Bukhta road driver's transition from an unloaded record to a body."""
import argparse
from math import dist
from pathlib import Path

from bukhta_motion_check import rows


def check(folder, driver, road_id):
    subject = f"$$$_GHOST_{driver}"
    road = {int(row[0]): row for row in rows(folder / "lane-agents.txt")
            if row[1] == subject}
    tags = {int(t): (ptr, model) for t, ptr, model, name in rows(folder / "actor-tags.txt")
            if name == subject}
    first = next((t for t in sorted(tags) if t - 1 not in tags and t - 1 in road and t in road
                  and road[t - 1][4:6] == ["4096", str(road_id)]
                  and road[t][5] == str(road_id) and road[t][4] != "4096"), None)
    if first is None:
        print(f"Driver {driver} did not activate on road {road_id} in this replay")
        return 2

    poses = {}
    for _, t, ptr, model, _, *values in rows(folder / "hop.txt"):
        tick = int(t)
        if first <= tick <= first + 2 and tags.get(tick) == (ptr, model):
            poses[tick] = tuple(map(float, values))
    if len(poses) != 3 or tags[first] != tags[first + 1] or tags[first] != tags[first + 2]:
        print("Missing consecutive poses of the same body at activation")
        return 2
    origin, placed, following = (poses[t] for t in range(first, first + 3))
    delta = [b - a for a, b in zip(origin[:3], placed[:3])]
    forward = sum(d * h for d, h in zip(delta, origin[3:]))
    travel = dist(origin[:3], placed[:3])
    next_travel = dist(placed[:3], following[:3])
    print(f"First body sample {first}, model {tags[first][1]}")
    print(f"First placement {travel:.4f} m, signed forward {forward:.4f} m, "
          f"next step {next_travel:.4f} m")
    # Allow the small model-origin and ground-height adjustments in this fixture.
    # The next update must demonstrate actual forward progress.
    next_forward = sum((b - a) * h for a, b, h in zip(placed[:3], following[:3], placed[3:]))
    return 0 if travel < 0.5 and forward > -0.1 and 0 < next_forward < 0.5 else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--driver", type=int, default=2547)
    parser.add_argument("--road", type=int, default=732)
    args = parser.parse_args()
    raise SystemExit(check(args.folder, args.driver, args.road))
