#!/usr/bin/env python3
"""Command-line tools for Compucolor II disk images."""

import argparse
import sys
from pathlib import Path

from ccvf import CCVFImage
from filesystem import FCSFilesystem
from sectors import SectorImage
from textcodec import decode_text, encode_text


def load_filesystem(path: str) -> FCSFilesystem:
    """Load and decode a CCVF image."""
    raw_image = CCVFImage.load(path)
    sector_image = SectorImage.from_ccvf(raw_image)
    return FCSFilesystem(sector_image)


def command_ls(path: str) -> int:
    try:
        filesystem = load_filesystem(path)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    print(f"Volume: {filesystem.volume_label}")
    print(
        f"Directory blocks: "
        f"{filesystem.max_directory_block + 1}"
    )
    print()

    files = filesystem.list_files()

    if not files:
        print("No files.")
    else:
        print(
            f"{'Name':<16} "
            f"{'Blocks':>6} "
            f"{'Bytes':>8}  "
            f"Attributes"
        )

        for entry in files:
            attributes = (
                "protected" if entry.protected else ""
            )

            print(
                f"{entry.spec:<16} "
                f"{entry.block_count:>6} "
                f"{entry.size_bytes:>8}  "
                f"{attributes}"
            )

    if filesystem.free_space is not None:
        free = filesystem.free_space

        print()
        print(
            f"Free space: {free.block_count} blocks "
            f"starting at block {free.start_block}"
        )

    for warning in filesystem.warnings:
        print(f"Warning: {warning}", file=sys.stderr)

    return 0


def command_extract(
    image_path: str,
    file_spec: str,
    output_path: str | None,
) -> int:
    try:
        filesystem = load_filesystem(image_path)
        entry = filesystem.find_file(file_spec)
        data = filesystem.read_file(entry)

        destination = Path(
            output_path or f"{entry.name}.{entry.file_type}"
        )

        destination.write_bytes(data)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    print(f"Extracted {entry.spec}")
    print(f"  Size: {len(data)} bytes")
    print(f"  Output: {destination}")

    return 0


def command_delete(image_path: str, file_spec: str) -> int:
    try:
        filesystem = load_filesystem(image_path)
        entry = filesystem.delete_file(file_spec)
        filesystem.image.save_ccvf(image_path)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    print(f"Deleted {entry.spec} from {image_path}")
    return 0


def command_put(image_path: str, source_path: str, name: str | None) -> int:
    try:
        data = Path(source_path).read_bytes()
        target_name = name or Path(source_path).name
        filesystem = load_filesystem(image_path)
        entry = filesystem.put_file(target_name, data)
        filesystem.image.save_ccvf(image_path)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    print(f"Wrote {entry.spec} ({len(data)} bytes) to {image_path}")
    return 0


def command_verify(path: str) -> int:
    try:
        filesystem = load_filesystem(path)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    errors = filesystem.verify()

    print(f"Volume: {filesystem.volume_label}")
    print(f"Files: {len(filesystem.list_files())}")
    print()

    for warning in filesystem.warnings:
        print(f"WARNING: {warning}")

    if errors:
        for error in errors:
            print(f"ERROR: {error}")

        print()
        print(f"Verification failed: {len(errors)} error(s)")
        return 1

    print("Verification passed.")
    return 0


def command_info(path: str) -> int:
    try:
        raw_image = CCVFImage.load(path)
        sector_image = SectorImage.from_ccvf(raw_image)
        filesystem = FCSFilesystem(sector_image)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    files = filesystem.list_files()
    allocated_blocks = sum(entry.block_count for entry in files)
    protected_files = sum(entry.protected for entry in files)

    print(f"Image: {path}")
    print(f"Volume: {filesystem.volume_label}")
    print()
    print(f"Physical tracks: {len(raw_image.tracks)}")
    print(f"Logical sectors: {len(sector_image.sectors)}")
    print(f"Directory blocks: {filesystem.max_directory_block + 1}")
    print()
    print(f"Files: {len(files)}")
    print(f"Protected files: {protected_files}")
    print(f"File-allocated blocks: {allocated_blocks}")

    if filesystem.free_space is not None:
        free = filesystem.free_space
        print(f"Free blocks: {free.block_count}")
        print(f"Free space starts at: {free.start_block}")
    else:
        print("Free space: not recorded")

    for warning in filesystem.warnings:
        print(f"WARNING: {warning}")

    return 0


