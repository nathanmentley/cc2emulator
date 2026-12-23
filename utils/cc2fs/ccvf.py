#!/usr/bin/env python3
"""
Read Compucolor Virtual Floppy Disk Image (CCVF) files.

This module intentionally knows nothing about sectors or filesystems.
It exposes the raw bitcell data stored in each track.
"""

from dataclasses import dataclass
from pathlib import Path


TRACK_COUNT = 41
TRACK_BYTES = 1920
BITCELLS_PER_TRACK = TRACK_BYTES * 8


@dataclass
class CCVFImage:
    tracks: dict[int, bytes]
    labels: list[str]

    @classmethod
    def load(cls, path: str | Path) -> "CCVFImage":
        tracks = {}
        labels = []

        current_track = None
        hex_data = []

        def finish_track():
            if current_track is None:
                return

            if current_track in tracks:
                raise ValueError(
                    f"Duplicate track {current_track}"
                )

            try:
                data = bytes.fromhex("".join(hex_data))
            except ValueError as exc:
                raise ValueError(
                    f"Invalid hexadecimal data in track {current_track}"
                ) from exc

            if len(data) != TRACK_BYTES:
                raise ValueError(
                    f"Track {current_track} contains "
                    f"{len(data)} bytes; expected {TRACK_BYTES}"
                )

            tracks[current_track] = data

        with open(path, "r", encoding="ascii") as file:
            for line_number, raw_line in enumerate(file, 1):
                line = raw_line.strip()

                if not line:
                    continue

                if line.startswith("Track "):
                    finish_track()

                    try:
                        current_track = int(line.split()[1])
                    except (IndexError, ValueError) as exc:
                        raise ValueError(
                            f"Invalid track header on line {line_number}"
                        ) from exc

                    if not 0 <= current_track < TRACK_COUNT:
                        raise ValueError(
                            f"Invalid track number {current_track}"
                        )

                    hex_data = []
                    continue

                if line.startswith("Label "):
                    labels.append(line[6:])
                    continue

                if line.startswith("Compucolor"):
                    continue

                if current_track is not None:
                    hex_data.append(line)

        finish_track()

        return cls(tracks=tracks, labels=labels)

    def get_track(self, number: int) -> bytes:
        """Return the raw bytes for a track."""
        if number not in self.tracks:
            raise KeyError(f"Track {number} is missing")

        return self.tracks[number]

    def get_bitcell(self, track: int, index: int) -> int:
        """Read one bitcell, using the CCVF LSB-first convention."""
        if not 0 <= index < BITCELLS_PER_TRACK:
            raise IndexError("Bitcell index out of range")

        data = self.get_track(track)

        return (
            data[index // 8] >> (index % 8)
        ) & 1

    def set_track(self, number: int, data: bytes) -> None:
        if not 0 <= number < TRACK_COUNT:
            raise ValueError(f"Invalid track number {number}")
        if len(data) != TRACK_BYTES:
            raise ValueError(
                f"Track {number} must be {TRACK_BYTES} bytes"
            )
        self.tracks[number] = bytes(data)

    def save(self, path: str | Path, label: str | None = None) -> None:
        """Write a CCVF image (raw track bitcells)."""
        with open(path, "w", encoding="ascii") as f:
            f.write("Compucolor Virtual Floppy Disk Image\n")
            if label is None and self.labels:
                label = self.labels[0]
            if label:
                f.write(f"Label {label}\n")

            for track_number in range(TRACK_COUNT):
                data = self.tracks.get(track_number, bytes(TRACK_BYTES))
                if len(data) != TRACK_BYTES:
                    raise ValueError(f"Track {track_number} has invalid size")
                f.write(f"Track {track_number}\n")
                for offset in range(0, len(data), 32):
                    f.write(data[offset:offset + 32].hex().upper() + "\n")