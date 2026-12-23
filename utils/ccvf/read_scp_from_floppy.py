#!/usr/bin/env python3
"""Read a floppy disk to an SCP flux image using Greaseweazle (`gw`)."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scp", help="Output .scp flux image path")
    parser.add_argument("--drive", default="A", help="Greaseweazle drive (default: A)")
    parser.add_argument("--device", help="Greaseweazle device (e.g. COM5, /dev/ttyACM0)")
    parser.add_argument("--tracks", help="Track set, e.g. c=0-40:h=0")
    parser.add_argument("--revs", type=int, help="Revolutions to read per track (recommended: 3+)")
    parser.add_argument("--raw", action="store_true", help="Pass --raw to gw read (if supported)")
    parser.add_argument("--gw", default="gw", help="Greaseweazle CLI command (default: gw)")
    parser.add_argument("--overwrite", action="store_true", help="Allow overwriting an existing output file")
    parser.add_argument(
        "extra",
        nargs=argparse.REMAINDER,
        help="Extra args passed through to gw (prefix with --)",
    )
    args = parser.parse_args(argv)

    scp = Path(args.scp)
    if scp.exists() and not args.overwrite:
        print(f"error: output file exists: {scp} (use --overwrite)", file=sys.stderr)
        return 2

    cmd = [args.gw]
    if args.device:
        cmd += ["--device", args.device]
    cmd += ["read", "--drive", args.drive]
    if args.tracks:
        cmd += ["--tracks", args.tracks]
    if args.revs is not None:
        cmd += ["--revs", str(args.revs)]
    if args.raw:
        cmd += ["--raw"]

    if args.extra:
        extra = args.extra[1:] if args.extra[:1] == ["--"] else args.extra
        cmd += extra

    cmd += [str(scp)]

    print("+", " ".join(cmd), flush=True)
    return subprocess.call(cmd)


if __name__ == "__main__":
    raise SystemExit(main())
