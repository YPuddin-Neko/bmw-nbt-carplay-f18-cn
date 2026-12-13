#!/usr/bin/env python3
"""Generate clean-room 40x51 monochrome white RGBA CarPlay statusbar icon for BMW NBT HMI.

Matches OEM BMW NBT statusbar icon dimensions (40x51 px, active glyph y=10..38)
and outputs:
  - src/idrive/carplay_status_icon.h (embedded PNG byte array for PluginApp::updateModel)
  - optional preview PNG (--preview <path>) composited on an NBT-style dark statusbar
"""

from __future__ import annotations

import argparse
import math
import pathlib
import struct
import zlib

WIDTH = 40
HEIGHT = 51
SUPERSAMPLE = 8


def _png_chunk(tag: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)


def encode_rgba_png(width: int, height: int, rgba_rows: list[bytes]) -> bytes:
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    raw = b"".join(b"\x00" + row for row in rgba_rows)
    idat = zlib.compress(raw, level=9)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", idat)
        + _png_chunk(b"IEND", b"")
    )


def _dist_seg(px: float, py: float, ax: float, ay: float, bx: float, by: float) -> float:
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    c1 = vx * wx + vy * wy
    if c1 <= 0.0:
        return math.hypot(px - ax, py - ay)
    c2 = vx * vx + vy * vy
    if c2 <= c1:
        return math.hypot(px - bx, py - by)
    t = c1 / c2
    return math.hypot(px - (ax + t * vx), py - (ay + t * vy))


def _sd_rounded_triangle(
    px: float,
    py: float,
    v0: tuple[float, float],
    v1: tuple[float, float],
    v2: tuple[float, float],
    radius: float,
) -> float:
    """Signed distance to a CCW triangle eroded/rounded by `radius`."""
    # Edge half-space tests for CCW winding in screen coords (y down -> check sign)
    def cross(a: tuple[float, float], b: tuple[float, float], p: tuple[float, float]) -> float:
        return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

    s0 = cross(v0, v1, (px, py))
    s1 = cross(v1, v2, (px, py))
    s2 = cross(v2, v0, (px, py))
    inside = (s0 >= 0 and s1 >= 0 and s2 >= 0) or (s0 <= 0 and s1 <= 0 and s2 <= 0)
    d = min(
        _dist_seg(px, py, v0[0], v0[1], v1[0], v1[1]),
        _dist_seg(px, py, v1[0], v1[1], v2[0], v2[1]),
        _dist_seg(px, py, v2[0], v2[1], v0[0], v0[1]),
    )
    return (-d if inside else d) - radius


def _sd_arc_capsule(
    px: float,
    py: float,
    cx: float,
    cy: float,
    r: float,
    half_thick: float,
    gap_half_deg: float,
) -> float:
    """Signed distance to a circular C-arc open on the right (+x) by +/- gap_half_deg."""
    dx = px - cx
    dy = py - cy
    ang = math.atan2(dy, dx)  # -pi..pi, 0 is +x
    gap = math.radians(gap_half_deg)
    if abs(ang) >= gap:
        return abs(math.hypot(dx, dy) - r) - half_thick
    # Distance to the two rounded arc end caps at +/- gap
    ex = cx + r * math.cos(gap)
    ey_pos = cy + r * math.sin(gap)
    ey_neg = cy - r * math.sin(gap)
    d_cap = min(math.hypot(px - ex, py - ey_pos), math.hypot(px - ex, py - ey_neg))
    return d_cap - half_thick


def sample_carplay_icon(x: float, y: float) -> bool:
    """Clean-room CarPlay emblem: bold open-C ring wrapping a crisp play triangle.

    Matches OEM 40x51 BMW NBT statusbar metrics (y active band ~10..38, center y=24).
    """
    cx, cy = 19.5, 24.0
    # Outer open C-ring: outer radius ~14.0 -> spans y=10..38 (28 px tall, identical to OEM icons)
    d_ring = _sd_arc_capsule(x, y, cx, cy, r=12.0, half_thick=1.95, gap_half_deg=38.0)

    # Centered right-pointing play triangle (slightly optical-shifted right for visual balance)
    tri_v0 = (16.4, 18.2)
    tri_v1 = (16.4, 29.8)
    tri_v2 = (26.6, 24.0)
    d_tri = _sd_rounded_triangle(x, y, tri_v0, tri_v1, tri_v2, radius=1.15)

    return min(d_ring, d_tri) <= 0.0


