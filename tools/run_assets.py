"""Retire identical game assets from a finished run and restore them on demand."""
from contextlib import contextmanager
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import tempfile

ASSET_DIRS = {"common", "env", "menv", "mtb", "mtr", "music"}
ASSET_TYPES = {".res", ".bne", ".b3d", ".avi", ".mp3", ".raw", ".way", ".fon", ".chm"}
MARKER = "archived-game-assets.json"


def plain(path):
    for name in (path, *path.parents):
        if not name.exists() or name.is_symlink() or getattr(name.lstat(), "st_file_attributes", 0) & 1024:
            raise ValueError(f"Missing or linked path: {name}")
    return path


def asset_key(relative):
    parts = relative.as_posix().lower().split("/")
    if parts[0] == 'disabled-music':
        parts[0] = 'music'
    if len(parts) > 1 and parts[0] not in ASSET_DIRS:
        return None
    if parts[-1] in {"kotr.avi.disabled", "kotr.disabled.avi"}:
        parts[-1] = "kotr.avi"
    key = "/".join(parts)
    return key if Path(key).suffix in ASSET_TYPES else None


def digest(file):
    return hashlib.file_digest(file, "sha256").hexdigest()


def publish(temp, dest):
    # Publish a complete file without replacing a concurrent result.
    if os.name == "nt":
        os.rename(temp, dest)
    else:
        os.link(temp, dest)


def index_donor(donor, store):
    plain(donor)
    parent = store
    while not os.path.lexists(parent):
        parent = parent.parent
    plain(parent)
    store.mkdir(parents=True, exist_ok=True)
    plain(store)
    index = {}
    for relative in run_files(donor):
        path = donor / relative
        key = asset_key(relative)
        if not key or path.stat().st_size < 32768:
            continue
        plain(path)
        with path.open("rb") as f:
            sha = digest(f)
        blob = store / sha
        if not blob.exists():
            with tempfile.NamedTemporaryFile(dir=store, delete=False) as f:
                tmp = Path(f.name)
            try:
                shutil.copyfile(path, tmp)
                with tmp.open("rb") as f:
                    if digest(f) != sha:
                        raise ValueError(f"Donor changed: {path}")
                try:
                    publish(tmp, blob)
                except FileExistsError:
                    pass
            finally:
                tmp.unlink(missing_ok=True)
        with plain(blob).open("rb") as f:
            if digest(f) != sha:
                raise ValueError(f"Invalid stored asset: {blob}")
        index[key] = (path.stat().st_size, sha)
    return index


def stamp(s):
    return s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns


def archive(folder, candidates, store, index):
    plain(folder)
    marker = folder / MARKER
    if marker.exists():
        # Recheck only existing candidates after an interrupted removal. New or
        # modified files in an evidence directory must remain untouched.
        data, recorded_store = read_manifest(folder)
        if recorded_store != store:
            raise ValueError(f"Existing archive uses another store: {recorded_store}")
        count = total = 0
        for row in data["files"]:
            rel, sha = record_path(row)
            path = folder / rel
            expected = index.get(asset_key(rel))
            if expected != (row["size"], sha) or not os.path.lexists(path):
                continue
            plain(path)
            with path.open("rb") as f:
                before = os.fstat(f.fileno())
                matches = digest(f) == sha
            if matches and stamp(path.lstat()) == stamp(before):
                path.unlink()
                count += 1
                total += before.st_size
        return count, total
    matches = []
    for rel in candidates:
        expected = index.get(asset_key(rel))
        p = folder / rel
        if not expected or rel.is_absolute() or ".." in rel.parts:
            continue
        plain(p.parent)
        s = p.lstat()
        if (not stat.S_ISREG(s.st_mode) or getattr(s, "st_file_attributes", 0) & 1024
                or s.st_size != expected[0]):
            continue
        with p.open("rb") as f:
            if stamp(os.fstat(f.fileno())) != stamp(s) or digest(f) != expected[1]:
                continue
        matches.append((rel, s, expected[1]))
    if not matches:
        return 0, 0
    records = [{"name": rel.as_posix(), "sha256": sha, "size": s.st_size, "mtime_ns": s.st_mtime_ns} for rel, s, sha in matches]
    with tempfile.NamedTemporaryFile(mode="w", dir=folder, encoding="utf8", delete=False) as f:
        temp = Path(f.name)
        try:
            location = os.path.relpath(store, folder)
        except ValueError:  # Windows drives have no relative path between them.
            location = str(store)
        json.dump({"version": 1, "store": location, "files": records}, f)
        f.flush()
        os.fsync(f.fileno())
    try:
        publish(temp, marker)
    finally:
        temp.unlink(missing_ok=True)
    count = total = 0
    for rel, s, sha in matches:
        path = folder / rel
        if stamp(path.lstat()) == stamp(s):
            path.unlink()
            count += 1
            total += s.st_size
    return count, total


