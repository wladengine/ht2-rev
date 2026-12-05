"""Measure the indication, actual lateral motion and lane crossing in a 10 ms highway capture."""
import argparse
from itertools import groupby
from math import hypot, isfinite
from pathlib import Path

from bukhta_junction_check import margin
from bukhta_motion_check import rows
from highway_gap_check import check as check_gap
from highway_lane_check import check as check_lane


def check_extra_driver(folder, name):
    subject, = (r[2] for r in rows(folder / "encounter.txt") if r[:2] == ["role", "0"])
    tracks = {subject: {}, name: {}}
    for r in rows(folder / "corners.txt"):
        tick = int(r[0])
        if tick >= 251 and r[1] in tracks:
            xy = list(map(float, r[2:10]))
            if len(xy) != 8 or not all(map(isfinite, xy)):
                raise ValueError("Incomplete outline at the third-driver pass")
            tracks[r[1]][tick] = list(zip(xy[::2], xy[1::2]))
    ego, other = tracks[subject], tracks[name]
    ticks = range(251, 4001)
    if any(t not in track for t in ticks for track in (ego, other)):
        raise ValueError("Missing third-driver footprint")
    # The first two corners are the rear edge, the last two the front edge.
    def signed_gap(t):
        a, b = ego[t], other[t]
        fx, fy = a[3][0] - a[0][0], a[3][1] - a[0][1]
        dx, dy = (sum(q[i] - p[i] for p, q in zip(a, b)) / 4 for i in (0, 1))
        return (dx*fx + dy*fy) / hypot(fx, fy)
    passage = next((t for t in ticks if t > 251 and signed_gap(t-1) < 0 <= signed_gap(t)), None)
    if passage is None or signed_gap(251) >= -15 or signed_gap(4000) <= 15:
        raise ValueError("The additional driver did not approach from behind and pass")
    ids = {(int(t), ptr): n for t, ptr, _, n in rows(folder / "actor-tags.txt") if n in tracks}
    for t, a, b, *_ in rows(folder / "impulses.txt"):
        tick = int(t)
        if tick in ticks and {ids.get((tick, a)), ids.get((tick, b))} == set(tracks):
            raise ValueError(f"Third driver hit the subject at {tick}")
    gap, closest = min((margin(ego[t], other[t]), t) for t in ticks)
    if gap <= 0:
        raise ValueError(f"Third driver's body crossed the subject at {closest}")
    print(f"  Additional driver passed at {passage}, least footprint clearance {gap:.3f} m at {closest}")


