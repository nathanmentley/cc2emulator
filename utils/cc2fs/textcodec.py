#!/usr/bin/env python3
"""Convert between Compucolor II text and UTF-8."""

from __future__ import annotations


def decode_text(data: bytes) -> str:
    """Decode Compucolor text into Unicode.

    Compucolor text uses ASCII character values and CR line endings.
    Invalid non-ASCII bytes are replaced with U+FFFD.
    """
    data = data.replace(b"\r\n", b"\n")
    data = data.replace(b"\r", b"\n")

    return data.decode("ascii", errors="replace")


def encode_text(text: str) -> bytes:
    """Encode Unicode text into Compucolor-compatible bytes.

    All newline conventions are normalized to CR.
    Characters outside ASCII are replaced with '?'.
    """
    text = text.replace("\r\n", "\n")
    text = text.replace("\r", "\n")
    text = text.replace("\n", "\r")

    return text.encode("ascii", errors="replace")