def read_manifest(folder, store_override=None):
    data = json.loads(plain(folder / MARKER).read_text(encoding="utf8"))
    if data["version"] != 1:
        raise ValueError("Unknown archive version")
    store = plain(Path(os.path.abspath(store_override or folder / data["store"])))
    return data, store


def record_path(row):
    rel, sha = Path(row["name"]), row["sha256"]
    if (rel.anchor or ".." in rel.parts or ":" in str(rel) or not asset_key(rel)
            or len(sha) != 64 or any(c not in "0123456789abcdef" for c in sha)):
        raise ValueError(f"Invalid archive record: {rel}")
    return rel, sha


@contextmanager
def locked_run(folder):
    # A persistent lock file gives concurrent archive/restore commands the
    # same inode. The OS releases the byte lock if a worker exits early.
    plain(folder)
    path = folder / ".run-assets.lock"
    if os.path.lexists(path):
        plain(path)
    with path.open("a+b") as lock:
        lock.seek(0)
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def restore(folder, store_override=None):
    with locked_run(folder):
        return restore_locked(folder, store_override)


def restore_locked(folder, store_override):
    data, store = read_manifest(folder, store_override)
    restored = 0
    for row in data["files"]:
        rel, sha = record_path(row)
        dest = folder / rel
        plain(dest.parent)
        if os.path.lexists(dest):
            with plain(dest).open("rb") as f:
                if digest(f) != sha:
                    raise ValueError(f"Preserved changed file: {dest}")
            continue
        blob = plain(store / sha)
        with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as f:
            tmp = Path(f.name)
        try:
            shutil.copyfile(blob, tmp)
            with tmp.open("rb") as f:
                if tmp.stat().st_size != row["size"] or digest(f) != sha:
                    raise ValueError(f"Invalid stored asset: {blob}")
            if "mtime_ns" in row:
                os.utime(tmp, ns=(tmp.stat().st_atime_ns, row["mtime_ns"]))
            publish(tmp, dest)
            restored += 1
        finally:
            tmp.unlink(missing_ok=True)
    (folder / MARKER).unlink()
    return restored


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    pack = commands.add_parser("archive")
    pack.add_argument("run", type=Path, nargs="+")
    pack.add_argument("--donor", required=True, type=Path)
    pack.add_argument("--store", required=True, type=Path)
    unpack = commands.add_parser("restore")
    unpack.add_argument("run", type=Path)
    unpack.add_argument("--store", type=Path)
    args = parser.parse_args()
    if args.command == "restore":
        folder = plain(Path(os.path.abspath(args.run)))
        print("Restored files", restore(folder, args.store))
        return
    for folder, count, size in retire_runs(args.donor, args.run, args.store):
        print(f"Archived {count} files ({size} bytes) in {folder}")


def retire_runs(donor, folders, store):
    donor, store = (Path(os.path.abspath(p)) for p in (donor, store))
    folders = [plain(Path(os.path.abspath(p))) for p in folders]
    for folder in folders:
        locations = (folder, donor, store)
        if any(a.is_relative_to(b) for i, a in enumerate(locations)
               for j, b in enumerate(locations) if i != j):
            raise ValueError("Use separate run, donor and store directories")
        if not (folder / "king.exe").is_file() and not (folder / "ENV/mod_ad.sch").is_file():
            raise ValueError(f"Expected a staged game run: {folder}")
    if (donor / MARKER).exists():
        raise ValueError(f"Restore the donor first: {donor}")
    index = index_donor(donor, store)
    results = []
    for folder in folders:
        with locked_run(folder):
            count, size = archive(folder, run_files(folder), store, index)
            results.append((folder, count, size))
    return results


def run_files(folder):
    candidates = [p.relative_to(folder) for p in folder.iterdir() if p.is_file()]
    for sub in folder.iterdir():
        if sub.name.lower() in ASSET_DIRS | {"disabled-music"} and sub.is_dir():
            plain(sub)
            candidates.extend(p.relative_to(folder) for p in sub.rglob("*") if p.is_file())
    return candidates


if __name__ == "__main__":
    main()
