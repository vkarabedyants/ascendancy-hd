// Test build: Ukrainian fonts + a few sample strings on the main menu and New Game screen.
const path = require('path');
const { readCob, writeCob } = require('../tools/cob');
const { encode } = require('../tools/cp1251');

const src = 'C:/code/game/Ascendancy/GAME';
const cob = readCob(path.join(src, 'ASCEND00.COB'));
const edit = (name, fn) => {
  const e = cob.entries.find(x => x.name === name);
  e.data = encode(fn(e.data.toString('latin1')));
};

edit('newgame.txt', t => t.replace(/^are a mysterious[^\r]*/m,
  '- таємнича група роботів, керованих невідомою позагалактичною силою. Жахливо сильні й швидкі. ' +
  'Ґанок, їжак, Єва, ще: ЄҐЇЩЖЮЯ щастя, обрій.'));
edit('static.txt', t => t.replace('"Player Species"', '"Раса гравця"').replace('"Begin New Game"', '"Почати нову гру"'));
edit('windows.txt', t => t
  .replace('Play^Introduction', 'Переглянути^вступ')
  .replace('TEXTITEM       0 Tutorial 3', 'TEXTITEM       0 Навчання 3')
  .replace('New^Game', 'Нова^гра')
  .replace('Return^to^Current^Game', 'Повернутися^до^гри')
  .replace('Load^Game', 'Завантажити')
  .replace('Star^Density', 'Щільність^зірок')
  .replace('TEXTITEM       0 Atmosphere 2', 'TEXTITEM       0 Атмосфера 2'));
writeCob('C:/code/game/_work/testgame/ASCEND00.COB', cob.entries);
console.log('sample build written');
