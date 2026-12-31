// Structural check of a Ukrainian translation against the English original.
// Usage: node validate-uk.js <origDir> <ukDir> [file ...]
// Exit code 1 if any ERROR. WARN lines are advisory (mostly length).
const fs = require('fs');
const path = require('path');

const ALLOWED = /^[\x20-\x7E\x1A\t\r\nА-ЩЬЮЯа-щьюяҐґЄєІіЇї]*$/u;
const BANNED_RU = /[ЁЫЭЪёыэъ]/u;
const HELP_FILES = new Set(['help.txt', 'battle.txt', 'beginnew.txt', 'galactic.txt', 'gizhelp.txt', 'planet.txt',
  'planhelp.txt', 'ship.txt', 'species.txt', 'tutintro.txt', 'tutorial.txt']);
// Only file names and numbers: nothing to translate.
const DATA_FILES = new Set(['batfx.txt', 'cosmos.txt', 'gwshare.txt', 'music.txt', 'soundfx.txt', 'starstat.txt']);
// The engine's buffers: a help text with its line ends, and a sentence of a .dip file (the rest is cut).
const MAX_HELP_TEXT = 595, MAX_DIP_SENTENCE = 127;
const TEXT_BLOCKS = { text: 'endtext', intro: 'endintro', power: 'endpower', peace: 'endpeace', neutral: 'endneutral',
  hostile: 'endhostile', enddesc: 'endtext', congrat: 'endtext' };

