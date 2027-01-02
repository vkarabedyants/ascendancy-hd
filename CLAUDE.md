# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A Windows 11 port and Ukrainian localization of the DOS game Ascendancy (1995): the original game, portable DOSBox Staging and Magpie, and Node.js/Python tools that unpack, translate and repack the game's data. There is no source code for the game itself; everything about its formats was reverse engineered.

`Ascendancy/ДОКУМЕНТАЦИЯ.md` (in Russian) is the project log: current status, what is still unverified in-game, next steps, and the reasoning behind graphics and font choices. Read it before continuing work and update it when status changes. `Ascendancy/КАК ИГРАТЬ.txt` is the player-facing readme.

The git repository is public on GitHub (`README.md` is its front page) and holds only our own work: tools, translations, documents, launchers and the HD engine. The game's data, everything derived from it (archives, `_work/cob*`, `hd/pack`, `AscendancyHD/`) and downloaded binaries are ignored, so they cannot be recovered from history; never add them.

## Commands

Run from the repo root. There is no package manifest, test suite or linter; the validator is the only automated check.

```powershell
# Validate all translations, or only named files (exit 1 on any ERROR; WARN is advisory, mostly length)
node tools\validate-uk.js _work\cob00 _work\uk
node tools\validate-uk.js _work\cob00 _work\uk static.txt

# Texts of the help, tutorials, histories and diplomacy as numbered lines, for retranslating many at once
node tools\uk-units.js extract|check|apply   (usage in the file)

# Build the Ukrainian archives into the game folder (third argument optional: adds ASCUA02.COB)
node tools\pack-uk.js Ascendancy\GAME _work\uk _work\intro-uk.fnt

# Inspect archives and fonts
node tools\cob.js list Ascendancy\GAME\ASCEND00.COB
node tools\cob.js extract Ascendancy\GAME\ASCEND00.COB _work\cob00
node tools\fnt.js info _work\cob01\data\smfont.fnt
node tools\fnt.js sheet _work\cob01\data\smfont.fnt _work\sheet.png

# Rebuild the intro subtitle font (Pillow and Capstone live in this venv)
_work\venv\Scripts\python.exe tools\intro_font.py _work\cob02\data\intro.fnt _work\intro-uk.fnt C:\Windows\Fonts\pala.ttf

# Run the game (the .bat launchers are thin wrappers around this)
Ascendancy\tools\run.ps1 -Mode neural|hd|sharp|crt -Lang ua|en -Exe ASCEND.EXE|ANTAG.EXE
```

The validator reports no errors now, only a dozen length warnings: any ERROR is real.

### HD version

```powershell
pwsh -File hd\build.ps1 -Tests                         # build the engine (compiler in hd\toolchain)
_work\venv\Scripts\python.exe hd\tools\make_pack.py pack [prefix..]   # upscaled pictures -> hd\pack (explosions take 8 min, the rest under one: name prefixes)
_work\venv\Scripts\python.exe hd\tools\make_pack.py check            # every frame: loads, 4x, right place
_work\venv\Scripts\python.exe hd\tools\package.py  # hd\ + translations -> AscendancyHD\ (keeps its saves)
node hd\tools\tour.js <data folder> <out> [filter] [parallel]  # screens: 640x480 frame must equal the original engine's
$env:OA_DATA='<data folder>'; $env:OA_HD='C:/code/game/hd/pack'
hd\build\release\tests\oa_tests.exe "[hd]"           # one group of tests; runtests.js runs them all
```

`oa_tests.exe "[text]"` measures every help, history and diplomacy text against its box: run it on a Ukrainian data folder after changing translations.

47 engine tests fail and 5 hang without the CD's own saves, in the unmodified engine too (`hd\build\base`): compare lists, not counts. The engine opens a message box on a bad option, so a scripted run with one hangs.

## Architecture

### Data flow

