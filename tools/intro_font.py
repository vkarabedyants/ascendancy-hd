"""Adds Ukrainian capitals to Ascendancy's intro subtitle font (intro.fnt).

The font is 39 px tall, capitals sit on rows 13..31. Pixel values: 246..254 = letter body with a
vertical colour gradient (index grows with the row), 240..245 = dark anti-aliasing and drop shadow,
255 = transparent. New letters are rendered from a TrueType serif and recoloured with that scheme.
Lowercase codes reuse the capitals, as the original font does with Latin small caps.
Usage: python intro_font.py <intro.fnt in> <intro.fnt out> <ttf> [sheet.png]
"""
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

CAP_TOP, BASELINE = 13, 31
UNIQUE = 'БГҐДЄЖЗИЙЇЛПУФЦЧШЩЬЮЯ'
SHARED = {'А': 'A', 'В': 'B', 'Е': 'E', 'І': 'I', 'К': 'K', 'М': 'M', 'Н': 'H', 'О': 'O', 'Р': 'P',
          'С': 'C', 'Т': 'T', 'Х': 'X'}


def cp1251(ch):
    return ch.encode('cp1251')[0]


def read_fnt(data):
    magic, count, height, transparent = struct.unpack_from('<4I', data, 0)
    glyphs = []
    for i in range(count):
        off = struct.unpack_from('<I', data, 16 + i * 4)[0]
        width = struct.unpack_from('<I', data, off)[0]
        glyphs.append({'width': width, 'pixels': bytes(data[off + 4: off + 4 + width * height])})
    return {'magic': magic, 'height': height, 'transparent': transparent, 'glyphs': glyphs}


def write_fnt(font):
    count = len(font['glyphs'])
    header = bytearray(struct.pack('<4I', font['magic'], count, font['height'], font['transparent']) + bytes(count * 4))
    body = bytearray()
    written = {}
    for i, g in enumerate(font['glyphs']):
        key = id(g)
        if key not in written:
            written[key] = len(header) + len(body)
            body += struct.pack('<I', g['width']) + g['pixels']
        struct.pack_into('<I', header, 16 + i * 4, written[key])
    return bytes(header + body)


def body_index(row):
    # Matches the original gradient: row 14 -> 247 ... row 31 -> 253.
    t = (row - 14) / (BASELINE - 14)
    return max(246, min(254, round(247 + t * 6)))


def render_letter(ch, ttf, height, transparent, ss=4):
    probe = ImageFont.truetype(ttf, 100)
    cap = probe.getbbox('H')
    size = 100 * (BASELINE - CAP_TOP + 1) / (cap[3] - cap[1])
    font = ImageFont.truetype(ttf, round(size * ss))
    left, top, right, bottom = font.getbbox(ch)
    h_top = font.getbbox('H')[1]
    width = (right - left) // ss + 4
    img = Image.new('L', (width * ss, height * ss), 0)
    # Place so that the top of 'H' lands on CAP_TOP.
    ImageDraw.Draw(img).text((2 * ss - left, CAP_TOP * ss - h_top), ch, fill=255, font=font)
    cov = img.resize((width, height), Image.BOX)
    c = [[cov.getpixel((x, y)) / 255 for x in range(width)] for y in range(height)]
    body = [[c[y][x] >= 0.45 for x in range(width)] for y in range(height)]
    out = bytearray([transparent]) * (width * height)
    for y in range(height):
        for x in range(width):
            if body[y][x]:
                v = body_index(y)
            elif y > 0 and body[y - 1][x]:
                v = 244  # shadow below
            elif x > 0 and body[y][x - 1]:
                v = 243  # shadow to the right
            elif c[y][x] >= 0.12:
                v = 242  # anti-aliased edge
            else:
                continue
            out[y * width + x] = v
    return {'width': width, 'pixels': bytes(out)}


def sheet(font, chars, path, scale=3):
    pal = {i: (60 + (i - 240) * 12,) * 3 for i in range(240, 246)}
    pal.update({i: (40 + (i - 246) * 25, 160, 200 - (i - 246) * 15) for i in range(246, 255)})
    glyphs = [font['glyphs'][ord(ch) if ord(ch) < 128 else cp1251(ch)] for ch in chars]
    w = sum(g['width'] for g in glyphs) + 2 * len(glyphs)
    img = Image.new('RGB', (w, font['height']), (20, 20, 30))
    x0 = 0
    for g in glyphs:
        for y in range(font['height']):
            for x in range(g['width']):
                v = g['pixels'][y * g['width'] + x]
                if v != font['transparent']:
                    img.putpixel((x0 + x, y), pal.get(v, (255, 0, 255)))
        x0 += g['width'] + 2
    img.resize((w * scale, font['height'] * scale), Image.NEAREST).save(path)


def main():
    src, dst, ttf = sys.argv[1:4]
    font = read_fnt(open(src, 'rb').read())
    empty = {'width': 0, 'pixels': b''}
    while len(font['glyphs']) < 256:
        font['glyphs'].append(empty)
    for ch, latin in SHARED.items():
        font['glyphs'][cp1251(ch)] = font['glyphs'][ord(latin)]
    for ch in UNIQUE:
        font['glyphs'][cp1251(ch)] = render_letter(ch, ttf, font['height'], font['transparent'])
    for ch in SHARED.keys() | set(UNIQUE):
        font['glyphs'][cp1251(ch.lower())] = font['glyphs'][cp1251(ch)]
    data = write_fnt(font)
    open(dst, 'wb').write(data)
    print(f'{dst}: {len(data)} bytes')
    if len(sys.argv) > 4:
        sheet(font, 'ABCDEHIOPT ' + 'АБВГҐДЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯ', sys.argv[4])


if __name__ == '__main__':
    main()
