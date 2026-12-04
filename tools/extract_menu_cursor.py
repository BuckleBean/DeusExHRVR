"""Extract only DXHRDC's menu arrow into a local cache; never modify game files.

Usage: python tools/extract_menu_cursor.py GAME_DIRECTORY OUTPUT.cursor
The output belongs beside DeusExHRVR.ini as DeusExHRVR-menu.cursor at installation.
No Pillow, archive tools or other dependencies are required.
"""
import argparse
import pathlib
import struct
import zlib


def u32(data, at):
    return struct.unpack_from('<I', data, at)[0]


def align(n):
    return (n + 15) & ~15


def arrow_texture(game):
    name = b'pc-w\\globalscaleformdatabase.drm'
    crc = zlib.crc32(bytes(int(f'{x:08b}'[::-1], 2) for x in name))
    key = int(f'{crc:032b}'[::-1], 2)
    with (game / 'BIGFILE.000').open('rb') as f:
        f.seek(68)
        count = u32(f.read(4), 0)
        if not 0 < count <= 2_000_000:
            raise ValueError('Invalid archive index')
        index = f.read(count * 20)
    if len(index) != count * 20:
        raise ValueError('Truncated archive index')
    entries = [struct.unpack_from('<4I', index, count*4+i*16)
               for i in range(count) if u32(index, i*4) == key]
    size, offset, _, _ = next(e for e in entries if e[2] & 0xbfff0001 == 0xbfff0001)
    if size > 64*1024*1024:
        raise ValueError('Unexpected menu archive size')
    segment, position = divmod(offset*2048, 0x7ff00000)
    with (game / f'BIGFILE.{segment:03d}').open('rb') as f:
        f.seek(position)
        packed = f.read(size)
    if len(packed) != size or packed[:4] != b'CDRM':
        raise ValueError('Unsupported menu archive')
    blocks = u32(packed, 8)
    if not 0 < blocks <= 16384:
        raise ValueError('Invalid block count')
    cursor = align(16+blocks*8)
    parts = []
    total = 0
    for i in range(blocks):
        info, size = struct.unpack_from('<II', packed, 16+i*8)
        expected = info >> 8
        total += align(expected)
        if total > 128*1024*1024 or cursor+size > len(packed):
            raise ValueError('Invalid block size')
        part = packed[cursor:cursor+size]
        cursor += align(size)
        if info & 255 == 2:
            inflater = zlib.decompressobj()
            part = inflater.decompress(part, expected+1)
            if not inflater.eof:
                raise ValueError('Invalid compressed block')
        elif info & 255 != 1:
            raise ValueError('Unsupported block compression')
        if len(part) != expected:
            raise ValueError('Block length mismatch')
        parts.extend((part, bytes(align(len(part))-len(part))))
    data = b''.join(parts)
    count = u32(data, 24)
    if count > 65536:
        raise ValueError('Invalid section count')
    cursor = align(32+count*20+u32(data, 4)+u32(data, 8))
    for i in range(count):
        h = 32+i*20
        size, reloc = u32(data, h), u32(data, h+8) >> 8
        cursor = align(cursor+reloc)
        payload = data[cursor:cursor+size]
        cursor = align(cursor+size)
        if u32(data, h+12) == 9545 and payload[:8] == b'PCD9DXT5':
            if struct.unpack_from('<HH', payload, 16) != (128, 128) or len(payload) < 28+16384:
                raise ValueError('Unexpected arrow texture layout')
            return payload[28:28+16384]
    raise ValueError('Verified arrow texture not found')


def decode(dxt):
    out = bytearray(128*128*4)
    for block in range(1024):
        p = dxt[block*16:block*16+16]
        a0, a1 = p[:2]
        alphas = [a0, a1]
        if a0 > a1:
            alphas += [((7-i)*a0+i*a1)//7 for i in range(1, 7)]
        else:
            alphas += [((5-i)*a0+i*a1)//5 for i in range(1, 5)] + [0, 255]
        abits = int.from_bytes(p[2:8], 'little')
        c0, c1, bits = struct.unpack_from('<HHI', p, 8)
        def rgb(c):
            r, g, b = c >> 11, (c >> 5) & 63, c & 31
            return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))
        colors = [rgb(c0), rgb(c1)]
        colors += [tuple((2*a+b)//3 for a, b in zip(*colors)),
                   tuple((a+2*b)//3 for a, b in zip(*colors))]
        for i in range(16):
            x, y = (block % 32)*4+i % 4, (block // 32)*4+i // 4
            r, g, b = colors[(bits >> (2*i)) & 3]
            out[(y*128+x)*4:(y*128+x)*4+4] = bytes((b, g, r, alphas[(abits >> (3*i)) & 7]))
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=pathlib.Path)
    parser.add_argument('output', type=pathlib.Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('Output already exists; choose a new output path')
    pixels = decode(arrow_texture(args.game))
    args.output.write_bytes(b'DXHRCSR1'+pixels)
    print(f'Extracted native menu arrow, 128 x 128: {args.output}')
