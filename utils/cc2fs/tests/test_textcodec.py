import unittest

from textcodec import decode_text, encode_text


class TextCodecTests(unittest.TestCase):
    def test_decode_ascii(self):
        self.assertEqual(
            decode_text(b"PRINT \"HELLO\""),
            'PRINT "HELLO"',
        )

    def test_decode_carriage_returns(self):
        self.assertEqual(
            decode_text(b"FIRST\rSECOND\r"),
            "FIRST\nSECOND\n",
        )

    def test_decode_crlf(self):
        self.assertEqual(
            decode_text(b"FIRST\r\nSECOND\r\n"),
            "FIRST\nSECOND\n",
        )

    def test_decode_unsupported_byte(self):
        self.assertEqual(
            decode_text(b"HELLO\xffWORLD"),
            "HELLO\ufffdWORLD",
        )

    def test_encode_ascii(self):
        self.assertEqual(
            encode_text('PRINT "HELLO"'),
            b'PRINT "HELLO"',
        )

    def test_encode_newlines(self):
        self.assertEqual(
            encode_text("FIRST\nSECOND\n"),
            b"FIRST\rSECOND\r",
        )

    def test_encode_mixed_newlines(self):
        self.assertEqual(
            encode_text("ONE\r\nTWO\rTHREE\n"),
            b"ONE\rTWO\rTHREE\r",
        )

    def test_encode_unsupported_character(self):
        self.assertEqual(
            encode_text("HELLO é WORLD"),
            b"HELLO ? WORLD",
        )


if __name__ == "__main__":
    unittest.main()