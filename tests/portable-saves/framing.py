"""Exercise the shipped CLI with source-generated XAI frames and byte-exact goldens."""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def block(tag, payload=b""):
    return tag + struct.pack("<I", len(payload)) + payload + b"\xcd" * (-len(payload) % 4)


def root(payload):
    return block(b"TOTL", payload)


def check(path, data, listing=b"", error=b""):
    path.write_bytes(data)
    result = subprocess.run([sys.argv[1], path], capture_output=True)
    actual = result.returncode, result.stdout, result.stderr
    expected = int(bool(error)), listing, error
    if actual != expected:
        raise AssertionError(f"expected {expected!r}\nreceived {actual!r}")


def run(path):
    # GLBL is opaque even when its scalar bytes resemble a header.
    check(path, root(block(b"GLBL", block(b"PLRS")) + block(b"\x00A\\\xff", b"x")),
          b"0\tTOTL\t0\t28\n1\tGLBL\t8\t8\n1\t\\x00A\\x5C\\xFF\t24\t1\n")
    town = block(b"TOWN", struct.pack("<I", 3) + b"aa\0" + block(b"TNDE", bytes(44)))
    check(path, root(block(b"TWNS", town)),
          b"0\tTOTL\t0\t76\n1\tTWNS\t8\t68\n2\tTOWN\t16\t59\n3\tTNDE\t31\t44\n")
    present = block(b"PRNT", bytes(89) + block(b"ORDR", bytes(40)))
    check(path, root(block(b"PRSS", present)),
          b"0\tTOTL\t0\t156\n1\tPRSS\t8\t148\n2\tPRNT\t16\t137\n3\tORDR\t113\t40\n")
    gilt = block(b"GILT", block(b"CGLT", bytes(12)) * 2 + bytes(27))
    state = block(b"SBLK", bytes(80) + gilt + b"x")
    player = block(b"PLYR", b"AB\0" + block(b"PLYD", state))
    check(path, root(block(b"PLRS", player)),
          b"0\tTOTL\t0\t196\n1\tPLRS\t8\t188\n2\tPLYR\t16\t179\n3\tPLYD\t27\t168\n"
          b"4\tSBLK\t35\t157\n5\tGILT\t123\t67\n6\tCGLT\t131\t12\n6\tCGLT\t151\t12\n")
    for group, tag in [(b"RDDD", b"ROAD"), (b"AMBS", b"AMBU"), (b"OBSS", b"OBST")]:
        check(path, root(block(group, block(tag, b"raw"))),
              b"0\tTOTL\t0\t20\n1\t" + group + b"\t8\t12\n2\t" + tag + b"\t16\t3\n")
    check(path, root(b""), b"0\tTOTL\t0\t0\n")
    for end in range(8):
        check(path, root(b"")[:end], error=f"truncated header at byte {end}\n".encode())
    check(path, root(town)[:-1], error=b"truncated payload at byte 75\n")
    check(path, b"TOTL\xff\xff\xff\xff", error=b"truncated payload at byte 8\n")
    check(path, block(b"NOPE"), error=b"expected TOTL at byte 0\n")
    check(path, root(b"") + b"x", b"0\tTOTL\t0\t0\n", b"trailing stream bytes at byte 8\n")
    # Child must fit its logical parent even when the following sibling has enough bytes.
    check(path, root(block(b"PLRS", b"PLYR\x01\0\0\0") + block(b"GLBL")),
          b"0\tTOTL\t0\t24\n1\tPLRS\t8\t8\n", b"truncated payload at byte 24\n")
    check(path, root(b"x"), b"0\tTOTL\t0\t1\n", b"truncated header at byte 9\n")
    check(path, root(b"TEST\x01\0\0\0x"), b"0\tTOTL\t0\t9\n", b"truncated padding at byte 17\n")
    check(path, root(block(b"TWNS", block(b"TOWN", b"\xff\xff\xff\xff"))),
          b"0\tTOTL\t0\t20\n1\tTWNS\t8\t12\n2\tTOWN\t16\t4\n", b"truncated field at byte 28\n")
    check(path, root(block(b"PLRS", block(b"PLYR", b"abc"))),
          b"0\tTOTL\t0\t20\n1\tPLRS\t8\t12\n2\tPLYR\t16\t3\n", b"unterminated player name at byte 27\n")


if __name__ == "__main__":
    # CTest's working directory is the preset's private build directory.
    with tempfile.TemporaryDirectory(dir=".") as tmp:
        run(Path(tmp) / "synthetic.xai")