```
GAME/ASCEND00-02.COB  --cob.js extract-->  _work/cob00..02   (English originals, reference for the validator)
_work/uk/*.txt|*.dip  (UTF-8 translations, same file names as in _work/cob00)
        |  validate-uk.js: structure compared with _work/cob00
        v
pack-uk.js:  ASCEND00 + translations            -> ASCUA00.COB  (files missing from _work/uk stay English)
             ASCEND01 + ukglyphs.js glyphs      -> ASCUA01.COB  (smfont, bigfont)
             ASCEND02 + _work/intro-uk.fnt      -> ASCUA02.COB  (optional)
             writes COB-UA.CFG / COB-EN.CFG
run.ps1:     copies COB-<LANG>.CFG over COB.CFG, then starts DOSBox
```

- Edits in `_work/uk/` do not reach the game until `pack-uk.js` runs.
- The game takes its archive list only from `GAME/COB.CFG`. That is the whole language switch, and `run.ps1` overwrites the file on every launch, so never edit it by hand.
- `COB-UA.CFG` points to `ASCUA02.COB` whenever that file exists, even if the current `pack-uk.js` run did not get an intro font.
- `GAME/ASCEND0*.COB` are the pristine inputs for every build and for English mode; never write to them. In particular, do not run `build-fonts.js` with the same input and output path: `pack-uk.js` already calls it as a module. Untouched copies are in `_src/inner/Ascendancy/` and `Ascendancy.zip`. The `ASCEND0*.COB` files in `_work/testgame/` are partly modified test files, not a source to restore from.

### Launcher and graphics

The game renders 640x480 in 256 colors, so image quality comes only from scaling the finished frame. `configs/ascendancy.conf` holds common DOSBox settings and `configs/<mode>.conf` is layered on top.

- `hd`, `sharp`, `crt`: DOSBox fullscreen with a shader.
- `neural` (default): DOSBox runs in a 640x480 window and Magpie scales it to fullscreen. This relies on two things in `run.ps1`: Magpie matches its profile by the exact path of `dosbox.exe` (rewritten into `Magpie/config/config.json` at launch), and `SDL_WINDOWS_DPI_SCALING=0` keeps the window at true 1:1 pixels on high-DPI displays. If `config.json` is missing, it is recreated from `Ascendancy/tools/magpie-config.template.json`.

### HD version (`hd/`, output `AscendancyHD/`)

`hd/engine` is OpenAscendance (C++20, SDL3, MIT) with an HD layer. The game's 8-bit 640x480 screen is untouched and must stay bit-exact; beside it lives a 2560x1920 twin (`HdCanvas`, pixels `0xIIRRGGBB`, II = palette index), and each `vfx_*` drawing function draws in both (`src/gfx/hd_draw.cpp`). `HdStore` (`src/assets/hd_store.cpp`) reads the pack and falls back to the enlarged original for a missing frame; `override/<file>/<n>.png` replaces a frame. The battle's explosions are not enlarged frames but light drawn by `hd/tools/blasts.py` (`.hdp` version 2: four moments per original frame, chosen by `HdCanvas::set_moment`, opacity from brightness, margins beyond the original's frame). Suns, galaxies, shots, map stars and lane balls are drawn by `hd/tools/lights.py` (light too; a sun adds its body's opacity, flags 4|1), pointers by `hd/tools/pointers.py`. The sky and the sun's shine in the system view are the engine's own (`src/gfx/hd_sky.cpp`), in the twin only; the star map has faint gas but no stars on purpose, extra ones would read as real. So are the sun's light on planets and ships, the air and the towns of colonies (`src/gfx/hd_light.cpp`), the glow of beams, flashes and research links (`vfx_glow_line`) and the fine grid (`vfx_far_line_draw`). The planet screen has the same sky and air (`PlanWnd::draw_sky`, `draw_air`). Planets turn under drifting clouds (`src/gfx/hd_globe.cpp`: the picture without its painted light, its middle laid around the ball three times), in the system view and its panel, so the view is drawn again without events (`BatModeWnd::live`); ships leave a trail along their way (`vfx_trail`). `[.hdspace]`, `[.hdglobe]` and `[.hdflight]` take pictures of systems from afar and near, of each kind of planet and of a flight. The `[hd]` tests that need the real pack are skipped when the whole group runs in one process: name them, or use `runtests.js`. Race-coloured frames carry a matte and a shade plane, so palette tables recolour them. Full screen stretches the 4:3 picture over the display unless `options.cfg` says otherwise (`Display::place`). `tr()` translates the engine's own texts from `hd/lang/uk.txt`; its `@` lines are the hints of the research and the ship design screens (`src/screens/res_hints.cpp`), which exist only when they are there, so without `--strings` the 8-bit screen stays the original's. Hint numbers come from the game's tables; the ones written into the texts were checked against the rules in `src/game`.

