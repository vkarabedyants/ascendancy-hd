import struct
import sys
sys.path.insert(0, r'C:\code\game\tools')
from le import LE

le = LE(r'C:\code\game\Ascendancy\GAME\ASCEND.EXE')
code = le.objects[0]
flic = [a for a in le.find_bytes(b'..\\flic.cpp\0')]
print('flic.cpp strings:', [hex(a) for a in flic])

# Find instructions carrying the immediate 1507 (0x5E3) near a reference to a flic.cpp string.
imm = struct.pack('<I', 1507)
img = code['img']
i = img.find(imm)
while i >= 0:
    window = img[max(0, i - 40): i + 40]
    if any(struct.pack('<I', a) in window for a in flic):
        addr = code['base'] + i
        print(f'\n--- candidate at {addr:08x}')
        print(le.disasm(addr - 0x60, 0xA0))
    i = img.find(imm, i + 1)