def _file_key(entry):
    """Return the identity of a directory entry."""
    return (
        entry.name,
        entry.file_type,
        entry.version,
    )


def command_compare(path_a: str, path_b: str) -> int:
    """Compare two CCVF images at track, sector, and file levels."""
    try:
        raw_a = CCVFImage.load(path_a)
        raw_b = CCVFImage.load(path_b)

        sector_a = SectorImage.from_ccvf(raw_a)
        sector_b = SectorImage.from_ccvf(raw_b)

        fs_a = FCSFilesystem(sector_a)
        fs_b = FCSFilesystem(sector_b)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    differences = 0

    print(f"Comparing {path_a}")
    print(f"       to {path_b}")
    print()

    # Raw track comparison.
    tracks_a = set(raw_a.tracks)
    tracks_b = set(raw_b.tracks)

    for track in sorted(tracks_a | tracks_b):
        if track not in tracks_a:
            print(f"Track {track}: missing from first image")
            differences += 1
            continue

        if track not in tracks_b:
            print(f"Track {track}: missing from second image")
            differences += 1
            continue

        data_a = raw_a.get_track(track)
        data_b = raw_b.get_track(track)

        if data_a != data_b:
            differing_bytes = sum(
                a != b for a, b in zip(data_a, data_b)
            )
            print(
                f"Track {track}: {differing_bytes} "
                f"different bytes"
            )
            differences += 1

    # Logical sector comparison.
    differing_sectors = []

    for number in sorted(
        set(sector_a.sectors) | set(sector_b.sectors)
    ):
        data_a = sector_a.sectors.get(number)
        data_b = sector_b.sectors.get(number)

        if data_a != data_b:
            differing_sectors.append(number)

    print()
    print(f"Different sectors: {len(differing_sectors)}")

    for number in differing_sectors:
        print(f"  Sector {number}")

    differences += len(differing_sectors)

    # Filesystem comparison.
    files_a = {
        _file_key(entry): entry
        for entry in fs_a.list_files()
    }
    files_b = {
        _file_key(entry): entry
        for entry in fs_b.list_files()
    }

    keys_a = set(files_a)
    keys_b = set(files_b)

    only_a = sorted(keys_a - keys_b)
    only_b = sorted(keys_b - keys_a)
    common = sorted(keys_a & keys_b)

    print()
    print("File differences:")

    for key in only_a:
        entry = files_a[key]
        print(f"  Only in first image: {entry.spec}")
        differences += 1

    for key in only_b:
        entry = files_b[key]
        print(f"  Only in second image: {entry.spec}")
        differences += 1

    for key in common:
        entry_a = files_a[key]
        entry_b = files_b[key]

        data_a = fs_a.read_file(entry_a)
        data_b = fs_b.read_file(entry_b)

        if data_a != data_b:
            print(f"  Contents differ: {entry_a.spec}")
            differences += 1
        elif entry_a != entry_b:
            print(f"  Metadata differs: {entry_a.spec}")
            differences += 1

    if fs_a.volume_label != fs_b.volume_label:
        print()
        print(
            f"Volume labels differ: "
            f"{fs_a.volume_label!r} vs {fs_b.volume_label!r}"
        )
        differences += 1

    print()

    if differences:
        print(f"Comparison found {differences} difference(s).")
        return 1

    print("Images are identical.")
    return 0


def _read_bytes(path: str) -> bytes:
    """Read bytes from a file or stdin."""
    if path == "-":
        return sys.stdin.buffer.read()

    return Path(path).read_bytes()


def _write_bytes(path: str, data: bytes) -> None:
    """Write bytes to a file or stdout."""
    if path == "-":
        sys.stdout.buffer.write(data)
        return

    Path(path).write_bytes(data)


