"""Check the two Avensis in the private 10 ms Bukhta depot recorder."""
import argparse
from itertools import groupby
from pathlib import Path

from bukhta_motion_check import rows


LEAD = "$$$_GHOST_2540"
REAR = "$$$_GHOST_2539"


def check(folder, scenario):
    fixture = list(rows(folder / "depot.txt"))
    starts = [r for r in fixture if r[0] == "start"]
    if not starts or starts[0][3] != LEAD:
        raise ValueError("Missing lead Avensis at the depot")
    begin = int(starts[0][1])
    end = begin + 3000
    if not any(r[0] == "release" and r[2] == starts[0][2] and int(r[1]) >= end for r in fixture):
        raise ValueError("Missing fixture release")

    identities = {}
    player_ticks = set()
    for tick, ptr, model, name in rows(folder / "actor-tags.txt"):
        t = int(tick)
        if name == "$$$_LIVE_0_0":
            player_ticks.add(t)
        if name in (LEAD, REAR) and model == "14" and begin <= t < end:
            identities[t, name] = ptr
    if player_ticks != set(range(1, 11001)):
        raise ValueError("Incomplete 110 s drive")
    for t in range(begin, end):
        if (t, LEAD) not in identities or (t, REAR) not in identities:
            raise ValueError(f"Missing one of the physical cars at update {t}")

    hits = []
    impulses = folder / "pair-impulses.txt"  # The recorder opens this on its first impulse.
    if impulses.exists():
        for tick, a, b, *_ in rows(impulses):
            t = int(tick)
            if begin <= t < end and {a, b} == {identities[t, LEAD], identities[t, REAR]}:
                hits.append(t)
    print(f"Pair impulse updates: {len(set(hits))}, first: {min(hits, default=None)}")
    if scenario == "contact":
        return bool(hits)

    pedals = list(rows(folder / "pedals.txt"))
    samples = [r for r in pedals if r[1] == LEAD]
    follower = {int(r[0]): r for r in pedals if r[1] == REAR}
    if [int(r[0]) for r in samples] != list(range(begin, end)):
        raise ValueError("Missing pedal samples")
    reverse = [list(group) for active, group in groupby(samples, lambda r: "2" in r[2:4]) if active]
    crossings = {}
    for r in rows(folder / "lane-agents.txt"):
        t, name = int(r[0]), r[1]
        if name in (LEAD, REAR) and -1726 < float(r[-3]) < -1708 and 3945 <= float(r[-2]) < 3960:
            crossings.setdefault(name, t)
    print(f"Reverse manoeuvres: {len(reverse)}, exit ticks: {crossings}")
    if hits or set(crossings) != {LEAD, REAR} or not end < crossings[LEAD] < crossings[REAR]:
        return False
    if scenario == "queued":
        # Include coasting after a reverse controller exits.
        peak = float(samples[0][5])
        retreat = 0.0
        for r in samples:
            y = float(r[5])
            peak = max(peak, y)
            retreat = max(retreat, peak - y)
        print(f"Maximum backward displacement: {retreat:.4f} m")
        return not reverse and retreat < 0.1
    if not reverse:
        return False
    first = reverse[0]
    travel = float(first[0][5]) - float(first[-1][5])
    print(f"First reverse: {first[0][0]}..{first[-1][0]}, {travel:.4f} m")
    start, stop = int(first[0][0]), int(first[-1][0])
    if any(t not in follower for t in range(start, stop + 1)):
        raise ValueError("Missing rear driver during reverse")
    separation = float(first[0][5]) - float(follower[start][5])
    rear_travel = float(follower[stop][5]) - float(follower[start][5])
    print(f"Origin separation at reverse entry: {separation:.3f} m, rear travel: {rear_travel:.3f} m")
    if scenario == "free":
        if separation < 40 or abs(rear_travel) > 0.1:
            raise ValueError("Missing stationary distant rear car")
        return len(first) >= 298 and 11 < travel < 12.5
    if not 20 <= separation <= 25 or rear_travel <= 2:
        raise ValueError("Missing approaching rear car")
    brake = next((i for i, r in enumerate(first) if float(r[9]) == -1), None)
    return (brake is not None and brake < len(first) - 1 and 0 < travel < 5
            and all(float(r[7]) == 0 and float(r[8]) == 1 for r in first[brake:])
            and first[-1][3] == "1" and float(first[-1][6]) < 0.25)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("scenario", choices=("queued", "arrival", "free", "contact"))
    args = parser.parse_args()
    try:
        passed = check(args.folder, args.scenario)
    except (ValueError, OSError) as exc:
        parser.exit(2, f"Insufficient trace coverage: {exc}\n")
    raise SystemExit(0 if passed else 1)
