
#!/usr/bin/env python3
"""
Compucolor II File Control System (FCS).

Reads and updates FCS directory/file data on a decoded SectorImage.
Write support is intentionally minimal (contiguous free-space layout).
"""

from __future__ import annotations

from dataclasses import dataclass

from sectors import SECTOR_SIZE, SectorImage


DEFAULT_FILE_TYPE = "PRG"
MAX_NAME_LENGTH = 6
MAX_TYPE_LENGTH = 3
MAX_VERSION = 0xFF

DIRECTORY_ENTRY_SIZE = 21
DIRECTORY_HEADER_SIZE = 2
DIRECTORY_ENTRIES_PER_BLOCK = 6

ATTR_END = 0x00
ATTR_FREE = 0x01
ATTR_FILE = 0x02
ATTR_PROTECTED_FILE = 0x03
ATTR_VOLUME = 0x41


def _u16(data: bytes, offset: int) -> int:
    """Read a little-endian 16-bit value."""
    return data[offset] | (data[offset + 1] << 8)


def _text(data: bytes, field: str) -> str:
    """Decode a padded ASCII directory field."""
    try:
        return data.decode("ascii").rstrip()
    except UnicodeDecodeError as exc:
        raise ValueError(
            f"Invalid ASCII in directory {field}"
        ) from exc


@dataclass(frozen=True)
class FileSpec:
    """An FCS file specification.

    Format:
        NAME
        NAME.TYPE
        NAME.TYPE;VERSION

    Names are up to six characters.
    Types are up to three characters.
    Versions are hexadecimal values from 00 through FF.
    """

    name: str
    type: str = DEFAULT_FILE_TYPE
    version: int | None = None

    def __post_init__(self):
        name = self.name.upper()
        file_type = self.type.upper()

        if not name or len(name) > MAX_NAME_LENGTH:
            raise ValueError(
                f"Filename must contain 1-{MAX_NAME_LENGTH} characters"
            )

        if not file_type or len(file_type) > MAX_TYPE_LENGTH:
            raise ValueError(
                f"File type must contain 1-{MAX_TYPE_LENGTH} characters"
            )

        if any(c in name + file_type for c in ".;/\\"):
            raise ValueError("Invalid character in file specification")

        if self.version is not None:
            if not 0 <= self.version <= MAX_VERSION:
                raise ValueError("Version must be between 00 and FF")

        object.__setattr__(self, "name", name)
        object.__setattr__(self, "type", file_type)

    @classmethod
    def parse(cls, value: str) -> "FileSpec":
        """Parse an FCS file specification."""
        if not value:
            raise ValueError("Empty file specification")

        if value.count(";") > 1:
            raise ValueError(f"Invalid file specification: {value}")

        filename, separator, version_text = value.partition(";")

        version = None

        if separator:
            if not version_text:
                raise ValueError("Missing file version")

            try:
                version = int(version_text, 16)
            except ValueError as exc:
                raise ValueError(
                    f"Invalid hexadecimal version: {version_text}"
                ) from exc

        if filename.count(".") > 1:
            raise ValueError(f"Invalid file specification: {value}")

        name, separator, file_type = filename.partition(".")

        if not separator:
            file_type = DEFAULT_FILE_TYPE

        return cls(name=name, type=file_type, version=version)

    def __str__(self) -> str:
        result = f"{self.name}.{self.type}"

        if self.version is not None:
            result += f";{self.version:02X}"

        return result


@dataclass(frozen=True)
class FCSDirectoryEntry:
    """One 21-byte FCS directory entry."""

    attribute: int
    name: str
    file_type: str
    version: int
    start_block: int
    block_count: int
    last_block_bytes: int
    load_address: int
    start_address: int
    spare: int

    @classmethod
    def decode(cls, data: bytes) -> "FCSDirectoryEntry":
        if len(data) != DIRECTORY_ENTRY_SIZE:
            raise ValueError(
                f"Directory entry is {len(data)} bytes; "
                f"expected {DIRECTORY_ENTRY_SIZE}"
            )

        return cls(
            attribute=data[0],
            name=_text(data[1:7], "filename"),
            file_type=_text(data[7:10], "file type"),
            version=data[10],
            start_block=_u16(data, 11),
            block_count=_u16(data, 13),
            last_block_bytes=data[15],
            load_address=_u16(data, 16),
            start_address=_u16(data, 18),
            spare=data[20],
        )

    @property
    def protected(self) -> bool:
        return self.attribute == ATTR_PROTECTED_FILE

    @property
    def size_bytes(self) -> int:
        if self.block_count == 0:
            return 0

        if not 0 <= self.last_block_bytes <= SECTOR_SIZE:
            raise ValueError(
                f"{self.name}.{self.file_type}: invalid last-block "
                f"byte count {self.last_block_bytes}"
            )

        return (
            (self.block_count - 1) * SECTOR_SIZE
            + self.last_block_bytes
        )

    @property
    def spec(self) -> str:
        return f"{self.name}.{self.file_type};{self.version:02X}"


