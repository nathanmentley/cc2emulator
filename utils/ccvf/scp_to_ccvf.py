#!/usr/bin/env python3
"""
Convert a Greaseweazle SCP flux image into two Compucolor II CCVF images.

Features:
  - Reads every revolution stored in the SCP image.
  - Caches parsed flux transitions.
  - Uses NumPy for vectorized bit sampling.
  - Uses FFT circular correlation for efficient bit alignment.
  - Detects normal and inverted signal polarity.
  - Searches sampling phase independently per track and revolution.
  - Compares against original CCVF images when supplied.
  - Supports multi-revolution consensus reconstruction.
  - Writes reconstructed CCVF images.

CCVF assumptions:
  - 41 tracks per side.
  - 1,920 bytes per track.
  - 15,360 bitcells per track.
  - 76,800 bitcells per second.
  - Bits are stored LSB-first within each byte.

SCP assumptions:
  - 16-bit big-endian flux words.
  - 25 ns time resolution.
  - Revolution descriptors are 12 bytes each.
  - Flux offsets are relative to the track data header.
"""

import argparse
import struct
import sys
from pathlib import Path

import numpy as np


# ---------------------------------------------------------------------------
# Compucolor constants
# ---------------------------------------------------------------------------

TRACK_COUNT = 41
TRACK_BYTES = 1920
BITS_PER_TRACK = TRACK_BYTES * 8

BIT_RATE = 76800


# ---------------------------------------------------------------------------
# SCP constants
# ---------------------------------------------------------------------------

SCP_UNIT_NS = 25
SCP_HEADER_SIZE = 0x2B0
SCP_TRACK_TABLE_OFFSET = 0x10
SCP_TRACK_TABLE_ENTRIES = 168

DEFAULT_PHASE_STEPS = 32


# ---------------------------------------------------------------------------
# CCVF parsing and writing
# ---------------------------------------------------------------------------

def parse_ccvf(path):
    """Read a CCVF file into a dictionary of cylinder -> bytes."""

    tracks = {}
    current_track = None
    hex_data = []

    with open(path, "r", encoding="ascii") as f:
        for raw_line in f:
            line = raw_line.strip()

            if not line:
                continue

            if line.startswith("Track "):
                if current_track is not None:
                    tracks[current_track] = bytes.fromhex(
                        "".join(hex_data)
                    )

                current_track = int(line.split()[1])
                hex_data = []
                continue

            if (
                line.startswith("Compucolor")
                or line.startswith("Label")
            ):
                continue

            if current_track is not None:
                hex_data.append(line)

    if current_track is not None:
        tracks[current_track] = bytes.fromhex(
            "".join(hex_data)
        )

    for track_number, track_data in tracks.items():
        if not 0 <= track_number < TRACK_COUNT:
            raise ValueError(
                f"{path}: invalid track number {track_number}"
            )

        if len(track_data) != TRACK_BYTES:
            raise ValueError(
                f"{path}: track {track_number} has "
                f"{len(track_data)} bytes, expected {TRACK_BYTES}"
            )

    return tracks


def write_ccvf(path, tracks, label=None):
    """Write a CCVF file."""

    with open(path, "w", encoding="ascii") as f:
        f.write("Compucolor Virtual Floppy Disk Image\n")

        if label:
            f.write(f"Label {label}\n")

        for track_number in range(TRACK_COUNT):
            data = tracks.get(
                track_number,
                bytes(TRACK_BYTES)
            )

            if len(data) != TRACK_BYTES:
                raise ValueError(
                    f"Track {track_number} has invalid size"
                )

            f.write(f"Track {track_number}\n")

            for offset in range(0, len(data), 32):
                f.write(
                    data[offset:offset + 32].hex().upper()
                    + "\n"
                )


def bytes_to_bits(data):
    """Expand CCVF bytes into LSB-first bit values."""

    if len(data) != TRACK_BYTES:
        raise ValueError(
            f"Expected {TRACK_BYTES} bytes, got {len(data)}"
        )

    return np.unpackbits(
        np.frombuffer(data, dtype=np.uint8),
        bitorder="little"
    )


def bits_to_bytes(bits):
    """Pack LSB-first bit values into CCVF bytes."""

    if len(bits) != BITS_PER_TRACK:
        raise ValueError(
            f"Expected {BITS_PER_TRACK} bits, got {len(bits)}"
        )

    return np.packbits(
        np.asarray(bits, dtype=np.uint8),
        bitorder="little"
    ).tobytes()


