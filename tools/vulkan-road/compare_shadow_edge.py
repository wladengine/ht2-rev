"""Compare both headlamp shadow maps to same-fragment ray tests in a bridge audit PPM."""
import argparse
import json

import numpy as np
from PIL import Image


def falling_edges(values, valid):
    # Require four valid and unbroken pixels on each side so vegetation,
    # clipped regions and isolated bright pixels do not define a bank edge.
    return [y for y in range(4, len(values) - 3)
            if valid[y-4:y+4].all() and values[y-4:y].all()
            and not values[y:y+4].any()]


def compare(image, bounds):
    x0, y0, x1, y1 = bounds
    if not (0 <= x0 < x1 <= image.width and 0 <= y0 < y1 <= image.height):
        raise ValueError("ROI is outside the frame")
    red, green, blue = np.asarray(image.convert("RGB").crop(bounds), dtype=int).transpose(2, 0, 1)
    # The legacy screenshot converts each 5-bit red channel back to 0..255.
    codes = np.array([32, 98, 156, 222])
    tag = np.argmin(abs(red[:, :, None] - codes), axis=2)
    valid = abs(red - codes[tag]) <= 3
    if not valid.any():
        raise ValueError("No audit pixels in ROI")
    output = {"pixels": int(valid.sum())}
    for i, channel in enumerate((green, blue)):
        exact = (tag & (1 << i)) != 0
        mapped = channel >= 128
        errors = []
        missing = 0
        for x in range(x1-x0):
            reference = falling_edges(exact[:, x], valid[:, x])
            candidate = falling_edges(mapped[:, x], valid[:, x])
            if not candidate:
                missing += len(reference)
                continue
            errors.extend(min(abs(y-z) for z in candidate) for y in reference)
        output[f"lamp_{i}"] = {
            "different_percent": float(100 * ((exact != mapped) & valid).sum() / valid.sum()),
            "matched_edges": len(errors), "unmatched_edges": missing,
            "edge_p95_px": float(np.percentile(errors, 95)) if errors else None,
            "edge_max_px": max(errors, default=None),
        }
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture")
    parser.add_argument("--roi", nargs=4, type=int, default=(825, 543, 910, 623))
    args = parser.parse_args()
    with Image.open(args.capture) as capture:
        print(json.dumps(compare(capture, tuple(args.roi)), indent=2))
