#!/usr/bin/env python3
"""Generate clean-room original medieval shield & sword launcher icons for Kingdom Come: Deliverance II Android."""
import math
import os
import struct
import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RES = os.path.join(ROOT, "android", "app", "src", "main", "res")
SIZES = {
    "mipmap-mdpi": 48,
    "mipmap-hdpi": 72,
    "mipmap-xhdpi": 96,
    "mipmap-xxhdpi": 144,
    "mipmap-xxxhdpi": 192,
}


def write_png(path: str, w: int, h: int, rgba: bytes) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(rgba[y * stride : (y + 1) * stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def clamp(v: float) -> int:
    return 0 if v < 0 else (255 if v > 255 else int(v + 0.5))


def render_icon(n: int) -> bytes:
    buf = bytearray(n * n * 4)
    for y in range(n):
        ny = (y + 0.5) / n * 2.0 - 1.0
        for x in range(n):
            nx = (x + 0.5) / n * 2.0 - 1.0
            # Rounded squircle mask
            rx = max(abs(nx) - 0.72, 0.0)
            ry = max(abs(ny) - 0.72, 0.0)
            sd = math.hypot(rx, ry) - 0.24
            alpha = 1.0 - max(0.0, min(1.0, sd * n * 0.45 + 0.5))
            if alpha <= 0.0:
                continue

            # Dark forged iron & crimson hearth gradient
            t = (ny + 1.0) * 0.5
            r = 28.0 + (1.0 - t) * 44.0
            g = 14.0 + (1.0 - t) * 14.0
            b = 12.0 + (1.0 - t) * 10.0

            # Heater shield silhouette
            sw = 0.56 if ny < 0.0 else max(0.0, 0.56 * (1.0 - ((ny / 0.72) ** 1.8)))
            in_shield = (-0.64 <= ny <= 0.70) and (abs(nx) <= sw)
            border_dist = min(abs(abs(nx) - sw), abs(ny + 0.64) if abs(nx) <= 0.58 else 9.0)
            if in_shield:
                # Deep Bohemian crimson field
                shade = 1.0 - 0.28 * (nx + 0.3)
                r, g, b = 128.0 * shade, 24.0 * shade, 22.0 * shade
                if border_dist < 0.055:
                    # Burnished gold shield rim
                    r, g, b = 224.0, 178.0, 86.0

            # Steel longsword silhouette centered on the shield
            blade = (-0.54 <= ny <= 0.26) and (abs(nx) < 0.055 * (1.0 - max(0.0, (-0.36 - ny) / 0.18)))
            guard = (0.22 <= ny <= 0.30) and (abs(nx) <= 0.28)
            grip = (0.30 <= ny <= 0.50) and (abs(nx) <= 0.042)
            pommel = math.hypot(nx, ny - 0.55) <= 0.075
            if blade:
                # Dual-bevel steel sheen
                r, g, b = (232.0, 232.0, 238.0) if nx < 0.0 else (168.0, 172.0, 182.0)
            elif guard or pommel:
                r, g, b = 232.0, 188.0, 96.0
            elif grip:
                r, g, b = 82.0, 44.0, 28.0

            off = (y * n + x) * 4
            buf[off + 0] = clamp(r)
            buf[off + 1] = clamp(g)
            buf[off + 2] = clamp(b)
            buf[off + 3] = clamp(alpha * 255.0)
    return bytes(buf)


def main() -> None:
    for folder, size in SIZES.items():
        write_png(os.path.join(RES, folder, "ic_launcher.png"), size, size, render_icon(size))
    print("Generated Kingdom Come: Deliverance II Android icons.")


if __name__ == "__main__":
    main()
