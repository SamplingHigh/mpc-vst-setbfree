# SPDX-License-Identifier: GPL-2.0-or-later
"""One reusable vertical strip for the Force's read-only TONEWHEEL display."""
import struct
import zlib
from pathlib import Path

w, h, frames = 8, 144, 81

def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

rows = bytearray()
for frame in range(frames):
    point = 136 - frame * 1.6
    for y in range(h):
        rows.append(0)
        for x in range(w):
            ink = (22, 18, 14)
            if y == 72:
                ink = (74, 62, 49)
            if min(point,72) < y < max(point,72):
                ink = (70, 42, 25) if x else (53, 35, 23)
            if abs(y-point) <= 3.2:
                ink = (255, 164, 94) if abs(y-point) > 2 else (255, 211, 157)
            rows.extend(ink)

png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h*frames, 8, 2, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
(Path(__file__).resolve().parents[1] / "images/tonewheel-scope.png").write_bytes(png)
