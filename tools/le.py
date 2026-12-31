"""Loader for DOS4GW Linear Executables (LE): builds relocated object images and disassembles with Capstone."""
import struct
import sys

import capstone


class LE:
    def __init__(self, path):
        data = open(path, 'rb').read()
        self.data = data
        le = struct.unpack_from('<I', data, 0x3C)[0]
        if data[le:le + 2] != b'LE':
            raise ValueError('not an LE executable')
        u32 = lambda off: struct.unpack_from('<I', data, le + off)[0]
        self.le = le
        self.page_size = u32(0x28)
        self.last_page = u32(0x2C)
        self.num_pages = u32(0x14)
        self.eip_obj, self.eip = u32(0x18), u32(0x1C)
        obj_tab, num_obj = u32(0x40), u32(0x44)
        page_tab = u32(0x48)
        fix_page_tab, fix_rec_tab = u32(0x68), u32(0x6C)
        data_pages = u32(0x80)

        pages = []
        for i in range(self.num_pages):
            e = data[le + page_tab + i * 4: le + page_tab + i * 4 + 4]
            pages.append((e[0] << 16) | (e[1] << 8) | e[2])

        self.objects = []
        for i in range(num_obj):
            vsize, base, flags, pidx, pcount, _ = struct.unpack_from('<6I', data, le + obj_tab + i * 24)
            img = bytearray(vsize)
            for p in range(pcount):
                pn = pages[pidx - 1 + p]
                size = self.last_page if pidx - 1 + p == self.num_pages - 1 else self.page_size
                src = data[data_pages + (pn - 1) * self.page_size: data_pages + (pn - 1) * self.page_size + size]
                img[p * self.page_size: p * self.page_size + len(src)] = src[:max(0, vsize - p * self.page_size)]
            self.objects.append({'base': base, 'size': vsize, 'flags': flags, 'pidx': pidx, 'pcount': pcount, 'img': img})

        self.fixups = 0
        for oi, obj in enumerate(self.objects):
            for p in range(obj['pcount']):
                page = obj['pidx'] - 1 + p
                start = u32(fix_page_tab + page * 4)
                end = u32(fix_page_tab + (page + 1) * 4)
                pos = le + fix_rec_tab + start
                stop = le + fix_rec_tab + end
                while pos < stop:
                    src, flags = data[pos], data[pos + 1]
                    pos += 2
                    if src & 0x20:
                        count = data[pos]; pos += 1
                    else:
                        srcoffs = [struct.unpack_from('<h', data, pos)[0]]; pos += 2
                    if flags & 0x03 != 0:
                        raise ValueError(f'unsupported fixup target type {flags & 3}')
                    if flags & 0x40:
                        tobj = struct.unpack_from('<H', data, pos)[0]; pos += 2
                    else:
                        tobj = data[pos]; pos += 1
                    toff = 0
                    if src & 0x0F != 0x02:
                        if flags & 0x10:
                            toff = struct.unpack_from('<I', data, pos)[0]; pos += 4
                        else:
                            toff = struct.unpack_from('<H', data, pos)[0]; pos += 2
                    if src & 0x20:
                        srcoffs = list(struct.unpack_from(f'<{count}h', data, pos)); pos += 2 * count
                    target = self.objects[tobj - 1]['base'] + toff
                    for so in srcoffs:
                        off = p * self.page_size + so
                        kind = src & 0x0F
                        if kind == 0x07 and 0 <= off <= obj['size'] - 4:
                            struct.pack_into('<I', obj['img'], off, target)
                            self.fixups += 1
                        elif kind == 0x08 and 0 <= off <= obj['size'] - 4:
                            rel = target - (obj['base'] + off + 4)
                            struct.pack_into('<i', obj['img'], off, rel)
                            self.fixups += 1

    def find_obj(self, addr):
        for obj in self.objects:
            if obj['base'] <= addr < obj['base'] + obj['size']:
                return obj
        return None

    def read(self, addr, n):
        obj = self.find_obj(addr)
        off = addr - obj['base']
        return bytes(obj['img'][off:off + n])

    def cstr(self, addr, maxlen=200):
        obj = self.find_obj(addr)
        if not obj:
            return None
        off = addr - obj['base']
        end = obj['img'].find(b'\0', off, off + maxlen)
        return bytes(obj['img'][off:end if end >= 0 else off + maxlen]).decode('latin1')

    def find_bytes(self, needle):
        hits = []
        for obj in self.objects:
            i = obj['img'].find(needle)
            while i >= 0:
                hits.append(obj['base'] + i)
                i = obj['img'].find(needle, i + 1)
        return hits

    def disasm(self, addr, n=64, count=None):
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        out = []
        for ins in md.disasm(self.read(addr, n), addr):
            note = ''
            for tok in ins.op_str.replace('[', ' ').replace(']', ' ').replace(',', ' ').split():
                if tok.startswith('0x'):
                    v = int(tok, 16)
                    s = self.cstr(v, 60) if self.find_obj(v) and v > 0x1000 else None
                    if s and len(s) >= 3 and all(32 <= ord(c) < 127 or c in '\r\n\t' for c in s):
                        note = f'    ; "{s[:60]}"'
            out.append(f'{ins.address:08x}: {ins.bytes.hex():<20} {ins.mnemonic} {ins.op_str}{note}')
            if count and len(out) >= count:
                break
        return '\n'.join(out)


if __name__ == '__main__':
    le = LE(sys.argv[1])
    print(f'pages={le.num_pages} page_size={le.page_size} eip={le.eip_obj}:{le.eip:x} fixups applied={le.fixups}')
    for i, o in enumerate(le.objects, 1):
        print(f'obj{i}: base={o["base"]:08x} size={o["size"]:x} flags={o["flags"]:x}')
