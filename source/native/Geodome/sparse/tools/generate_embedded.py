#!/usr/bin/env python3
"""Generate the portable C11 canonical image initializer."""

from pathlib import Path
from hashlib import sha256
import sys

EXPECTED_SIZE = 648010
EXPECTED_SHA = (
    "9d8a9cc9207acc4bcdad2b9419ff901d4"
    "e29bddb7a36f0b2878937b9bb8dc74b"
)

def generate(source, destination):
    data = source.read_bytes()

    if len(data) != EXPECTED_SIZE:
        raise ValueError("Unexpected canonical image size")

    if sha256(data).hexdigest() != EXPECTED_SHA:
        raise ValueError("Unexpected canonical image identity")

    with destination.open("w", encoding="ascii", newline="\n") as out:
        out.write("/* Generated canonical Geodome image v1. */\n")

        for offset in range(0, len(data), 16):
            chunk = data[offset:offset+16]
            out.write(
                "    " +
                ",".join("0x%02x" % b for b in chunk) +
                ",\n"
            )

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: generate_embedded.py IMAGE OUTPUT")

    generate(Path(sys.argv[1]), Path(sys.argv[2]))
