// Usage: node make-font-variant.js <variant>
//   pad      : keep 128 glyphs, append 4 KB of padding to both fonts
//   sm256    : extend only smfont to 256 glyphs
//   big256   : extend only bigfont to 256 glyphs
//   both256  : extend both
const path = require('path');
const { readCob, writeCob } = require('../tools/cob');
const { readFnt, writeFnt } = require('../tools/fnt');

const variant = process.argv[2];
const cob = readCob('C:/code/game/Ascendancy/GAME/ASCEND01.COB');
for (const e of cob.entries) {
  const isSm = /smfont\.fnt$/i.test(e.name), isBig = /bigfont\.fnt$/i.test(e.name);
  if (!isSm && !isBig) continue;
  if (variant === 'pad') {
    e.data = Buffer.concat([e.data, Buffer.alloc(4096)]);
  } else if ((variant === 'sm256' && isSm) || (variant === 'big256' && isBig) || variant === 'both256') {
    const font = readFnt(e.data);
    const hash = font.glyphs[35];
    while (font.glyphs.length < 256) font.glyphs.push({ width: hash.width, pixels: Buffer.from(hash.pixels) });
    e.data = writeFnt(font);
  }
  console.log(`${variant}: ${e.name} -> ${e.data.length} bytes`);
}
writeCob('C:/code/game/_work/testgame/ASCEND01.COB', cob.entries);
