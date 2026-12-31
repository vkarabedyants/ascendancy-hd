// Visible texts of the game's scripts, taken out for translation and put back.
//   node uk-units.js extract <origDir> <outFile> <file ...>          texts as "#<id> | <where>" + one line each
//   node uk-units.js apply <origDir> <ukDir> <translated> <file ...> writes ukDir/<file> from "#<id>" + one line each
//   node uk-units.js check <origDir> <translated> [file ...]         problems of the texts; of these files, also the missing
// Ids count the different texts of all known files, so they do not depend on the files named. Everything but the
// texts is copied from the original. Buttons (title ...) come from TITLES.
const fs = require('fs');
const path = require('path');

const FILES = ['help', 'battle', 'beginnew', 'galactic', 'gizhelp', 'planet', 'planhelp', 'ship', 'species', 'tutintro',
  'tutorial', 'history'].map(f => f + '.txt')
  .concat([...Array(21).keys()].map(i => `race${String(i).padStart(2, '0')}.dip`), 'player.dip', 'subtitle.txt');
const ENDS = { text: 'endtext', intro: 'endintro', power: 'endpower', peace: 'endpeace', neutral: 'endneutral', hostile: 'endhostile' };
const TITLES = { 'OK': 'OK', 'Continue^Tutorial': 'Продовжити^урок', 'Use^Ability': 'Задіяти^здібність', 'Cancel': 'Скасувати',
  'Go^to^System': 'До^системи', 'Go^to^Planet': 'До^планети', 'Go^to^Research': 'До^досліджень', 'End^Tutorial': 'Завершити^урок',
  'Yes': 'Так', 'No': 'Ні', 'Respond': 'Відповісти', 'Specific^Help': 'Докладна^довідка', 'Next^Day': 'Наступний^день' };
const WIDTH = 76;
// The engine's buffers: a help text with its line ends, and a sentence of a .dip file.
const MAX_HELP = 595, MAX_DIP = 126;

const flat = lines => lines.join(' ').replace(/\s+/g, ' ').trim();

