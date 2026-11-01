#!/usr/bin/env python3
"""Pack PNG icons into a macOS .icns file (P3, docs/MACOS.md).

    tools/packaging/macos/make_icns.py out.icns logo-128.png logo-256.png logo-512.png logo-1024.png

Each PNG must be square, 16 to 1024 pixels, one of the sizes macOS knows.
An .icns file is a list of (type, length, data) records after an 'icns'
header; since macOS 10.7 each record may hold a whole PNG. Works anywhere
(no iconutil or sips needed), so the icon is made the same on every host.
"""
import struct
import sys

# Pixel size -> the record type macOS reads it from.
TYPES = {16: b"icp4", 32: b"icp5", 64: b"icp6", 128: b"ic07", 256: b"ic08", 512: b"ic09", 1024: b"ic10"}


def png_size(data, name):
    if data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        sys.exit(f"make_icns: {name} is not a PNG")
    w, h = struct.unpack(">II", data[16:24])
    if w != h or w not in TYPES:
        sys.exit(f"make_icns: {name} is {w}x{h}; it must be square and one of {sorted(TYPES)}")
    return w


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    records = {}
    for name in sys.argv[2:]:
        with open(name, "rb") as f:
            data = f.read()
        records[png_size(data, name)] = data
    body = b"".join(TYPES[s] + struct.pack(">I", 8 + len(d)) + d for s, d in sorted(records.items()))
    with open(sys.argv[1], "wb") as f:
        f.write(b"icns" + struct.pack(">I", 8 + len(body)) + body)


if __name__ == "__main__":
    main()
