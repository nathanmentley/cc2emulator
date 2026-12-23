# CC2 Utilities

Python utilities for working with Compucolor II disk images.

## `ccvf/` - CCVF <-> SCP flux conversion (Greaseweazle)

Utilities for converting between Compucolor II disk images (`.ccvf`) and Greaseweazle flux captures (`.scp`).

These scripts make it possible to move disk data between the Compucolor II's virtual disk image format and raw floppy flux captures, allowing disk images to be written to and read back from physical media using a Greaseweazle.

### Scripts

- `ccvf_to_scp.py` - converts a `.ccvf` disk image into an `.scp` flux image.
- `scp_to_ccvf.py` - converts an `.scp` flux capture into `.ccvf` disk image(s). Supports `--consensus` for multi-revolution reconstruction and can compare against existing CCVF images.
- `write_scp_to_floppy.py` - thin wrapper around `gw write` to write an `.scp` image to a physical floppy.
- `read_scp_from_floppy.py` - thin wrapper around `gw read` to read a physical floppy into an `.scp` image.

### Greaseweazle examples

Write an SCP to drive A:

```sh
python3 utils/ccvf/write_scp_to_floppy.py disk.scp --drive A --tracks c=0-40:h=0
```

Read a floppy to SCP (multiple revolutions recommended):

```sh
python3 utils/ccvf/read_scp_from_floppy.py disk.scp --drive A --tracks c=0-40:h=0 --revs 3 --overwrite
```

Use `--device /dev/ttyACM0` (or `COM5` on Windows) if Greaseweazle is not auto-detected. Any extra `gw` options can be passed after `--`.

### Dependencies

```sh
python3 -m pip install -r utils/ccvf/requirements.txt
```

(`scp_to_ccvf.py` requires NumPy; the Greaseweazle wrapper scripts use only the Python stdlib but require the Greaseweazle `gw` CLI.)

## `cc2fs/` - CCVF filesystem tools

Tools for inspecting/extracting/verifying Compucolor FCS filesystem contents inside `.ccvf` images.

### Scripts

- `cli.py` - CLI for listing/extracting/verifying/modifying files.
- `filesystem.py`, `ccvf.py`, `sectors.py`, `textcodec.py` - supporting modules.

### Usage

```sh
python3 utils/cc2fs/cli.py ls path/to/disk.ccvf
python3 utils/cc2fs/cli.py extract path/to/disk.ccvf FILE.EXT
python3 utils/cc2fs/cli.py put path/to/disk.ccvf ./local.bin NAME.TYP
python3 utils/cc2fs/cli.py delete path/to/disk.ccvf FILE.EXT
python3 utils/cc2fs/cli.py verify path/to/disk.ccvf
```

`put` and `delete` modify the `.ccvf` image in place. Write support is intentionally minimal: it assumes the common contiguous-free-space FCS layout and will refuse deletes that would create unsupported fragmented free space.

### Dependencies

No external Python dependencies required (stdlib only). See `utils/cc2fs/requirements.txt`.