def command_cat(image_path: str, file_spec: str) -> int:
    """Write a disk file's raw contents to stdout."""
    try:
        filesystem = load_filesystem(image_path)
        entry = filesystem.find_file(file_spec)
        data = filesystem.read_file(entry)

        sys.stdout.buffer.write(data)

    except (OSError, ValueError, KeyError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    return 0


def command_decode(input_path: str, output_path: str) -> int:
    """Decode Compucolor text into UTF-8."""
    try:
        data = _read_bytes(input_path)
        text = decode_text(data)
        output = text.encode("utf-8")

        _write_bytes(output_path, output)

    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    return 0


def command_encode(input_path: str, output_path: str) -> int:
    """Encode UTF-8 text into Compucolor text."""
    try:
        data = _read_bytes(input_path)
        text = data.decode("utf-8")
        output = encode_text(text)

        _write_bytes(output_path, output)

    except (OSError, UnicodeDecodeError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    return 0



def main() -> int:
    parser = argparse.ArgumentParser(
        description="Inspect Compucolor II CCVF disk images"
    )

    subparsers = parser.add_subparsers(
        dest="command",
        required=True,
    )

    ls_parser = subparsers.add_parser(
        "ls",
        help="list files in an FCS disk image",
    )
    ls_parser.add_argument("image", help="CCVF image path")

    extract_parser = subparsers.add_parser(
        "extract",
        help="extract a file from an FCS disk image",
    )
    extract_parser.add_argument("image", help="CCVF image path")
    extract_parser.add_argument("file", help="FCS file specification")
    extract_parser.add_argument(
        "output",
        nargs="?",
        help="output filename (defaults to NAME.TYPE)",
    )

    delete_parser = subparsers.add_parser(
        "delete",
        help="delete a file from an FCS disk image (in place)",
    )
    delete_parser.add_argument("image", help="CCVF image path")
    delete_parser.add_argument("file", help="FCS file specification")

    put_parser = subparsers.add_parser(
        "put",
        help="copy a host file into an FCS disk image (in place)",
    )
    put_parser.add_argument("image", help="CCVF image path")
    put_parser.add_argument("source", help="local file to write")
    put_parser.add_argument(
        "name",
        nargs="?",
        help="FCS file name (defaults to source filename, e.g. NAME.TYP)",
    )

    verify_parser = subparsers.add_parser(
        "verify",
        help="check FCS filesystem allocation consistency",
    )
    verify_parser.add_argument("image", help="CCVF image path")

    info_parser = subparsers.add_parser(
        "info",
        help="show disk image information",
    )
    info_parser.add_argument("image", help="CCVF image path")

    compare_parser = subparsers.add_parser(
        "compare",
        help="compare two CCVF disk images",
    )
    compare_parser.add_argument("image_a", help="first CCVF image")
    compare_parser.add_argument("image_b", help="second CCVF image")

    cat_parser = subparsers.add_parser(
        "cat",
        help="write a file's raw contents to stdout",
    )
    cat_parser.add_argument("image", help="CCVF image path")
    cat_parser.add_argument("file", help="FCS file specification")

    decode_parser = subparsers.add_parser(
        "decode",
        help="decode Compucolor text into UTF-8",
    )
    decode_parser.add_argument(
        "input",
        nargs="?",
        default="-",
        help="input file (defaults to stdin)",
    )
    decode_parser.add_argument(
        "output",
        nargs="?",
        default="-",
        help="output file (defaults to stdout)",
    )

    encode_parser = subparsers.add_parser(
        "encode",
        help="encode UTF-8 text into Compucolor text",
    )
    encode_parser.add_argument(
        "input",
        nargs="?",
        default="-",
        help="input file (defaults to stdin)",
    )
    encode_parser.add_argument(
        "output",
        nargs="?",
        default="-",
        help="output file (defaults to stdout)",
    )

    args = parser.parse_args()

    if args.command == "ls":
        return command_ls(args.image)

    if args.command == "extract":
        return command_extract(
            args.image,
            args.file,
            args.output,
        )

    if args.command == "delete":
        return command_delete(args.image, args.file)

    if args.command == "put":
        return command_put(args.image, args.source, args.name)

    if args.command == "verify":
        return command_verify(args.image)

    if args.command == "info":
        return command_info(args.image)

    if args.command == "compare":
        return command_compare(args.image_a, args.image_b)

    if args.command == "cat":
        return command_cat(args.image, args.file)

    if args.command == "decode":
        return command_decode(args.input, args.output)

    if args.command == "encode":
        return command_encode(args.input, args.output)

    return 2


if __name__ == "__main__":
    raise SystemExit(main())
