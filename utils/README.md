# CCVF Utilities

Utilities for converting between Compucolor II disk images (`.ccvf`) and Greaseweazle flux captures (`.scp`).

These scripts make it possible to move disk data between the Compucolor II's virtual disk image format and raw floppy flux captures, allowing disk images to be written to and read back from physical media using a Greaseweazle.

## Scripts

### `ccvf_to_scp.py`

Converts Compucolor II CCVF disk images into an SCP flux image.

The script takes the data from the CCVF tracks and generates the corresponding floppy flux transitions, producing an SCP file that can be used by Greaseweazle to write the disk to physical media.

### `scp_to_ccvf.py`

Converts a Greaseweazle SCP flux capture into two Compucolor II CCVF disk images, one for each disk side.

The script reads the flux data from the SCP file and reconstructs the original bitstream. It accounts for rotational alignment, sampling phase, and signal polarity when decoding tracks.

It supports comparing decoded data against existing CCVF images, which helps verify how accurately a physical disk was read. It can also reconstruct tracks using multiple revolutions and majority voting through the `--consensus` option.

This is useful both for recovering data from physical disks and for verifying that a disk written by Greaseweazle contains the expected data.

## Dependencies

`scp_to_ccvf.py` requires Python 3 and NumPy.

