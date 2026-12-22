#!/usr/bin/env python3
"""
Convert two Compucolor Virtual Floppy Disk Images (CCVF) into one
SuperCard Pro (SCP) flux image.

Usage:
    python3 ccvf_to_scp.py side0.ccvf side1.ccvf output.scp

Side 0 is the bottom head.
Side 1 is the top head.

No hardware access or physical disk writes are performed.
"""

import argparse
import struct
import sys
from pathlib import Path


TRACK_COUNT = 41
TRACK_SIZE = 1920
BITS_PER_TRACK = TRACK_SIZE * 8

BIT_RATE = 76800
RPM = 300
TPI = 48

SCP_HEADER_SIZE = 0x2B0
SCP_TRACK_COUNT = 168

# SCP stores timing in units of 25 nanoseconds.
SCP_UNITS_PER_SECOND = 40_000_000
REVOLUTION_UNITS = SCP_UNITS_PER_SECOND // (RPM // 60)


def parse_ccvf(filename):
    """Read and validate a CCVF image."""

    tracks = {}
    labels = []

    current_track = None
    track_data = bytearray()

    def finish_track():
        if current_track is None:
            return

        if len(track_data) != TRACK_SIZE:
            raise ValueError(
                f"{filename}: Track {current_track} has "
                f"{len(track_data)} bytes; expected {TRACK_SIZE}"
            )

        if current_track in tracks:
            raise ValueError(
                f"{filename}: Duplicate track {current_track}"
            )

        tracks[current_track] = bytes(track_data)

    with open(filename, "r", encoding="ascii") as file:
        first_line = file.readline().strip()

        if first_line != "Compucolor Virtual Floppy Disk Image":
            raise ValueError(
                f"{filename}: Not a recognized CCVF image"
            )

        for line_number, raw_line in enumerate(file, start=2):
            line = raw_line.strip()

            if not line:
                continue

            if line.startswith("Label "):
                if current_track is None:
                    labels.append(line)
                continue

            if line.startswith("Track "):
                finish_track()

                try:
                    current_track = int(line[6:])
                except ValueError:
                    raise ValueError(
                        f"{filename}:{line_number}: Invalid track header"
                    )

                if not 0 <= current_track < TRACK_COUNT:
                    raise ValueError(
                        f"{filename}:{line_number}: "
                        f"Track outside range: {current_track}"
                    )

                track_data = bytearray()
                continue

            if current_track is None:
                raise ValueError(
                    f"{filename}:{line_number}: Unexpected data"
                )

            if len(line) != 64:
                raise ValueError(
                    f"{filename}:{line_number}: "
                    "Expected 64 hexadecimal characters"
                )

            try:
                track_data.extend(bytes.fromhex(line))
            except ValueError:
                raise ValueError(
                    f"{filename}:{line_number}: Invalid hexadecimal data"
                )

            if len(track_data) > TRACK_SIZE:
                raise ValueError(
                    f"{filename}: Track {current_track} is too large"
                )

    finish_track()

    missing = sorted(set(range(TRACK_COUNT)) - set(tracks))

    if missing:
        raise ValueError(
            f"{filename}: Missing tracks: {missing}"
        )

    return tracks, labels


def unpack_bits(track_data):
    """Expand bytes into the emulator's LSB-first bit order."""

    bits = []

    for byte in track_data:
        for bit in range(8):
            bits.append((byte >> bit) & 1)

    return bits


