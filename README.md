# Ascendancy HD

**[English](#english) · [Українською](#українською) · [По-русски](#по-русски)**

## English

An HD engine and a complete Ukrainian translation for *Ascendancy*, the space strategy game published by The Logic Factory in 1995, together with every tool used to make them.

> **There is no game here.** You need your own copy of Ascendancy. This repository holds no game files, no pictures, sounds or fonts taken from it, and no upscaled art: the tools make the HD art on your computer, from your copy.

### What it does

**The HD version (`hd/`)** runs on Windows without DOSBox. It is [OpenAscendance](https://github.com/mkende/OpenAscendance), Mathias Kende's remake of the game, with an HD layer added:

- a 2560x1920 picture instead of 640x480, in true colour; F12 switches to the 1995 graphics and back at any moment;
- 1569 pictures and the introduction film enlarged by a neural network, fonts drawn anew;
- battle explosions drawn anew as light: flames, sparks, glow and shock waves, with four pictures for each original one;
- living suns with a corona, galaxies, shots and star lanes drawn anew, and a sky of far stars behind every system that turns with the camera;
- living planets: they turn slowly under drifting clouds, lit by their own sun, with a day and a night side, a glowing atmosphere, and the lights of towns on colonies at night;
- ships leave a glowing trail behind them, beams and flashes glow, and the planet screen has the sky and the air of its system;
- race colours and the saves stay the original's, and so do the rules, but for the three mistakes below: the 640x480 screen is still drawn underneath, and tests compare it with the unmodified engine byte for byte;
- a third, stronger opponent, **Antagonizer+**: the authors' own Antagonizer AI with a mistake of theirs corrected, so that it replaces outdated warships. In trial galaxies it was ahead of the original Antagonizer on 88-100% of the maps by day 3000;
- three mistakes of the original's authors put right: the Alien Hospitality project now does improve relations, the Ungooma's ability turns back every ship on a star lane, and races are ranked by the size of their fleets. The launchers ask for it with `--fixes`; without it the rules are those of 1995;
- hints in the research tree and on the ship design screen (Ukrainian): what a technology, a building or a ship's device gives, with numbers from the game's own tables;
- saves of the DOS version load;
- any picture can be replaced with your own PNG.

**The Ukrainian translation (`_work/uk/`)** covers the interface, help, tutorials, race histories, diplomacy and film subtitles. It works in the HD version and in the original DOS game.

**The DOS version (`Ascendancy/`)** has launchers for the original game on Windows 11: DOSBox Staging, with the picture enlarged by Magpie.

### Build the HD version

You need Windows 10 or 11 (x64), PowerShell 7, Node.js, Python 3 and a graphics card with Vulkan. Run everything from the root of the repository.

**1. The game.** Put `ASCEND00.COB`, `ASCEND01.COB`, `ASCEND02.COB` and `LOGIC.FLC` from your copy into `Ascendancy\GAME\`. The tools only read them.

**2. The tools.** Nothing is installed into the system; unpack each one into its folder:

| Folder | What |
|---|---|
| `hd\toolchain\llvm-mingw` | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases) (ucrt, x86_64) |
| `hd\toolchain\cmake`, `hd\toolchain\ninja` | [CMake](https://cmake.org/download/), [Ninja](https://github.com/ninja-build/ninja/releases) |
| `hd\toolchain\esrgan` | [realesrgan-ncnn-vulkan](https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0), the Windows archive, with its `models` |
| `hd\deps\sdl` | [SDL](https://github.com/libsdl-org/SDL/tree/release-3.4.18), tag `release-3.4.18` |
| `hd\deps\catch2` | [Catch2](https://github.com/catchorg/Catch2/tree/v3.16.0), tag `v3.16.0` |
| `hd\deps\fonts` | [Roboto Condensed](https://github.com/google/fonts/tree/main/ofl/robotocondensed): the upright font as `robotocondensed_RobotoCondensed.ttf`, its licence as `robotocondensed_OFL.txt` |

```powershell
python -m venv _work\venv
_work\venv\Scripts\python.exe -m pip install numpy pillow
Set-Alias py3 "$PWD\_work\venv\Scripts\python.exe"
```

**3. The engine and the Ukrainian data.**

```powershell
pwsh -File hd\build.ps1

node tools\cob.js extract Ascendancy\GAME\ASCEND02.COB _work\cob02
py3 tools\intro_font.py _work\cob02\data\intro.fnt _work\intro-uk.fnt C:\Windows\Fonts\pala.ttf
mkdir hd\work\data
copy Ascendancy\GAME\ASCEND0?.COB hd\work\data
node tools\pack-uk.js hd\work\data _work\uk _work\intro-uk.fnt full
```

**4. The HD art.** On a laptop's built-in graphics the pictures took about 20 minutes, the explosions 10 and the film 15. Every enlarged picture is checked against its source; `upscale` can be stopped and run again.

```powershell
py3 hd\tools\make_pack.py extract
py3 hd\tools\make_pack.py upscale
py3 hd\tools\make_pack.py pack
py3 hd\tools\make_fonts.py hd\work\data ASCUA01.COB ASCUA02.COB
py3 hd\tools\film.py extract hd\work\data
py3 hd\tools\film.py upscale
py3 hd\tools\film.py pack hd\work\data
py3 hd\tools\make_pack.py check
```

**5. The game.** `py3 hd\tools\package.py` puts everything together in `AscendancyHD\`. Start it with `Play HD (English).bat` or `Играть HD.bat` (Ukrainian).

Please do not share the finished folder: it contains the game's data and art made from it.

### Ukrainian translation for the DOS game

After making `_work\intro-uk.fnt` as in step 3:

```powershell
node tools\pack-uk.js Ascendancy\GAME _work\uk _work\intro-uk.fnt
```

This writes new archives `ASCUA00-02.COB` beside the originals and the lists `COB-UA.CFG` and `COB-EN.CFG`; copying one of them over `COB.CFG` chooses the language. The launchers do that for you. They expect the whole game in `Ascendancy\GAME\`, [DOSBox Staging 0.83.0](https://github.com/dosbox-staging/dosbox-staging/releases/tag/v0.83.0) in `Ascendancy\DOSBox\` and [Magpie 0.12.1](https://github.com/Blinue/Magpie/releases/tag/v0.12.1) in `Ascendancy\Magpie\`.

### What is where

| Path | What |
|---|---|
| `hd/engine` | the engine: OpenAscendance with the HD layer (C++20, SDL3) |
| `hd/tools` | HD art, explosions, film, packaging, checks |
| `tools` | archives (`.COB`), fonts (`.FNT`), the translation's validator and packer, a loader for DOS4GW executables |
| `_work/uk` | the translation, with its rules and glossary |
| `Ascendancy` | launchers and settings of the DOS version, the project log (in Russian) |
| `CLAUDE.md` | architecture, file formats and commands in more detail |

### Rights

- *Ascendancy*, its data, texts and trademarks belong to their owner, The Logic Factory. This is an unofficial fan project, not connected with it. The Ukrainian texts are a fan translation of the game's own.
- The engine in `hd/engine` is under the [MIT licence](hd/engine/LICENSE), © Mathias Kende.
- `.claude/skills/reverse-engineer-anything` is [REA](https://github.com/morluto/rea), [MIT licence](.claude/skills/reverse-engineer-anything/LICENSE), © morluto.

---

## Українською

HD-рушій і повний український переклад гри *Ascendancy* (The Logic Factory, 1995), а також усі інструменти, якими їх зроблено.

> **Самої гри тут немає.** Потрібна ваша власна копія. У репозиторії немає файлів гри, її картинок, звуків, шрифтів чи збільшеної графіки: HD-графіку інструменти роблять на вашому комп'ютері з вашої копії.

- **HD-версія** працює у Windows без DOSBox: картинка 2560x1920 замість 640x480, нові шрифти, збільшений нейромережею вступний фільм, перемальовані вибухи, сонця, галактики й постріли, зоряне небо за кожною системою, планети повільно обертаються під хмарами, їх освітлює їхнє сонце, а вночі на колоніях світяться міста; за кораблями тягнеться слід двигунів. Є підказки в дереві технологій і до пристроїв корабля, а також сильніший суперник Antagonizer+. Виправлено три помилки авторів: проєкт «Гостинність до чужинців» справді поліпшує стосунки, здібність раси Унгума повертає всі кораблі з зоряних шляхів, сила раси рахується за розміром флоту. F12 будь-коли перемикає графіку на оригінальну. Збереження DOS-версії підходять.
- **Переклад**: інтерфейс, довідка, навчання, історії рас, дипломатія, титри. Працює і в HD-версії, і в оригінальній грі для DOS.
- **Як зібрати**: кроки 1-5 в [англійському розділі](#build-the-hd-version), команди ті самі. Потім запустіть `AscendancyHD\Играть HD.bat`.
- **Лише переклад для DOS**: [окремий розділ](#ukrainian-translation-for-the-dos-game).
- Помітили помилку в перекладі? Напишіть в [Issues](https://github.com/vkarabedyants/ascendancy-hd/issues). Правила й словник: [`RULES.md`](_work/uk/RULES.md), [`GLOSSARY.md`](_work/uk/GLOSSARY.md).

---

## По-русски

HD-движок и полный украинский перевод игры *Ascendancy* (The Logic Factory, 1995), а также все инструменты, которыми они сделаны.

> **Самой игры здесь нет.** Нужна ваша собственная копия. В репозитории нет файлов игры, её картинок, звуков, шрифтов и увеличенной графики: HD-графику инструменты делают на вашем компьютере из вашей копии.

- **HD-версия** работает в Windows без DOSBox: картинка 2560x1920 вместо 640x480, новые шрифты, увеличенный нейросетью вступительный фильм, перерисованные взрывы, солнца, галактики и выстрелы, звёздное небо за каждой системой, планеты медленно вращаются под облаками, их освещает их солнце, а ночью на колониях светятся города; за кораблями тянется след двигателей. Есть подсказки в дереве технологий и к устройствам корабля, а также более сильный соперник Antagonizer+. Исправлены три ошибки авторов: проект «Гостинність до чужинців» правда улучшает отношения, способность расы Унгума возвращает все корабли со звёздных путей, сила расы считается по размеру флота. F12 в любой момент переключает графику на исходную. Сохранения DOS-версии подходят.
- **Языки**: украинский и английский. Русского перевода нет.
- **Как собрать**: шаги 1-5 в [английском разделе](#build-the-hd-version), команды те же. Затем запустите `AscendancyHD\Играть HD.bat`.
- **Подробности**: как всё устроено, что проверено и что нет, описано в [`ДОКУМЕНТАЦИЯ.md`](Ascendancy/ДОКУМЕНТАЦИЯ.md).
