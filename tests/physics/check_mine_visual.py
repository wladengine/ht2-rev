"""Compare finalized draw probes and identical ride CSVs from the mine side replay."""
import csv
import sys
from pathlib import Path


def check(before, after):
    trace = before.with_suffix(".csv").read_bytes()
    if trace != after.with_suffix(".csv").read_bytes():
        raise ValueError("vehicle or input changed")
    ride = list(csv.DictReader(trace.decode("ascii").splitlines()))
    expected = {int(row["tick"]) - 1 for row in ride
                if abs(float(row["RL_x"]) - 2550) < 8 and float(row["RL_support"]) == 1}
    if len(expected) != 129:
        raise ValueError("incomplete corner replay")
    for folder in (before, after):
        seen = set()
        worst = 0.
        with (folder / "surface.csv").open() as stream:
            for tick, *values in csv.reader(stream):
                k = int(tick)
                if k not in expected:
                    continue
                x, y, contact, query, mesh = map(float, values)
                row = ride[k + 1]
                if [x, y, contact] != [float(row["RL_" + axis]) for axis in "xyz"]:
                    raise ValueError("draw/contact mismatch")
                if not (abs(mesh-contact) < 100 and abs(mesh-query) < 100):
                    raise ValueError("invalid probe")
                worst = max(worst, abs(mesh-contact), abs(mesh-query))
                seen.add(k)
        if seen != expected:
            raise ValueError("missing visible triangles")
        print(folder.name, len(seen), worst)
        if folder == after and worst > .01:
            raise ValueError("mesh exceeds 1 cm tolerance")


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
