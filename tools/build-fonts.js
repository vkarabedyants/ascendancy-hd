// Extends smfont/bigfont to 256 glyphs with Ukrainian letters at their CP1251 codes.
// Usage: node build-fonts.js <in ASCEND01.COB> <out ASCEND01.COB> [sheetDir]
const fs = require('fs');
const path = require('path');
const { readCob, writeCob } = require('./cob');
const { readFnt, writeFnt, renderSheet } = require('./fnt');
const { SHARED, SMALL, BIG } = require('./ukglyphs');

// Ukrainian letters (and the rest of CP1251 0xC0-0xFF) -> byte code.
const CP1251 = new Map();
'АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюя'.split('').forEach((c, i) => CP1251.set(c, 0xC0 + i));
[['Ґ', 0xA5], ['ґ', 0xB4], ['Є', 0xAA], ['є', 0xBA], ['І', 0xB2], ['і', 0xB3], ['Ї', 0xAF], ['ї', 0xBF]]
  .forEach(([c, b]) => CP1251.set(c, b));

function makeGlyph(rows, height, ink, blank) {
  if (rows.length !== height) throw new Error(`glyph has ${rows.length} rows, font height is ${height}: ${rows}`);
  const w = rows[0].length;
  if (rows.some(r => r.length !== w)) throw new Error(`ragged glyph rows: ${rows}`);
  const width = w + 1;
  const pixels = Buffer.alloc(width * height, blank);
  rows.forEach((r, y) => [...r].forEach((ch, x) => { if (ch === '#') pixels[y * width + x + 1] = ink; }));
  return { width, pixels };
}

function extendFont(data, designs) {
  const font = readFnt(data);
  const ink = 243, blank = font.transparent;
  const empty = { width: 0, pixels: Buffer.alloc(0) };
  while (font.glyphs.length < 256) font.glyphs.push(empty);
  for (const [ch, latin] of Object.entries(SHARED)) font.glyphs[CP1251.get(ch)] = font.glyphs[latin.charCodeAt(0)];
  for (const [ch, rows] of Object.entries(designs)) font.glyphs[CP1251.get(ch)] = makeGlyph(rows, font.height, ink, blank);
  return font;
}

module.exports = { CP1251, extendFont };

if (require.main === module) {
  const [inCob, outCob, sheetDir] = process.argv.slice(2);
  const cob = readCob(inCob);
  let total = 0;
  for (const e of cob.entries) {
    const designs = /smfont\.fnt$/i.test(e.name) ? SMALL : /bigfont\.fnt$/i.test(e.name) ? BIG : null;
    if (!designs) continue;
    const font = extendFont(e.data, designs);
    e.data = writeFnt(font);
    total += e.data.length;
    console.log(`${e.name}: ${e.data.length} bytes`);
    if (sheetDir) {
      const sheetFont = { ...font, glyphs: font.glyphs.slice(0xA0) };
      renderSheet(sheetFont, path.join(sheetDir, path.basename(e.name, '.fnt') + '-uk.png'), { first: 0, scale: 4 });
    }
  }
  console.log(`fonts total ${total} bytes (game asserted at ~31.6 KB, ran fine at 24.4 KB)`);
  writeCob(outCob, cob.entries);
}
