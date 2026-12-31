// Repairs effect names in the Magpie test modes (path separators were lost) and prints all modes.
const fs = require('fs');
const p = 'C:/code/game/Ascendancy/Magpie/config/config.json';
const j = JSON.parse(fs.readFileSync(p, 'utf8'));
const fixes = {
  'Anime4KAnime4K_Upscale_Denoise_L': 'Anime4K\\Anime4K_Upscale_Denoise_L',
  'CuNNyCuNNy-4x8C-NVL-DN': 'CuNNy\\CuNNy-4x8C-NVL-DN',
  'Anime4KAnime4K_3D_Upscale_US': 'Anime4K\\Anime4K_3D_Upscale_US',
};
j.scalingModes.forEach((m, i) => {
  m.effects.forEach(e => { if (fixes[e.name]) e.name = fixes[e.name]; });
  console.log(i, m.name, m.effects.map(e => e.name).join(' -> '));
});
fs.writeFileSync(p, JSON.stringify(j, null, 2));