# ---------------------------------------------------------------------------
# SCP parsing
# ---------------------------------------------------------------------------

def read_scp(path):
    """
    Parse an SCP image.

    Each track contains one or more revolution descriptors.
    Flux transitions are parsed once and cached.
    """

    data = Path(path).read_bytes()

    if len(data) < SCP_HEADER_SIZE:
        raise ValueError("SCP file is too small")

    if data[:3] != b"SCP":
        raise ValueError("Invalid SCP signature")

    version = data[3]
    revolutions = data[5]
    start_track = data[6]
    end_track = data[7]
    flags = data[8]
    checksum = struct.unpack_from("<I", data, 12)[0]

    if revolutions == 0:
        raise ValueError("SCP declares zero revolutions")

    tracks = {}

    for track_number in range(SCP_TRACK_TABLE_ENTRIES):
        table_offset = (
            SCP_TRACK_TABLE_OFFSET + track_number * 4
        )

        offset = struct.unpack_from(
            "<I",
            data,
            table_offset
        )[0]

        if offset == 0:
            continue

        if offset + 4 > len(data):
            raise ValueError(
                f"Track {track_number}: invalid track offset"
            )

        if data[offset:offset + 3] != b"TRK":
            raise ValueError(
                f"Track {track_number}: missing TRK signature"
            )

        available_descriptors = (
            len(data) - offset - 4
        ) // 12

        track_revolutions = min(
            revolutions,
            available_descriptors
        )

        if track_revolutions == 0:
            continue

        parsed_revolutions = []

        for rev_number in range(track_revolutions):
            descriptor_offset = (
                offset + 4 + rev_number * 12
            )

            index_time, flux_count, flux_offset = (
                struct.unpack_from(
                    "<III",
                    data,
                    descriptor_offset
                )
            )

            flux_start = offset + flux_offset
            flux_end = flux_start + flux_count * 2

            if flux_start < offset or flux_end > len(data):
                raise ValueError(
                    f"Track {track_number}, revolution "
                    f"{rev_number}: invalid flux data bounds"
                )

            words = np.frombuffer(
                data,
                dtype=">u2",
                count=flux_count,
                offset=flux_start
            )

            intervals = words.astype(np.uint64)
            intervals[words == 0] = 65536

            cumulative = np.cumsum(
                intervals,
                dtype=np.uint64
            )

            transitions = cumulative[words != 0]

            parsed_revolutions.append({
                "index_time": index_time,
                "transitions": transitions,
                "revolution": rev_number,
            })

        tracks[track_number] = {
            "offset": offset,
            "revolutions": parsed_revolutions,
        }

    return {
        "version": version,
        "revolutions": revolutions,
        "start_track": start_track,
        "end_track": end_track,
        "flags": flags,
        "checksum": checksum,
        "tracks": tracks,
    }


# ---------------------------------------------------------------------------
# Flux decoding
# ---------------------------------------------------------------------------

def decode_track(index_time, transitions, phase):
    """
    Sample flux transitions into a CCVF bitstream.

    phase is expressed as a fraction of one bitcell.
    """

    if index_time <= 0:
        raise ValueError("Invalid revolution index time")

    # A CC2 track always contains BITS_PER_TRACK bitcells per revolution.
    # Derive the bitcell length from the measured index period rather than a
    # fixed 76,800 bps, so reads from drives spinning at other speeds (for
    # example a 360 RPM 5.25" HD mechanism) still sample at the right rate.
    cell_units = index_time / BITS_PER_TRACK

    sample_times = (
        np.arange(
            BITS_PER_TRACK,
            dtype=np.float64
        ) * cell_units
        + phase * cell_units
    )

    transition_indices = np.searchsorted(
        transitions,
        sample_times,
        side="right"
    )

    bits = (transition_indices & 1).astype(np.uint8)

    return bits


# ---------------------------------------------------------------------------
# Circular alignment and comparison
# ---------------------------------------------------------------------------

