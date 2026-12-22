
#!/usr/bin/env python3
"""
Compucolor II File Control System (FCS).

Reads FCS directory information from a decoded SectorImage.
This implementation is read-only.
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


class FCSFilesystem:
    """Read-only view of an FCS filesystem on a SectorImage."""

    def __init__(self, image: SectorImage):
        self.image = image
        self.volume_label = ""
        self.max_directory_block = 0
        self.free_space: FCSFreeSpace | None = None
        self.warnings: list[str] = []
        self._files: list[FCSDirectoryEntry] = []

        self._read_directory()

    def read_block(self, number: int) -> bytes:
        """Read one 128-byte FCS block."""
        return self.image.read_sector(number)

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