// Calls text(source, where, notes) for each visible text and title(source); builds the file from what they return.
function walk(file, body, { text, title }) {
  const out = [], lines = body.replace(/\r/g, '').split('\n');
  const dip = file.endsWith('.dip'), sub = file === 'subtitle.txt';
  let where = '', notes = [], actions = false;
  for (let i = 0; i < lines.length; i++) {
    const l = lines[i], t = l.replace(/\x1a/g, '').trim();
    if (sub) {
      const m = l.match(/^(TEXT\s+)(\S+)\s*$/);
      out.push(m ? m[1] + text(m[2].replace(/_/g, ' '), 'subtitle', []).toUpperCase().replace(/ /g, '_') : l);
    } else if (dip) {
      actions = actions || /^ACTIONS/.test(t);
      if (!actions && t && !/^DIPVALUES/.test(t) && !/^[A-Z_]+\s+-?\d/.test(t)) notes.push(t);
      if (actions && t && !/^(D[A-Z]_\S+|ACTIONS|RESPONSES|END|END DIPLOMACY)$/i.test(t)) out.push(text(t, where, notes.splice(0)));
      else { if (/^D[A-Z]_/.test(t)) where = t; out.push(l); }
    } else {
      const key = t.split(/\s+/)[0].toLowerCase();
      if (/^(help|specnum)$/.test(key)) where = t;
      if (/^(#|\/\/)[^\d-]*[A-Za-z]/.test(t) && !/\{flag|#Name|gizmoXX/.test(t)) notes.push(t.replace(/^(#|\/\/)\s*/, ''));
      const m = l.match(/^(\s*title\s+)(\S+)\s*$/i);
      if (m) out.push(m[1] + title(m[2]));
      else out.push(l);
      if (!ENDS[t.toLowerCase()]) continue;
      const content = [];
      while (lines[++i].trim().toLowerCase().slice(0, ENDS[t.toLowerCase()].length) !== ENDS[t.toLowerCase()]) content.push(lines[i]);
      const source = flat(content.filter(c => !/^\s*(#|\/\/)/.test(c)));
      if (source) out.push(...wrap(text(source, t === 'text' ? where : `${where} ${t}`, notes.splice(0))));
      out.push(lines[i]);
    }
  }
  return out.join('\n');
}

// Lines of up to WIDTH characters; a paragraph mark starts a line. The game skips lines that begin with # or /.
function wrap(s) {
  const lines = [];
  for (const part of s.split(/(?=@+)(?<!@)/)) {
    let line = '';
    for (const w of part.trim().split(/\s+/)) {
      if (line && line.length + 1 + w.length > WIDTH && !/^[#\/]/.test(w)) { lines.push(line); line = w; } else line = line ? `${line} ${w}` : w;
    }
    lines.push(line);
  }
  return lines;
}

// The frames of the comments are no letters.
const read = (dir, f) => fs.readFileSync(path.join(dir, f), 'latin1').replace(/[^\x00-\x7f]/g, '-');

function units(dir) {
  const ids = new Map(), list = [];
  for (const f of FILES) {
    walk(f, read(dir, f), {
      title: t => t,
      text: (s, where, notes) => {
        if (!ids.has(s)) { ids.set(s, list.length + 1); list.push({ id: list.length + 1, file: f, where, notes, s }); }
        return s;
      },
    });
  }
  return { ids, list };
}

function translations(file) {
  const uk = new Map();
  let id = 0;
  for (const l of fs.readFileSync(file, 'utf8').replace(/^\uFEFF|\r/g, '').split('\n')) {
    const m = l.match(/^#(\d+)\b/);
    if (m) id = +m[1];
    else if (l.trim() && !/^(===|\/\/)/.test(l)) uk.set(id, uk.has(id) ? `${uk.get(id)} ${l.trim()}` : l.trim());
  }
  return uk;
}

function problems(u, t) {
  const out = [], dip = u.file.endsWith('.dip'), marks = (s, re) => (s.match(re) || []).join('');
  const bad = t.match(/[^\x20-\x7EА-ЩЬЮЯа-щьюяҐґЄєІіЇї]/gu);
  if (bad) out.push(`forbidden characters ${[...new Set(bad)].join('')}`);
  if (marks(u.s, /@+|_{4,}|\^{4,}/g) !== marks(t, /@+|_{4,}|\^{4,}/g)) out.push('@@ or _____ marks differ');
  const vars = s => dip ? (s.match(/%[a-z]/g) || []).sort().join() : (s.match(/%(\.0)?[a-z]/g) || []).join().replace(/%\.0s/g, '%s');
  if (vars(u.s) !== vars(t)) out.push(`variables: ${vars(u.s)} -> ${vars(t)}`);
  if (dip && t.length > MAX_DIP) out.push(`${t.length} characters, at most ${MAX_DIP}`);
  if (!dip && u.file !== 'history.txt' && u.file !== 'subtitle.txt') {
    const n = wrap(t).join('\n').length + 1;
    if (n > MAX_HELP) out.push(`${n} characters, at most ${MAX_HELP}`);
  }
  if (u.s.length > 60 && t.length > u.s.length * 1.25) out.push(`long: ${u.s.length} -> ${t.length} characters`);
  if (t !== '%s' && t.replace(/[^A-Za-z]/g, '').length > t.length * 0.4) out.push('looks untranslated');
  return out;
}

const [mode, dir, second, ...rest] = process.argv.slice(2);
const { ids, list } = units(dir);
if (mode === 'extract') {
  const mine = list.filter(u => rest.includes(u.file));
  let file = '';
  fs.writeFileSync(second, mine.map(u => (u.file !== file ? `=== ${file = u.file}\n` : '') + u.notes.map(n => `// ${n}\n`).join('') +
    `#${u.id} | ${u.where}\n${u.s}\n`).join(''));
  console.log(second, mine.length, 'texts', mine.reduce((n, u) => n + u.s.length, 0), 'characters');
} else if (mode === 'check') {
  const uk = translations(second);
  let n = 0;
  for (const u of list) {
    const t = uk.get(u.id);
    const found = t ? problems(u, t) : rest.includes(u.file) ? ['missing'] : [];
    n += found.length;
    for (const f of found) console.log(`#${u.id} ${u.file}: ${f}`);
  }
  console.log(uk.size, 'texts,', n, 'problems');
  process.exit(n ? 1 : 0);
} else {
  const [translated, ...files] = rest;
  const uk = translations(translated);
  const missing = new Set();
  for (const f of files) {
    const body = walk(f, read(dir, f), {
      title: t => TITLES[t] || (missing.add(`title ${t}`), t),
      text: s => uk.get(ids.get(s)) || (missing.add(ids.get(s)), s),
    });
    fs.writeFileSync(path.join(second, f), body);
  }
  if (missing.size) { console.log('no translation:', [...missing].join(' ')); process.exit(1); }
  console.log(files.length, 'files written');
}
