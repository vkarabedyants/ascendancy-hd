// Ascendancy .COB archive: u32 count, count x 50-byte names, count x u32 offsets, data.
const fs = require('fs');
const path = require('path');

const NAME_LEN = 50;

function readCob(file) {
  const buf = fs.readFileSync(file);
  const count = buf.readUInt32LE(0);
  const names = [];
  for (let i = 0; i < count; i++) {
    const raw = buf.subarray(4 + i * NAME_LEN, 4 + (i + 1) * NAME_LEN);
    const end = raw.indexOf(0);
    names.push(raw.subarray(0, end < 0 ? NAME_LEN : end).toString('latin1'));
  }
  const offBase = 4 + count * NAME_LEN;
  const offsets = [];
  for (let i = 0; i < count; i++) offsets.push(buf.readUInt32LE(offBase + i * 4));
  const entries = names.map((name, i) => {
    const start = offsets[i];
    const end = i + 1 < count ? offsets[i + 1] : buf.length;
    return { name, start, size: end - start, data: buf.subarray(start, end) };
  });
  return { count, entries, headerEnd: offBase + count * 4 };
}

function writeCob(file, entries) {
  const count = entries.length;
  const header = Buffer.alloc(4 + count * NAME_LEN + count * 4);
  header.writeUInt32LE(count, 0);
  let pos = header.length;
  entries.forEach((e, i) => {
    header.write(e.name, 4 + i * NAME_LEN, 'latin1');
    header.writeUInt32LE(pos, 4 + count * NAME_LEN + i * 4);
    pos += e.data.length;
  });
  fs.writeFileSync(file, Buffer.concat([header, ...entries.map(e => e.data)]));
}

module.exports = { readCob, writeCob };

if (require.main === module) {
  const [cmd, file, outDir] = process.argv.slice(2);
  const { count, entries, headerEnd } = readCob(file);
  if (cmd === 'list') {
    console.log(`${file}: ${count} entries, header end ${headerEnd}, first data at ${entries[0].start}`);
    for (const e of entries) console.log(`${e.size}\t${e.name}`);
  } else if (cmd === 'extract') {
    const root = path.resolve(outDir);
    for (const e of entries) {
      // A name in a foreign archive may point outside the folder.
      const out = path.resolve(root, ...e.name.split(/[\\/]/));
      if (/[:\0]/.test(e.name) || !out.startsWith(root + path.sep)) throw new Error(`unsafe entry name: ${JSON.stringify(e.name)}`);
      fs.mkdirSync(path.dirname(out), { recursive: true });
      fs.writeFileSync(out, e.data);
    }
    console.log(`extracted ${count} entries to ${outDir}`);
  }
}
