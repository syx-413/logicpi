#!/usr/bin/env python3
"""Convert a Gowin text .fs bitstream to packed bytes and compare a readback."""

from __future__ import annotations

import argparse
from pathlib import Path


def load_fs(path: Path) -> tuple[bytes, int]:
    bits: list[str] = []
    for line_no, raw in enumerate(path.read_text(encoding="ascii").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("//"):
            continue
        if any(ch not in "01" for ch in line):
            raise ValueError(f"{path}:{line_no}: expected only 0/1 bits")
        bits.append(line)

    bitstream = "".join(bits)
    if len(bitstream) % 8:
        raise ValueError(f"{path}: bit count {len(bitstream)} is not byte-aligned")
    return int(bitstream, 2).to_bytes(len(bitstream) // 8, "big"), len(bitstream)


def hexdump(data: bytes, start: int, length: int = 64) -> None:
    end = min(start + length, len(data))
    for offset in range(start, end, 16):
        chunk = data[offset:min(offset + 16, end)]
        print(f"{offset:08x}: {chunk.hex(' ')}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bitstream", type=Path, help="Gowin text .fs file")
    parser.add_argument("-o", "--output", type=Path, help="write packed bytes here")
    parser.add_argument("-c", "--compare", type=Path, help="Flash readback file")
    parser.add_argument(
        "-n", "--limit", type=int, default=0,
        help="compare only this many bytes (default: whole bitstream)",
    )
    args = parser.parse_args()

    expected, bit_count = load_fs(args.bitstream)
    if not expected or not 0 <= args.limit <= len(expected):
        parser.error("empty bitstream or invalid comparison length")
    print(f"bitstream: {args.bitstream}")
    print(f"bits: {bit_count}, bytes: {len(expected)}")
    print("first 64 bytes:")
    hexdump(expected, 0)

    if args.output:
        args.output.write_bytes(expected)
        print(f"wrote: {args.output} ({len(expected)} bytes)")

    if args.compare:
        actual = args.compare.read_bytes()
        count = args.limit or len(expected)
        if len(actual) < count:
            print(f"compare: SHORT READ ({len(actual)} of {count} bytes)")
            return 1
        mismatch = next((i for i in range(count) if expected[i] != actual[i]), None)
        print(f"readback: {args.compare} ({len(actual)} bytes), compared: {count}")
        if mismatch is None:
            print("compare: MATCH in compared range")
        else:
            context = max(0, mismatch - 8)
            print(
                f"compare: MISMATCH at 0x{mismatch:08x} "
                f"expected 0x{expected[mismatch]:02x}, got 0x{actual[mismatch]:02x}"
            )
            print("expected context:")
            hexdump(expected, context, 32)
            print("actual context:")
            hexdump(actual, context, 32)
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
