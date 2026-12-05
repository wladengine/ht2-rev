"""Check cargo mass and human pace against delivery times and payments."""
from pathlib import Path
import re
import sys


def read(directory, suffix):
    report = (directory / f"freight-limited-{suffix}.txt").read_text(encoding="cp1251")
    if not report.rstrip().endswith("PASS"):
        raise ValueError(f"Incomplete drive: {suffix}")
    unloads = re.findall(r"^UNLOAD ([0-9.]+) \$\$\$_AI_17 job=3 ", report, re.MULTILINE)
    payments = re.findall(r"^FREIGHT [0-9.]+ \$\$\$_AI_17 ([0-9.]+)", report, re.MULTILINE)
    if len(unloads) != 1 or len(payments) != 1 or float(payments[0]) <= 0:
        raise ValueError(f"Expected one unload and one payment: {suffix}")
    return float(unloads[0])


def check(directory):
    for step in ("10ms", "20ms"):
        normal = read(directory, f"daf-paced-{step}")
        delayed = read(directory, f"daf-paced-{step}-delayed")
        if abs(normal - delayed) > .05:
            raise ValueError(f"Delayed human changed DAF delivery at {step}: {normal}, {delayed}")
    times = {}
    for vehicle in ("daf", "kamaz"):
        moving = read(directory, f"{vehicle}-paced-gears-10ms")
        parked = read(directory, f"{vehicle}-gears-10ms")
        if abs(moving - parked) > .05:
            raise ValueError(f"Parked human changed {vehicle} delivery: {moving}, {parked}")
        for step in ("10ms", "20ms"):
            light = read(directory, f"{vehicle}-gears-paced-one-tonne-{step}")
            medium = read(directory, f"{vehicle}-paced-gears-{step}")
            heavy = read(directory, f"{vehicle}-gears-paced-eight-tonnes-{step}")
            if not light < medium < heavy:
                raise ValueError(f"{vehicle} load ordering at {step}: {light}, {medium}, {heavy}")
        times[vehicle] = moving
    if times["daf"] >= times["kamaz"]:
        raise ValueError(f"Loaded chassis lost their performance difference: {times}")
    print("PASS independent pace, one payment per delivery", times)


if __name__ == "__main__":
    check(Path(sys.argv[1]))