Opponents: `game/variant.h`. `antagonizer` is `ANTAG.EXE` with its bugs kept; `antagonizer-plus` is the same with one of them corrected (`ship_obsolescence` in `antag_ai.cpp`). Test both with `is_antagonizer()`, never `== kAntagonizer`. Five smaller bugs of the AI were corrected on trial and gained nothing. Three bugs of the rules are put right by `Session::fixes` in every variant (Alien Hospitality, Ungooma's ability, the ranking by fleet size; `tests/fixes_test.cpp`): off by default, so that the tests and the tour compare with the original, and switched on by `--fixes` in the packaged launchers and `live.ps1`. The other bugs are marked `Original bug kept`.

The pack is made by a neural network on a shared Intel GPU, which can silently return garbage under load: `make_pack.py` checks every output against its source, and nothing should skip that check.

### Formats

- **COB**: `u32` file count, 50-byte names, `u32` offsets, data. An entry's size is implied by the next offset.
- **FNT**: magic, `u32` glyph count, height, transparent color, offset table; each glyph is `u32` width plus row-major pixel bytes. Originals have 128 glyphs; the engine also draws codes 128-255 if the font is extended to 256, which is how CP1251 Cyrillic works.
- **Font memory limit**: the game crashes (`Assert Failed: flic.cpp Line 1507`) when smfont and bigfont together are too large: 24.4 KB works, 31.6 KB fails, the current build is 19.1 KB. The size stays low because Cyrillic lookalikes reuse the Latin glyph and all empty codes share one glyph. Both FNT writers deduplicate by object identity, so copying a glyph object silently undoes the saving.
- **Intro font**: the same memory limit; `pack-uk.js` keeps only the letters used in `subtitle.txt` (28 KB of 84 KB), so a changed subtitle needs a rebuild, never a hand-made `ASCUA02.COB`. The HD version needs the whole font (`pack-uk.js ... full`, as `package.py` calls it): the letters of its pack are matched against it, and with the small one its film has no titles.
- **Text**: `_work/uk/` is UTF-8 with any line endings; `pack-uk.js` produces CP1251 and restores the original CRLF and the trailing Ctrl+Z (0x1A). The encoder accepts Russian ъ, ы and э even though the fonts have no glyphs for them; only the validator catches those.

`tools/le.py` loads DOS4GW LE executables with relocations applied and provides Capstone disassembly for studying `ASCEND.EXE`. It is mainly used as an importable module (`LE(path).disasm(addr)`).

## Translating

`_work/uk/RULES.md` (markup, printf and length rules) and `_work/uk/GLOSSARY.md` (mandatory names for races, technologies, items, buildings, screens and buttons) are authoritative; read both before touching a translation. The game files are scripts parsed by the engine, so only player-visible text may change. The rules that are easiest to break:

- `static.txt` and help texts use positional printf: keep the order and number of specifiers. An English plural suffix (`day%s`) becomes `%.0s`, which consumes the argument and prints nothing.
- In `.dip` files `%m %y %t %s` are named variables: they can be reordered, but the set and count must match.
- Names in `restree`, `gizmos` and `planitem` use `^` instead of spaces.
- `subtitle.txt`: only `TEXT` lines change, in uppercase, with `_` instead of spaces.
- Only ASCII plus Ukrainian letters: ASCII `'` and `"`, `-` instead of a dash, `...` instead of an ellipsis character.
- `static.txt` strings 171-177 stay in English on purpose: they are printed in DOS text mode, where CP1251 is unreadable.

The validator picks its checks by file name, so a new kind of file needs a branch in `validate()`; otherwise only its characters and line count are checked.
