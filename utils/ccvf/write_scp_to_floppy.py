#!/usr/bin/env python3
"""Write an SCP flux image to a floppy disk using Greaseweazle (`gw`)."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scp", help="Input .scp flux image")
    parser.add_argument("--drive", default="A", help="Greaseweazle drive (default: A)")
    parser.add_argument("--device", help="Greaseweazle device (e.g. COM5, /dev/ttyACM0)")
    parser.add_argument("--tracks", help="Track set, e.g. c=0-40:h=0")
    parser.add_argument("--pre-erase", action="store_true", help="Erase tracks before writing")
    parser.add_argument("--no-verify", action="store_true", help="Skip write verification")
    parser.add_argument("--gw", default="gw", help="Greaseweazle CLI command (default: gw)")
    parser.add_argument(
        "extra",
        nargs=argparse.REMAINDER,
        help="Extra args passed through to gw (prefix with --)",
    )
    args = parser.parse_args(argv)

    scp = Path(args.scp)
    if not scp.is_file():
        print(f"error: SCP file not found: {scp}", file=sys.stderr)
        return 2

    cmd = [args.gw]
    if args.device:
        cmd += ["--device", args.device]
    cmd += ["write", "--drive", args.drive]
    if args.tracks:
        cmd += ["--tracks", args.tracks]
    if args.pre_erase:
        cmd += ["--pre-erase"]
    if args.no_verify:
        cmd += ["--no-verify"]

    if args.extra:
        extra = args.extra[1:] if args.extra[:1] == ["--"] else args.extra
        cmd += extra

    cmd += [str(scp)]

    print("+", " ".join(cmd), flush=True)
    return subprocess.call(cmd)


if __name__ == "__main__":
    raise SystemExit(main())
