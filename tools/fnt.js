// Ascendancy .FNT bitmap font: "1.\0\0", u32 glyphCount, u32 height, u32 transparent,
// glyphCount x u32 offsets (from file start), each glyph = u32 width + width*height pixel bytes.
const fs = require('fs');
const { writePng } = require('./png');

function readFnt(buf) {
  const magic = buf.readUInt32LE(0);
  const count = buf.readUInt32LE(4);
  const height = buf.readUInt32LE(8);
  const transparent = buf.readUInt32LE(12);
  const glyphs = [];
  for (let i = 0; i < count; i++) {
    const off = buf.readUInt32LE(16 + i * 4);
    const width = buf.readUInt32LE(off);
    const pixels = Buffer.from(buf.subarray(off + 4, off + 4 + width * height));
    glyphs.push({ width, pixels });
  }
  return { magic, height, transparent, glyphs };
}

function writeFnt(font) {
  const count = font.glyphs.length;
  const header = Buffer.alloc(16 + count * 4);
  header.writeUInt32LE(font.magic, 0);
  header.writeUInt32LE(count, 4);
  header.writeUInt32LE(font.height, 8);
  header.writeUInt32LE(font.transparent, 12);
  const parts = [header];
  let pos = header.length;
  // Glyph objects shared between codes are written once (the game caps total font memory).
  const written = new Map();
  font.glyphs.forEach((g, i) => {
    if (!written.has(g)) {
      written.set(g, pos);
      const w = Buffer.alloc(4);
      w.writeUInt32LE(g.width);
      parts.push(w, g.pixels);
      pos += 4 + g.pixels.length;
    }
    header.writeUInt32LE(written.get(g), 16 + i * 4);
  });
  return Buffer.concat(parts);
}

// Pixel (x, y) of a glyph; layout is row-major (width bytes per row).
const px = (font, g, x, y) => g.pixels[y * g.width + x];

function renderSheet(font, file, { cols = 16, scale = 4, first = 0 } = {}) {
  const cellW = Math.max(...font.glyphs.map(g => g.width), 1) + 2;
  const cellH = font.height + 2;
  const n = font.glyphs.length - first;
  const rows = Math.ceil(n / cols);
  const W = cols * cellW * scale, H = rows * cellH * scale;
  const rgba = Buffer.alloc(W * H * 4);
  for (let i = 0; i < W * H; i++) { rgba[i * 4] = 40; rgba[i * 4 + 1] = 40; rgba[i * 4 + 2] = 60; rgba[i * 4 + 3] = 255; }
  for (let i = 0; i < n; i++) {
    const g = font.glyphs[first + i];
    const cx = (i % cols) * cellW + 1, cy = Math.floor(i / cols) * cellH + 1;
    for (let y = 0; y < font.height; y++) for (let x = 0; x < cellW - 2; x++) {
      let r = 60, gg = 60, b = 90;
      if (x < g.width) {
        const v = px(font, g, x, y);
        if (v !== font.transparent) { r = gg = b = Math.min(255, 80 + v * 8); if (v === 0) { r = 255; gg = 0; b = 255; } }
        else { r = 20; gg = 20; b = 30; }
      }
      for (let sy = 0; sy < scale; sy++) for (let sx = 0; sx < scale; sx++) {
        const o = (((cy + y) * scale + sy) * W + (cx + x) * scale + sx) * 4;
        rgba[o] = r; rgba[o + 1] = gg; rgba[o + 2] = b;
      }
    }
  }
  writePng(file, W, H, rgba);
}

module.exports = { readFnt, writeFnt, renderSheet, px };

if (require.main === module) {
  const [cmd, file, out] = process.argv.slice(2);
  const font = readFnt(fs.readFileSync(file));
  if (cmd === 'info') {
    console.log(`glyphs=${font.glyphs.length} height=${font.height} transparent=${font.transparent}`);
    const vals = new Map();
    font.glyphs.forEach(g => g.pixels.forEach(v => vals.set(v, (vals.get(v) || 0) + 1)));
    console.log('pixel values:', [...vals.entries()].sort((a, b) => a[0] - b[0]).map(([v, c]) => `${v}:${c}`).join(' '));
    console.log('widths:', font.glyphs.map((g, i) => `${i}:${g.width}`).filter((_, i) => i >= 32).join(' '));
  } else if (cmd === 'sheet') {
    renderSheet(font, out, { first: 32, scale: font.height > 20 ? 2 : 4 });
    console.log(`sheet -> ${out}`);
  }
}
