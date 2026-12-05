"""Build a private native terrain override or a refined OBJ from a stock 257-square tile."""
import argparse
from pathlib import Path
import math
import numpy as np


def read_tile(path):
    raw = path.read_bytes()
    if len(raw) != 257 * 257 * 2:
        raise ValueError("expected a 257 x 257 little-endian height tile")
    return np.frombuffer(raw, dtype="<u2").reshape(257, 257).astype(float)


def mine_grid(directory):
    """Assemble the 3 km drawable lattice using TGrid_Height's tile selection."""
    tiles = np.stack([read_tile(directory / f"terrain{i}.raw") for i in range(3)])
    x, y = np.ogrid[:769, :769]
    tx, ty = x // 257, y // 257
    selected = np.where(tx + ty == 2, 0, 2)
    use_second = ((tx == 0) & (ty == 2) & (771-y <= 257-x)) | (
                  (tx == 2) & (ty == 0) & (771-x <= 257-y))
    return tiles[np.where(use_second, 1, selected), x % 257, y % 257]


def influence(side, area, factor):
    """Fade from zero on the rectangle boundary to full strength eight source samples inside."""
    if area is None:
        return 1.
    x, y = np.ogrid[:side, :side]
    x0, y0, x1, y1 = area
    dx = np.minimum(x / factor - x0, x1 - x / factor)
    dy = np.minimum(y / factor - y0, y1 - y / factor)
    t = np.clip(np.minimum(dx, dy) / 8, 0, 1)
    return t*t*(3-2*t)


def relax(a, strength):
    """One bounded Laplacian step. Keep shared tile edges and diagonal joins."""
    out = a.copy()
    near = (a[:-2, 1:-1] + a[2:, 1:-1] + a[1:-1, :-2] + a[1:-1, 2:]) * .25
    out[1:-1, 1:-1] += strength * (near - a[1:-1, 1:-1])
    np.fill_diagonal(out, a.diagonal())
    return out


def midpoints(a):
    """Midpoint of a cubic Hermite segment with monotone harmonic-mean tangents."""
    delta = np.diff(a, axis=0)
    slope = np.zeros_like(a)
    slope[0], slope[-1] = delta[0], delta[-1]
    left, right = delta[:-1], delta[1:]
    np.divide(2 * left * right, left + right, out=slope[1:-1], where=left * right > 0)
    return (a[:-1] + a[1:]) * .5 + (slope[:-1] - slope[1:]) * .125


def subdivide(a, strength):
    n = a.shape[0]
    fine = np.empty((2*n-1, 2*n-1))
    fine[::2, ::2] = a
    mx, my = midpoints(a), midpoints(a.T).T
    ex, ey = (a[:-1]+a[1:])*.5, (a[:, :-1]+a[:, 1:])*.5
    cx = ex + strength*(mx-ex)
    cy = ey + strength*(my-ey)
    cx[:, [0,-1]] = ex[:, [0,-1]]
    cy[[0,-1], :] = ey[[0,-1], :]
    fine[1::2, ::2], fine[::2, 1::2] = cx, cy
    # Both directions contribute equally to avoid an X/Y preference.
    center = (midpoints(my) + midpoints(mx.T).T)*.5
    diagonal = (a[:-1, :-1]+a[1:, 1:])*.5
    middle = diagonal + strength*(center-diagonal)
    np.fill_diagonal(middle, diagonal.diagonal())
    fine[1::2, 1::2] = middle
    return fine


def refined_grid(a, factor, strength, max_offset, area=None):
    # Compare every level to the original planar mesh. Successive levels
    # must not accumulate a fresh displacement allowance at each midpoint.
    planar = a
    limit = max_offset * 65535 / 100
    for level in range(1, factor.bit_length()):
        smooth = subdivide(a, strength)
        if area is not None:
            linear = subdivide(a, 0)
            smooth = linear + (smooth - linear)*influence(len(smooth), area, 2**level)
        planar = subdivide(planar, 0)
        a = planar + np.clip(smooth - planar, -limit, limit)
    return a


def export_obj(file, a, spacing, origin=(0., 0.)):
    side = len(a)
    # X-major ordering and the stock height scale from Tile_ReadHeights.
    height_unit = float(np.float32(1.5259021893143654e-05))
    for x, row in enumerate(a):
        for y, raw in enumerate(row):
            height = (raw * height_unit - .5)*100 + 474.8999938964844
            file.write(f"v {origin[0] + x*spacing:.6f} {origin[1] + y*spacing:.6f} {height:.6f}\n")
    for x in range(side-1):
        for y in range(side-1):
            i = 1 + x*side + y
            file.write(f"f {i} {i+side} {i+side+1}\nf {i} {i+side+1} {i+1}\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tile", type=Path, help="one stock RAW, or its ENV directory for a mine terrain OBJ")
    parser.add_argument("output", type=Path, help="new .raw override or .obj mesh")
    parser.add_argument("--strength", type=float, required=True, help="0..1")
    parser.add_argument("--max-offset", type=float, default=.25,
                        help="maximum height change from the input surface in metres (default .25)")
    parser.add_argument("--factor", type=int, choices=(1,2,4), default=2, help="OBJ subdivision")
    parser.add_argument("--spacing", type=float, help="OBJ source grid spacing in metres")
    parser.add_argument("--origin", nargs=2, type=float, metavar=("X", "Y"),
                        help="OBJ lower-left coordinates (Almazny world origin for the assembled mine)")
    parser.add_argument("--area", nargs=4, type=int, metavar=("X0", "Y0", "X1", "Y1"),
                        help="limit smoothing to this rectangle in source grid samples")
    args = parser.parse_args()
    if not 0 <= args.strength <= 1:
        parser.error("strength must be between 0 and 1")
    ext = args.output.suffix.lower()
    if args.tile.is_dir() and ext != ".obj":
        parser.error("a terrain directory exports one assembled OBJ")
    a = mine_grid(args.tile) if args.tile.is_dir() else read_tile(args.tile)
    if args.area is not None:
        x0, y0, x1, y1 = args.area
        if not (0 <= x0 < x1 < len(a) and 0 <= y0 < y1 < len(a)):
            parser.error("area must lie within the input lattice")
    if not math.isfinite(args.max_offset) or args.max_offset < 0:
        parser.error("max-offset must be finite and nonnegative")
    if ext == ".raw":
        limit = math.floor(args.max_offset * 65535 / 100)
        change = np.clip(np.rint((relax(a, args.strength) - a) * influence(len(a), args.area, 1)), -limit, limit)
        data = (a + change).astype("<u2").tobytes()
        with args.output.open("xb") as f:
            f.write(data)
    elif ext == ".obj":
        spacing = args.spacing
        if spacing is None and args.tile.is_dir():
            spacing = 3000 / 768
        origin = args.origin or ((2050., -6000.) if args.tile.is_dir() else (0., 0.))
        if not all(map(math.isfinite, origin)):
            parser.error("OBJ origin must be finite")
        if spacing is None or not math.isfinite(spacing) or spacing <= 0:
            parser.error("OBJ export requires positive finite --spacing")
        a = refined_grid(a, args.factor, args.strength, args.max_offset, args.area)
        with args.output.open("x", encoding="ascii") as f:
            export_obj(f, a, spacing/args.factor, origin)
    else:
        parser.error("output must end in .raw or .obj")


if __name__ == "__main__":
    main()
