"""Check road-to-wheel velocity continuity and actual player/body contact at 10 ms."""
import argparse
from math import ceil, dist, hypot, isfinite
from pathlib import Path

from bukhta_motion_check import rows


def turn(a, b, c):
    return (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0])


def hull(points):
    points = sorted(set(points))

    def side(sequence):
        result = []
        for point in sequence:
            while len(result) >= 2 and turn(result[-2], result[-1], point) <= 0:
                result.pop()
            result.append(point)
        return result[:-1]

    outline = side(points) + side(reversed(points))
    if len(outline) < 3:
        raise ValueError("Degenerate contact outline")
    return outline


def edges(poly):
    return zip(poly, poly[1:] + poly[:1])


def point_distance(point, poly):
    if all(turn(a, b, point) >= 0 for a, b in edges(poly)):
        return 0.
    best = float("inf")
    for a, b in edges(poly):
        dx, dy = b[0] - a[0], b[1] - a[1]
        t = ((point[0]-a[0])*dx + (point[1]-a[1])*dy) / (dx*dx + dy*dy)
        t = max(0., min(1., t))
        best = min(best, hypot(point[0]-a[0]-t*dx, point[1]-a[1]-t*dy))
    return best


def separation(a, b):
    # A separating axis exists exactly when these two convex polygons are disjoint.
    for poly in (a, b):
        for p, q in edges(poly):
            values = [turn(p, q, vertex) for vertex in (b if poly is a else a)]
            if max(values) < 0:
                return min(min(point_distance(v, b) for v in a),
                           min(point_distance(v, a) for v in b))
    return 0.


def check_restart_speed(folder, samples, leave, encounter):
    # Both runs prescribe 20 m/s from the first road tick. Use the measured
    # centres for the speed check so a limiter that only logs its result fails.
    requests = {int(t): (float(dt), float(step)) for t, dt, step in rows(folder / "road-request.txt")}
    initial = hypot(*map(float, samples[leave-1][14:16]))
    if not (2 < initial < 10 if encounter else 15 < initial < 20):
        raise ValueError(f"Wrong outgoing wheel speed {initial:.3f}")
    # A slower body needs longer to reach cruise under the same acceleration limit.
    end = max(650, 10 * ceil((20. - initial) / (2.5 * .1)) + 60)
    for tick in range(leave, leave + end):
        if tick not in requests:
            raise ValueError(f"Missing cruise request at {tick}")
        dt, step = requests[tick]
        if not (dt > 0 and abs(step / dt - 20.) <= .02):
            raise ValueError(f"The road controller did not request cruising speed at {tick}")
    speeds = []
    for offset in range(50, end, 10):
        tick = leave + offset
        start = tuple(map(float, samples[tick][8:10]))
        end = tuple(map(float, samples[tick+10][8:10]))
        speed = dist(start, end) / .1
        limit = min(20., initial + 2.5 * (offset + 5) * .01)
        # The body is offset from the spline on a bend. Its horizontal
        # speed can differ slightly from the route parameter speed.
        if speed > limit + .75:
            raise ValueError(f"Early cruise-speed jump {speed:.3f} m/s at {tick}, expected at most {limit+.75:.3f}")
        speeds.append(speed)
    if max(speeds[-10:]) < 18:
        raise ValueError("The driver did not recover cruising speed")
    print(f"Departure {initial:.3f} m/s, first post-blend 100 ms {speeds[0]:.3f} m/s, "
          f"peak during the last second {max(speeds[-10:]):.3f} m/s")


