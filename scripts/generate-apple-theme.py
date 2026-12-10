#!/usr/bin/env python3
"""Generates a crisp Apple/macOS-style Fcitx5 classicui theme (apple-macos)."""

import math
import os
import struct
import zlib


def write_png(path, w, h, rgba):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = bytearray()
    for y in range(h):
        raw.append(0)  # filter type 0
        raw.extend(rgba[y * w * 4 : (y + 1) * w * 4])

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def sd_rounded_rect(px, py, x0, y0, x1, y1, r):
    cx = (x0 + x1) * 0.5
    cy = (y0 + y1) * 0.5
    hx = (x1 - x0) * 0.5 - r
    hy = (y1 - y0) * 0.5 - r
    dx = max(abs(px - cx) - hx, 0.0)
    dy = max(abs(py - cy) - hy, 0.0)
    return math.hypot(dx, dy) - r


def make_panel_png(path):
    w, h = 48, 48
    pad = 6.0  # shadow margin
    r = 10.0
    buf = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            d = sd_rounded_rect(x + 0.5, y + 0.5, pad, pad - 1.0, w - pad, h - pad - 1.0, r)
            d_shadow = sd_rounded_rect(x + 0.5, y + 0.5, pad, pad + 0.5, w - pad, h - pad + 0.5, r)

            # Soft macOS drop shadow outside
            shadow_a = 0.0
            if d_shadow > 0.0 and d_shadow < 6.0:
                shadow_a = max(0.0, (1.0 - d_shadow / 6.0) ** 2) * 0.18

            # Frosted white fill (#FAFBFD, alpha 245) + 1px border (#D1D5DB)
            if d <= -1.0:
                cr, cg, cb, ca = 250, 251, 253, 245
            elif d <= 0.0:
                t = -d  # 0 at outer edge, 1 at inner
                cr = int(209 * (1 - t) + 250 * t)
                cg = int(213 * (1 - t) + 251 * t)
                cb = int(219 * (1 - t) + 253 * t)
                ca = 245
            elif d < 1.0:
                edge_a = 1.0 - d
                ca_f = max(shadow_a, edge_a * (245 / 255.0))
                cr, cg, cb, ca = 209, 213, 219, int(ca_f * 255)
            else:
                cr, cg, cb, ca = 0, 0, 0, int(shadow_a * 255)

            idx = (y * w + x) * 4
            buf[idx : idx + 4] = bytes((cr, cg, cb, ca))
    write_png(path, w, h, buf)


def make_highlight_png(path):
    w, h = 28, 28
    r = 6.0
    buf = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            d = sd_rounded_rect(x + 0.5, y + 0.5, 0.5, 0.5, w - 0.5, h - 0.5, r)
            a = 0.0
            if d <= 0.0:
                a = 1.0
            elif d < 1.0:
                a = 1.0 - d
            idx = (y * w + x) * 4
            # Apple System Blue #007AFF
            buf[idx : idx + 4] = bytes((0, 122, 255, int(a * 255)))
    write_png(path, w, h, buf)


def make_arrow_png(path, direction):
    w, h = 16, 16
    buf = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            px, py = x + 0.5, y + 0.5
            # Chevron centered at (8, 8)
            dy = abs(py - 8.0)
            if direction == "prev":
                target_x = 6.0 + dy * 0.85
            else:
                target_x = 10.0 - dy * 0.85
            dist = abs(px - target_x)
            if dy <= 4.0 and dist < 1.3:
                a = max(0.0, min(1.0, (1.3 - dist) * 1.1))
                idx = (y * w + x) * 4
                buf[idx : idx + 4] = bytes((142, 142, 147, int(a * 255)))
    write_png(path, w, h, buf)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.join(root, "themes", "apple-macos")
    os.makedirs(out_dir, exist_ok=True)

    make_panel_png(os.path.join(out_dir, "panel.png"))
    make_highlight_png(os.path.join(out_dir, "highlight.png"))
    make_arrow_png(os.path.join(out_dir, "prev.png"), "prev")
    make_arrow_png(os.path.join(out_dir, "next.png"), "next")

    theme_conf = """[Metadata]
Name=Apple macOS
Name[zh_CN]=苹果 macOS 风格
Version=1
Author=榫卯-Linux
Description=Clean macOS-inspired light frosted theme
ScaleWithDPI=True

[InputPanel]
Font=Noto Sans CJK SC 11
NormalColor=#1D1D1F
HighlightCandidateColor=#FFFFFF
HighlightColor=#FFFFFF
HighlightBackgroundColor=#007AFF
Spacing=6

[InputPanel/TextMargin]
Left=8
Right=8
Top=4
Bottom=4

[InputPanel/ContentMargin]
Left=10
Right=10
Top=8
Bottom=8

[InputPanel/Background]
Image=panel.png

[InputPanel/Background/Margin]
Left=16
Right=16
Top=16
Bottom=16

[InputPanel/Highlight]
Image=highlight.png

[InputPanel/Highlight/Margin]
Left=8
Right=8
Top=8
Bottom=8

[InputPanel/PrevPage]
Image=prev.png

[InputPanel/PrevPage/ClickMargin]
Left=4
Right=4
Top=4
Bottom=4

[InputPanel/NextPage]
Image=next.png

[InputPanel/NextPage/ClickMargin]
Left=4
Right=4
Top=4
Bottom=4

[Menu]
Font=Noto Sans CJK SC 10
NormalColor=#1D1D1F
HighlightCandidateColor=#FFFFFF
Spacing=4

[Menu/Background]
Image=panel.png

[Menu/Background/Margin]
Left=16
Right=16
Top=16
Bottom=16

[Menu/Highlight]
Image=highlight.png

[Menu/Highlight/Margin]
Left=8
Right=8
Top=8
Bottom=8

[Menu/ContentMargin]
Left=10
Right=10
Top=8
Bottom=8

[Menu/TextMargin]
Left=8
Right=8
Top=4
Bottom=4
"""
    with open(os.path.join(out_dir, "theme.conf"), "w", encoding="utf-8") as f:
        f.write(theme_conf)
    print(f"Generated apple-macos theme in {out_dir}")


if __name__ == "__main__":
    main()