def find_circular_match(decoded, expected, expected_fft=None):
    """
    Find the best circular alignment using FFT correlation.

    Returns:
        offset
        inverted
        mismatches
    """

    decoded_array = np.asarray(
        decoded,
        dtype=np.float64
    )

    expected_array = np.asarray(
        expected,
        dtype=np.float64
    )

    if len(decoded_array) != len(expected_array):
        raise ValueError("Bitstream lengths do not match")

    decoded_signed = 1.0 - 2.0 * decoded_array
    expected_signed = 1.0 - 2.0 * expected_array

    if expected_fft is None:
        expected_fft = np.fft.rfft(expected_signed)

    decoded_fft = np.fft.rfft(decoded_signed)

    correlation = np.fft.irfft(
        np.conj(expected_fft) * decoded_fft,
        n=len(decoded_signed)
    )

    offset = int(np.argmax(np.abs(correlation)))

    best_score = float(correlation[offset])

    inverted = best_score < 0

    mismatches = int(round(
        (len(decoded_signed) - abs(best_score)) / 2
    ))

    return offset, inverted, mismatches


def align_bits(decoded, offset, inverted):
    """Rotate a decoded bitstream and optionally invert its polarity."""

    aligned = np.concatenate((
        decoded[offset:],
        decoded[:offset]
    ))

    if inverted:
        aligned = 1 - aligned

    return aligned.astype(np.uint8)


def compare_track(decoded, expected, expected_fft=None):
    """Compare two bitstreams with circular alignment and inversion."""

    offset, inverted, mismatches = find_circular_match(
        decoded,
        expected,
        expected_fft
    )

    match = 100.0 * (
        1.0 - mismatches / BITS_PER_TRACK
    )

    return {
        "offset": offset,
        "inverted": inverted,
        "mismatches": mismatches,
        "match": match,
    }


# ---------------------------------------------------------------------------
# Phase and revolution selection
# ---------------------------------------------------------------------------

def phase_candidates(steps):
    """Generate evenly spaced sampling phases across one bitcell."""

    return [
        i / steps
        for i in range(steps)
    ]


def find_best_revolution(revolutions, expected_bits, steps):
    """
    Search every revolution and sampling phase for the best match.

    The expected track FFT is calculated only once.
    """

    expected_signed = (
        1.0 - 2.0 * np.asarray(
            expected_bits,
            dtype=np.float64
        )
    )

    expected_fft = np.fft.rfft(expected_signed)

    best = None

    phases = phase_candidates(steps)

    for revolution in revolutions:
        index_time = revolution["index_time"]
        transitions = revolution["transitions"]

        for phase in phases:
            decoded = decode_track(
                index_time,
                transitions,
                phase
            )

            comparison = compare_track(
                decoded,
                expected_bits,
                expected_fft
            )

            result = {
                "phase": phase,
                "decoded": decoded,
                "comparison": comparison,
                "revolution": revolution["revolution"],
            }

            if (
                best is None
                or comparison["mismatches"]
                < best["comparison"]["mismatches"]
            ):
                best = result

            if comparison["mismatches"] == 0:
                return best

    return best


def find_best_revolution_without_reference(revolutions):
    """
    Without an original CCVF reference, use the first revolution
    and a midpoint sampling phase.
    """

    revolution = revolutions[0]

    decoded = decode_track(
        revolution["index_time"],
        revolution["transitions"],
        0.5
    )

    return {
        "phase": 0.5,
        "decoded": decoded,
        "comparison": None,
        "revolution": revolution["revolution"],
    }


# ---------------------------------------------------------------------------
# Multi-revolution consensus reconstruction
# ---------------------------------------------------------------------------

def find_best_aligned_revolution(
    revolution,
    reference_bits,
    steps,
    reference_fft=None,
):
    """Decode and align one revolution against a reference bitstream."""

    if reference_fft is None:
        reference_signed = (
            1.0 - 2.0 * np.asarray(
                reference_bits,
                dtype=np.float64
            )
        )
        reference_fft = np.fft.rfft(reference_signed)

    best = None

    for phase in phase_candidates(steps):
        decoded = decode_track(
            revolution["index_time"],
            revolution["transitions"],
            phase
        )

        comparison = compare_track(
            decoded,
            reference_bits,
            reference_fft
        )

        aligned = align_bits(
            decoded,
            comparison["offset"],
            comparison["inverted"]
        )

        result = {
            "phase": phase,
            "decoded": decoded,
            "aligned": aligned,
            "comparison": comparison,
            "revolution": revolution["revolution"],
        }

        if (
            best is None
            or comparison["mismatches"]
            < best["comparison"]["mismatches"]
        ):
            best = result

        if comparison["mismatches"] == 0:
            break

    return best


