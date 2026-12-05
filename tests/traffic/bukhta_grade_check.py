"""Five-car stop and release in both directions on Bukhta road 731 (10 ms)."""
import argparse
import math
from pathlib import Path

from bukhta_motion_check import rows


ORDER = [f'$$$_GHOST_{n}' for n in (2540, 2539, 2541, 2542, 2538)]


def check(folder, reverse):
    sign = -1 if reverse else 1
    seeds = {row[1] for row in rows(folder / 'seed-body.txt')
             if row[0] == '250' and row[2:4] == ['0', '0']}
    routes = {row[1]: row[2] for row in rows(folder / 'encounter.txt') if row[0] == 'placed'}
    if seeds != set(ORDER) or any(routes[name] != ('1048/731/1' if reverse else '1067/731/0')
                                   for name in ORDER):
        raise ValueError('The five vehicles did not start in the specified lane and direction')
    frames = {}
    for tick, name, road, obj, u, step, x, y, z, lane in rows(folder / 'advance.txt'):
        t = int(tick)
        if name not in ORDER or not 251 <= t <= 1749:
            continue
        if road != '731' or obj != '0' or lane != '0':
            raise ValueError(f'{t}: {name} left the measured road or lost lane 0 ({road}/{obj}, {lane})')
        sample = tuple(map(float, (u, step, x, y, z)))
        frame = frames.setdefault(t, {})
        if not all(map(math.isfinite, sample)) or name in frame:
            raise ValueError(f'{t}: invalid or duplicate sample for {name}')
        frame[name] = sample

    starts = {}
    min_gap = math.inf
    for t in range(251, 1750):
        frame = frames.get(t, {})
        if set(frame) != set(ORDER):
            raise ValueError(f'{t}: incomplete queue')
        for leader, follower in zip(ORDER, ORDER[1:]):
            front, back = frame[leader], frame[follower]
            if sign * (front[0] - back[0]) <= 0:
                raise ValueError(f'{t}: {follower} crossed {leader}')
            min_gap = min(min_gap, math.dist(front[2:], back[2:]))
        for name, sample in frame.items():
            if t > 251 and sign * (sample[0] - frames[t-1][name][0]) < -0.0001:
                raise ValueError(f'{t}: {name} moved back up the queue')
            if 1250 <= t < 1350 and (sample[1] > 0.0001 or
                    math.dist(sample[2:], frames[1250][name][2:]) > 0.02):
                raise ValueError(f'{t}: {name} did not hold its stop')
            if t >= 1350 and math.dist(sample[2:], frames[1350][name][2:]) >= 0.10:
                starts.setdefault(name, t)
    lead, last = frames[251][ORDER[0]], frames[251][ORDER[-1]]
    grade = 100 * (lead[4] - last[4]) / math.dist(lead[2:4], last[2:4])
    if sign * grade < 4 or min_gap < 18 or set(starts) != set(ORDER):
        raise ValueError(f'Grade {grade:.2f}%, minimum anchor gap {min_gap:.2f} m, restarts {starts}')
    print(f'{grade:+.2f}% grade, minimum 3D anchor separation {min_gap:.2f} m, '
          f'0.10 m after release in {[round((starts[n]-1350)*0.01, 2) for n in ORDER]} s')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('up', type=Path)
    parser.add_argument('down', type=Path)
    args = parser.parse_args()
    check(args.up, False)
    check(args.down, True)