@dataclass(frozen=True)
class FCSFreeSpace:
    """The free-space allocation record."""

    start_block: int
    block_count: int


def _u16le(value: int) -> bytes:
    if not 0 <= value <= 0xFFFF:
        raise ValueError(f"Value out of range for u16: {value}")
    return bytes((value & 0xFF, (value >> 8) & 0xFF))


def _encode_text_field(value: str, length: int, field: str) -> bytes:
    value = value.upper()
    if len(value) > length:
        raise ValueError(f"{field} is too long: {value}")
    try:
        raw = value.encode("ascii")
    except UnicodeEncodeError as exc:
        raise ValueError(f"Invalid ASCII in {field}") from exc
    return raw.ljust(length, b" ")


def _encode_directory_entry(entry: FCSDirectoryEntry) -> bytes:
    if not 0 <= entry.attribute <= 0xFF:
        raise ValueError("Invalid directory attribute")
    if not 0 <= entry.version <= MAX_VERSION:
        raise ValueError("Invalid file version")
    if not 0 <= entry.last_block_bytes <= SECTOR_SIZE:
        raise ValueError("Invalid last block byte count")
    if not 0 <= entry.spare <= 0xFF:
        raise ValueError("Invalid spare byte")
    data = bytearray(DIRECTORY_ENTRY_SIZE)
    data[0] = entry.attribute
    data[1:7] = _encode_text_field(entry.name, 6, "filename")
    data[7:10] = _encode_text_field(entry.file_type, 3, "file type")
    data[10] = entry.version
    data[11:13] = _u16le(entry.start_block)
    data[13:15] = _u16le(entry.block_count)
    data[15] = entry.last_block_bytes
    data[16:18] = _u16le(entry.load_address)
    data[18:20] = _u16le(entry.start_address)
    data[20] = entry.spare
    return bytes(data)