def reconstruct_track(revolutions, steps=DEFAULT_PHASE_STEPS):
    """
    Reconstruct one logical CC2 track from multiple SCP revolutions.

    Revolution zero establishes the initial alignment. Subsequent
    revolutions are independently decoded, aligned, and polarity
    corrected before majority voting.

    Ties retain revolution zero's value.
    """

    if not revolutions:
        raise ValueError(
            "Cannot reconstruct a track with no revolutions"
        )

    anchor_revolution = revolutions[0]

    anchor_bits = decode_track(
        anchor_revolution["index_time"],
        anchor_revolution["transitions"],
        0.5
    )

    aligned_revolutions = [anchor_bits]

    observations = [{
        "revolution": anchor_revolution["revolution"],
        "phase": 0.5,
        "offset": 0,
        "inverted": False,
        "mismatches": 0,
        "match": 100.0,
        "anchor": True,
    }]

    reference_signed = (
        1.0 - 2.0 * anchor_bits.astype(np.float64)
    )

    reference_fft = np.fft.rfft(reference_signed)

    for revolution in revolutions[1:]:
        best = find_best_aligned_revolution(
            revolution,
            anchor_bits,
            steps,
            reference_fft
        )

        aligned_revolutions.append(best["aligned"])

        comparison = best["comparison"]

        observations.append({
            "revolution": best["revolution"],
            "phase": best["phase"],
            "offset": comparison["offset"],
            "inverted": comparison["inverted"],
            "mismatches": comparison["mismatches"],
            "match": comparison["match"],
            "anchor": False,
        })

    observations_array = np.stack(
        aligned_revolutions,
        axis=0
    )

    one_votes = np.sum(
        observations_array,
        axis=0,
        dtype=np.uint16
    )

    total_votes = len(aligned_revolutions)
    zero_votes = total_votes - one_votes

    reconstructed = (
        one_votes > zero_votes
    ).astype(np.uint8)

    tied = one_votes == zero_votes

    reconstructed[tied] = anchor_bits[tied]

    winning_votes = np.maximum(
        one_votes,
        zero_votes
    )

    agreement = float(
        np.mean(winning_votes / total_votes)
    )

    return {
        "bits": reconstructed,
        "observations": observations,
        "agreement": agreement,
        "ties": int(np.count_nonzero(tied)),
        "revolution_count": total_votes,
    }


# ---------------------------------------------------------------------------
# Comparison reporting
# ---------------------------------------------------------------------------

def compare_side(scp, original, side, steps):
    """Compare one SCP side against its original CCVF image."""

    total_mismatches = 0
    total_bits = 0

    results = {}

    for cylinder in range(TRACK_COUNT):
        track_number = cylinder * 2 + side

        track_info = scp["tracks"].get(track_number)
        expected = original.get(cylinder)

        if track_info is None:
            print(
                f"  Track {cylinder:02d} side {side}: "
                "missing from SCP"
            )
            continue

        if expected is None:
            print(
                f"  Track {cylinder:02d} side {side}: "
                "missing from reference CCVF"
            )
            continue

        expected_bits = bytes_to_bits(expected)

        best = find_best_revolution(
            track_info["revolutions"],
            expected_bits,
            steps
        )

        comparison = best["comparison"]

        total_mismatches += comparison["mismatches"]
        total_bits += BITS_PER_TRACK

        results[cylinder] = best

        polarity = (
            "inverted"
            if comparison["inverted"]
            else "normal"
        )

        print(
            f"  Track {cylinder:02d} side {side}: "
            f"rev {best['revolution']}, "
            f"phase {best['phase']:.5f}, "
            f"offset {comparison['offset']:5d}, "
            f"{polarity:8s}, "
            f"{comparison['match']:8.4f}%"
        )

    if total_bits:
        match = 100.0 * (
            1.0 - total_mismatches / total_bits
        )

        print(
            f"\nSide {side} total: "
            f"{total_mismatches:,} mismatches / "
            f"{total_bits:,} bits"
        )

        print(f"Side {side} match: {match:.6f}%")

    return results


# ---------------------------------------------------------------------------
# CCVF reconstruction
# ---------------------------------------------------------------------------

