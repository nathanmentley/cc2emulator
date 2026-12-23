#!/usr/bin/env python3
"""
Decode Compucolor II floppy sectors from a CCVF bitcell image.

CCVF tracks contain the raw serial bitstream. This module reconstructs
UART bytes, locates sector ID/data blocks, validates their CRCs, and
exposes the 400 logical 128-byte sectors.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from ccvf import CCVFImage


TRACK_COUNT = 40
SECTORS_PER_TRACK = 10
SECTOR_SIZE = 128
SECTOR_COUNT = TRACK_COUNT * SECTORS_PER_TRACK
TRACK_BYTES = 1920

ID_MARK = 0x55
DATA_MARK = 0x5A
ID_DUMMY_BYTES = 3
ID_BLOCK_SIZE = 5
DATA_BLOCK_SIZE = 1 + SECTOR_SIZE + 2


def _bits_lsb_first(data: bytes) -> list[int]:
    """Expand CCVF bytes into their stored LSB-first bitcell order."""
    return [
        (byte >> bit) & 1
        for byte in data
        for bit in range(8)
    ]


def _rotate_after_longest_mark_run(bits: list[int]) -> list[int]:
    """Rotate a circular track to begin after its longest run of 1 bits."""
    length = len(bits)

    starts = [
        i for i, bit in enumerate(bits)
        if bit == 1 and bits[(i - 1) % length] == 0
    ]

    if not starts:
        raise ValueError("Track contains no mark-to-space transition")

    longest_start = None
    longest_length = -1

    for start in starts:
        run_length = 0

        while (
            run_length < length
            and bits[(start + run_length) % length] == 1
        ):
            run_length += 1

        if run_length > longest_length:
            longest_start = start
            longest_length = run_length

    if longest_start is None or longest_length == length:
        raise ValueError("Track does not contain a usable UART idle gap")

    end = (longest_start + longest_length) % length
    return bits[end:] + bits[:end]


def _decode_uart(bits: list[int]) -> list[tuple[int, int]]:
    """
    Decode asynchronous 8N1 bytes by detecting high-to-low start edges.

    Returns (byte_value, stop_bit) pairs.
    """
    decoded = []
    previous_bit = 1
    position = 0

    while position + 9 < len(bits):
        bit = bits[position]

        if previous_bit == 1 and bit == 0:
            value = sum(
                bits[position + 1 + offset] << offset
                for offset in range(8)
            )
            stop_bit = bits[position + 9]

            decoded.append((value, stop_bit))
            previous_bit = stop_bit
            position += 10
        else:
            previous_bit = bit
            position += 1

    return decoded


def crc16_ccitt(data: bytes) -> int:
    """CRC-16/CCITT-FALSE."""
    crc = 0xFFFF

    for byte in data:
        crc ^= byte << 8

        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF

    return crc


def _decode_track(
    track_number: int,
    raw_track: bytes,
) -> dict[int, bytes]:
    """Decode and validate the ten sectors on one physical track."""
    bits = _bits_lsb_first(raw_track)
    bits = _rotate_after_longest_mark_run(bits)
    uart_bytes = _decode_uart(bits)

    sectors: dict[int, bytes] = {}

    for position, (value, _) in enumerate(uart_bytes):
        if value != ID_MARK:
            continue

        end = position + ID_BLOCK_SIZE
        if end > len(uart_bytes):
            continue

        id_frame = uart_bytes[position:end]

        if any(stop != 1 for _, stop in id_frame):
            continue

        id_bytes = bytes(byte for byte, _ in id_frame)
        encoded_track = id_bytes[1]
        sector_number = id_bytes[2]

        if encoded_track != track_number:
            continue

        if sector_number >= SECTORS_PER_TRACK:
            continue

        expected_crc = crc16_ccitt(id_bytes[:3])
        stored_crc = (id_bytes[3] << 8) | id_bytes[4]

        if stored_crc != expected_crc:
            continue

        data_start = position + ID_BLOCK_SIZE + ID_DUMMY_BYTES
        data_end = data_start + DATA_BLOCK_SIZE

        if data_end > len(uart_bytes):
            continue

        data_frame = uart_bytes[data_start:data_end]

        if any(stop != 1 for _, stop in data_frame):
            continue

        data_bytes = bytes(byte for byte, _ in data_frame)

        if data_bytes[0] != DATA_MARK:
            continue

        expected_crc = crc16_ccitt(data_bytes[:-2])
        stored_crc = (data_bytes[-2] << 8) | data_bytes[-1]

        if stored_crc != expected_crc:
            continue

        if sector_number in sectors:
            raise ValueError(
                f"Track {track_number} contains duplicate "
                f"sector {sector_number}"
            )

        sectors[sector_number] = data_bytes[1:-2]

    missing = sorted(set(range(SECTORS_PER_TRACK)) - sectors.keys())

    if missing:
        raise ValueError(
            f"Track {track_number}: failed to decode sectors {missing}"
        )

    return sectors


def _uart_encode_byte(value: int) -> list[int]:
    bits = [0]  # start bit
    bits += [(value >> i) & 1 for i in range(8)]
    bits += [1]  # stop bit
    return bits


def _uart_encode_bytes(data: bytes) -> list[int]:
    bits: list[int] = []
    for b in data:
        bits.extend(_uart_encode_byte(b))
    return bits


def _pack_bits_lsb_first(bits: list[int]) -> bytes:
    out = bytearray((len(bits) + 7) // 8)
    for i, bit in enumerate(bits):
        if bit:
            out[i // 8] |= 1 << (i % 8)
    return bytes(out)


def _build_id_block(track: int, sector: int) -> bytes:
    payload = bytes([ID_MARK, track & 0xFF, sector & 0xFF])
    crc = crc16_ccitt(payload)
    return payload + bytes([(crc >> 8) & 0xFF, crc & 0xFF])


def _build_data_block(data: bytes) -> bytes:
    if len(data) != SECTOR_SIZE:
        raise ValueError(f"Sector data must be {SECTOR_SIZE} bytes")
    payload = bytes([DATA_MARK]) + data
    crc = crc16_ccitt(payload)
    return payload + bytes([(crc >> 8) & 0xFF, crc & 0xFF])


def encode_track(track_number: int, sector_data: dict[int, bytes]) -> bytes:
    """Encode one physical track (10 sectors) into CCVF raw bitcell bytes."""
    bits: list[int] = []

    # Lead-in idle gap (mark bits) so decoder finds a long 1-run.
    bits.extend([1] * 200)

    for sector_number in range(SECTORS_PER_TRACK):
        data = sector_data.get(sector_number, bytes(SECTOR_SIZE))
        bits.extend(_uart_encode_bytes(_build_id_block(track_number, sector_number)))
        bits.extend(_uart_encode_bytes(bytes([0xFF]) * ID_DUMMY_BYTES))
        bits.extend(_uart_encode_bytes(_build_data_block(data)))
        bits.extend([1] * 40)  # inter-sector gap

    total = TRACK_BYTES * 8
    if len(bits) < total:
        bits.extend([1] * (total - len(bits)))
    elif len(bits) > total:
        bits = bits[:total]

    return _pack_bits_lsb_first(bits[:total])


@dataclass
class SectorImage:
    """A decoded Compucolor II disk containing 400 logical sectors."""

    sectors: dict[int, bytes]
    source: CCVFImage | None = None

    @classmethod
    def from_ccvf(cls, image: CCVFImage) -> "SectorImage":
        """Decode all logical sectors from a CCVF image."""
        sectors: dict[int, bytes] = {}

        for physical_track in range(1, TRACK_COUNT + 1):
            track_sectors = _decode_track(
                physical_track,
                image.get_track(physical_track),
            )

            for sector_number, data in track_sectors.items():
                logical_sector = (
                    (physical_track - 1) * SECTORS_PER_TRACK
                    + sector_number
                )
                sectors[logical_sector] = data

        if len(sectors) != SECTOR_COUNT:
            raise ValueError(
                f"Decoded {len(sectors)} sectors; expected {SECTOR_COUNT}"
            )

        return cls(sectors=sectors, source=image)

    def read_sector(self, number: int) -> bytes:
        """Read one logical sector, numbered 0 through 399."""
        if not 0 <= number < SECTOR_COUNT:
            raise IndexError(
                f"Logical sector must be between 0 and {SECTOR_COUNT - 1}"
            )

        return self.sectors[number]

    def write_sector(self, number: int, data: bytes) -> None:
        """Write one logical 128-byte sector."""
        if not 0 <= number < SECTOR_COUNT:
            raise IndexError(
                f"Logical sector must be between 0 and {SECTOR_COUNT - 1}"
            )
        if len(data) != SECTOR_SIZE:
            raise ValueError(f"Sector must be {SECTOR_SIZE} bytes")
        self.sectors[number] = bytes(data)

    def save_ccvf(self, path, label: str | None = None) -> None:
        """Save the decoded sectors back to a CCVF image.

        Rebuilds physical tracks 1-40 from logical sectors. Track 0 is
        preserved from the source image when available.
        """
        from ccvf import CCVFImage

        image = self.source if self.source is not None else CCVFImage(tracks={}, labels=[])

        for physical_track in range(1, TRACK_COUNT + 1):
            track_sectors = {
                sector_number: self.sectors[(physical_track - 1) * SECTORS_PER_TRACK + sector_number]
                for sector_number in range(SECTORS_PER_TRACK)
            }
            image.set_track(physical_track, encode_track(physical_track, track_sectors))

        # Preserve track 0 if missing (not used by FCS, but keep image well-formed).
        if 0 not in image.tracks:
            image.set_track(0, bytes(TRACK_BYTES))

        image.save(path, label=label)