def check(folder, cancelled=False, partial=False, smooth=False, closing_driver=None):
    case = (folder / "encounter-mode.txt").read_text().strip().split("-")[-1]
    if case == "gap":
        check_gap(folder, accelerating_rear=cancelled, resident_pass=partial)
    else:
        check_lane(folder)
    samples = [(int(t), float(now), float(before), float(after), float(width), int(intent), int(lamp))
               for t, now, before, after, width, intent, lamp in rows(folder / "signals.txt")]
    expected = [-1, 1] if case in ("slow", "gap") else [1]
    groups = [(direction, list(series)) for direction, series in groupby(samples, key=lambda r: r[5])
              if direction]
    if cancelled:
        direction, aborted = groups.pop(0)
        next_start = groups[0][1][0][0]
        between = [r for r in samples if aborted[-1][0] < r[0] < next_start]
        # A newly closing gap can cancel an illuminated pulse at any point
        # before the notice interval expires, including its first 100 ms.
        if (direction != -1 or aborted[0][6] != direction
                or not 0 < aborted[-1][1] - aborted[0][1] < .69
                or any(r[6] not in (0, direction) for r in aborted)
                or not between or any(r[5] or r[6] for r in between)
                or any(abs(r[3] - r[2]) > .004 for r in aborted + between)
                or any(int(r[3] / r[4]) != 2 for r in aborted + between)):
            raise ValueError("A cancelled indication moved the car or stayed active")
        print(f"  Aborted at {aborted[-1][0]+1} before lateral movement")
    def first_motion(series, direction):
        if smooth:
            # Two millimetres of sustained displacement exceeds road-frame
            # jitter even on the curved 340 approach.
            return next(r for r in series if direction * (r[3] - series[0][3]) >= .002)
        return next(r for r in series if direction * (r[3] - r[2]) > .004)

    maximum_notice = .77 if smooth else .73
    if partial:
        direction, first = groups.pop(0)
        following = [r for r in samples if first[-1][0] < r[0] < groups[0][1][0][0]]
        width = first[0][4]
        origin = first[0][3]
        began = first_motion(first, direction)
        excursion = origin - min(r[3] for r in first)
        if (direction != -1 or first[0][6] != -1 or not .695 <= began[1] - first[0][1] <= maximum_notice
                or not .10*width < excursion < .5*width or not following
                or any(int(r[3]/width) != 2 for r in first + following)
                or any(r[5] or r[6] for r in following)
                or abs(following[-1][3]-origin) > .01*width):
            raise ValueError("The interrupted pass failed to signal or recover in its original lane")
        if smooth:
            # Check the commanded lateral speed, expressed in each update's
            # own road frame. Reject an immediate reversal or oscillation at
            # the centre of the original lane.
            motion = first[-2:] + following
            rates = [(row[3] - row[2]) / (row[1] - prev[1])
                     for prev, row in zip(motion, motion[1:])]
            peak = max(abs(b - a) / (row[1] - prev[1])
                       for a, b, prev, row in zip(rates, rates[1:], motion[1:], motion[2:]))
            if peak > 3.2 or rates[0] >= -1 or min(rates[1:3]) >= 0:
                raise ValueError(f"Discontinuous lateral reversal, peak {peak:.2f} m/s²")
            if max(r[3] - origin for r in following) > .025:
                raise ValueError("Recovery overshot the centre of the original lane")
            print(f"  Peak lateral acceleration during recovery {peak:.2f} m/s²")
        print(f"  Cancelled at {first[-1][0]+1} after {excursion:.3f} m within the original lane")
    if closing_driver:
        check_extra_driver(folder, closing_driver)
        if [direction for direction, _ in groups] != [-1, 1, 1]:
            raise ValueError("Expected a cancelled return followed by one completed return")
        direction, aborted = groups.pop(1)
        quiet = [r for r in samples if aborted[-1][0] < r[0] < groups[1][1][0][0]]
        origin, width = aborted[0][3:5]
        if (aborted[0][6] != direction or not 0 < aborted[-1][1] - aborted[0][1] < .69
                or not quiet or any(r[5] or r[6] for r in quiet)
                or any(int(r[3]/width) != 1 or abs(r[3]-origin) > .01 for r in aborted + quiet)):
            raise ValueError("Rightward movement continued into the third driver's gap")
        print(f"  Right indication cancelled at {aborted[-1][0]+1} before the return")
    if [direction for direction, _ in groups] != expected:
        raise ValueError("Unexpected number or direction of signals")
    for direction, series in groups:
        tick, start, _, origin, width, _, first_lamp = series[0]
        if first_lamp != direction or any(b[0] != a[0] + 1 for a, b in zip(series, series[1:])):
            raise ValueError(f"Missing first flash or incomplete manoeuvre at {tick}")
        # Sub-millimetre corrections on the road curve can occur while keeping lane.
        # A deliberate crossing produces a sustained step of several mm per update.
        moving = first_motion(series, direction)
        cross = next(r for r in series if int(r[3] / r[4]) != int(origin / width))
        notice = moving[1] - start
        if not .695 <= notice <= maximum_notice or cross[0] <= moving[0]:
            raise ValueError(f"Incorrect warning time {notice:.3f} s at {tick}")
        phases = [(value, list(group)) for value, group in groupby(series, key=lambda r: r[6])]
        if len(phases) < 3:
            raise ValueError(f"Missing blink cycle at {tick}")
        for (lamp, pulse), (_, following) in zip(phases, phases[1:]):
            duration = following[0][1] - pulse[0][1]
            if lamp not in (0, direction) or not .3899 <= duration <= .4101:
                raise ValueError(f"Wrong lamp state or duration at {pulse[0][0]}")
        print(f"  {'Right' if direction > 0 else 'Left'} flash {tick}, "
              f"{'2 mm displacement' if smooth else 'first lateral step'} {moving[0]}, crossed {cross[0]}, notice {notice:.2f} s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    aborts = parser.add_mutually_exclusive_group()
    aborts.add_argument("--cancelled", action="store_true", help="accelerating rear, cancel before movement")
    aborts.add_argument("--partial", action="store_true", help="steady rear, cancel within the original lane")
    parser.add_argument("--smooth", action="store_true", help="measure eased starts and cancellation")
    aborts.add_argument("--closing-driver", help="name of an additional unscripted driver overtaking from behind")
    args = parser.parse_args()
    for folder in args.folders:
        check(folder, args.cancelled, args.partial, args.smooth, args.closing_driver)
