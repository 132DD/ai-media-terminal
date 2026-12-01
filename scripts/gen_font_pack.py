#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
生成零外部C库依赖的 UTF-8 抗锯齿点阵字库包 (zh_font16.bin / zh_font24.bin)
格式:
  Header (16 bytes):
    magic: 4s ("ZFNT")
    size: uint16 (16 or 24)
    glyph_bytes: uint16 (size*size // 2, 4-bit alpha packed)
    count: uint32
    reserved: uint32
  Records (sorted by codepoint ascending, each record):
    codepoint: uint32
    adv_w: uint8
    reserved1: uint8
    reserved2: uint8
    reserved3: uint8
    bitmap: glyph_bytes bytes (high nibble = even x, low nibble = odd x)
"""

import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont


FONT_CANDIDATES = [
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 2),
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 0),
    ("/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf", 0),
    ("/usr/share/fonts/truetype/wqy/wqy-microhei.ttc", 0),
    ("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", 0),
]


def load_font(px_size):
    for path, idx in FONT_CANDIDATES:
        if os.path.exists(path):
            try:
                f = ImageFont.truetype(path, px_size, index=idx)
                print("Using font:", path, "index=", idx, "size=", px_size)
                return f
            except Exception:
                continue
    raise RuntimeError("No usable Chinese TrueType/TTC font found on system")


def collect_codepoints():
    cps = set()
    # ASCII printable
    for c in range(0x20, 0x7F):
        cps.add(c)
    # Common symbols & punctuation
    extra = (
        "°×÷±≈≠≤≥∞·—–‘’“”…•←↑→↓■□▲△▼▽◆◇○●★☆♪♫✓✕＋－＊／"
        "▶⏸⏹♥♡♯"
        "，。、；：？！（）【】《》「」『』〈〉￥％＃＠＆"
        "嗯哦啊呢吧吗呀哈嗨哇呗呃啰喵鸢話"
        "零一二三四五六七八九十百千万亿两"
    )
    for ch in extra:
        cps.add(ord(ch))
    # Kana (Hiragana & Katakana) for artist/song tags
    for c in range(0x3041, 0x30F7):
        cps.add(c)
    # Scan media/music/catalog.json if present so every track title/artist glyph is guaranteed included
    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    cat_path = os.path.join(base, "media", "music", "catalog.json")
    if os.path.exists(cat_path):
        try:
            with open(cat_path, "r", encoding="utf-8") as cf:
                for ch in cf.read():
                    if ord(ch) >= 0x20:
                        cps.add(ord(ch))
        except Exception:
            pass
    # Fullwidth ASCII
    for c in range(0xFF01, 0xFF5F):
        cps.add(c)
    # Full GB2312 (Level 1 + Level 2 ~ 6763 Hanzi + symbols)
    for b1 in range(0xA1, 0xF8):
        for b2 in range(0xA1, 0xFF):
            try:
                s = bytes([b1, b2]).decode("gb2312")
                if len(s) == 1:
                    cps.add(ord(s))
            except UnicodeDecodeError:
                pass
    return sorted(cps)


def build_pack(px_size, out_path):
    render_pt = 13 if px_size <= 16 else 20
    font = load_font(render_pt)
    cps = collect_codepoints()

    pad = 12
    canvas_sz = px_size * 3
    ref_top = canvas_sz
    ref_bot = 0
    for rch in ("国", "室", "星", "霞", "霓", "笺", "A", "g", "y"):
        rim = Image.new("L", (canvas_sz, canvas_sz), 0)
        ImageDraw.Draw(rim).text((pad, pad), rch, fill=255, font=font)
        rbb = rim.getbbox()
        if rbb:
            if rbb[1] < ref_top:
                ref_top = rbb[1]
            if rbb[3] > ref_bot:
                ref_bot = rbb[3]
    ref_h = ref_bot - ref_top
    base_y0 = ref_top - max(0, (px_size - ref_h) // 2)

    glyph_bytes = (px_size * px_size) // 2
    records = []

    for cp in cps:
        ch = chr(cp)
        if cp == 0x20:
            adv_w = max(4, px_size // 2 - 1)
            img = Image.new("L", (px_size, px_size), 0)
        else:
            big = Image.new("L", (canvas_sz, canvas_sz), 0)
            ImageDraw.Draw(big).text((pad, pad), ch, fill=255, font=font)
            bb = big.getbbox()
            if not bb:
                adv_w = px_size // 2 if cp < 0x80 else px_size
                img = Image.new("L", (px_size, px_size), 0)
            else:
                ink_w = bb[2] - bb[0]
                if cp < 0x80:
                    w_m, _ = font.getsize(ch)
                    adv_w = max(ink_w + 1, min(px_size, w_m + 1))
                    if adv_w > px_size:
                        adv_w = px_size
                    x0 = pad
                    if bb[0] < x0:
                        x0 = bb[0]
                    if bb[2] > x0 + px_size:
                        x0 = bb[2] - px_size
                else:
                    adv_w = px_size
                    x0 = bb[0] - max(0, (px_size - ink_w) // 2)
                    if bb[2] > x0 + px_size:
                        x0 = bb[2] - px_size

                y0 = base_y0
                if bb[1] < y0:
                    y0 = bb[1]
                if bb[3] > y0 + px_size:
                    y0 = bb[3] - px_size
                if y0 < 0:
                    y0 = 0
                if x0 < 0:
                    x0 = 0

                img = big.crop((x0, y0, x0 + px_size, y0 + px_size))

        raw = img.tobytes()
        packed = bytearray(glyph_bytes)
        for i in range(glyph_bytes):
            p0 = raw[i * 2] >> 4
            p1 = raw[i * 2 + 1] >> 4
            packed[i] = (p0 << 4) | p1
        records.append((cp, adv_w, bytes(packed)))

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sHHII", b"ZFNT", px_size, glyph_bytes, len(records), 0))
        for cp, adv_w, bmp in records:
            f.write(struct.pack("<IBBBB", cp, adv_w, 0, 0, 0))
            f.write(bmp)
    print("Wrote %s: %d glyphs, %d bytes" % (out_path, len(records), os.path.getsize(out_path)))


def main():
    base = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_pack(16, os.path.join(base, "assets", "fonts", "zh_font16.bin"))
    build_pack(24, os.path.join(base, "assets", "fonts", "zh_font24.bin"))


if __name__ == "__main__":
    main()
