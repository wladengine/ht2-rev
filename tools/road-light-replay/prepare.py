"""Prepare one private x86 capture for the offscreen headlamp replay."""

import argparse
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image


class Reader:
    def __init__(self, path):
        self.data = memoryview(path.read_bytes())
        self.offset = 0

    def take(self, size):
        end = self.offset + size
        if end > len(self.data):
            raise ValueError(f"Truncated draw at byte {self.offset}")
        chunk = self.data[self.offset:end]
        self.offset = end
        return chunk

    def floats(self, count):
        return np.frombuffer(self.take(4 * count), "<f4")


def read_texture(path):
    raw = path.read_bytes()
    width, height, bits, *masks = struct.unpack_from("<6I", raw)
    if bits not in (16, 32) or min(masks) == 0:
        raise ValueError(f"Unsupported RGB format in {path}")
    values = np.frombuffer(raw, "<u2" if bits == 16 else "<u4", offset=24)
    channels = []
    for mask in masks:
        unit = mask & -mask
        channels.append((((values.astype(np.uint32) & mask) / unit) *
                         (255 / (mask / unit))).astype("u1"))
    image = Image.fromarray(np.stack(channels, -1).reshape(height, width, 3))
    return np.asarray(image.resize((128, 128), Image.Resampling.BILINEAR).convert("RGBA"))


def triangles(primitive, indices):
    if primitive == 4:
        return indices.reshape(-1, 3)
    result = np.column_stack([indices[:-2], indices[1:-1], indices[2:]])
    if primitive == 5:
        result[1::2, :2] = result[1::2, 1::-1]
    elif primitive == 6:
        result[:, 0] = indices[0]
    else:
        raise ValueError(f"Unsupported primitive {primitive}")
    return result


def pack_shadows(source, origin, output):
    faces = np.fromfile(source, "<f4").reshape(-1, 3, 3) - origin
    nodes, ordered = [], []

    def build(group):
        index = len(nodes)
        nodes.append(None)
        low, high = group.min((0, 1)), group.max((0, 1))
        first = len(ordered)
        count = 0
        if len(group) <= 8:
            count = len(group)
            ordered.extend(group)
        else:
            axis = (high - low).argmax()
            permutation = np.argsort(group[:, :, axis].mean(1))
            for child in np.array_split(group[permutation], 2):
                build(child)
        nodes[index] = [*low, len(nodes), *high, count, first, 0, 0, 0]

    if len(faces):
        build(faces)
    else:
        nodes.append([0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0])
        ordered.append(np.zeros((3, 3)))
    np.asarray(nodes, "<f4").tofile(output / "nodes")
    np.pad(np.array(ordered), ((0, 0), (0, 0), (0, 1))).astype("<f4").tofile(output / "tris")