class FCSFilesystem:
    """View of an FCS filesystem on a SectorImage (read + basic write)."""

    def __init__(self, image: SectorImage):
        self.image = image
        self.volume_label = ""
        self.max_directory_block = 0
        self.free_space: FCSFreeSpace | None = None
        self.warnings: list[str] = []
        self._files: list[FCSDirectoryEntry] = []
        self._volume_entry_raw: bytes | None = None

        self._read_directory()

    def read_block(self, number: int) -> bytes:
        """Read one 128-byte FCS block."""
        return self.image.read_sector(number)

    def write_block(self, number: int, data: bytes) -> None:
        """Write one 128-byte FCS block."""
        if len(data) != SECTOR_SIZE:
            raise ValueError(f"Block must be {SECTOR_SIZE} bytes")
        self.image.write_sector(number, bytes(data))

    def list_files(self) -> list[FCSDirectoryEntry]:
        """Return files in directory order."""
        return list(self._files)

    def find_file(self, spec: str | FileSpec) -> FCSDirectoryEntry:
        """Find a file by specification, rejecting ambiguous matches."""
        if isinstance(spec, str):
            spec = FileSpec.parse(spec)

        matches = [
            entry
            for entry in self._files
            if entry.name.upper() == spec.name
            and entry.file_type.upper() == spec.type
            and (
                spec.version is None
                or entry.version == spec.version
            )
        ]

        if not matches:
            raise ValueError(f"File not found: {spec}")

        if len(matches) > 1:
            versions = ", ".join(
                f"{entry.version:02X}" for entry in matches
            )
            raise ValueError(
                f"Ambiguous file specification {spec}; "
                f"available versions: {versions}"
            )

        return matches[0]

    def read_file(self, entry: FCSDirectoryEntry) -> bytes:
        """Read the contents of a file using its allocation metadata."""
        if entry not in self._files:
            raise ValueError("Directory entry does not belong to this filesystem")

        if entry.block_count == 0:
            return b""

        end_block = entry.start_block + entry.block_count

        if entry.start_block < 0 or end_block > len(self.image.sectors):
            raise ValueError(
                f"{entry.spec}: allocation is outside the disk image"
            )

        data = b"".join(
            self.read_block(block_number)
            for block_number in range(entry.start_block, end_block)
        )

        return data[:entry.size_bytes]

    def verify(self) -> list[str]:
        """Check filesystem allocation metadata.

        Returns a list of consistency errors. An empty list means
        all checks performed by this implementation passed.
        """
        errors = []
        disk_blocks = len(self.image.sectors)

        directory_start = 0
        directory_end = self.max_directory_block + 1

        def overlaps(a_start, a_end, b_start, b_end):
            return a_start < b_end and b_start < a_end

        allocations = []

        for entry in self._files:
            if not 0 <= entry.block_count <= disk_blocks:
                errors.append(
                    f"{entry.spec}: invalid block count {entry.block_count}"
                )
                continue

            if entry.block_count == 0:
                continue

            start = entry.start_block
            end = start + entry.block_count

            if start < 0 or end > disk_blocks:
                errors.append(
                    f"{entry.spec}: allocation {start}-{end - 1} "
                    f"is outside the disk image"
                )
                continue

            try:
                size = entry.size_bytes
            except ValueError as exc:
                errors.append(str(exc))
                continue

            if size > entry.block_count * SECTOR_SIZE:
                errors.append(
                    f"{entry.spec}: file size exceeds allocated space"
                )

            if overlaps(
                start, end,
                directory_start, directory_end,
            ):
                errors.append(
                    f"{entry.spec}: allocation overlaps directory blocks"
                )

            for other_start, other_end, other_name in allocations:
                if overlaps(start, end, other_start, other_end):
                    errors.append(
                        f"{entry.spec}: allocation overlaps "
                        f"{other_name}"
                    )

            allocations.append((start, end, entry.spec))

        if self.free_space is not None:
            free = self.free_space
            start = free.start_block
            end = start + free.block_count

            if free.block_count < 0 or start < 0 or end > disk_blocks:
                errors.append(
                    f"Free space: invalid allocation "
                    f"{start}-{end - 1}"
                )
            elif free.block_count:
                if overlaps(
                    start, end,
                    directory_start, directory_end,
                ):
                    errors.append(
                        "Free space overlaps directory blocks"
                    )

                for file_start, file_end, file_name in allocations:
                    if overlaps(start, end, file_start, file_end):
                        errors.append(
                            f"Free space overlaps {file_name}"
                        )

        return errors

    def _directory_capacity(self) -> int:
        total = (self.max_directory_block + 1) * DIRECTORY_ENTRIES_PER_BLOCK
        return total - 1  # volume entry in block 0

    def _write_directory(self) -> None:
        """Write directory blocks (volume, files, free space, end marker)."""
        # Preserve the original volume entry bytes when possible so we don't
        # corrupt volume-label metadata (the on-disk label field is 10 bytes).
        if self._volume_entry_raw is not None and len(self._volume_entry_raw) == DIRECTORY_ENTRY_SIZE:
            volume_raw = bytes(self._volume_entry_raw)
        else:
            vname = _encode_text_field(self.volume_label, 10, "volume label")
            volume_raw = bytes([ATTR_VOLUME]) + vname + bytes(DIRECTORY_ENTRY_SIZE - 11)

        entries: list[FCSDirectoryEntry] = []
        entries.extend(self._files)

        if self.free_space is not None and self.free_space.block_count > 0:
            entries.append(FCSDirectoryEntry(
                attribute=ATTR_FREE,
                name="      ",
                file_type="   ",
                version=0,
                start_block=self.free_space.start_block,
                block_count=self.free_space.block_count,
                last_block_bytes=0,
                load_address=0,
                start_address=0,
                spare=0,
            ))

        # End marker entry
        entries.append(FCSDirectoryEntry(
            attribute=ATTR_END,
            name="      ",
            file_type="   ",
            version=0,
            start_block=0,
            block_count=0,
            last_block_bytes=0,
            load_address=0,
            start_address=0,
            spare=0,
        ))

        slot_payloads: list[bytes] = [volume_raw] + [_encode_directory_entry(e) for e in entries]

        max_entries = (self.max_directory_block + 1) * DIRECTORY_ENTRIES_PER_BLOCK
        if len(slot_payloads) > max_entries:
            raise ValueError("Directory is full; cannot write directory entries")

        # Flatten entries into block slots in order.
        slot = 0
        for block_number in range(self.max_directory_block + 1):
            block = bytearray(SECTOR_SIZE)
            block[0] = block_number
            block[1] = self.max_directory_block
            for entry_number in range(DIRECTORY_ENTRIES_PER_BLOCK):
                if slot < len(slot_payloads):
                    raw = slot_payloads[slot]
                else:
                    # Unused slot: zeroed entry.
                    raw = bytes(DIRECTORY_ENTRY_SIZE)
                offset = DIRECTORY_HEADER_SIZE + entry_number * DIRECTORY_ENTRY_SIZE
                block[offset:offset + DIRECTORY_ENTRY_SIZE] = raw
                slot += 1
            self.write_block(block_number, bytes(block))

    def delete_file(self, spec: str | FileSpec) -> FCSDirectoryEntry:
        """Delete a file and reclaim its space into free space.

        Supports the common contiguous-free-space FCS layout. If the deleted
        file is not adjacent to the single free-space region, deletion is
        rejected to avoid creating unsupported fragmented free space.
        """
        entry = self.find_file(spec)
        if entry.protected:
            raise ValueError(f"{entry.spec}: file is protected")

        start = entry.start_block
        end = entry.start_block + entry.block_count

        free = self.free_space
        if entry.block_count == 0:
            new_free = free
        elif free is None:
            new_free = FCSFreeSpace(start_block=start, block_count=entry.block_count)
        else:
            free_start = free.start_block
            free_end = free.start_block + free.block_count
            if end == free_start:
                # File is immediately before free space.
                new_free = FCSFreeSpace(start_block=start, block_count=free.block_count + entry.block_count)
            elif free_end == start:
                # File is immediately after free space.
                new_free = FCSFreeSpace(start_block=free_start, block_count=free.block_count + entry.block_count)
            else:
                raise ValueError(
                    f"{entry.spec}: cannot reclaim non-contiguous space "
                    "(fragmented free space is not supported)"
                )

        self._files = [f for f in self._files if f is not entry]
        self.free_space = new_free
        self._write_directory()
        return entry

    def put_file(
        self,
        name: str,
        data: bytes,
        *,
        load_address: int = 0x82A0,
        start_address: int = 0x82A0,
        protected: bool = False,
    ) -> FCSDirectoryEntry:
        """Write a new file into the image using contiguous free space.

        `name` is an FCS file spec (NAME.TYPE or NAME.TYPE;VER). If version is
        omitted, version 00 is used.
        """
        spec = FileSpec.parse(name)
        version = 0 if spec.version is None else spec.version

        # Avoid duplicate exact spec.
        for existing in self._files:
            if (
                existing.name.upper() == spec.name and
                existing.file_type.upper() == spec.type and
                existing.version == version
            ):
                raise ValueError(f"File already exists: {spec.name}.{spec.type};{version:02X}")

        if self.free_space is None or self.free_space.block_count <= 0:
            raise ValueError("No free space available")

        needed_blocks = max(1, (len(data) + SECTOR_SIZE - 1) // SECTOR_SIZE) if len(data) > 0 else 0
        # Empty file: allocate 0 blocks.
        if len(data) == 0:
            needed_blocks = 0

        if needed_blocks > self.free_space.block_count:
            raise ValueError(
                f"Not enough free space: need {needed_blocks} blocks, "
                f"have {self.free_space.block_count}"
            )

        # Ensure directory has room for a new file entry.
        # (volume + files + new file + free? + end)
        max_entries = (self.max_directory_block + 1) * DIRECTORY_ENTRIES_PER_BLOCK
        future_count = 1 + (len(self._files) + 1) + (1 if self.free_space.block_count - needed_blocks > 0 else 0) + 1
        if future_count > max_entries:
            raise ValueError("Directory is full")

        start_block = self.free_space.start_block
        # Write data blocks
        remaining = data
        for i in range(needed_blocks):
            chunk = remaining[i * SECTOR_SIZE:(i + 1) * SECTOR_SIZE]
            if len(chunk) < SECTOR_SIZE:
                chunk = chunk + bytes(SECTOR_SIZE - len(chunk))
            self.write_block(start_block + i, chunk)

        last_block_bytes = (len(data) % SECTOR_SIZE) if len(data) > 0 else 0
        if len(data) > 0 and last_block_bytes == 0:
            last_block_bytes = SECTOR_SIZE

        entry = FCSDirectoryEntry(
            attribute=ATTR_PROTECTED_FILE if protected else ATTR_FILE,
            name=spec.name,
            file_type=spec.type,
            version=version,
            start_block=start_block if needed_blocks > 0 else 0,
            block_count=needed_blocks,
            last_block_bytes=last_block_bytes,
            load_address=load_address & 0xFFFF,
            start_address=start_address & 0xFFFF,
            spare=0,
        )

        self._files.append(entry)

        new_free_count = self.free_space.block_count - needed_blocks
        new_free_start = self.free_space.start_block + needed_blocks
        self.free_space = FCSFreeSpace(start_block=new_free_start, block_count=new_free_count) if new_free_count > 0 else None

        self._write_directory()
        return entry

    def _read_directory(self) -> None:
        first_block = self.read_block(0)

        self.max_directory_block = first_block[1]

        if self.max_directory_block >= len(self.image.sectors):
            raise ValueError(
                "Directory maximum block number is outside the disk image"
            )

        volume_entry = first_block[
            DIRECTORY_HEADER_SIZE:
            DIRECTORY_HEADER_SIZE + DIRECTORY_ENTRY_SIZE
        ]

        if volume_entry[0] != ATTR_VOLUME:
            raise ValueError(
                f"Expected volume entry attribute 0x{ATTR_VOLUME:02X}, "
                f"found 0x{volume_entry[0]:02X}"
            )

        self._volume_entry_raw = bytes(volume_entry)
        self.volume_label = _text(volume_entry[1:11], "volume label")

        for block_number in range(self.max_directory_block + 1):
            block = self.read_block(block_number)

            # Compatibility handling for an allocated but unwritten
            # directory block. This is accepted only after the
            # free-space entry has been encountered.
            if block == bytes([0xE5]) * SECTOR_SIZE:
                if self.free_space is None:
                    raise ValueError(
                        f"Directory block {block_number} is erased, "
                        "but no free-space entry has been encountered"
                    )

                self.warnings.append(
                    f"Directory block {block_number} is erased "
                    "after the free-space entry"
                )
                break

            if block[0] != block_number:
                raise ValueError(
                    f"Directory block {block_number} identifies itself "
                    f"as block {block[0]}"
                )

            first_entry = 1 if block_number == 0 else 0

            for entry_number in range(
                first_entry,
                DIRECTORY_ENTRIES_PER_BLOCK,
            ):
                offset = (
                    DIRECTORY_HEADER_SIZE
                    + entry_number * DIRECTORY_ENTRY_SIZE
                )

                raw_entry = block[
                    offset:offset + DIRECTORY_ENTRY_SIZE
                ]

                if len(raw_entry) != DIRECTORY_ENTRY_SIZE:
                    raise ValueError(
                        f"Directory block {block_number} has a "
                        f"truncated entry {entry_number}"
                    )

                attribute = raw_entry[0]

                if attribute == ATTR_END:
                    return

                entry = FCSDirectoryEntry.decode(raw_entry)

                if attribute == ATTR_FREE:
                    if self.free_space is not None:
                        raise ValueError(
                            "Multiple free-space entries found"
                        )

                    self.free_space = FCSFreeSpace(
                        start_block=entry.start_block,
                        block_count=entry.block_count,
                    )

                elif attribute in (
                    ATTR_FILE,
                    ATTR_PROTECTED_FILE,
                ):
                    self._files.append(entry)

                else:
                    raise ValueError(
                        f"Unknown directory attribute 0x{attribute:02X} "
                        f"in block {block_number}, entry {entry_number}"
                    )

