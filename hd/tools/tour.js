// Обход экранов: каждый экран снимается исходным движком и HD-движком без окна.
//   node tour.js <папка данных> <папка вывода> [фильтр]     (HD_ARGS - доп. аргументы HD-движка)
// Проверяет, что логический кадр 640x480 совпал байт в байт, и сохраняет HD-кадры в BMP.
const { spawn } = require('child_process'); const fs = require('fs'); const path = require('path');
const hd = path.join(__dirname, '..'); const [data, out, filter = '', par = '4'] = process.argv.slice(2);
const base = path.join(hd, 'build/base/src/app/open_ascendance.exe'), mine = path.join(hd, 'build/release/src/app/open_ascendance.exe');
const R = '-120,click:318:317,-90'; // меню -> «Продолжить игру»
const T = {
  logo: ['-1', 40], menu: ['-150'], options: ['-120,click:318:350,-40'], newgame: ['-120,click:318:282,-60'],
  newgame_start: ['-120,click:318:282,-60,click:567:460,-60'], load: ['-120,click:318:385,-60'], save: [R + ',esc,-40,click:318:420,-40'],
  starmap: [R], starmap_rot: [R + ',click:495:380,-20,click:495:420,-20'], planets: [R + ',click:520:140,-60'], fleet: [R + ',click:520:180,-60'],
  research: [R + ',click:520:217,-60'], special: [R + ',click:520:255,-60'], races: [R + ',click:490:297,-60'],
  system: [R + ',click:164:152,-90'], system2: [R + ',click:75:168,-90'], system3: [R + ',click:183:306,-90'], system_ship: [R + ',click:164:152,-90,click:240:240,-40'],
  planet: [R + ',click:520:140,-60,click:200:120,-80'], planet2: [R + ',click:520:140,-60,click:200:200,-80'], planet_list: [R + ',click:520:140,-60,click:200:120,-80,click:300:330,-40'],
  shipdes: [R + ',click:520:180,-60,click:200:120,-80'], help: [R + ',shiftclick:520:140,-40'], nextday: [R + ',click:510:67,-120'],
  tutorial: ['-120,click:318:247,-120'], intel: [R + ',click:490:297,-60,click:553:317,-80'],
  talk: [R + ',click:490:297,-60,click:370:131,-90'], talk2: [R + ',click:490:297,-60,click:158:388,-90'],
  load1: ['-120,click:318:385,-60,click:160:78,-120'], load2: ['-120,click:318:385,-60,click:160:163,-120'], load3: ['-120,click:318:385,-60,click:160:248,-120'],
  load4: ['-120,click:318:385,-60,click:160:332,-120'], load5: ['-120,click:318:385,-60,click:160:417,-120'],
  days: [R + ',click:510:67,-150,click:510:67,-150,click:510:67,-150'],
  film1: ['-120,click:318:211,-700'], film2: ['-120,click:318:211,-1700'],
};
const run = (exe, args, env) => new Promise(r => { const p = spawn(exe, args, { env: { ...process.env, ...env } }); let o = ''; p.stderr.on('data', d => o += d); p.stdout.on('data', d => o += d); const t = setTimeout(() => p.kill('SIGKILL'), 240000); p.on('close', c => { clearTimeout(t); r([c, o]); }); });
fs.mkdirSync(out, { recursive: true });
const frames = k => k.split(',').reduce((n, s) => n + (s[0] === '-' ? +s.slice(1) || 1 : s.startsWith('click') ? 2 : s.startsWith('shift') ? 5 : 1), 0);
(async () => {
  const jobs = Object.entries(T).filter(([n]) => n.includes(filter)); let bad = 0; const t0 = Date.now();
  const one = async ([name, [keys, fr]]) => {
    const n = fr || 200 + frames(keys); const files = [];
    const shot = async (exe, tag, extra) => {
      const save = path.join(out, 'saves', tag + '-' + name); fs.rmSync(save, { recursive: true, force: true }); fs.mkdirSync(save, { recursive: true });
      for (const f of fs.readdirSync(data)) if (/\.(sav|gam|cfg)$/i.test(f) && !/^cob/i.test(f)) fs.copyFileSync(path.join(data, f), path.join(save, f));
      const bmp = path.join(out, `${name}.${tag}.bmp`); fs.rmSync(bmp, { force: true }); files.push(bmp);
      const t = Date.now(); const [c, o] = await run(exe, ['--data', data, '--save-dir', save, '--seed', '3', '--keys', keys, '--frames', String(n), '--screenshot', bmp, ...extra]);
      return [c, o, Date.now() - t];
    };
    const [a, b] = await Promise.all([shot(base, 'base', []), shot(mine, 'my', ['--hd', path.join(hd, 'pack'), ...(process.env.HD_ARGS || '').split(' ').filter(Boolean)])]);
    const ok = a[0] === 0 && b[0] === 0 && fs.readFileSync(files[0]).equals(fs.readFileSync(files[1])); if (!ok) bad++;
    console.log((ok ? 'ok  ' : 'BAD ') + name.padEnd(16), `кадров ${n}, эталон ${a[2]} мс, HD ${b[2]} мс`, ok ? '' : `код ${a[0]}/${b[0]} ${b[1].slice(-300)}`);
  };
  let i = 0; await Promise.all(Array.from({ length: +par }, async () => { while (i < jobs.length) await one(jobs[i++]); }));
  console.log(`экранов ${jobs.length}, расхождений ${bad}, ${((Date.now() - t0) / 1000).toFixed(0)} с`); process.exit(bad ? 1 : 0);
})();
