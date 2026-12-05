"""Check that a moving ambient driver survives a remote jam and returns after a reload."""
import argparse
from hashlib import sha256
from math import dist
from pathlib import Path

from bukhta_motion_check import rows
from highway_reload_check import read


def downstream_group(first, second, roles):
    # This fixture continues for 40 s after the slot is written. The observer
    # stays behind as the three ordinary vehicles spread out along the route.
    routes = ((340, 341, 223), (340,), (340, 341, 223, 207))
    for role, name in sorted(roles.items()):
        last = [0, 0]
        peak = (0., 0)
        for tick in (1050, 1200, 1500, 2000, 2500, 3000, 3500, 4000):
            states = []
            for i, (table, base) in enumerate(((first, 2500), (second, 0))):
                state = table.get(("stream", base + tick, name))
                if state is None:
                    raise ValueError(f"Missing {name} at {tick} updates after save")
                if state[:2] != first["before", 2500, name][:2]:
                    raise ValueError(f"Driver or vehicle identity changed for {name} at {tick}")
                edge = int(state[3])
                if edge not in routes[role] or routes[role].index(edge) < last[i]:
                    raise ValueError(f"Unexpected route for {name} at {tick}: {edge}")
                last[i] = routes[role].index(edge)
                states.append(state)
            a, b = states
            gap = dist(tuple(map(float, a[9:12])), tuple(map(float, b[9:12])))
            peak = max(peak, (gap, tick))
        print(f"{name} at 40 s: edges {a[3]}/{b[3]}, lanes {a[2]}/{b[2]}, "
              f"position difference {gap:.3f} m, largest sampled {peak[0]:.3f} m at {peak[1]*.01:.2f} s")


def check(write, reload, ordinary=False, long_drive=False):
    roles = {int(r[1]): r[2] for r in rows(write / "encounter.txt") if r[0] == "role"}
    if set(roles) != {0, 1, 2} or len(set(roles.values())) != 3:
        raise ValueError("Expected three distinct highway drivers")
    if (reload / "observed-names.txt").read_text().split() != [roles[i] for i in range(3)]:
        raise ValueError("Reload selected different drivers")
    profiles = list(write.glob("*.pl1"))
    if len(profiles) != 1:
        raise ValueError("Stage exactly one profile for the reload check")
    profile = profiles[0].name
    if sha256((write / profile).read_bytes()).digest() != sha256((reload / profile).read_bytes()).digest():
        raise ValueError("The fresh process did not use the saved profile")
    first, bodies = read(write)
    second, resumed = read(reload)
    subject = roles[0]
    if bodies["before", 2500, subject] or not bodies["stream", 3550, subject]:
        raise ValueError("Subject must be streamed out before the save and visible on return")
    saved = first["before", 2500, subject]
    if saved[0] != "8" or saved[3] != "340" or not 0 <= int(saved[2]) < 3:
        raise ValueError("Unexpected ambient driver or saved road lane")
    if second.get(("loaded", 0, subject)) != saved:
        raise ValueError("Identity, lane, position or flags changed at the slot reader")
    for folder in (write, reload):
        if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
            raise ValueError("Truncated drive")
    if resumed.get(("stream", 500, subject)) != 0 or resumed.get(("stream", 1050, subject)) != 1:
        raise ValueError("The moving driver never returned after the observer approached")
    continuous = first["stream", 3550, subject]
    returned = second["stream", 1050, subject]
    if continuous[:2] != saved[:2] or returned[:2] != saved[:2]:
        raise ValueError("A different driver or vehicle took the subject's place")
    def point(snapshot):
        return tuple(map(float, snapshot[9:12]))
    if min(dist(point(saved), point(end)) for end in (continuous, returned)) < 100:
        raise ValueError("Driver did not travel the route")
    def order(table, tick):
        snapshots = [table["stream", tick, roles[i]] for i in range(3)]
        if any((s[3], s[5]) != ("340", "1") for s in snapshots):
            raise ValueError("Cannot compare road order across different directed edges")
        return sorted(range(3), key=lambda i: (int(snapshots[i][4]), int(snapshots[i][8]), float(snapshots[i][6])))
    if order(first, 3550) != order(second, 1050):
        raise ValueError("Longitudinal order changed after the return")
    if ordinary:
        entries = [r for r in rows(write / "encounter.txt") if r[0] == "role"]
        if any(r[3] not in ("2", "7", "8") or r[-1] != "racer=0" for r in entries):
            raise ValueError("An active racer entered the ordinary-traffic control")
        for name in roles.values():
            a = first["stream", 3550, name]
            b = second["stream", 1050, name]
            if (a[:6] != b[:6] or not bodies["stream", 3550, name]
                    or not resumed["stream", 1050, name]):
                raise ValueError(f"Lost the lane, identity, edge or visible body for {name}")
        def passage(folder, earliest):
            for r in rows(folder / "moving-step.txt"):
                if (int(r[0]) >= earliest and r[1] == subject and r[7:9] == ["340", "2"]
                        and float(r[9]) <= .20):
                    return int(r[0]) - earliest
            raise ValueError("Missing subject at the downstream timing point")
        original, restored = passage(write, 2500), passage(reload, 0)
        print(f"Downstream timing point after {original}/{restored} updates from the save")
        if long_drive:
            downstream_group(first, second, roles)
    elif long_drive:
        raise ValueError("The long drive requires an ordinary traffic group")
    print(f"Restored lane {saved[2]}, returned lanes {continuous[2]}/{returned[2]}, "
          f"longitudinal order {order(second, 1050)}, "
          f"road-position difference {dist(point(continuous), point(returned)):.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("write", type=Path)
    parser.add_argument("reload", type=Path)
    parser.add_argument("--ordinary", action="store_true", help="require all three non-racing drivers to return in their lanes")
    parser.add_argument("--long-drive", action="store_true", help="follow the ordinary group for 40 s after the save")
    check(**vars(parser.parse_args()))