def prepare(game, sample, output):
    output.mkdir(parents=True, exist_ok=True)
    lamps = []
    for path in sorted(game.glob(f"lamp-{sample}-*.bin")):
        values = np.fromfile(path, "<f4")
        if len(values) != 38:
            raise ValueError(f"Invalid lamp size in {path}")
        lamps.append(np.array([np.r_[values[13:16], values[19]],
                               *[np.r_[values[j:j+3], 0] for j in (26, 29, 32, 35)]]))
    if len(lamps) != 2:
        raise ValueError("This capture requires two working player lamps")
    origin = lamps[0][0, :3].copy()
    for lamp in lamps:
        lamp[0, :3] -= origin
    np.array(lamps, "<f4").tofile(output / "lamps")
    pack_shadows(game / f"block-{sample}.bin", origin, output)

    source = game / f"packet-{sample}.bin"
    reader = Reader(source)
    parts = [[], []]
    counts, texture_index = {}, {}
    atlas, cameras = [], []
    corner_normals = None
    while reader.offset < len(reader.data):
        layer, primitive, count, index_count = struct.unpack("<4I", reader.take(16))
        name = bytes(reader.take(40)).split(b"\0")[0].decode("ascii")
        world = reader.floats(12).reshape(4, 3)
        view, projection = [reader.floats(16).reshape(4, 4) for _ in range(2)]
        vp = np.frombuffer(reader.take(16), "<u4").astype(float)
        material = reader.floats(17)
        texture, _ = struct.unpack("<2I", reader.take(8))
        points = reader.floats(15 * count).reshape(count, 15)
        indices = (np.frombuffer(reader.take(2 * index_count), "<u2").astype("i4")
                   if index_count else np.arange(count))
        if vp[2] < 800:  # Skip the mirror in the 1600 x 1200 capture.
            continue
        if layer > 1 or not len(indices) or indices.max() >= count:
            raise ValueError(f"Invalid draw for {name} at byte {reader.offset}")
        faces = triangles(primitive, indices)
        if texture not in texture_index:
            path = game / f"tex-{sample}-{texture:08X}.bin"
            texture_index[texture] = len(atlas)
            atlas.append(read_texture(path))

        positions = points[:, :3].astype("f8") @ world[:3] + world[3]
        clip = np.c_[positions, np.ones(count)] @ view @ projection
        translation = np.eye(4)
        translation[3, :3] = origin
        camera = translation @ view @ projection
        for coords in (clip, camera):
            coords[:, 0] = (coords[:, 0] * vp[2] / 1600 +
                            coords[:, 3] * ((2 * vp[0] + vp[2]) / 1600 - 1))
            coords[:, 1] = (coords[:, 1] * vp[3] / 1200 +
                            coords[:, 3] * (1 - (2 * vp[1] + vp[3]) / 1200))
        cameras.append(camera)
        normals = points[:, 3:6] @ np.linalg.inv(world[:3]).T
        normals /= np.maximum(1e-8, np.linalg.norm(normals, axis=1, keepdims=True))
        rgb = points[:, 10].copy().view("u4")
        stream = np.column_stack([
            clip, positions - origin, np.full(count, texture_index[texture]),
            normals, np.full(count, material[0]), points[:, 6:8],
            ((rgb >> 16) & 255) / 255, ((rgb >> 8) & 255) / 255, (rgb & 255) / 255,
            np.full(count, material[1]), np.full(count, material[2]), np.zeros(count)])
        if layer == 0:
            # One authored draw can flush several refined batches. Keep its
            # corner map alive until every matching batch has been consumed.
            if name == 'mat_ZturnR':
                # Player headlamp contribution on the reflective sign face.
                stream[:, [11, 17, 18]] *= 8
            corner_normals = {}
            base_name = name
            parts[0].append((stream, faces, corner_normals, points[:, :3]))
        else:
            if corner_normals is None or base_name != name:
                raise ValueError(f"Refined {name} has no matching authored draw")
            correction = points[:, 11:15]
            effective = normals * (1 - correction[:, 3:4]) + correction[:, :3] * correction[:, 3:4]
            stream[:, 8:11] = effective
            corner_normals.update(zip(map(tuple, points[:, :3]), effective))
            parts[1].append((stream, faces, None, None))
        key = f"{layer}/{name}"
        counts[key] = counts.get(key, 0) + len(faces)

    if not cameras or any(not np.array_equal(cameras[0], camera) for camera in cameras[1:]):
        raise ValueError("Expected one main camera in the selected terrain draws")
    cameras[0].astype("<f4").tofile(output / "camera")
    for layer, filename in enumerate(("base", "refined")):
        with (output / filename).open("wb") as file:
            for stream, faces, corrections, points in parts[layer]:
                if corrections is not None:
                    for index, key in enumerate(map(tuple, points)):
                        if key in corrections:
                            stream[index, 8:11] = corrections[key]
                if not np.isfinite(stream).all():
                    raise ValueError(f"Invalid vertex in {filename}")
                stream[faces.ravel()].astype("<f4").tofile(file)
    np.array(atlas).tofile(output / "atlas")
    (output / "source.json").write_text(json.dumps({
        "packet": str(source), "texture_ids": list(texture_index), "triangles": counts
    }, indent=2), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("sample", type=int)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    prepare(args.game, args.sample, args.output)