def round_div(numerator, denominator):
    """Integer division rounded to nearest."""

    return (numerator + denominator // 2) // denominator


def transition_positions(track_data):
    """
    Find signal transitions in a circular CCVF track.

    Transitions are placed half a bitcell after the index boundary.
    This avoids a zero-length first flux interval.
    """

    bits = unpack_bits(track_data)

    positions = []

    for i in range(len(bits)):
        previous = bits[i - 1]
        current = bits[i]

        if current != previous:
            numerator = (
                (2 * i + 1) * SCP_UNITS_PER_SECOND
            )

            denominator = 2 * BIT_RATE

            position = round_div(numerator, denominator)
            positions.append(position)

    return positions


def encode_flux_intervals(positions):
    """Convert transition positions into SCP 16-bit flux intervals."""

    intervals = []
    previous = 0

    for position in positions:
        delta = position - previous

        if delta <= 0:
            raise ValueError("Invalid or duplicate flux transition")

        # SCP uses zero words to represent 65536 additional units.
        while delta > 0xFFFF:
            intervals.append(0)
            delta -= 65536

        if delta == 0:
            raise ValueError(
                "Flux interval cannot be represented exactly"
            )

        intervals.append(delta)
        previous = position

    return intervals


def make_track(track_number, track_data):
    """Build one SCP Track Data Header and its flux data."""

    positions = transition_positions(track_data)

    if not positions:
        return None

    intervals = encode_flux_intervals(positions)

    flux_data = b"".join(
        struct.pack(">H", interval)
        for interval in intervals
    )

    # TRK header:
    # 4-byte identifier and track number
    # 4-byte revolution duration
    # 4-byte flux word count
    # 4-byte offset to flux data
    tdh = (
        b"TRK"
        + bytes([track_number])
        + struct.pack(
            "<III",
            REVOLUTION_UNITS,
            len(intervals),
            16,
        )
    )

    return tdh + flux_data


def convert(side0_filename, side1_filename, output_filename):
    """Convert both CCVF images into one SCP image."""

    side0, labels0 = parse_ccvf(side0_filename)
    side1, labels1 = parse_ccvf(side1_filename)

    print(f"Loaded side 0: {side0_filename}")
    print(f"Loaded side 1: {side1_filename}")

    # Standard SCP floppy header and 168-entry track table.
    image = bytearray(SCP_HEADER_SIZE)

    image[0:3] = b"SCP"
    image[3] = 0x20       # SCP format version
    image[4] = 0x80       # Other / generic disk type
    image[5] = 1          # One revolution
    image[6] = 0          # First track
    image[7] = 81         # Last track: 41 cylinders, two heads

    # Index-aligned, 48 TPI drive, 300 RPM, third-party flux creator.
    image[8] = 0x01 | 0x80

    image[9] = 0          # 16-bit flux entries
    image[10] = 0         # Both heads
    image[11] = 0         # 25 ns resolution

    converted = 0
    skipped = 0

    for cylinder in range(TRACK_COUNT):
        for head, tracks in (
            (0, side0),
            (1, side1),
        ):
            # SCP interleaves heads:
            # cylinder 0/head 0 = track 0
            # cylinder 0/head 1 = track 1
            # cylinder 1/head 0 = track 2
            # cylinder 1/head 1 = track 3
            scp_track = cylinder * 2 + head

            track_data = tracks[cylinder]

            track_image = make_track(scp_track, track_data)

            if track_image is None:
                skipped += 1
                continue

            offset = len(image)

            struct.pack_into(
                "<I",
                image,
                0x10 + scp_track * 4,
                offset,
            )

            image.extend(track_image)

            converted += 1

    # SCP checksum: sum of bytes from 0x10 through EOF.
    checksum = sum(image[0x10:]) & 0xFFFFFFFF

    struct.pack_into("<I", image, 0x0C, checksum)

    Path(output_filename).write_bytes(image)

    print()
    print("Conversion complete")
    print(f"  Output: {output_filename}")
    print(f"  Tracks converted: {converted}")
    print(f"  Empty tracks skipped: {skipped}")
    print(f"  SCP size: {len(image):,} bytes")
    print(f"  Checksum: 0x{checksum:08X}")
    print(f"  Revolution: {REVOLUTION_UNITS:,} units")
    print(f"  RPM: {RPM}")
    print(f"  Bit rate: {BIT_RATE:,} bitcells/sec")


def main():
    parser = argparse.ArgumentParser(
        description="Convert two Compucolor CCVF images into SCP"
    )

    parser.add_argument("side0", help="CCVF image for side 0")
    parser.add_argument("side1", help="CCVF image for side 1")
    parser.add_argument("output", help="Output SCP filename")

    args = parser.parse_args()

    try:
        convert(args.side0, args.side1, args.output)
    except (OSError, ValueError) as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