const readOrig = f => fs.readFileSync(f, 'latin1').replace(/\r/g, '');
const readUk = f => fs.readFileSync(f, 'utf8').replace(/^﻿/, '').replace(/\r/g, '');
const printfSeq = s => (s.match(/%(?:\.0)?[-+ #0-9]*l?[sdcxu%]/g) || []).map(t => t.replace('%.0s', '%s'));
const dipVars = s => (s.match(/%[a-z]/g) || []).sort().join(',');
const count = (s, re) => (s.match(re) || []).length;

const report = [];
const err = (file, line, msg) => report.push({ level: 'ERROR', file, line, msg });
const warn = (file, line, msg) => report.push({ level: 'WARN', file, line, msg });

function checkChars(file, uk) {
  uk.split('\n').forEach((l, i) => {
    if (isComment(l)) return; // never displayed; the packer sanitizes them
    if (!ALLOWED.test(l)) err(file, i + 1, `bad characters: ${[...l].filter(c => !ALLOWED.test(c)).join('')}`);
    if (BANNED_RU.test(l)) err(file, i + 1, `Russian-only letter: ${l.match(BANNED_RU)[0]}`);
  });
}

const isComment = l => /^\s*(\/\/|#)/.test(l);

// Splits a script into structural lines and translatable blocks. Lines inside blocks are content.
function parseBlocks(text) {
  const lines = text.split('\n');
  const skeleton = [], blocks = [];
  let open = null, cur = null;
  lines.forEach((l, i) => {
    const t = l.trim();
    if (open) {
      if (t === open) { skeleton.push({ line: i + 1, text: t }); blocks.push(cur); open = null; return; }
      cur.content.push(l);
      return;
    }
    const kw = t.split(/\s+/)[0];
    if (TEXT_BLOCKS[kw] && t === kw) { open = TEXT_BLOCKS[kw]; cur = { kw, line: i + 1, content: [] }; }
    skeleton.push({ line: i + 1, text: t });
  });
  return { skeleton, blocks };
}

function checkBlocks(file, orig, uk, { titles = false, ranks = false, lineLimit = 0 } = {}) {
  const a = parseBlocks(orig), b = parseBlocks(uk);
  const sa = a.skeleton.filter(s => !isComment(s.text)), sb = b.skeleton.filter(s => !isComment(s.text));
  if (sa.length !== sb.length) err(file, 0, `structure lines differ: ${sa.length} vs ${sb.length}`);
  let inRanks = false;
  for (let i = 0; i < Math.min(sa.length, sb.length); i++) {
    const x = sa[i].text, y = sb[i].text;
    if (ranks && inRanks && x && !/^\x1a|^end\b/i.test(x)) {
      if (!y) err(file, sb[i].line, `empty rank for "${x}"`);
      continue;
    }
    if (x === 'ranks') inRanks = true;
    if (titles && x.startsWith('title') && y.startsWith('title')) {
      const ot = x.slice(5).trim(), nt = y.slice(5).trim();
      if (!nt) err(file, sb[i].line, 'empty title');
      const longest = s => Math.max(...s.split('^').map(p => p.length));
      if (longest(nt) > longest(ot) * 1.25 + 2) warn(file, sb[i].line, `title longer: "${ot}" -> "${nt}"`);
      continue;
    }
    if (x !== y) { err(file, sb[i].line, `structure line changed: "${x}" -> "${y}"`); break; }
  }
  if (a.blocks.length !== b.blocks.length) err(file, 0, `text blocks: ${a.blocks.length} vs ${b.blocks.length}`);
  for (let i = 0; i < Math.min(a.blocks.length, b.blocks.length); i++) {
    const x = a.blocks[i].content.join('\n'), y = b.blocks[i].content.join('\n');
    const line = b.blocks[i].line;
    if (y.trim() === '' && x.trim() !== '') err(file, line, 'empty translation block');
    if (count(x, /@@/g) !== count(y, /@@/g)) err(file, line, `@@ count ${count(x, /@@/g)} vs ${count(y, /@@/g)}`);
    if (count(x, /_____/g) !== count(y, /_____/g)) err(file, line, `_____ indent count differs`);
    if (count(x, /\^\^\^\^\^/g) !== count(y, /\^\^\^\^\^/g)) err(file, line, `^^^^^ indent count differs`);
    if (printfSeq(x).join() !== printfSeq(y).join()) err(file, line, `printf ${printfSeq(x)} vs ${printfSeq(y)}`);
    if (titles) {
      // The game skips lines that begin like a comment or with a blank.
      const shown = b.blocks[i].content.filter(l => !/^([ \t\/#]|$)/.test(l));
      const size = shown.reduce((n, l) => n + l.length + 1, 0);
      if (size > MAX_HELP_TEXT) err(file, line, `${size} characters, at most ${MAX_HELP_TEXT}`);
      if (b.blocks[i].content.some(l => /^[\/#]/.test(l))) err(file, line, 'a line begins with # or /: the game skips it');
    }
    if (x.trim() && y.trim() && y.replace(/[^A-Za-z]/g, '').length > y.length * 0.5) warn(file, line, 'block looks untranslated');
    if (lineLimit) b.blocks[i].content.forEach((l, k) => { if (l.length > lineLimit) warn(file, line + k + 1, `line ${l.length} chars`); });
  }
}

function checkStatic(file, orig, uk) {
  const qa = orig.match(/"(?:[^"\\]|\\.)*"/g) || [], qb = uk.match(/"(?:[^"\\]|\\.)*"/g) || [];
  if (qa.length !== qb.length) err(file, 0, `quoted strings: ${qa.length} vs ${qb.length}`);
  const ca = orig.split('\n').filter(l => /^\s*\/\//.test(l)), cb = uk.split('\n').filter(l => /^\s*\/\//.test(l));
  if (ca.join() !== cb.join()) err(file, 0, 'comment lines (string ids) changed');
  for (let i = 0; i < Math.min(qa.length, qb.length); i++) {
    if (printfSeq(qa[i]).join() !== printfSeq(qb[i]).join()) err(file, 0, `#${i} printf ${qa[i]} -> ${qb[i]}`);
    if (count(qa[i], /\\n/g) !== count(qb[i], /\\n/g)) warn(file, 0, `#${i} \\n count ${qa[i]} -> ${qb[i]}`);
    const la = qa[i].replace(/%[^a-z%]*[a-z%]/g, '').length, lb = qb[i].replace(/%[^a-z%]*[a-z%]/g, '').length;
    if (lb > la * 1.4 + 4) warn(file, 0, `#${i} longer: ${qa[i]} -> ${qb[i]}`);
  }
}

function checkNameList(file, orig, uk) {
  const a = orig.split('\n'), b = uk.split('\n');
  if (a.length !== b.length) err(file, 0, `line count ${a.length} vs ${b.length}`);
  for (let i = 0; i < Math.min(a.length, b.length); i++) {
    const x = a[i].trim(), y = b[i].trim();
    const numeric = s => /^[-\d\s.{}]+$/.test(s);
    if (numeric(x) || isComment(x) || x === '' || /^#/.test(x)) {
      if (x !== y) { err(file, i + 1, `non-name line changed: "${x}" -> "${y}"`); }
      continue;
    }
    // "Name   numbers" (restree) or "Name" alone.
    const mx = x.match(/^(\S+)(\s.*)?$/), my = y.match(/^(\S+)(\s.*)?$/);
    if (!my) { err(file, i + 1, `bad line "${y}"`); continue; }
    if ((mx[2] || '').trim().split(/\s+/).join(' ') !== (my[2] || '').trim().split(/\s+/).join(' '))
      err(file, i + 1, `fields after name changed: "${x}" -> "${y}"`);
    const longest = s => Math.max(...s.split('^').map(p => p.length));
    if (longest(my[1]) > longest(mx[1]) * 1.3 + 2) warn(file, i + 1, `name longer: ${mx[1]} -> ${my[1]}`);
  }
}

function checkDip(file, orig, uk) {
  const split = t => { const i = t.indexOf('\nACTIONS'); return [t.slice(0, i), t.slice(i)]; };
  const [ha, aa] = split(orig), [hb, ab] = split(uk);
  const vals = s => s.slice(s.indexOf('DIPVALUES')).trim();
  if (vals(ha) !== vals(hb)) err(file, 0, 'DIPVALUES section changed');
  const la = aa.split('\n'), lb = ab.split('\n');
  if (la.length !== lb.length) err(file, 0, `ACTIONS line count ${la.length} vs ${lb.length}`);
  for (let i = 0; i < Math.min(la.length, lb.length); i++) {
    const x = la[i].trim(), y = lb[i].trim();
    if (/^(D[A-Z]_|ACTIONS|RESPONSES|END\b|end\b)/.test(x) || x === '') { if (x !== y) err(file, i, `key line changed: "${x}" -> "${y}"`); continue; }
    if (dipVars(x) !== dipVars(y)) err(file, i, `variables ${dipVars(x)} vs ${dipVars(y)}: ${y}`);
    if (y.length > MAX_DIP_SENTENCE) err(file, i, `${y.length} characters, at most ${MAX_DIP_SENTENCE}: ${y}`);
    if (y.replace(/[^A-Za-z]/g, '').length > y.length * 0.6) warn(file, i, `looks untranslated: ${y}`);
  }
}

// Windows without a TEXTITEM show their NAME; no code looks these two up by it.
const SHOWN_NAMES = /^NAME\s+(Player\^Color|Intelligence)\s*$/;

function checkWindows(file, orig, uk) {
  const a = orig.split('\n'), b = uk.split('\n');
  if (a.length !== b.length) return err(file, 0, `line count ${a.length} vs ${b.length}`);
  a.forEach((x, i) => {
    const y = b[i];
    const mx = x.match(/^(\s*TEXTITEM\s+\d+\s+)(\S+)(\s.*)$/), my = y.match(/^(\s*TEXTITEM\s+\d+\s+)(\S+)(\s.*)$/);
    if (mx) {
      if (!my || mx[3].trim() !== my[3].trim()) err(file, i + 1, `TEXTITEM fields changed: ${y}`);
      else if (Math.max(...my[2].split('^').map(p => p.length)) > Math.max(...mx[2].split('^').map(p => p.length)) * 1.3 + 2)
        warn(file, i + 1, `TEXTITEM longer: ${mx[2]} -> ${my[2]}`);
    } else if (SHOWN_NAMES.test(x)) {
      if (!/^NAME\s+\S+\s*$/.test(y)) err(file, i + 1, `NAME must be one word (use ^): ${y}`);
    } else if (x !== y) err(file, i + 1, `line changed: "${x}" -> "${y}"`);
  });
}

function checkSubtitle(file, orig, uk) {
  const a = orig.split('\n'), b = uk.split('\n');
  if (a.length !== b.length) return err(file, 0, `line count ${a.length} vs ${b.length}`);
  a.forEach((x, i) => {
    const y = b[i];
    if (/^TEXT\s/.test(x)) {
      const t = y.replace(/^TEXT\s+/, '');
      if (!/^TEXT\s+\S+$/.test(y)) err(file, i + 1, `TEXT must be one token (use _): ${y}`);
      if (t !== t.toUpperCase()) err(file, i + 1, `TEXT must be uppercase: ${y}`);
    } else if (x !== y) err(file, i + 1, `line changed: "${x}" -> "${y}"`);
  });
}

function checkLines(file, orig, uk) {
  const a = orig.split('\n'), b = uk.split('\n');
  if (a.length !== b.length) err(file, 0, `line count ${a.length} vs ${b.length}`);
}

function validate(origDir, ukDir, files) {
  for (const f of files) {
    const op = path.join(origDir, f), up = path.join(ukDir, f);
    if (DATA_FILES.has(f)) continue;
    if (!fs.existsSync(up)) { warn(f, 0, 'not translated yet'); continue; }
    const orig = readOrig(op), uk = readUk(up);
    checkChars(f, uk);
    if (HELP_FILES.has(f)) checkBlocks(f, orig, uk, { titles: true });
    else if (f === 'history.txt' || /^end-/.test(f)) checkBlocks(f, orig, uk, { ranks: /^end-/.test(f) });
    else if (f === 'static.txt') checkStatic(f, orig, uk);
    else if (['restree.txt', 'gizmos.txt', 'planitem.txt'].includes(f)) checkNameList(f, orig, uk);
    else if (/\.dip$/.test(f)) checkDip(f, orig, uk);
    else if (f === 'windows.txt') checkWindows(f, orig, uk);
    else if (f === 'subtitle.txt') checkSubtitle(f, orig, uk);
    else checkLines(f, orig, uk);
  }
  return report;
}

module.exports = { validate };

if (require.main === module) {
  const [origDir, ukDir, ...files] = process.argv.slice(2);
  const list = files.length ? files : fs.readdirSync(origDir).filter(f => /\.(txt|dip)$/.test(f));
  const r = validate(origDir, ukDir, list);
  for (const x of r) console.log(`${x.level} ${x.file}:${x.line} ${x.msg}`);
  const errors = r.filter(x => x.level === 'ERROR').length;
  console.log(`${errors} errors, ${r.length - errors} warnings`);
  process.exit(errors ? 1 : 0);
}
