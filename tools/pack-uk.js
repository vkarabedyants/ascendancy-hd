// Builds the Ukrainian data archives next to the original ones and the COB.CFG language variants.
// Usage: node pack-uk.js <GAME dir> <uk translations dir> [intro-uk.fnt [full]]
//   full: the whole intro font, for the HD engine, whose letters must match it; the DOS game cannot load it
//   ASCUA00.COB  texts (translated files from <uk dir>, UTF-8 -> CP1251; missing files stay English)
//   ASCUA01.COB  ASCEND01 with Ukrainian glyphs in smfont/bigfont
//   COB-UA.CFG / COB-EN.CFG  archive lists; the launcher copies one of them to COB.CFG
const fs = require('fs');
const path = require('path');
const { readCob, writeCob } = require('./cob');
const { readFnt, writeFnt } = require('./fnt');
const { extendFont } = require('./build-fonts');
const { SMALL, BIG } = require('./ukglyphs');
const { encode } = require('./cp1251');

const [gameDir, ukDir, introFont, full] = process.argv.slice(2);
const SAFE_COMMENT = /[^\x20-\x7E\t]/g;

function toGameText(utf8, original) {
  const crlf = original.includes('\r\n');
  const eof = original[original.length - 1] === 0x1a;
  let text = utf8.replace(/^﻿/, '').replace(/\r/g, '').replace(/\x1a/g, '');
  // Comment lines are never displayed; keep them ASCII so they always encode.
  text = text.split('\n').map(l => (/^\s*(\/\/|#)/.test(l) ? l.replace(SAFE_COMMENT, '-') : l)).join('\n');
  if (crlf) text = text.replace(/\n/g, '\r\n');
  const bytes = encode(text);
  return eof ? Buffer.concat([bytes, Buffer.from([0x1a])]) : bytes;
}

const texts = readCob(path.join(gameDir, 'ASCEND00.COB'));
let translated = 0;
for (const e of texts.entries) {
  const f = path.join(ukDir, e.name);
  if (!fs.existsSync(f)) continue;
  e.data = toGameText(fs.readFileSync(f, 'utf8'), e.data);
  translated++;
}
writeCob(path.join(gameDir, 'ASCUA00.COB'), texts.entries);
console.log(`ASCUA00.COB: ${translated}/${texts.count} files translated`);

const data = readCob(path.join(gameDir, 'ASCEND01.COB'));
for (const e of data.entries) {
  const designs = /smfont\.fnt$/i.test(e.name) ? SMALL : /bigfont\.fnt$/i.test(e.name) ? BIG : null;
  if (designs) e.data = writeFnt(extendFont(e.data, designs));
}
writeCob(path.join(gameDir, 'ASCUA01.COB'), data.entries);
console.log('ASCUA01.COB: fonts with Ukrainian glyphs');

// The DOS game has no memory for the whole font (84 KB; "Assert Failed: flic.cpp Line 1507" at the start):
// only the letters of the subtitles stay in it.
function subtitleFont(font) {
  const used = new Set([0x20, 0x5f]);
  const script = texts.entries.find(x => /subtitle\.txt$/i.test(x.name)).data;
  for (const m of script.toString('latin1').matchAll(/^TEXT\s+(\S+)/gm)) for (const c of m[1]) used.add(c.charCodeAt(0));
  const empty = { width: 0, pixels: Buffer.alloc(0) };
  font.glyphs = font.glyphs.map((g, code) => (used.has(code) ? g : empty));
  return writeFnt(font);
}

// Optional: intro subtitle font with Ukrainian capitals (built by intro_font.py).
if (introFont) {
  const intro = readCob(path.join(gameDir, 'ASCEND02.COB'));
  const e = intro.entries.find(x => /intro\.fnt$/i.test(x.name));
  e.data = full ? fs.readFileSync(introFont) : subtitleFont(readFnt(fs.readFileSync(introFont)));
  writeCob(path.join(gameDir, 'ASCUA02.COB'), intro.entries);
  console.log(`ASCUA02.COB: intro font ${full ? "whole" : "with the letters of the subtitles"}, ${e.data.length} bytes`);
}
const third = fs.existsSync(path.join(gameDir, 'ASCUA02.COB')) ? 'ASCUA02.COB' : 'ASCEND02.COB';
fs.writeFileSync(path.join(gameDir, 'COB-UA.CFG'), `ASCUA00.COB\r\nASCUA01.COB\r\n${third}\r\n`);
fs.writeFileSync(path.join(gameDir, 'COB-EN.CFG'), 'ASCEND00.COB\r\nASCEND01.COB\r\nASCEND02.COB\r\n');
console.log(`COB-UA.CFG uses ${third}; COB-EN.CFG written`);
