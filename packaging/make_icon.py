#!/usr/bin/env python3
"""Generate packaging/CSDStudio.icns without external image libraries."""
import math
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

SIZE = 1024
OUT_DIR = Path(__file__).resolve().parent
PNG_PATH = OUT_DIR / "icon_1024.png"
ICNS_PATH = OUT_DIR / "CSDStudio.icns"

FONT = {
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
}


def rounded_box_sdf(px, py, cx, cy, half_w, half_h, radius):
    qx = abs(px - cx) - (half_w - radius)
    qy = abs(py - cy) - (half_h - radius)
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    inside = min(max(qx, qy), 0.0)
    return outside + inside - radius


def write_png(path, width, height, rgba):
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)  # filter: none
        raw.extend(rgba[y * stride:(y + 1) * stride])

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
           + chunk(b"IEND", b""))
    path.write_bytes(png)


def main():
    pixels = bytearray(SIZE * SIZE * 4)
    cx = cy = SIZE / 2.0
    half = SIZE / 2.0 - 8.0
    radius = SIZE * 0.225

    # Background: vertical gradient + soft top highlight.
    for y in range(SIZE):
        t = y / (SIZE - 1)
        base = (
            int(22 + (11 - 22) * t),
            int(36 + (18 - 36) * t),
            int(58 + (32 - 58) * t),
        )
        for x in range(SIZE):
            i = (y * SIZE + x) * 4
            sdf = rounded_box_sdf(x + 0.5, y + 0.5, cx, cy, half, half, radius)
            alpha = max(0.0, min(1.0, 0.5 - sdf))
            if alpha <= 0.0:
                continue
            glow = max(0.0, 1.0 - y / (SIZE * 0.45)) * 10.0
            pixels[i:i + 4] = bytes((
                min(255, base[0] + int(glow)),
                min(255, base[1] + int(glow)),
                min(255, base[2] + int(glow * 1.4)),
                int(255 * alpha),
            ))

    # "CSD" in a 5x7 bitmap font, centred.
    scale = 52
    gap = scale
    text_w = len(FONT) * 5 * scale + (len(FONT) - 1) * gap
    text_h = 7 * scale
    x0 = (SIZE - text_w) // 2
    y0 = (SIZE - text_h) // 2 - 10
    for glyph_index, ch in enumerate("CSD"):
        glyph = FONT[ch]
        gx = x0 + glyph_index * (5 * scale + gap)
        for row, bits in enumerate(glyph):
            for col, bit in enumerate(bits):
                if bit != "1":
                    continue
                for yy in range(y0 + row * scale, y0 + (row + 1) * scale):
                    base_i = (yy * SIZE + gx + col * scale) * 4
                    for xx in range(scale):
                        i = base_i + xx * 4
                        pixels[i:i + 4] = bytes((246, 250, 255, 255))

    # Accent underline.
    bar_w, bar_h = text_w, 10
    bx, by = (SIZE - bar_w) // 2, y0 + text_h + 34
    for yy in range(by, by + bar_h):
        for xx in range(bx, bx + bar_w):
            i = (yy * SIZE + xx) * 4
            pixels[i:i + 4] = bytes((79, 156, 255, 255))

    write_png(PNG_PATH, SIZE, SIZE, pixels)

    iconset = OUT_DIR / "CSDStudio.iconset"
    if iconset.exists():
        shutil.rmtree(iconset)
    iconset.mkdir()
    specs = [
        (16, "icon_16x16.png"), (32, "icon_16x16@2x.png"),
        (32, "icon_32x32.png"), (64, "icon_32x32@2x.png"),
        (128, "icon_128x128.png"), (256, "icon_128x128@2x.png"),
        (256, "icon_256x256.png"), (512, "icon_256x256@2x.png"),
        (512, "icon_512x512.png"), (1024, "icon_512x512@2x.png"),
    ]
    for size, name in specs:
        subprocess.run(["sips", "-z", str(size), str(size), str(PNG_PATH),
                        "--out", str(iconset / name)], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["iconutil", "-c", "icns", str(iconset), "-o", str(ICNS_PATH)], check=True)
    shutil.rmtree(iconset)
    print(f"wrote {ICNS_PATH}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
