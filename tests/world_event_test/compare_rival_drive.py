"""Compare the same freight racer on the same road with two loaded trucks."""
from pathlib import Path
import sys


def read(root, side, model, mode, step):
    path = root / side / f"rival-drive-{model}-{mode}-{step}.txt"
    samples = [(int(t), float(v)) for t, v in (line.split() for line in path.read_text().splitlines())]
    if [t for t, _ in samples] != [step, *range(1000, 8001, 1000)]:
        raise ValueError(f"Incomplete speed trace: {path}")
    return [v for _, v in samples]


def check(root):
    classic = read(root, "stock", "kamaz", "classic", 10)
    speeds = {}
    for model in ("kamaz", "daf"):
        for side in ("stock", "canonical"):
            if read(root, side, model, "classic", 10) != classic:
                raise ValueError(f"Classic target changed for {side} {model}")
        if classic != read(root, "stock", model, "limited", 10):
            raise ValueError("Stock controls differ")
        for step in (10, 20):
            run = read(root, "canonical", model, "limited", step)
            if not (0 < run[0] < 0.1 and all(a < b for a, b in zip(run, run[1:])) and run[-1] < classic[-1]):
                raise ValueError(f"Unexpected launch or acceleration: {model}, {step} ms")
            speeds[model, step] = run
        for a, b in zip(speeds[model, 10][1:], speeds[model, 20][1:]):
            if abs(a - b) > 0.5:
                raise ValueError(f"Step-sensitive speed for {model}: {a}, {b} m/s")
    for step in (10, 20):
        if not all(a < b for a, b in zip(speeds["kamaz", step][1:], speeds["daf", step][1:])):
            raise ValueError(f"Missing drivetrain distinction at {step} ms")
        print(f'{step} ms, 8 s: KamazR {speeds["kamaz", step][-1]:.3f}, DafR {speeds["daf", step][-1]:.3f} m/s')


if __name__ == "__main__":
    check(Path(sys.argv[1]))
