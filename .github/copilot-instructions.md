# Repository context

This repository packages and translates Ascendancy (1995) for Windows 11. It combines the original DOS game, portable DOSBox/Magpie binaries, reverse-engineering/repacking tools, and Ukrainian text/font assets.

The main working areas are:
- `Ascendancy/`: runnable distribution. `GAME/` contains the game archives and configuration, `DOSBox/` and `Magpie/` are portable runtimes, and `configs/` contains DOSBox profile fragments.
- `_work/cob00/`, `_work/cob01/`, `_work/cob02/`: extracted original archive contents at each inspection/build stage.
- `_work/uk/`: Ukrainian translation sources; `_work/uk/RULES.md` and `_work/uk/GLOSSARY.md` are authoritative translation rules and terminology.
- `_work/testgame/`: disposable runtime copy used for in-game checks.
- `tools/`: Node.js COB/font/translation utilities. `_work/venv/` contains the Python environment used for the intro font tool.
- `_src/`: unpacked source downloads and original artifacts; treat it as scratch/reference material, not the build output.

`Ascendancy.zip`, the torrent, and the files under `_src/` are source artifacts and should not be rewritten casually.

## Build, run, validate

Prerequisites: Windows, Node.js, and PowerShell for the normal workflow. The intro font builder additionally uses `_work/venv/Scripts/python.exe` with Pillow.

Run the game:
- Ukrainian, neural upscale: `Ascendancy\Играть.bat`
- English, neural upscale: `Ascendancy\Play (English).bat`
- Full launcher options: `Ascendancy\tools\run.ps1 -Mode neural|hd|sharp|crt -Lang ua|en -Exe ASCEND.EXE`

The launcher copies `COB-UA.CFG` or `COB-EN.CFG` to `GAME\COB.CFG`; it does not belong in translation diffs unless intentionally changing the generated language selection.

Validate the entire Ukrainian translation set:

```powershell
node tools\validate-uk.js _work\cob00 _work\uk
```

Validate one translated file:

```powershell
node tools\validate-uk.js _work\cob00 _work\uk static.txt
node tools\validate-uk.js _work\cob00 _work\uk windows.txt
```

The validator exits nonzero for errors and reports warnings separately. Known warning behavior is content-specific; do not weaken its structural checks to remove an advisory.

Pack the generated Ukrainian archives:

```powershell
node tools\pack-uk.js Ascendancy\GAME _work\uk _work\intro-uk.fnt
```

This overwrites `ASCUA00.COB`, `ASCUA01.COB`, `ASCUA02.COB`, and writes `COB-UA.CFG`/`COB-EN.CFG`.

Useful format-specific commands:
- List a COB archive: `node tools\cob.js list Ascendancy\GAME\ASCEND00.COB`
- Extract a COB archive: `node tools\cob.js extract Ascendancy\GAME\ASCEND00.COB _work\cob00`
- Inspect a font: `node tools\fnt.js info Ascendancy\GAME\smfont.fnt`
- Render a font sheet: `node tools\fnt.js sheet Ascendancy\GAME\smfont.fnt _work\sheet.png`
- Rebuild UTF-8 Ukrainian fonts into an archive: `node tools\build-fonts.js Ascendancy\GAME\ASCEND01.COB Ascendancy\GAME\ASCUA01.COB _work` (never the same file twice: that would overwrite the original)
- Build the intro font: `_work\venv\Scripts\python.exe tools\intro_font.py _work\cob02\data\intro.fnt _work\intro-uk.fnt C:\Windows\Fonts\palatinlin.ttf`

There is no package manifest, formal unit-test runner, or configured linter. Structural validation is the primary automated check.

## Binary formats and architecture

The game reads data through COB archives and a font format, rather than normal source-level resources:
- COB: a LE header containing a file count, 50-byte entry names, LE offsets, and concatenated entry data.
- FNT: a 128/256-glyph bitmap table. Each glyph is width plus row-major pixel bytes; glyph offsets may intentionally point to the same data to reduce font memory.
- Text files inside COB are CP1251 game data. Working translation files in `_work/uk/` are UTF-8. `pack-uk.js` performs CP1251 conversion and restores the original CRLF/EOF conventions.
- `COB.CFG` selects which COB archives the DOS executable uses, allowing Ukrainian and English variants to coexist.

Keep archive reconstruction byte-oriented: preserve entry names, offsets, line endings, file sizes, and unchanged entry data unless the task explicitly changes that entry.

The launcher has two output paths:
- Non-neural modes launch DOSBox directly with `ascendancy.conf` plus `hd.conf`, `sharp.conf`, or `crt.conf`.
- Neural mode runs DOSBox at 640x480 and launches Magpie against the exact DOSBox executable path. Magpie profile matching is path-sensitive, and launcher cleanup stops Magpie when it started that session.

## Translation conventions

Follow `_work\uk\RULES.md` and `_work\uk\GLOSSARY.md` before editing translated text. The glossary is mandatory for races, technologies, components, buildings, screens, buttons, and other terminology.

Never edit only the visible word in a script file. Preserve engine syntax and structural fields:
- Keep keywords, IDs, comments, numbers, line/block order, and file line count.
- Preserve `^`, `@@`, `_____`, `^^^^^`, `|NNN|`, and `\n` according to their existing meaning.
- Preserve printf and dip-variable structure. `%m/%y/%t/%s` may be reordered in `.dip` files, but the set and count must remain exact.
- Text in `_work\uk/` uses UTF-8; convert comments to ASCII-safe text through the packer rather than inventing a second encoding.
- Ukrainian text uses CP1251-compatible letters only; avoid Russian-only letters and typographic punctuation. ASCII apostrophe and quotes are used in the translation assets.

The validator defines file-specific structure. In particular:
- `windows.txt` and fixed name lists require coordinates/field changes to remain in place.
- `TEXTITEM` labels and `title`/button labels are length-sensitive.
- `subtitle.txt` uses uppercase `TEXT` entries with `_` in place of spaces.
- `.dip` files preserve `DIPVALUES` and `ACTIONS` structure.

Font changes are constrained by game memory. Prefer shared glyph objects for Latin/Ukrainian lookalikes and other lowercase/uppercase pairs. Current smfont/bigfont assets intentionally reuse glyph data to stay below the engine limit observed at roughly 31.6 KB.