def check(folder, encounter, cruise=False):
    samples = {int(r[0]): r for r in rows(folder / "handoff-player.txt")}
    switches = [t for t in samples if t-1 in samples and
                samples[t-1][4] == "2" and samples[t][4] == "1"]
    if len(switches) != 1:
        raise ValueError("Expected one observed road-to-wheel transition")
    start, = switches
    def velocity(t):
        return dist([float(x) for x in samples[t][8:11]],
                    [float(x) for x in samples[t+1][8:11]]) / .010
    before = velocity(start-2)
    after = velocity(start)
    switch_speed = velocity(start-1)
    if not (18 < before < 22 and abs(after-before) < 1
            and abs(switch_speed-before) < 2 and abs(velocity(start+1)-before) < 1):
        raise ValueError(f"Velocity discontinuity at {start}: {before:.3f} -> {after:.3f} m/s")
    ids = set(samples[start][2:4])
    hits = [(int(t), (float(x), float(y))) for t, a, b, x, y, *_ in rows(folder / "impulses.txt")
            if {a, b} == ids]
    if bool(hits) != encounter or any(samples[t][4] != "1" or samples[t][7] != "1" for t, _ in hits):
        raise ValueError("Unexpected pair contact or inactive body")
    # Only the prescribed close encounter is needed for the 2-D collision check.
    near = {t for t, r in samples.items() if float(r[6]) < 25 and r[4] == "1"}
    if not near or not all(t in near for t, _ in hits):
        raise ValueError("Missing close approach")
    exits = [t for t in samples if t-1 in samples and samples[t-1][4] == "1" and samples[t][4] == "2"]
    if len(exits) != 1:
        raise ValueError("Expected one observed wheel-to-road transition")
    leave, = exits
    if cruise:
        check_restart_speed(folder, samples, leave, encounter)
    before_leave = velocity(leave-2)
    if abs(velocity(leave-1) - before_leave) > 1:
        raise ValueError(f"Discontinuous departure speed at {leave}")
    track = {}
    outlines = {}
    for t, name, count, *values in rows(folder / "contact-hull.txt"):
        t = int(t)
        if leave-1 <= t <= leave+55 and name == samples[start][1]:
            values_at_tick = list(map(float, values))
            track[t] = list(zip(values_at_tick[::3], values_at_tick[1::3], values_at_tick[2::3]))
        if t not in near or name not in (samples[start][1], "$$$_LIVE_0_0"):
            continue
        xyz = list(map(float, values))
        if len(xyz) != 3*int(count) or not all(map(isfinite, xyz)):
            raise ValueError("Invalid collision points")
        outlines[t, name] = hull(list(zip(xyz[::3], xyz[1::3])))
    def pair(t):
        return outlines[t, samples[start][1]], outlines[t, "$$$_LIVE_0_0"]
    closest = min(separation(*pair(t)) for t in near)
    if encounter:
        tick, point = hits[0]
        # The solver writes its impulse after the sampled pose. Inspect the two
        # bracketing updates for each body at the reported world-space point.
        errors = [min(point_distance(point, pair(t)[j]) for t in (tick, tick+1)) for j in (0, 1)]
        if max(errors) > .35 or closest > .15:
            raise ValueError(f"Actual contact disagrees with either body outline: {errors}")
        change = dist(tuple(map(float, samples[tick][14:17])), tuple(map(float, samples[tick+1][14:17])))
        if change < .25:
            raise ValueError("Missing response to the first player impulse")
    elif closest < .1:
        raise ValueError(f"Adjacent vehicle contacted the body outline: {closest:.3f}")
    peak_step = max(dist(a, b) for t in range(leave-1, leave+55)
                    for a, b in zip(track[t], track[t+1]))
    if peak_step > .26:
        raise ValueError(f"A collision point jumped {peak_step:.3f} m during road return")
    if not any(r[:2] == ["P", "4000"] for r in rows(folder / "hop.txt")):
        raise ValueError("Incomplete route")
    print(f"Mode change {start}, speed {before:.3f} -> {after:.3f} m/s, "
          f"minimum hull gap {closest:.3f} m, first pair impulse {hits[0][0] if hits else 'none'}, "
          f"road return {leave} at {velocity(leave-1):.3f} m/s, peak point step {peak_step:.3f} m")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("contact", type=Path)
    parser.add_argument("adjacent", type=Path)
    parser.add_argument("--cruise", action="store_true", help="check controlled acceleration back to 20 m/s")
    args = parser.parse_args()
    check(args.contact, True, args.cruise)
    check(args.adjacent, False, args.cruise)
