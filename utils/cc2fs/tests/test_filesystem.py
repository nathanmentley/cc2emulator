import unittest
from pathlib import Path

from filesystem import FCSFilesystem, FileSpec
from sectors import SectorImage


PROJECT_ROOT = Path(__file__).resolve().parents[3]
DISK_DIR = PROJECT_ROOT / "data" / "disks"


def make_entry(
    attribute,
    name="",
    file_type="",
    version=1,
    start_block=0,
    block_count=0,
    last_block_bytes=0,
):
    """Build a synthetic 21-byte FCS directory entry."""
    entry = bytearray(21)

    entry[0] = attribute
    entry[1:7] = name.encode("ascii").ljust(6, b" ")
    entry[7:10] = file_type.encode("ascii").ljust(3, b" ")
    entry[10] = version
    entry[11:13] = start_block.to_bytes(2, "little")
    entry[13:15] = block_count.to_bytes(2, "little")
    entry[15] = last_block_bytes

    return bytes(entry)


def make_filesystem(files, free_start=2, free_count=398):
    """Build a small synthetic FCS filesystem in memory."""
    sectors = {
        number: bytes(128)
        for number in range(400)
    }

    directory = bytearray(128)

    directory[0] = 0
    directory[1] = 0

    volume = make_entry(
        attribute=0x41,
        name="TESTDISK",
    )
    directory[2:23] = volume

    entries = list(files)

    entries.append(
        make_entry(
            attribute=0x01,
            start_block=free_start,
            block_count=free_count,
        )
    )

    for index, entry in enumerate(entries):
        offset = 23 + index * 21
        directory[offset:offset + 21] = entry

    # End-of-directory marker.
    end_offset = 23 + len(entries) * 21
    directory[end_offset] = 0x00

    sectors[0] = bytes(directory)

    return FCSFilesystem(SectorImage(sectors=sectors))


class FileSpecTests(unittest.TestCase):

    def test_parse_default_type(self):
        spec = FileSpec.parse("ALIEN")

        self.assertEqual(spec.name, "ALIEN")
        self.assertEqual(spec.type, "PRG")
        self.assertIsNone(spec.version)

    def test_parse_explicit_type(self):
        spec = FileSpec.parse("ALIEN.BAS")

        self.assertEqual(spec.name, "ALIEN")
        self.assertEqual(spec.type, "BAS")

    def test_parse_version(self):
        spec = FileSpec.parse("ALIEN.PRG;0A")

        self.assertEqual(spec.version, 10)
        self.assertEqual(str(spec), "ALIEN.PRG;0A")

    def test_parse_is_case_insensitive(self):
        spec = FileSpec.parse("alien.bas")

        self.assertEqual(spec.name, "ALIEN")
        self.assertEqual(spec.type, "BAS")

    def test_reject_invalid_name(self):
        with self.assertRaises(ValueError):
            FileSpec.parse("TOOLONGNAME.PRG")

    def test_reject_invalid_version(self):
        with self.assertRaises(ValueError):
            FileSpec.parse("ALIEN.PRG;XYZ")


class FilesystemTests(unittest.TestCase):

    def test_read_file(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            )
        ])

        filesystem.image.sectors[1] = (
            b"HELLO" + bytes(123)
        )

        entry = filesystem.find_file("TEST.PRG")
        data = filesystem.read_file(entry)

        self.assertEqual(data, b"HELLO")
        self.assertEqual(len(data), 5)

    def test_find_file_by_type(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="BAS",
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            )
        ])

        entry = filesystem.find_file("TEST.BAS")

        self.assertEqual(entry.file_type, "BAS")

    def test_find_file_by_version(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                version=1,
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            ),
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                version=2,
                start_block=2,
                block_count=1,
                last_block_bytes=5,
            ),
        ])

        entry = filesystem.find_file("TEST.PRG;02")

        self.assertEqual(entry.version, 2)

    def test_ambiguous_versions_are_rejected(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                version=1,
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            ),
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                version=2,
                start_block=2,
                block_count=1,
                last_block_bytes=5,
            ),
        ])

        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            filesystem.find_file("TEST.PRG")

    def test_file_not_found(self):
        filesystem = make_filesystem([])

        with self.assertRaisesRegex(ValueError, "File not found"):
            filesystem.find_file("NOFILE.PRG")

    def test_verify_valid_allocation(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            )
        ])

        self.assertEqual(filesystem.verify(), [])

    def test_verify_directory_overlap(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                start_block=0,
                block_count=1,
                last_block_bytes=5,
            )
        ])

        errors = filesystem.verify()

        self.assertTrue(
            any("directory blocks" in error for error in errors)
        )

    def test_verify_file_overlap(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="FIRST",
                file_type="PRG",
                start_block=1,
                block_count=2,
                last_block_bytes=128,
            ),
            make_entry(
                attribute=0x02,
                name="SECOND",
                file_type="PRG",
                start_block=2,
                block_count=1,
                last_block_bytes=5,
            ),
        ])

        errors = filesystem.verify()

        self.assertTrue(
            any("overlaps" in error for error in errors)
        )

    def test_verify_free_space_overlap(self):
        filesystem = make_filesystem([
            make_entry(
                attribute=0x02,
                name="TEST",
                file_type="PRG",
                start_block=1,
                block_count=1,
                last_block_bytes=5,
            )
        ], free_start=1, free_count=399)

        errors = filesystem.verify()

        self.assertTrue(
            any("Free space overlaps" in error for error in errors)
        )


class RealDiskTests(unittest.TestCase):

    def load_disk(self, filename):
        from ccvf import CCVFImage

        raw = CCVFImage.load(DISK_DIR / filename)
        return FCSFilesystem(SectorImage.from_ccvf(raw))

    def test_action_collection(self):
        filesystem = self.load_disk("action_collection.ccvf")

        self.assertEqual(filesystem.volume_label, "ACTION")
        self.assertEqual(len(filesystem.list_files()), 10)

        self.assertTrue(
            any("Directory block 2 is erased" in warning
                for warning in filesystem.warnings)
        )

        self.assertEqual(filesystem.verify(), [])

    def test_life(self):
        filesystem = self.load_disk("life.ccvf")

        self.assertEqual(filesystem.volume_label, "LIFE")
        self.assertEqual(len(filesystem.list_files()), 18)
        self.assertEqual(filesystem.warnings, [])
        self.assertEqual(filesystem.verify(), [])

    def test_all_action_collection_files_extract(self):
        filesystem = self.load_disk("action_collection.ccvf")

        for entry in filesystem.list_files():
            with self.subTest(file=entry.spec):
                data = filesystem.read_file(entry)

                self.assertEqual(
                    len(data),
                    entry.size_bytes,
                )

    def test_all_life_files_extract(self):
        filesystem = self.load_disk("life.ccvf")

        for entry in filesystem.list_files():
            with self.subTest(file=entry.spec):
                data = filesystem.read_file(entry)

                self.assertEqual(
                    len(data),
                    entry.size_bytes,
                )

    def test_alien_extraction(self):
        filesystem = self.load_disk("action_collection.ccvf")

        entry = filesystem.find_file("ALIEN.PRG")
        data = filesystem.read_file(entry)

        self.assertEqual(len(data), 4338)


if __name__ == "__main__":
    unittest.main()
