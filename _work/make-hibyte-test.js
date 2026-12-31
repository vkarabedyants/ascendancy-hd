// Builds a test copy of the game: fonts extended to 256 glyphs ('#' copies), species texts prefixed with bytes 0xC0-0xC5.
const fs = require('fs');
const path = require('path');
const { readCob, writeCob } = require('../tools/cob');
const { readFnt, writeFnt } = require('../tools/fnt');

const src = 'C:/code/game/Ascendancy/GAME';
const dst = 'C:/code/game/_work/testgame';

const cob01 = readCob(path.join(src, 'ASCEND01.COB'));
for (const e of cob01.entries) {
  if (!/(smfont|bigfont)\.fnt$/i.test(e.name)) continue;
  const font = readFnt(e.data);
  const hash = font.glyphs[35];
  while (font.glyphs.length < 256) font.glyphs.push(hash);
  e.data = writeFnt(font);
  console.log(`${e.name}: extended to ${font.glyphs.length} glyphs`);
}
writeCob(path.join(dst, 'ASCEND01.COB'), cob01.entries);

const cob00 = readCob(path.join(src, 'ASCEND00.COB'));
for (const e of cob00.entries) {
  if (e.name !== 'newgame.txt') continue;
  const lines = e.data.toString('latin1').split('\r\n');
  const marked = lines.map(l => (l.trim() ? '\xC0\xC1\xC2 TEST \xC3\xC4\xC5 ' + l : l));
  e.data = Buffer.from(marked.join('\r\n'), 'latin1');
  console.log(`newgame.txt: marked ${lines.filter(l => l.trim()).length} lines`);
}
writeCob(path.join(dst, 'ASCEND00.COB'), cob00.entries);
