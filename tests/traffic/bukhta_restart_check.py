"""Check the stop wave on road 753 in an unstaged 10 ms bukhta_lights trace."""
import argparse
from math import dist
from pathlib import Path

from bukhta_motion_check import rows


def check_previous_hold(folder):
    head, middle, back = ("$$$_GHOST_" + n for n in ("2542", "2543", "2545"))
    first, last = 2679, 2726
    positions = {n: {} for n in (head, middle, back)}
    for r in rows(folder / "lane-agents.txt"):
        t, n = int(r[0]), r[1]
        if n in positions and r[5] == "753":
            positions[n][t] = tuple(map(float, r[12:15]))

    # Driver 2542 is in physics. Check the tagged body independently of its
    # road projection, which can lag the moving body.
    tags = {int(t): ptr for t, ptr, _, n in rows(folder / "actor-tags.txt") if n == head}
    head_body = {int(t): tuple(map(float, xyz[:3]))
                 for _, t, ptr, _, _, *xyz in rows(folder / "hop.txt") if tags.get(int(t)) == ptr}
    if max(dist(head_body[first], head_body[t]) for t in range(first, last + 1)) > .001:
        raise ValueError("Lead body was moving during the reported hold")
    if dist(head_body[last], head_body[last + 1]) < .0001:
        raise ValueError("Lead body's release sample is missing")
    for n, track in positions.items():
        if n != head and max(dist(track[first], track[t]) for t in range(first, last + 1)) > .001:
            raise ValueError(f"{n} was moving during the hold")
        if dist(track[last], track[last + 250]) <= 1:
            raise ValueError(f"{n} failed to restart")
    if dist(positions[back][last], positions[back][first - 500]) < .1:
        raise ValueError("Rear driver did not advance before the second stop")

    # Depending on its lane, 2545 can be capped by the ordinary follower or
    # the receiving-lane front-gap check. Require the right neighbour and a
    # binding constraint on every update in the hold.
    decisions = {middle: set(), back: set()}
    for t, _, follower, leader, _, proposed, allowed in rows(folder / "giveway.txt"):
        if (follower, leader) in ((middle, head), (back, middle)):
            if float(allowed) < .00001 and float(proposed) > .001:
                decisions[follower].add(int(t))
    merge = folder / "merge-gaps.txt"
    if merge.exists():
        for t, other, ahead, gap, requested in rows(merge):
            if other == middle and ahead == "1" and abs(float(gap) - 20) < .001 and float(requested) >= 1:
                decisions[back].add(int(t))
    for n, evidence in decisions.items():
        missing = set(range(first, last)) - evidence
        if missing:
            raise ValueError(f"Missing limiting neighbour for {n} at {min(missing)}")
    print("2542 body resumed at", last + 1, "upstream constraints verified through", last - 1)
    print("Road displacement in the next 2.5 s (m)",
          {n: round(dist(tr[last], tr[last + 250]), 3) for n, tr in positions.items()})


def check_release(folder):
    names = ["$$$_GHOST_" + n for n in ("2542", "2543", "2545")]
    positions = {n: {} for n in names}
    for r in rows(folder / "lane-agents.txt"):
        if r[1] in positions:
            positions[r[1]][int(r[0])] = tuple(map(float, r[12:15]))
    first, last = 2679, 2726
    exits = []
    for name, track in positions.items():
        if min(dist(track[t - 1], track[t]) for t in range(first, last + 1)) < .001:
            raise ValueError(f"{name} stopped during the former hold")
        gate = next((t for t in range(last + 1, 6600)
                     if track[t-1][1] < 3945 <= track[t][1] and -1730 < track[t][0] < -1704), None)
        if gate is None:
            raise ValueError(f"{name} did not cross the exit")
        exits.append(gate)
        print(name, "road displacement (m)", round(dist(track[first-1], track[last]), 3),
              "exit update", gate)
    if not exits[0] < exits[1] < exits[2]:
        raise ValueError("Lost queue order")
    targets = {int(r[0]): float(r[1]) for r in rows(folder / "head-target.txt")}
    brakes = {int(r[0]): float(r[6]) for r in rows(folder / "head-pedal.txt")}
    if min(targets[t] for t in range(first, last + 1)) <= 0:
        raise ValueError("2542 still requested a stop")
    if max(brakes[t] for t in range(first, last + 1)) >= .99:
        raise ValueError("2542 applied full brake behind the departing leader")
    tags = {(int(t), ptr): name for t, ptr, _, name in rows(folder / "actor-tags.txt")}
    for tick, a, b, *_ in rows(folder / "impulses.txt"):
        t = int(tick)
        if 415 <= t <= exits[-1] and tags.get((t, a)) in names and tags.get((t, b)) in names:
            raise ValueError(f"Queue contact at {t}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--previous-hold", action="store_true", help="verify the original stop chain")
    args = parser.parse_args()
    if args.previous_hold:
        check_previous_hold(args.folder)
    else:
        check_release(args.folder)