def decode_side(
    scp,
    side,
    reference_results=None,
    consensus=False,
    phase_steps=DEFAULT_PHASE_STEPS,
):
    """Decode one SCP side into a dictionary of CCVF tracks."""

    output = {}

    for cylinder in range(TRACK_COUNT):
        track_number = cylinder * 2 + side

        track_info = scp["tracks"].get(track_number)

        if track_info is None:
            output[cylinder] = bytes(TRACK_BYTES)
            continue

        if consensus:
            result = reconstruct_track(
                track_info["revolutions"],
                phase_steps
            )

            output[cylinder] = bits_to_bytes(
                result["bits"]
            )

            print(
                f"  Track {cylinder:02d} side {side}: "
                f"{result['revolution_count']} revs, "
                f"agreement {result['agreement'] * 100:.3f}%, "
                f"ties {result['ties']:,}"
            )

            for observation in result["observations"]:
                if observation["anchor"]:
                    continue

                print(
                    f"    Rev {observation['revolution']}: "
                    f"phase {observation['phase']:.5f}, "
                    f"offset {observation['offset']:5d}, "
                    f"match {observation['match']:.3f}%"
                )

            continue

        if (
            reference_results is not None
            and cylinder in reference_results
        ):
            best = reference_results[cylinder]

            aligned = align_bits(
                best["decoded"],
                best["comparison"]["offset"],
                best["comparison"]["inverted"]
            )

            output[cylinder] = bits_to_bytes(aligned)
            continue

        best = find_best_revolution_without_reference(
            track_info["revolutions"]
        )

        output[cylinder] = bits_to_bytes(
            best["decoded"]
        )

    return output


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(
        description=(
            "Convert SCP flux images into Compucolor II CCVF images."
        )
    )

    parser.add_argument(
        "scp",
        help="Input SCP image"
    )

    parser.add_argument(
        "side0",
        help="Output CCVF for side 0"
    )

    parser.add_argument(
        "side1",
        help="Output CCVF for side 1"
    )

    parser.add_argument(
        "--compare-side0",
        help="Original side 0 CCVF for comparison"
    )

    parser.add_argument(
        "--compare-side1",
        help="Original side 1 CCVF for comparison"
    )

    parser.add_argument(
        "--phase-steps",
        type=int,
        default=DEFAULT_PHASE_STEPS,
        help=(
            "Number of sampling phases to test per bitcell "
            f"(default: {DEFAULT_PHASE_STEPS})"
        )
    )

    parser.add_argument(
        "--consensus",
        action="store_true",
        help=(
            "Reconstruct tracks using all revolutions "
            "and majority voting"
        )
    )

    args = parser.parse_args()

    if args.phase_steps < 1:
        parser.error("--phase-steps must be at least 1")

    print(f"Loading SCP: {args.scp}")

    scp = read_scp(args.scp)

    print(f"  Version: {scp['version']}")
    print(f"  Revolutions: {scp['revolutions']}")
    print(f"  Track records: {len(scp['tracks'])}")
    print(f"  Flags: 0x{scp['flags']:02X}")
    print(f"  Checksum: 0x{scp['checksum']:08X}")

    total_revolutions = sum(
        len(track["revolutions"])
        for track in scp["tracks"].values()
    )

    print("\nParsed revolution data:")
    print(f"  Total revolutions cached: {total_revolutions}")

    original_side0 = (
        parse_ccvf(args.compare_side0)
        if args.compare_side0
        else None
    )

    original_side1 = (
        parse_ccvf(args.compare_side1)
        if args.compare_side1
        else None
    )

    results_side0 = None
    results_side1 = None

    if original_side0 is not None:
        print("\nComparing side 0:")

        results_side0 = compare_side(
            scp,
            original_side0,
            0,
            args.phase_steps
        )

    if original_side1 is not None:
        print("\nComparing side 1:")

        results_side1 = compare_side(
            scp,
            original_side1,
            1,
            args.phase_steps
        )

    print("\nDecoding side 0...")

    side0_tracks = decode_side(
        scp,
        0,
        results_side0,
        consensus=args.consensus,
        phase_steps=args.phase_steps,
    )

    print(f"Writing {args.side0}")

    write_ccvf(
        args.side0,
        side0_tracks,
        "Decoded side 0"
    )

    print("\nDecoding side 1...")

    side1_tracks = decode_side(
        scp,
        1,
        results_side1,
        consensus=args.consensus,
        phase_steps=args.phase_steps,
    )

    print(f"Writing {args.side1}")

    write_ccvf(
        args.side1,
        side1_tracks,
        "Decoded side 1"
    )

    print("\nDone.")


if __name__ == "__main__":
    try:
        main()

    except (ValueError, OSError, struct.error) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        sys.exit(1)
