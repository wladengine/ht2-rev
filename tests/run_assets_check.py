"""Synthetic round trip for the disposable run archiver. No game files required."""
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from run_assets import MARKER, restore, retire_runs


def main():
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        donor, run, store = (root / name for name in ("donor", "run", "store"))
        for path in (donor, run):
            (path / "ENV").mkdir(parents=True)
            (path / "ENV/mod_ad.sch").write_bytes(b"scenario")
            (path / "ENV/world.res").write_bytes(b"A" * 40000)
            (path / "ENV/changed.b3d").write_bytes(b"B" * 40000)
        asset = run / "ENV/world.res"
        os.utime(asset, (1234567890, 1234567890))
        mtime = asset.stat().st_mtime_ns
        (run / "ENV/changed.b3d").write_bytes(b"C" * 40000)
        (run / "saved.pl1").write_bytes(b"save")
        assert retire_runs(donor, [run], store) == [(run, 1, 40000)]
        assert not asset.exists()
        assert (run / "saved.pl1").read_bytes() == b"save"
        assert (run / "ENV/changed.b3d").read_bytes() == b"C" * 40000
        # Simulate an interruption between publishing the manifest and unlinking.
        asset.write_bytes(b"A" * 40000)
        assert retire_runs(donor, [run], store) == [(run, 1, 40000)]
        asset.write_bytes(b"modified locally")
        try:
            restore(run)
        except ValueError:
            assert asset.read_bytes() == b"modified locally"
        else:
            raise AssertionError("Overwrote a changed resource")
        asset.unlink()
        marker = run / MARKER
        original = marker.read_bytes()
        data = json.loads(original)
        data["files"][0]["name"] = "../donor/ENV/world.res"
        marker.write_text(json.dumps(data), encoding="utf8")
        try:
            restore(run)
        except ValueError:
            pass
        else:
            raise AssertionError("Accepted a parent path")
        marker.write_bytes(original)
        assert restore(run) == 1 and not marker.exists()
        assert asset.stat().st_mtime_ns == mtime
        asset.write_bytes(b"independent")
        assert (donor / "ENV/world.res").read_bytes() == b"A" * 40000
        assert any(
            path.read_bytes() == b"A" * 40000 for path in store.iterdir())
    print("PASS run asset archive, retry, path checks and independent restore")


if __name__ == "__main__":
    main()
