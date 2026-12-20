#!/usr/bin/env python3
"""Reject PNG artwork whose pixels the renderer would turn into holes or shadows.

The SDL renderers treat exact colours as keys:
- an opaque RGB image (no alpha channel) uses pure cyan (0,255,255) as its colour key;
- an indexed image without transparency keys an exact cyan palette entry, a
  magenta (255,0,255) first entry, and the Heroes III DEF palette colours below.
RGBA, grey and grey+alpha images carry their own alpha and have no key.

Checks every PNG payload of an NHART package (default: the shipped pack) or the
PNG files given with --files, for example a portrait export before packing.
Needs only the standard library. BMP/PCX/DEF payloads are original-format
resources and are not checked here.
"""
import argparse
import json
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / 'Mods/new-horizons/NewHorizons.nhart'
CYAN = (0, 255, 255)
# clientsdl3/render/ScalableImage.cpp sourcePalette: transparency, shadows, selection.
DEF_KEYS = frozenset({CYAN, (255, 150, 255), (255, 100, 255), (255, 50, 255), (255, 0, 255),
                      (255, 255, 0), (180, 0, 255), (0, 255, 0)})
# Deliberately keyed Academy town building masks: cyan marks the transparent area.
INTENTIONAL = frozenset('DATA/%s%s.png' % (town, name) for town in ('TO', 'TZ')
                        for name in ('CSM501', 'SMAGSW1', 'SMAGSW2', 'SMAGSW3', 'SMAGSW4', 'SMAGSW5'))


def _chunks(data):
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('not a PNG')
    position = 8
    while position + 8 <= len(data):
        length, kind = struct.unpack('>I4s', data[position:position + 8])
        yield kind, data[position + 8:position + 8 + length]
        position += 12 + length
        if kind == b'IEND':
            return
    raise ValueError('truncated PNG')


def _unfilter(raw, width, height, bpp, rowbytes):
    out = bytearray(height * rowbytes)
    previous = bytearray(rowbytes)
    position = 0
    for y in range(height):
        kind = raw[position]
        line = bytearray(raw[position + 1:position + 1 + rowbytes])
        position += 1 + rowbytes
        if kind == 1:
            for x in range(bpp, rowbytes):
                line[x] = (line[x] + line[x - bpp]) & 255
        elif kind == 2:
            line = bytearray((a + b) & 255 for a, b in zip(line, previous))
        elif kind == 3:
            for x in range(rowbytes):
                left = line[x - bpp] if x >= bpp else 0
                line[x] = (line[x] + ((left + previous[x]) >> 1)) & 255
        elif kind == 4:
            for x in range(rowbytes):
                a = line[x - bpp] if x >= bpp else 0
                b = previous[x]
                c = previous[x - bpp] if x >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        elif kind != 0:
            raise ValueError('invalid PNG filter')
        out[y * rowbytes:(y + 1) * rowbytes] = line
        previous = line
    return out


def key_colour_problems(data):
    """Return a list of human-readable problems; empty when the PNG is safe."""
    header, palette, transparency, compressed = None, None, None, []
    for kind, body in _chunks(data):
        if kind == b'IHDR':
            header = struct.unpack('>IIBBBBB', body)
        elif kind == b'PLTE':
            palette = [tuple(body[i:i + 3]) for i in range(0, len(body) - 2, 3)]
        elif kind == b'tRNS':
            transparency = body
        elif kind == b'IDAT':
            compressed.append(body)
    if header is None:
        raise ValueError('PNG without header')
    width, height, depth, colour_type, _, _, interlace = header
    if colour_type in (0, 4, 6) or (colour_type == 2 and transparency):
        return []  # own alpha (or a grey/explicit tRNS key chosen by the author): no renderer key
    if colour_type == 3 and transparency:
        return []  # transparent palettes are expanded to RGBA
    if interlace or depth != 8 and colour_type == 2:
        return ['unsupported interlaced or 16-bit image; export 8-bit non-interlaced PNG']
    if colour_type == 2:
        pixels = _unfilter(zlib.decompress(b''.join(compressed)), width, height, 3, width * 3)
        count = sum(1 for i in range(0, len(pixels), 3) if pixels[i:i + 3] == b'\x00\xff\xff')
        return ['%d opaque pixel(s) are pure cyan (0,255,255), the RGB colour key' % count] if count else []
    if colour_type == 3:
        rowbytes = (width * depth + 7) // 8
        rows = _unfilter(zlib.decompress(b''.join(compressed)), width, height, 1, rowbytes)
        used = set()
        per_byte = 8 // depth
        for y in range(height):
            line = rows[y * rowbytes:(y + 1) * rowbytes]
            for x in range(width):
                byte = line[x // per_byte]
                shift = 8 - depth * (x % per_byte + 1)
                used.add((byte >> shift) & ((1 << depth) - 1))
        problems = []
        keyed = sorted({palette[index] for index in used if palette[index] in DEF_KEYS})
        if keyed:
            problems.append('used palette colour(s) %s are renderer keys' % ', '.join(map(str, keyed)))
        if palette and palette[0] == (255, 0, 255):
            problems.append('palette entry 0 is magenta, which turns entries 0, 1 and 4 into transparency/shadow')
        return problems
    raise ValueError('unknown PNG colour type')


def check_archive(archive):
    sys.path.insert(0, str(ROOT / 'tools'))
    import nhart
    result = nhart.verify(archive)
    failures = {}
    with Path(archive).open('rb') as stream:
        for row in result['entries']:
            name = row['resource']
            if not name.lower().endswith('.png') or name in INTENTIONAL:
                continue
            stream.seek(row['offset'])
            problems = key_colour_problems(stream.read(row['size']))
            if problems:
                failures[name] = problems
    return failures


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('archive', nargs='?', type=Path, default=ARCHIVE)
    parser.add_argument('--files', nargs='+', type=Path, help='check loose PNG files instead of an archive')
    args = parser.parse_args(argv)
    if args.files:
        failures = {str(path): problems for path in args.files
                    if (problems := key_colour_problems(path.read_bytes()))}
    else:
        failures = check_archive(args.archive)
    print(json.dumps({'keyColourFailures': failures}, indent=2, sort_keys=True))
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