def render_icon() -> list[bytes]:
    rows: list[bytes] = []
    inv_ss = 1.0 / SUPERSAMPLE
    total = SUPERSAMPLE * SUPERSAMPLE
    for y in range(HEIGHT):
        row = bytearray(WIDTH * 4)
        for x in range(WIDTH):
            hits = 0
            for sy in range(SUPERSAMPLE):
                fy = y + (sy + 0.5) * inv_ss
                for sx in range(SUPERSAMPLE):
                    fx = x + (sx + 0.5) * inv_ss
                    if sample_carplay_icon(fx, fy):
                        hits += 1
            alpha = int(round(255.0 * hits / total))
            if alpha > 0:
                # White RGB with crisp anti-aliased alpha (works in both RGBA & alpha-tinted shaders)
                row[4 * x + 0] = 255
                row[4 * x + 1] = 255
                row[4 * x + 2] = 255
                row[4 * x + 3] = alpha
        rows.append(bytes(row))
    return rows


def write_header(header_path: pathlib.Path, png_bytes: bytes) -> None:
    lines = [
        "#ifndef NBT_CARPLAY_STATUS_ICON_H",
        "#define NBT_CARPLAY_STATUS_ICON_H",
        "",
        "// Clean-room 40x51 RGBA PNG CarPlay statusbar icon for BMW NBT HMI.",
        "// Generated by scripts/gen_carplay_status_icon.py (matches OEM 51 px statusbar metrics).",
        f"static const unsigned char kCarPlayStatusIconPng[{len(png_bytes)}] = {{",
    ]
    for i in range(0, len(png_bytes), 16):
        chunk = png_bytes[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.extend(["};", "", "#endif", ""])
    header_path.write_text("\n".join(lines), encoding="ascii")


def write_preview(preview_path: pathlib.Path, icon_rows: list[bytes]) -> None:
    """Render a 4x preview strip on a dark BMW NBT statusbar background."""
    scale = 4
    pw = WIDTH * scale * 2 + 80
    ph = HEIGHT * scale + 32
    canvas = [[(20, 22, 26, 255) for _ in range(pw)] for _ in range(ph)]

    # Simulated dark NBT statusbar band (y = 16 .. 16 + 51*scale)
    bar_y0 = 16
    bar_h = HEIGHT * scale
    for y in range(bar_h):
        shade = 12 + int(10 * (1.0 - y / max(1, bar_h - 1)))
        for x in range(pw):
            canvas[bar_y0 + y][x] = (shade, shade + 2, shade + 4, 255)
    # Subtle silver bottom separator like NBT statusbar
    for x in range(pw):
        canvas[bar_y0 + bar_h - 1][x] = (68, 72, 78, 255)

    # Left: 4x zoomed icon
    ox1 = 24
    for y in range(HEIGHT):
        row = icon_rows[y]
        for x in range(WIDTH):
            a = row[4 * x + 3] / 255.0
            if a <= 0.0:
                continue
            for dy in range(scale):
                for dx in range(scale):
                    bg = canvas[bar_y0 + y * scale + dy][ox1 + x * scale + dx]
                    r = int(round(bg[0] * (1.0 - a) + 245 * a))
                    g = int(round(bg[1] * (1.0 - a) + 247 * a))
                    b = int(round(bg[2] * (1.0 - a) + 250 * a))
                    canvas[bar_y0 + y * scale + dy][ox1 + x * scale + dx] = (r, g, b, 255)

    # Right: 1:1 native-scale icon centered vertically in bar
    ox2 = ox1 + WIDTH * scale + 60
    oy2 = bar_y0 + (bar_h - HEIGHT) // 2
    for y in range(HEIGHT):
        row = icon_rows[y]
        for x in range(WIDTH):
            a = row[4 * x + 3] / 255.0
            if a <= 0.0:
                continue
            bg = canvas[oy2 + y][ox2 + x]
            r = int(round(bg[0] * (1.0 - a) + 245 * a))
            g = int(round(bg[1] * (1.0 - a) + 247 * a))
            b = int(round(bg[2] * (1.0 - a) + 250 * a))
            canvas[oy2 + y][ox2 + x] = (r, g, b, 255)

    out_rows = [b"".join(bytes(px) for px in row) for row in canvas]
    preview_path.write_bytes(encode_rgba_png(pw, ph, out_rows))


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--out",
        default="src/idrive/carplay_status_icon.h",
        help="Output C header path",
    )
    parser.add_argument("--preview", default="", help="Optional preview PNG path")
    args = parser.parse_args()

    rows = render_icon()
    png_bytes = encode_rgba_png(WIDTH, HEIGHT, rows)
    out_path = pathlib.Path(args.out)
    write_header(out_path, png_bytes)
    print(f"Wrote {out_path} ({WIDTH}x{HEIGHT} RGBA PNG, {len(png_bytes)} bytes)")
    if args.preview:
        prev_path = pathlib.Path(args.preview)
        write_preview(prev_path, rows)
        print(f"Wrote preview {prev_path}")


if __name__ == "__main__":
    main()
