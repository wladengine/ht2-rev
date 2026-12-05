"""Compare the ordered native traces, keeping the first mismatch and a summary in the run."""
import hashlib
import json
import struct
import sys
from collections import Counter
from itertools import zip_longest
from pathlib import Path


def clock_value(word):
    return struct.unpack(">d", bytes.fromhex(word.split("=")[1]))[0]


def observations(data):
    lines = data.decode("ascii").splitlines()
    if not lines or lines[-1] != "PASS":
        raise ValueError("incomplete trace")
    events = {"load": Counter(), "ticks": Counter()}
    poses = {}
    start = {}
    clocks = []
    rosters = []
    draws = {}
    position_rows = 0
    for line in lines:
        row = line.split()
        if row[0] in ("event", "present"):
            phase = "load" if row[1] == "0" else "ticks"
            events[phase][f"{row[0]}-{row[2]}"] += 1
        elif row[0] == "clock":
            tick = int(row[1])
            if tick != len(clocks):
                raise ValueError(f"missing or unordered checkpoint before tick {tick}")
            clocks.append(dict(session=clock_value(row[2]), campaign=clock_value(row[3]),
                               hour=clock_value(row[4])))
            poses = {}
        elif row[0] == "pose":
            if int(row[1]) != len(clocks) - 1 or row[2] in poses:
                raise ValueError(f"unexpected pose {row[1:3]}")
            poses[row[2]] = row[-1]
            position_rows += 1
        elif row[0] == "roster":
            if len(poses) != int(row[2]) or int(row[1]) != len(rosters):
                raise ValueError(f"incomplete roster at {row[1]}")
            rosters.append(len(poses))
            if row[1] == "0":
                start = poses.copy()
        elif row[0] == "rng":
            draws[row[2]] = int(row[4].split("=")[1])
    if len(clocks) != 257 or len(rosters) != len(clocks):
        raise ValueError("expected post-load state and 256 complete ticks")
    return dict(sha256=hashlib.sha256(data).hexdigest(), ticks=len(clocks)-1,
                first_clock=clocks[0], last_clock=clocks[-1], events=events, rng_draws=draws,
                position_rows=position_rows, roster_range=[min(rosters), max(rosters)],
                common_ids=len(start.keys() & poses.keys()),
                moved_since_load=sum(start[k] != poses[k] for k in start.keys() & poses.keys()))


def main(stock_path, candidate_path, output):
    stock, candidate = stock_path.read_bytes(), candidate_path.read_bytes()
    result = {"match": stock == candidate}
    if not result["match"]:
        for line, (left, right) in enumerate(zip_longest(stock.splitlines(keepends=True),
                                                         candidate.splitlines(keepends=True)), 1):
            if left != right:
                result["first_difference"] = dict(line=line,
                    stock=left.decode("ascii") if left is not None else None,
                    canonical=right.decode("ascii") if right is not None else None)
                break
    for label, data in [("stock", stock), ("canonical", candidate)]:
        try:
            result[label] = observations(data)
        except (ValueError, IndexError) as exc:
            result[label] = {"error": str(exc)}
            result["match"] = False
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    return 0 if result["match"] else 1


if __name__ == "__main__":
    sys.exit(main(*map(Path, sys.argv[1:])))
