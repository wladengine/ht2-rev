"""Optional Windows CTest for the same copied profile as the world-event respawn case."""
import os
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path


def check_hash(label, data, expected):
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected:
        raise ValueError(f"{label} SHA-256: expected {expected}, got {actual}")


def run(extractor, lister, profile, dest):
    check_hash("profile", profile.read_bytes(),
               os.environ.get("HT2_TEST_PROFILE_SHA256", "").lower())
    raw = dest / "slot.xai"
    subprocess.run([extractor, profile, "Б.СОХР", raw], check=True)
    check_hash("XAI", raw.read_bytes(),
               os.environ.get("HT2_TEST_XAI_SHA256", "").lower())
    rows = subprocess.check_output([lister, raw])
    check_hash("2388-row listing", rows,
               os.environ.get("HT2_TEST_LISTING_SHA256", "").lower())


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir=".") as tmp:
        run(sys.argv[1], sys.argv[2], Path(sys.argv[3]), Path(tmp))
