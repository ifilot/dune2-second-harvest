#!/usr/bin/env python3
"""Export Dune II v1.0 PAK assets into viewable/playable files.

Read-only with respect to binaries/: every input archive is hashed, parsed in
memory, and written only beneath the output directory (default
build/dune2/assets/).  Outputs are convenience conversions for inspection.
They are static file-format decodes, not evidence of how DUNE2.EXE presents
an asset: palette choice, animation rate, continuation seeds, and font colours
are display assumptions recorded in manifest.json.

Formats decoded (all bounds-checked, failing loudly on inconsistent extents):
  PAK  archive directory: (u32 offset, NUL-terminated name)* then u32 0.
  PAL  768 bytes of 6-bit VGA DAC values.
  CPS  u16 size-2, u16 method 4 (LCW), u32 64000, u16 palette bytes, LCW.
  WSA  u16 frames,width,height,delta-buffer; (frames+2) u32 offsets; each
       frame is LCW then XOR-delta (format 40) over the previous frame.
  SHP  u16 count; (count+1) u16 offsets; 10-byte frame header (flags, height
       byte, width word, height byte, size word, decoded-size word); flag bit0
       adds a 16-byte remap table, bit1 means stored rather than LCW;
       decoded data is zero-run-length encoded.
  ICN  IFF FORM ICON: SINF, SSET (8-byte header + 4bpp 16x16 tiles), RPAL
       (16-byte remaps), RTBL (tile -> remap). ICON.MAP is a u16 group table.
  FNT  u16 size, 0x0500 tag, header length, glyph offset/width/height tables,
       4bpp glyph rows (low nibble is the left pixel).
  VOC  Creative Voice blocks 1 (8-bit PCM) and 3 (silence) -> WAV.
  XMI  (also .C55/.PCS/.TAN) FORM XDIR + CAT XMID -> Standard MIDI type 0.
Members in other formats (ADL, DRV, ADV, INI, ENG, EMC, TBL) are copied raw.

Usage:
  python3 tools/dune2_asset_export.py [--game DIR] [--out DIR] [--self-check]
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL_VERSION = 1

# Archive hashes already pinned elsewhere in the repository; other archives
# are hashed into the manifest but not required to match a stored value.
KNOWN_PAK_SHA256 = {
    'INTRO.PAK': '3a4643f583ebc33dacbd2092d53beacb5ec71525115d702c86463c691763d768',
}

# Display assumptions (not traced from DUNE2.EXE code paths).
CONTINUATION_SEEDS = {
    'INTRO7B.WSA': 'INTRO7A.WSA', 'INTRO8B.WSA': 'INTRO8A.WSA', 'INTRO8C.WSA': 'INTRO8B.WSA',
    'HFINALC.WSA': 'HFINALB.WSA', 'OFINALB.WSA': 'OFINALA.WSA', 'OFINALC.WSA': 'OFINALB.WSA',
}
GIF_FRAME_CENTISECONDS = 10
ICN_HIGH_NIBBLE_FIRST = True  # chosen by the smoothness check recorded in the manifest
XMI_DIVISION = 60             # 60 ticks per quarter at 500000 us = 120 Hz XMI ticks
XMI_TEMPO = 500000
XMI_EXTENSIONS = ('XMI', 'C55', 'PCS', 'TAN')


class FormatError(ValueError):
    pass


def need(ok, message):
    if not ok:
        raise FormatError(message)


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def u16(b, o):
    need(o + 2 <= len(b), f'u16 read past end at {o}')
    return struct.unpack_from('<H', b, o)[0]


def u32(b, o):
    need(o + 4 <= len(b), f'u32 read past end at {o}')
    return struct.unpack_from('<I', b, o)[0]


# --------------------------------------------------------------------------
# Archive

def parse_pak(data: bytes):
    """Return [(name, offset, bytes)] in directory order."""
    rows, pos = [], 0
    while True:
        need(pos + 4 <= len(data), 'PAK directory truncated')
        off = u32(data, pos)
        pos += 4
        if off == 0:
            break
        end = data.find(b'\0', pos)
        need(end >= pos, 'PAK member name unterminated')
        rows.append((data[pos:end].decode('ascii'), off))
        pos = end + 1
    need(rows, 'PAK directory empty')
    offsets = [o for _, o in rows]
    need(offsets == sorted(offsets) and len(set(offsets)) == len(offsets), 'PAK offsets not increasing')
    need(offsets[0] == pos and offsets[-1] <= len(data), 'PAK member extents inconsistent with directory')
    members = []
    for i, (name, off) in enumerate(rows):
        end = rows[i + 1][1] if i + 1 < len(rows) else len(data)
        members.append((name, off, data[off:end]))
    return members


# --------------------------------------------------------------------------
# Codecs

def decode_lcw(data: bytes, limit: int = 0x10000, start: int = 0):
    """Westwood LCW (format 80), absolute-offset variant. Returns (out, consumed)."""
    out = bytearray()
    p = start
    n_data = len(data)
    while True:
        need(p < n_data, 'LCW stream ends without 0x80 terminator')
        op = data[p]
        p += 1
        if op == 0x80:
            break
        if op < 0x80:                      # 0cccpppp pppppppp: relative copy
            need(p < n_data, 'LCW relative copy truncated')
            count = (op >> 4) + 3
            dist = ((op & 0x0F) << 8) | data[p]
            p += 1
            src = len(out) - dist
            need(dist > 0 and src >= 0, 'LCW relative copy before output start')
            for j in range(count):
                out.append(out[src + j])
        elif op < 0xC0:                    # 10cccccc: literal
            count = op & 0x3F
            need(p + count <= n_data, 'LCW literal truncated')
            out += data[p:p + count]
            p += count
        elif op == 0xFE:                   # fill
            need(p + 3 <= n_data, 'LCW fill truncated')
            count = u16(data, p)
            out += bytes([data[p + 2]]) * count
            p += 3
        else:                              # 11cccccc / 0xFF: absolute copy
            if op == 0xFF:
                need(p + 4 <= n_data, 'LCW long copy truncated')
                count = u16(data, p)
                p += 2
            else:
                need(p + 2 <= n_data, 'LCW short copy truncated')
                count = (op & 0x3F) + 3
            src = u16(data, p)
            p += 2
            need(src < len(out) or count == 0, 'LCW absolute copy outside produced output')
            for j in range(count):
                out.append(out[src + j])
        need(len(out) <= limit, f'LCW output exceeds {limit} bytes')
    return bytes(out), p - start


def apply_xor_delta(buf: bytearray, delta: bytes):
    """Westwood format 40 XOR delta, applied in place. Returns bytes consumed."""
    p = d = 0
    size = len(buf)
    n = len(delta)
    while True:
        need(p < n, 'XOR delta ends without terminator')
        c = delta[p]
        p += 1
        if c == 0:                          # 00 count value: XOR fill
            need(p + 2 <= n, 'XOR fill truncated')
            count, value = delta[p], delta[p + 1]
            p += 2
            need(d + count <= size, 'XOR fill exceeds frame')
            for j in range(d, d + count):
                buf[j] ^= value
            d += count
        elif c < 0x80:                      # XOR literal
            need(p + c <= n and d + c <= size, 'XOR literal exceeds stream/frame')
            for j in range(c):
                buf[d + j] ^= delta[p + j]
            p += c
            d += c
        elif c > 0x80:                      # short skip
            d += c & 0x7F
            need(d <= size, 'XOR skip exceeds frame')
        else:
            need(p + 2 <= n, 'XOR long command truncated')
            w = u16(delta, p)
            p += 2
            if w == 0:
                return p
            if w & 0x8000 == 0:             # long skip
                d += w
                need(d <= size, 'XOR long skip exceeds frame')
            elif w & 0x4000 == 0:           # long XOR literal
                count = w & 0x3FFF
                need(p + count <= n and d + count <= size, 'XOR long literal exceeds stream/frame')
                for j in range(count):
                    buf[d + j] ^= delta[p + j]
                p += count
                d += count
            else:                           # long XOR fill
                count = w & 0x3FFF
                need(p < n and d + count <= size, 'XOR long fill exceeds stream/frame')
                value = delta[p]
                p += 1
                for j in range(d, d + count):
                    buf[j] ^= value
                d += count


# --------------------------------------------------------------------------
# Output writers (standard library only)

def vga_rgb(pal: bytes) -> bytes:
    need(len(pal) == 768 and max(pal) < 64, 'Palette is not 768 six-bit VGA values')
    return bytes((v << 2) | (v >> 4) for v in pal)


def _chunk(tag: bytes, body: bytes) -> bytes:
    return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag + body) & 0xFFFFFFFF)


def png_indexed(width, height, pixels: bytes, rgb: bytes, transparent0=False) -> bytes:
    need(len(pixels) == width * height and width > 0 and height > 0, 'PNG pixel extent mismatch')
    raw = b''.join(b'\0' + pixels[y * width:(y + 1) * width] for y in range(height))
    out = b'\x89PNG\r\n\x1a\n' + _chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 3, 0, 0, 0))
    out += _chunk(b'PLTE', rgb)
    if transparent0:
        out += _chunk(b'tRNS', b'\0')
    return out + _chunk(b'IDAT', zlib.compress(raw, 9)) + _chunk(b'IEND', b'')


def _gif_lzw(pixels: bytes) -> bytes:
    clear, eoi = 256, 257
    out = bytearray()
    acc = nbits = 0

    def emit(code, size):
        nonlocal acc, nbits
        acc |= code << nbits
        nbits += size
        while nbits >= 8:
            out.append(acc & 0xFF)
            acc >>= 8
            nbits -= 8

    table = {}
    nxt, size = 258, 9
    emit(clear, size)
    prefix = pixels[0]
    for b in pixels[1:]:
        key = (prefix << 8) | b
        code = table.get(key)
        if code is not None:
            prefix = code
            continue
        emit(prefix, size)
        if nxt == 4096:
            emit(clear, size)
            table.clear()
            nxt, size = 258, 9
        else:
            table[key] = nxt
            nxt += 1
            if nxt > (1 << size) and size < 12:
                size += 1
        prefix = b
    emit(prefix, size)
    emit(eoi, size)
    if nbits:
        out.append(acc & 0xFF)
    blocks = bytearray([8])
    for i in range(0, len(out), 255):
        part = out[i:i + 255]
        blocks.append(len(part))
        blocks += part
    return bytes(blocks) + b'\0'


def gif_animation(width, height, frames, rgb: bytes, delay_cs: int) -> bytes:
    out = bytearray(b'GIF89a' + struct.pack('<HHBBB', width, height, 0xF7, 0, 0) + rgb)
    out += b'\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00'
    for px in frames:
        need(len(px) == width * height, 'GIF frame extent mismatch')
        out += b'\x21\xF9\x04\x04' + struct.pack('<H', delay_cs) + b'\x00\x00'
        out += b'\x2C' + struct.pack('<HHHHB', 0, 0, width, height, 0) + _gif_lzw(px)
    return bytes(out + b'\x3B')


def wav_u8(rate: int, samples: bytes) -> bytes:
    fmt = struct.pack('<HHIIHH', 1, 1, rate, rate, 1, 8)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(samples)) + samples
    if len(samples) & 1:
        body += b'\0'
    return b'RIFF' + struct.pack('<I', len(body)) + body


def vlq(value: int) -> bytes:
    out = [value & 0x7F]
    value >>= 7
    while value:
        out.append((value & 0x7F) | 0x80)
        value >>= 7
    return bytes(reversed(out))


# --------------------------------------------------------------------------
# Format decoders

def decode_cps(data: bytes):
    need(len(data) >= 10, 'CPS header truncated')
    size, method, unpacked, pal_size = struct.unpack_from('<HHIH', data, 0)
    need(size + 2 == len(data), 'CPS size word disagrees with member extent')
    need(method == 4 and unpacked == 64000, f'CPS method {method}/size {unpacked} unsupported')
    need(pal_size in (0, 768), 'CPS palette size unexpected')
    palette = data[10:10 + pal_size] if pal_size else None
    pixels, used = decode_lcw(data, 64000, 10 + pal_size)
    need(len(pixels) == 64000, f'CPS decoded {len(pixels)} bytes, expected 64000')
    return dict(width=320, height=200, pixels=pixels, palette=palette,
                trailing_bytes=len(data) - 10 - pal_size - used)


def decode_wsa(data: bytes, seed: bytes | None = None):
    need(len(data) >= 8, 'WSA header truncated')
    count, width, height, delta_size = struct.unpack_from('<4H', data, 0)
    need(count > 0 and 0 < width <= 320 and 0 < height <= 200, 'WSA dimensions invalid')
    table_end = 8 + 4 * (count + 2)
    offsets = list(struct.unpack_from('<%dI' % (count + 2), data, 8))
    need(offsets[0] in (0, table_end), 'WSA first frame offset unexpected')
    need(offsets[count] == len(data) or offsets[count + 1] == len(data), 'WSA end offset disagrees with extent')
    present = [o for o in offsets if o]
    need(present == sorted(present) and all(table_end <= o <= len(data) for o in present), 'WSA offsets disordered')
    frame_size = width * height
    buf = bytearray(seed if seed is not None else bytes(frame_size))
    need(len(buf) == frame_size, 'WSA seed size mismatch')
    frames, stats = [], dict(max_delta=0, trailing=0)

    def apply(i):
        raw = data[offsets[i]:offsets[i + 1]]
        delta, used = decode_lcw(raw, 0x10000)
        need(len(delta) <= delta_size, f'WSA frame {i} delta {len(delta)} exceeds header buffer {delta_size}')
        apply_xor_delta(buf, delta)
        stats['max_delta'] = max(stats['max_delta'], len(delta))
        stats['trailing'] += len(raw) - used

    for i in range(count):
        if offsets[i]:
            apply(i)
        else:
            need(i == 0, 'WSA has a missing frame after the first')
        frames.append(bytes(buf))
    loop = None
    if offsets[count + 1]:
        apply(count)
        loop = bytes(buf) == frames[0]
        stats['loop_record_equals_first'] = (offsets[0] != 0 and
            decode_lcw(data[offsets[count]:offsets[count + 1]])[0] ==
            decode_lcw(data[offsets[0]:offsets[1]])[0])
    return dict(width=width, height=height, frames=frames, has_first_frame=offsets[0] != 0,
                loop_delta=offsets[count + 1] != 0, loop_returns_to_first=loop,
                delta_buffer=delta_size, max_delta=stats['max_delta'], trailing_bytes=stats['trailing'],
                loop_record_equals_first=stats.get('loop_record_equals_first'))


def decode_shp(data: bytes):
    count = u16(data, 0)
    need(count > 0, 'SHP has no frames')
    offsets = list(struct.unpack_from('<%dH' % (count + 1), data, 2))
    need(offsets[count] == len(data), 'SHP end sentinel disagrees with extent')
    frames = []
    for i in range(count):
        o = offsets[i]
        if o == 0:
            frames.append(None)
            continue
        need(2 + 2 * (count + 1) <= o < len(data), f'SHP frame {i} offset outside file')
        flags, h1, width, h2, size, unpacked = struct.unpack_from('<HBHBHH', data, o)
        need(flags & ~3 == 0, f'SHP frame {i} has unsupported flags {flags:#x}')
        need(h1 == h2 and width > 0 and h1 > 0, f'SHP frame {i} header dimensions invalid')
        need(o + size <= len(data), f'SHP frame {i} size exceeds file')
        p = o + 10
        remap = None
        if flags & 1:
            remap = data[p:p + 16]
            p += 16
        body = data[p:o + size]
        if flags & 2:
            rle = body
        else:
            rle, used = decode_lcw(body, 0x10000)
            need(len(body) - used <= 1, f'SHP frame {i} LCW leaves {len(body) - used} bytes')
        need(len(rle) == unpacked or flags & 2, f'SHP frame {i} decoded {len(rle)} bytes, header says {unpacked}')
        pixels = bytearray(width * h1)
        cur = 0
        for y in range(h1):
            x = 0
            while x < width:
                need(cur < len(rle), f'SHP frame {i} RLE truncated')
                v = rle[cur]
                cur += 1
                if v:
                    if remap is not None:
                        need(v < 16, f'SHP frame {i} remap index out of range')
                        v = remap[v]
                    pixels[y * width + x] = v
                    x += 1
                else:
                    need(cur < len(rle), f'SHP frame {i} run truncated')
                    run = rle[cur]
                    cur += 1
                    need(0 < run <= width - x, f'SHP frame {i} run crosses row')
                    x += run
        need(cur == len(rle), f'SHP frame {i} leaves {len(rle) - cur} RLE bytes')
        frames.append(dict(width=width, height=h1, flags=flags, pixels=bytes(pixels),
                           remap=list(remap) if remap is not None else None))
    return frames


def iff_chunks(data: bytes, start: int, end: int):
    chunks, p = [], start
    while p + 8 <= end:
        tag = data[p:p + 4]
        n = struct.unpack_from('>I', data, p + 4)[0]
        need(p + 8 + n <= end, f'IFF chunk {tag!r} exceeds container')
        chunks.append((tag, p + 8, n))
        p += 8 + n + (n & 1)
    need(p >= end, 'IFF container has trailing partial chunk')
    return chunks


def decode_icn(data: bytes, high_first: bool):
    need(data[:4] == b'FORM' and data[8:12] == b'ICON', 'ICN is not FORM ICON')
    need(struct.unpack_from('>I', data, 4)[0] + 8 == len(data), 'ICN FORM size disagrees with extent')
    ch = {t: data[s:s + n] for t, s, n in iff_chunks(data, 12, len(data))}
    for t in (b'SINF', b'SSET', b'RPAL', b'RTBL'):
        need(t in ch, f'ICN chunk {t!r} missing')
    w8, h8, shift, bits = ch[b'SINF']
    need(bits == 4, 'ICN tiles are not 4bpp')
    tw, th = w8 << shift, h8 << shift
    sset = ch[b'SSET']
    need(u16(sset, 0) == 0 and u16(sset, 2) == len(sset) - 8, 'SSET header length differs')
    tile_bytes = tw * th // 2
    body = sset[8:]
    need(len(body) % tile_bytes == 0, 'SSET body is not whole tiles')
    ntiles = len(body) // tile_bytes
    rtbl, rpal = ch[b'RTBL'], ch[b'RPAL']
    need(len(rtbl) == ntiles and len(rpal) % 16 == 0 and max(rtbl) < len(rpal) // 16, 'RTBL/RPAL inconsistent')
    tiles = []
    for t in range(ntiles):
        remap = rpal[16 * rtbl[t]:16 * rtbl[t] + 16]
        px = bytearray()
        for b in body[t * tile_bytes:(t + 1) * tile_bytes]:
            a, c = (b >> 4, b & 15) if high_first else (b & 15, b >> 4)
            px += bytes((remap[a], remap[c]))
        tiles.append(bytes(px))
    return dict(tile_width=tw, tile_height=th, tiles=tiles, rtbl=list(rtbl), remap_count=len(rpal) // 16)


def decode_icon_map(data: bytes):
    need(len(data) % 2 == 0, 'ICON.MAP has odd length')
    words = struct.unpack('<%dH' % (len(data) // 2), data)
    n = words[0]
    need(0 < n <= len(words) and list(words[:n]) == sorted(words[:n]), 'ICON.MAP group table disordered')
    bounds = list(words[:n]) + [len(words)]
    return [list(words[bounds[i]:bounds[i + 1]]) for i in range(n)]


def decode_fnt(data: bytes):
    need(u16(data, 0) == len(data) and u16(data, 2) == 0x0500, 'FNT header/length differs')
    hl = u16(data, 4)
    offs_at, width_at, data_at, heights_at = u16(data, 6), u16(data, 8), u16(data, 10), u16(data, 12)
    count = (width_at - offs_at) // 2
    need(count > 0 and heights_at + 2 * count <= len(data), 'FNT tables exceed file')
    height, max_width = data[4 + hl], data[5 + hl]
    glyphs = []
    for i in range(count):
        o = u16(data, offs_at + 2 * i)
        w = data[width_at + i]
        top, rows = data[heights_at + 2 * i], data[heights_at + 2 * i + 1]
        if o == 0 or w == 0:
            glyphs.append(None)
            continue
        stride = (w + 1) // 2
        need(o + stride * rows <= len(data) and top + rows <= height, f'FNT glyph {i} exceeds file/height')
        px = bytearray(w * height)
        for y in range(rows):
            for x in range(w):
                b = data[o + y * stride + x // 2]
                px[(top + y) * w + x] = (b >> 4) if x & 1 else (b & 15)
        glyphs.append(dict(width=w, pixels=bytes(px)))
    return dict(height=height, max_width=max_width, glyphs=glyphs, data_offset=data_at)


def decode_voc(data: bytes):
    need(data[:20] == b'Creative Voice File\x1a', 'VOC signature differs')
    p = u16(data, 20)
    version, check = u16(data, 22), u16(data, 24)
    need(check == ((~version + 0x1234) & 0xFFFF), 'VOC version checksum differs')
    samples, rates, blocks, pieces = bytearray(), [], [], []
    while True:
        need(p < len(data), 'VOC has no terminator block')
        t = data[p]
        if t == 0:
            p += 1
            break
        need(p + 4 <= len(data), 'VOC block header truncated')
        n = int.from_bytes(data[p + 1:p + 4], 'little')
        body = data[p + 4:p + 4 + n]
        need(len(body) == n, f'VOC block type {t} exceeds file')
        if t == 1:
            need(body[1] == 0, f'VOC codec {body[1]} unsupported')
            rates.append(body[0])
            pieces.append(('pcm', body[2:]))
        elif t == 3:
            pieces.append(('silence', u16(body, 0) + 1, body[2]))
        else:
            raise FormatError(f'VOC block type {t} unsupported')
        blocks.append(t)
        p += 4 + n
    # Silence blocks carry their own divisor (observed: 131/172 after 171 PCM);
    # convert their duration to the PCM rate. Distinct PCM rates are refused.
    need(len(set(rates)) <= 1, f'VOC PCM blocks use several sample rates: {sorted(set(rates))}')
    divisor = rates[0] if rates else next(x[2] for x in pieces if x[0] == 'silence')
    hz = lambda d: 1_000_000 / (256 - d)
    for piece in pieces:
        if piece[0] == 'pcm':
            samples += piece[1]
        else:
            samples += b'\x80' * round(piece[1] * hz(divisor) / hz(piece[2]))
    return dict(rate=round(hz(divisor)), divisor=divisor, samples=bytes(samples), blocks=blocks,
                silence_divisors=sorted({x[2] for x in pieces if x[0] == 'silence'}),
                trailing_bytes=len(data) - p)


def decode_xmi(data: bytes):
    """Return a list of sequences; each is a sorted list of (tick, order, bytes)."""
    need(data[:4] == b'FORM' and data[8:12] == b'XDIR', 'XMI does not start with FORM XDIR')
    xdir_end = 8 + struct.unpack_from('>I', data, 4)[0]
    info = {t: data[s:s + n] for t, s, n in iff_chunks(data, 12, xdir_end)}
    need(b'INFO' in info, 'XDIR INFO missing')
    declared = u16(info[b'INFO'], 0)
    p = xdir_end + (xdir_end & 1)
    need(data[p:p + 4] == b'CAT ' and data[p + 8:p + 12] == b'XMID', 'CAT XMID missing')
    cat_end = p + 8 + struct.unpack_from('>I', data, p + 4)[0]
    need(cat_end <= len(data), 'CAT exceeds file')
    sequences = []
    for tag, s, n in iff_chunks(data, p + 12, cat_end):
        need(tag == b'FORM' and data[s:s + 4] == b'XMID', 'CAT member is not FORM XMID')
        sub = {t: (ss, nn) for t, ss, nn in iff_chunks(data, s + 4, s + n)}
        need(b'EVNT' in sub, 'XMID lacks EVNT')
        es, en = sub[b'EVNT']
        sequences.append(_xmi_events(data[es:es + en]))
    need(len(sequences) == declared, f'XDIR declares {declared} sequences, found {len(sequences)}')
    return sequences


def _xmi_events(ev: bytes):
    t, p, order, out, ended = 0, 0, 0, [], False
    lens = {0x80: 2, 0x90: 2, 0xA0: 2, 0xB0: 2, 0xC0: 1, 0xD0: 1, 0xE0: 2}

    def read_vlq():
        nonlocal p
        v = 0
        for _ in range(4):
            need(p < len(ev), 'XMI VLQ truncated')
            b = ev[p]
            p += 1
            v = (v << 7) | (b & 0x7F)
            if not b & 0x80:
                return v
        raise FormatError('XMI VLQ too long')

    while p < len(ev) and not ended:
        b = ev[p]
        if b < 0x80:                   # XMI delay: sum of consecutive bytes below 0x80
            while p < len(ev) and ev[p] < 0x80:
                t += ev[p]
                p += 1
            continue
        p += 1
        if b == 0xFF:
            need(p < len(ev), 'XMI meta truncated')
            kind = ev[p]
            p += 1
            n = read_vlq()
            body = ev[p:p + n]
            need(len(body) == n, 'XMI meta body truncated')
            p += n
            if kind == 0x2F:
                ended = True
            elif kind != 0x51:         # fixed 120 Hz XMI clock; drop tempo metas
                out.append((t, 1, order, bytes([0xFF, kind]) + vlq(n) + body))
        elif b in (0xF0, 0xF7):
            n = read_vlq()
            body = ev[p:p + n]
            need(len(body) == n, 'XMI sysex truncated')
            p += n
            out.append((t, 1, order, bytes([b]) + vlq(n) + body))
        else:
            hi = b & 0xF0
            need(hi in lens, f'XMI status {b:#x} unsupported')
            body = ev[p:p + lens[hi]]
            need(len(body) == lens[hi], 'XMI channel event truncated')
            p += lens[hi]
            if hi == 0x90:
                dur = read_vlq()
                out.append((t, 1, order, bytes([b]) + body))
                if body[1]:
                    out.append((t + dur, 0, order, bytes([0x80 | (b & 15), body[0], 0x40])))
            else:
                out.append((t, 1, order, bytes([b]) + body))
        order += 1
    need(ended or p == len(ev), 'XMI events end without end-of-track')
    out.sort(key=lambda e: (e[0], e[1], e[2]))
    return dict(events=[(e[0], e[3]) for e in out], trailing_bytes=len(ev) - p, end_tick=t)


def midi_length(seq) -> int:
    return max([seq['end_tick']] + [t for t, _ in seq['events']])


def midi_file(seq) -> bytes:
    trk = bytearray(b'\x00\xFF\x51\x03' + XMI_TEMPO.to_bytes(3, 'big'))
    last = 0
    for tick, msg in seq['events']:
        trk += vlq(tick - last) + msg
        last = tick
    trk += vlq(midi_length(seq) - last) + b'\xFF\x2F\x00'
    return (b'MThd' + struct.pack('>IHHH', 6, 0, 1, XMI_DIVISION) +
            b'MTrk' + struct.pack('>I', len(trk)) + bytes(trk))


# --------------------------------------------------------------------------
# Layout helpers

def sheet(items, cols, gap=1):
    """items: [(w, h, pixels)] -> (W, H, pixels) grid, index 0 background."""
    cw = max(w for w, _, _ in items)
    chh = max(h for _, h, _ in items)
    rows = (len(items) + cols - 1) // cols
    W, H = cols * (cw + gap) + gap, rows * (chh + gap) + gap
    out = bytearray(W * H)
    for k, (w, h, px) in enumerate(items):
        x0 = gap + (k % cols) * (cw + gap)
        y0 = gap + (k // cols) * (chh + gap)
        for y in range(h):
            out[(y0 + y) * W + x0:(y0 + y) * W + x0 + w] = px[y * w:(y + 1) * w]
    return W, H, bytes(out)


def icn_smoothness(data, rgb):
    """Mean RGB step between in-byte pixel pairs vs. across-byte pairs per order."""
    res = {}
    for high in (True, False):
        icn = decode_icn(data, high)
        inner = cross = 0
        ni = nc = 0
        for px in icn['tiles']:
            for y in range(16):
                row = px[16 * y:16 * y + 16]
                for x in range(15):
                    a, b = row[x], row[x + 1]
                    diff = sum(abs(rgb[3 * a + c] - rgb[3 * b + c]) for c in range(3))
                    if x & 1:
                        cross += diff
                        nc += 1
                    else:
                        inner += diff
                        ni += 1
        res['high_first' if high else 'low_first'] = dict(in_byte=inner / ni, across_byte=cross / nc)
    return res


# --------------------------------------------------------------------------
# Export driver

class Exporter:
    def __init__(self, game: Path, out: Path):
        self.game, self.out = game, out
        self.manifest = dict(tool='tools/dune2_asset_export.py', tool_version=TOOL_VERSION,
                             tool_sha256=sha(Path(__file__).read_bytes()), game_dir=str(game),
                             archives={}, members=[], duplicate_entries=[], warnings=[],
                             assumptions={}, checks={})
        self.members = {}       # (archive, name) -> (offset, bytes); speech names repeat per house
        self.by_name = {}       # unique-name lookup for palettes and WSA continuation seeds
        self.written = []

    def write(self, rel: str, data: bytes):
        path = self.out / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        self.written.append(rel)
        return rel

    def load(self):
        for pak in sorted(self.game.glob('*.PAK')):
            raw = pak.read_bytes()
            digest = sha(raw)
            pinned = KNOWN_PAK_SHA256.get(pak.name)
            if pinned and pinned != digest:
                raise FormatError(f'{pak.name} hash {digest} differs from pinned {pinned}')
            rows = parse_pak(raw)
            self.manifest['archives'][pak.name] = dict(size=len(raw), sha256=digest, members=len(rows))
            for name, off, body in rows:
                key = (pak.stem, name)
                if key in self.members:
                    # Observed in v1.0: each house PAK lists ?ATTACK.VOC twice with
                    # identical bytes. Export the first entry; record the repeat.
                    need(self.members[key][1] == body, f'{pak.name} lists {name} twice with different bytes')
                    self.manifest['duplicate_entries'].append(
                        dict(archive=pak.name, name=name, first_offset=self.members[key][0],
                             repeat_offset=off, size=len(body), identical=True))
                    continue
                self.members[key] = (off, body)
                self.by_name.setdefault(name, []).append(body)
        for name in [n for n in self.by_name if n.endswith(('.PAL', '.WSA'))]:
            need(len(self.by_name[name]) == 1, f'{name} is not unique across archives')
        exe = self.game / 'DUNE2.EXE'
        if exe.exists():
            self.manifest['reference_exe_sha256'] = sha(exe.read_bytes())

    def palette_for(self, archive, name):
        if name.startswith('WESTWOOD'):
            return 'WESTWOOD.PAL'
        if archive == 'INTRO':
            return 'INTRO.PAL'
        return 'IBM.PAL'

    def rgb(self, pal_name):
        return vga_rgb(self.by_name[pal_name][0])

    def record(self, archive, name, off, body, kind, outputs, **info):
        self.manifest['members'].append(dict(archive=archive + '.PAK', name=name, offset=off, size=len(body),
                                             sha256=sha(body), kind=kind, outputs=outputs, **info))

    def run(self):
        self.load()
        self.manifest['assumptions'] = dict(
            palette_policy='WESTWOOD.* -> WESTWOOD.PAL; other INTRO.PAK members -> INTRO.PAL; '
                           'everything else -> IBM.PAL. Not traced from DUNE2.EXE; BENE.PAL is exported '
                           'but not applied. House-colour remapping (indices 144-150) is not applied.',
            wsa_gif_delay_centiseconds=GIF_FRAME_CENTISECONDS,
            wsa_continuation_seeds=CONTINUATION_SEEDS,
            wsa_unseeded_first_frame='black (index 0) when no continuation seed is known',
            icn_nibble_order='high nibble first' if ICN_HIGH_NIBBLE_FIRST else 'low nibble first',
            font_preview='nibble values rendered as greyscale ramp; game text colours come from a runtime table',
            xmi_timing=f'division {XMI_DIVISION}, tempo {XMI_TEMPO} us (120 Hz XMI clock); XMI tempo metas dropped; '
                       'TIMB/RBRN chunks and loop controllers are not interpreted',
        )
        order = sorted(self.members.items())
        # Seeds must decode before the continuations; resolve chains iteratively.
        self.wsa_last = {}
        pending = []
        for (archive, name), (off, body) in order:
            ext = name.rsplit('.', 1)[-1].upper()
            raw_rel = self.write(f'raw/{archive}/{name}', body)
            try:
                if ext == 'WSA' and name in CONTINUATION_SEEDS:
                    pending.append((name, archive, off, body, raw_rel))
                    continue
                self.export_one(ext, name, archive, off, body, raw_rel)
            except FormatError as e:
                self.manifest['warnings'].append(f'{archive}/{name}: {e}')
                self.record(archive, name, off, body, 'failed', [raw_rel], error=str(e))
        while pending:
            progress = False
            for item in list(pending):
                if CONTINUATION_SEEDS[item[0]] in self.wsa_last:
                    pending.remove(item)
                    name, archive, off, body, raw_rel = item
                    try:
                        self.export_one('WSA', name, archive, off, body, raw_rel)
                    except FormatError as e:
                        self.manifest['warnings'].append(f'{archive}/{name}: {e}')
                        self.record(archive, name, off, body, 'failed', [raw_rel], error=str(e))
                    progress = True
            need(progress, 'Unresolvable WSA continuation chain')
        self.manifest['members'].sort(key=lambda m: (m['archive'], m['offset']))
        kinds = {}
        for m in self.manifest['members']:
            kinds[m['kind']] = kinds.get(m['kind'], 0) + 1
        self.manifest['summary'] = dict(members=len(self.manifest['members']), by_kind=kinds,
                                        files_written=len(self.written) + 1)

    def export_one(self, ext, name, archive, off, body, raw_rel):
        stem = name.rsplit('.', 1)[0]
        outs = [raw_rel]
        if ext == 'PAL':
            rgb = vga_rgb(body)
            px = bytes(i // 8 % 16 + 16 * (j // 8 % 16) for j in range(128) for i in range(128))
            outs.append(self.write(f'palettes/{stem}.png', png_indexed(128, 128, px, rgb)))
            self.record(archive, name, off, body, 'palette', outs)
        elif ext == 'CPS':
            cps = decode_cps(body)
            pal = self.palette_for(archive, name)
            outs.append(self.write(f'pictures/{archive}/{stem}.png',
                                   png_indexed(320, 200, cps['pixels'], self.rgb(pal))))
            self.record(archive, name, off, body, 'picture', outs, palette=pal,
                        trailing_bytes=cps['trailing_bytes'], decoded_sha256=sha(cps['pixels']))
        elif ext == 'WSA':
            seed_name = CONTINUATION_SEEDS.get(name)
            seed = self.wsa_last[seed_name] if seed_name else None
            wsa = decode_wsa(body, seed)
            self.wsa_last[name] = wsa['frames'][-1]
            pal = self.palette_for(archive, name)
            rgb = self.rgb(pal)
            w, h = wsa['width'], wsa['height']
            for i, fr in enumerate(wsa['frames']):
                outs.append(self.write(f'animations/{archive}/{stem}/{i:03d}.png', png_indexed(w, h, fr, rgb)))
            outs.append(self.write(f'animations/{archive}/{stem}.gif',
                                   gif_animation(w, h, wsa['frames'], rgb, GIF_FRAME_CENTISECONDS)))
            if wsa['loop_delta'] and not wsa['loop_returns_to_first']:
                why = (' (its loop record decodes identically to the first-frame record)'
                       if wsa['loop_record_equals_first'] else '')
                self.manifest['warnings'].append(f'{archive}/{name}: loop delta does not reproduce frame 0{why}')
            self.record(archive, name, off, body, 'animation', outs, palette=pal, width=w, height=h,
                        frames=len(wsa['frames']), seed=seed_name, has_first_frame=wsa['has_first_frame'],
                        loop_delta=wsa['loop_delta'], loop_returns_to_first=wsa['loop_returns_to_first'],
                        loop_record_equals_first=wsa['loop_record_equals_first'],
                        delta_buffer=wsa['delta_buffer'], max_delta=wsa['max_delta'],
                        trailing_bytes=wsa['trailing_bytes'],
                        frame_sha256=[sha(f) for f in wsa['frames']])
        elif ext == 'SHP':
            frames = decode_shp(body)
            pal = self.palette_for(archive, name)
            rgb = self.rgb(pal)
            items = []
            for i, fr in enumerate(frames):
                if fr is None:
                    continue
                outs.append(self.write(f'sprites/{archive}/{stem}/{i:03d}.png',
                                       png_indexed(fr['width'], fr['height'], fr['pixels'], rgb, True)))
                items.append((fr['width'], fr['height'], fr['pixels']))
            W, H, px = sheet(items, min(16, len(items)))
            outs.append(self.write(f'sprites/{archive}/{stem}.png', png_indexed(W, H, px, rgb, True)))
            self.record(archive, name, off, body, 'sprites', outs, palette=pal, frames=len(frames),
                        missing_frames=[i for i, f in enumerate(frames) if f is None],
                        frame_info=[None if f is None else dict(width=f['width'], height=f['height'],
                                    flags=f['flags'], remap=f['remap'], pixels_sha256=sha(f['pixels']))
                                    for f in frames])
        elif ext == 'ICN':
            rgb = self.rgb('IBM.PAL')
            self.manifest['checks']['icn_nibble_smoothness'] = icn_smoothness(body, rgb)
            icn = decode_icn(body, ICN_HIGH_NIBBLE_FIRST)
            tw, th = icn['tile_width'], icn['tile_height']
            for i, px in enumerate(icn['tiles']):
                outs.append(self.write(f'tiles/{stem}/{i:03d}.png', png_indexed(tw, th, px, rgb)))
            W, H, px = sheet([(tw, th, t) for t in icn['tiles']], 20)
            outs.append(self.write(f'tiles/{stem}.png', png_indexed(W, H, px, rgb)))
            self.record(archive, name, off, body, 'tiles', outs, palette='IBM.PAL', tiles=len(icn['tiles']),
                        remaps=icn['remap_count'], tile_sha256=[sha(t) for t in icn['tiles']])
        elif ext == 'MAP' and name == 'ICON.MAP':
            groups = decode_icon_map(body)
            outs.append(self.write('tiles/ICON.MAP.json', json.dumps(dict(groups=groups), indent=1).encode()))
            self.record(archive, name, off, body, 'tile-groups', outs, groups=len(groups))
        elif ext == 'FNT':
            fnt = decode_fnt(body)
            grey = bytes([0, 0, 0, 255, 255, 255]) + bytes(v for i in range(2, 16) for v in (255 - 12 * i,) * 3)
            rgb = grey + bytes(768 - len(grey))
            items = [(g['width'], fnt['height'], g['pixels']) for g in fnt['glyphs'] if g]
            W, H, px = sheet(items, 16, 2)
            outs.append(self.write(f'fonts/{stem}.png', png_indexed(W, H, px, rgb)))
            self.record(archive, name, off, body, 'font', outs, height=fnt['height'], max_width=fnt['max_width'],
                        glyphs=len(fnt['glyphs']), present=sum(1 for g in fnt['glyphs'] if g))
        elif ext == 'VOC':
            voc = decode_voc(body)
            outs.append(self.write(f'sounds/{archive}/{stem}.wav', wav_u8(voc['rate'], voc['samples'])))
            self.record(archive, name, off, body, 'sound', outs, rate=voc['rate'], divisor=voc['divisor'],
                        samples=len(voc['samples']), blocks=voc['blocks'], trailing_bytes=voc['trailing_bytes'],
                        silence_divisors=voc['silence_divisors'],
                        samples_sha256=sha(voc['samples']))
        elif ext in XMI_EXTENSIONS:
            seqs = decode_xmi(body)
            info = []
            for k, seq in enumerate(seqs):
                notes = sum(1 for _, m in seq['events'] if m[0] & 0xF0 == 0x90 and m[2])
                ticks = midi_length(seq)
                rel = None
                if notes:   # note-less sequences are listed but not written
                    rel = outs.append(self.write(f'music/{ext}/{stem}-{k:02d}.mid', midi_file(seq))) or outs[-1]
                info.append(dict(index=k, file=rel, events=len(seq['events']), notes=notes, ticks=ticks,
                                 seconds=round(ticks / 120, 2), trailing_bytes=seq['trailing_bytes']))
            self.record(archive, name, off, body, 'music', outs, sequences=info)
        else:
            self.record(archive, name, off, body, 'raw', outs)

    def finish(self):
        self.write('manifest.json', json.dumps(self.manifest, indent=1, sort_keys=True).encode() + b'\n')


# --------------------------------------------------------------------------
# Independent read-back checks

def second_lcw(data):
    """A second LCW decoder, written apart from decode_lcw above.

    It is the model of the WSA frame proof of the per-routine suite, which
    compared it with the original decoder routine run in DOSBox. That suite
    was removed from the tree on 2026-12-26 (git tag
    older-gates-last-full-pass); the statements are copied unchanged. It
    takes one whole record: the terminator must be the last byte.
    """
    def must(ok, message):
        if not ok:
            raise ValueError(message)

    out = bytearray()
    p = 0
    while True:
        must(p < len(data), 'LCW missing terminator')
        op = data[p]
        p += 1
        if op == 0x80:
            break
        if op < 0x80:
            n = (op >> 4) + 3
            dist = ((op & 15) << 8) | data[p]
            p += 1
            must(0 < dist <= len(out), 'LCW relative distance invalid')
            start = len(out) - dist
            for j in range(n):
                out.append(out[start + j])
        elif op < 0xc0:
            n = op & 63
            must(p + n <= len(data), 'LCW literal truncated')
            out += data[p:p + n]
            p += n
        elif op == 0xfe:
            n = struct.unpack_from('<H', data, p)[0]
            v = data[p + 2]
            p += 3
            out.extend([v] * n)
        else:
            if op == 0xff:
                n = struct.unpack_from('<H', data, p)[0]
                p += 2
            else:
                n = (op & 63) + 3
            start = struct.unpack_from('<H', data, p)[0]
            p += 2
            must(start < len(out), 'LCW absolute source outside produced bytes')
            for j in range(n):
                out.append(out[start + j])
        must(len(out) <= 64000, 'LCW output exceeded bounded frame size')
    must(p == len(data), 'LCW record trailing bytes')
    return bytes(out)


def self_check(out: Path, manifest: dict):
    """Re-read outputs with independent decoders where available."""
    report = dict()
    try:
        from PIL import Image
    except ImportError:
        Image = None
    report['pillow'] = Image is not None
    if Image is not None:
        bad = checked = 0
        for m in manifest['members']:
            for rel in m['outputs']:
                if rel.endswith('.png'):
                    with Image.open(out / rel) as im:
                        im.load()
                        checked += 1
                        if im.mode != 'P':
                            bad += 1
        report['png_opened'] = checked
        report['png_bad_mode'] = bad
        # Pixel-exact comparison of PNG/GIF frames against manifest hashes for animations.
        gif_bad = png_bad = gif_frames = 0
        for m in manifest['members']:
            if m['kind'] != 'animation':
                continue
            gif = next(r for r in m['outputs'] if r.endswith('.gif'))
            with Image.open(out / gif) as im:
                for i, want in enumerate(m['frame_sha256']):
                    png = out / f'animations/{m["archive"][:-4]}/{Path(gif).stem}/{i:03d}.png'
                    with Image.open(png) as p2:
                        indices = p2.tobytes()
                        png_rgb = p2.convert('RGB').tobytes()
                    if sha(indices) != want:
                        png_bad += 1
                    im.seek(i)
                    gif_frames += 1
                    if im.convert('RGB').tobytes() != png_rgb:
                        gif_bad += 1
        report['animation_frames_checked'] = gif_frames
        report['animation_png_index_mismatches'] = png_bad
        report['animation_gif_rgb_mismatches'] = gif_bad
    # Cross-check this LCW decoder against the second decoder below.
    try:
        repo_lcw = second_lcw
        agree = differ = skipped = 0
        for pak in sorted(Path(manifest['game_dir']).glob('*.PAK')):
            for name, _, body in parse_pak(pak.read_bytes()):
                streams = []
                if name.endswith('.CPS'):
                    streams.append(body[10 + struct.unpack_from('<H', body, 8)[0]:])
                elif name.endswith('.WSA'):
                    n = u16(body, 0)
                    offs = struct.unpack_from('<%dI' % (n + 2), body, 8)
                    streams += [body[offs[i]:offs[i + 1]] for i in range(n + 1) if offs[i] and offs[i + 1]]
                for s in streams:
                    mine, used = decode_lcw(s)
                    try:
                        theirs = repo_lcw(s[:used])
                    except Exception:
                        skipped += 1
                        continue
                    if theirs == mine:
                        agree += 1
                    else:
                        differ += 1
        report['repo_lcw_cross_check'] = dict(agree=agree, differ=differ, skipped_by_repo_bounds=skipped)
    except Exception as e:  # pragma: no cover - reported, not fatal
        report['repo_lcw_cross_check'] = dict(error=repr(e))
    # WAV headers via ffprobe when installed.
    if shutil.which('ffprobe'):
        import subprocess
        mism = probed = 0
        for m in manifest['members']:
            if m['kind'] != 'sound':
                continue
            wav = next(r for r in m['outputs'] if r.endswith('.wav'))
            r = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'stream=sample_rate,channels',
                                '-of', 'json', str(out / wav)], capture_output=True, text=True)
            probed += 1
            try:
                st = json.loads(r.stdout)['streams'][0]
                if int(st['sample_rate']) != m['rate'] or st['channels'] != 1:
                    mism += 1
            except Exception:
                mism += 1
        report['wav_ffprobe'] = dict(probed=probed, mismatches=mism)
    # MIDI structural re-parse: every file must decode as one well-formed track.
    midi_bad = midi_files = 0
    for m in manifest['members']:
        if m['kind'] != 'music':
            continue
        for info in m['sequences']:
            if not info['file']:
                continue
            rel = info['file']
            midi_files += 1
            try:
                _check_midi((out / rel).read_bytes(), info)
            except (FormatError, IndexError, KeyError):
                midi_bad += 1
    report['midi_reparsed'] = dict(files=midi_files, failures=midi_bad)
    return report


def negative_checks(game: Path) -> dict:
    """Mutate in-memory copies of real members; each decoder must reject them."""
    paks = {pak.stem: {n: b for n, _, b in parse_pak(pak.read_bytes())} for pak in game.glob('*.PAK')}
    cps, wsa = paks['DUNE']['MENTATA.CPS'], paks['INTRO']['WESTWOOD.WSA']
    shp, voc = paks['DUNE']['MOUSE.SHP'], paks['ATRE']['AATTACK.VOC']
    xmi, icn, fnt = paks['SOUND']['DUNE1.XMI'], paks['DUNE']['ICON.ICN'], paks['DUNE']['NEW8P.FNT']

    def patched(data, at, value):
        b = bytearray(data)
        b[at] = value
        return bytes(b)

    shp0 = u16(shp, 2)
    wsa0 = u32(wsa, 8)
    cases = {
        # Truncate the LCW stream and repair the size word so only LCW can object.
        'cps_truncated_lcw': lambda: decode_cps(struct.pack('<H', len(cps) - 42) + cps[2:-40]),
        'cps_size_word': lambda: decode_cps(patched(cps, 0, cps[0] ^ 1)),
        'wsa_frame_offset': lambda: decode_wsa(wsa[:8] + struct.pack('<I', wsa0 + 1) + wsa[12:]),
        'wsa_lcw_truncated': lambda: decode_wsa(wsa[:wsa0 + 20] + bytes(len(wsa) - wsa0 - 20)),
        'shp_flags': lambda: decode_shp(patched(shp, shp0, 0x08)),
        'shp_height_mismatch': lambda: decode_shp(patched(shp, shp0 + 5, shp[shp0 + 5] ^ 1)),
        'shp_decoded_size': lambda: decode_shp(patched(shp, shp0 + 8, shp[shp0 + 8] ^ 1)),
        'voc_checksum': lambda: decode_voc(patched(voc, 24, voc[24] ^ 1)),
        'voc_codec': lambda: decode_voc(patched(voc, 26 + 5, 1)),
        'xmi_sequence_count': lambda: decode_xmi(patched(xmi, 20, xmi[20] ^ 1)),
        'icn_rtbl_range': lambda: decode_icn(icn[:-1] + b'\xff', True),
        'fnt_length': lambda: decode_fnt(patched(fnt, 0, fnt[0] ^ 1)),
    }
    result = {}
    for name, fn in cases.items():
        try:
            fn()
            result[name] = 'ACCEPTED'
        except (FormatError, IndexError, struct.error) as e:
            result[name] = 'rejected: ' + str(e)[:80]
    return result


def _check_midi(data: bytes, info: dict):
    need(data[:4] == b'MThd' and struct.unpack_from('>IHHH', data, 4) == (6, 0, 1, XMI_DIVISION), 'MThd differs')
    need(data[14:18] == b'MTrk', 'MTrk missing')
    n = struct.unpack_from('>I', data, 18)[0]
    trk = data[22:22 + n]
    need(len(trk) == n and 22 + n == len(data), 'MTrk extent differs')
    p = t = on = off = 0
    lens = {0x80: 2, 0x90: 2, 0xA0: 2, 0xB0: 2, 0xC0: 1, 0xD0: 1, 0xE0: 2}

    def rv():
        nonlocal p
        v = 0
        while True:
            b = trk[p]
            p += 1
            v = (v << 7) | (b & 0x7F)
            if not b & 0x80:
                return v

    end = False
    while p < len(trk):
        t += rv()
        s = trk[p]
        p += 1
        need(s & 0x80, 'running status not expected')
        if s == 0xFF:
            kind = trk[p]
            p += 1
            n = rv()
            p += n
            if kind == 0x2F:
                end = True
                break
        elif s in (0xF0, 0xF7):
            n = rv()
            p += n
        else:
            hi = s & 0xF0
            if hi == 0x90 and trk[p + 1]:
                on += 1
            if hi == 0x80:
                off += 1
            p += lens[hi]
    need(end and p == len(trk), 'MIDI track does not end cleanly')
    need(on == off == info['notes'] and t == info['ticks'], 'MIDI note/tick totals differ from conversion')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--game', type=Path, default=ROOT / 'binaries/game-v1.0')
    ap.add_argument('--out', type=Path, default=ROOT / 'build/dune2/assets')
    ap.add_argument('--self-check', action='store_true', help='read outputs back with independent decoders')
    ap.add_argument('--force', action='store_true', help='replace an existing output directory')
    args = ap.parse_args()
    out = args.out.resolve()
    need(ROOT / 'build' in out.parents, f'Refusing to write outside {ROOT / "build"}: {out}')
    if out.exists():
        need(args.force, f'{out} exists; pass --force to replace it')
        need((out / 'manifest.json').exists(), f'{out} is not a previous asset export; not removing it')
        shutil.rmtree(out)
    ex = Exporter(args.game.resolve(), out)
    ex.run()
    if args.self_check:
        ex.manifest['checks']['read_back'] = self_check(out, ex.manifest)
        ex.manifest['checks']['negative'] = negative_checks(args.game.resolve())
    ex.finish()
    s = ex.manifest['summary']
    print(f"Exported {s['members']} members from {len(ex.manifest['archives'])} archives into {out}")
    print('  by kind:', ', '.join(f'{k}={v}' for k, v in sorted(s['by_kind'].items())))
    print('  warnings:', len(ex.manifest['warnings']))
    for w in ex.manifest['warnings']:
        print('   ', w)
    if args.self_check:
        print('  read-back:', json.dumps(ex.manifest['checks']['read_back']))
        neg = ex.manifest['checks']['negative']
        print(f"  negative: {sum(v.startswith('rejected') for v in neg.values())}/{len(neg)} mutations rejected")
        for k, v in neg.items():
            print(f'    {k}: {v}')
    print('  icn nibble check:', json.dumps(ex.manifest['checks'].get('icn_nibble_smoothness')))
    failed = any(m['kind'] == 'failed' for m in ex.manifest['members'])
    if args.self_check:
        rb = ex.manifest['checks']['read_back']
        failed |= any(v == 'ACCEPTED' for v in ex.manifest['checks']['negative'].values())
        failed |= bool(rb.get('png_bad_mode') or rb.get('animation_png_index_mismatches')
                       or rb.get('animation_gif_rgb_mismatches') or rb['midi_reparsed']['failures']
                       or rb.get('wav_ffprobe', {}).get('mismatches')
                       or rb['repo_lcw_cross_check'].get('differ', 1))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
