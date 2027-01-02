"""Puts the HD game together in C:/code/game/AscendancyHD:  package.py

The DOS version in Ascendancy/ is only read. The player's saves in AscendancyHD/saves are never overwritten.
"""
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile

HD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(HD)
GAME = os.path.join(ROOT, 'Ascendancy', 'GAME')
OUT = os.path.join(ROOT, 'AscendancyHD')
COBS = ('ASCEND00.COB', 'ASCEND01.COB', 'ASCEND02.COB')
# The HD version does not come from DOS, and does not go back to it.
TEXTS = {'windows.txt': [('Вийти^в^DOS', 'Вийти^з^гри')]}


def put(src, dst):
    """Copies a file when it is new or changed."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if not (os.path.exists(dst) and filecmp.cmp(src, dst, shallow=False)):
        shutil.copyfile(src, dst)


def text(name, body, encoding='utf-8-sig'):
    path = os.path.join(OUT, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding=encoding, newline='\r\n') as f:
        f.write(body)


def tree(src, dst, skip=()):
    """Makes `dst` the same as `src`."""
    wanted = set()
    for folder, _, names in os.walk(src):
        for n in names:
            rel = os.path.relpath(os.path.join(folder, n), src)
            if rel.split(os.sep)[0] not in skip:
                wanted.add(rel)
                put(os.path.join(src, rel), os.path.join(dst, rel))
    for folder, _, names in os.walk(dst):
        for n in names:
            rel = os.path.relpath(os.path.join(folder, n), dst)
            if rel not in wanted and rel.split(os.sep)[0] not in skip:
                os.remove(os.path.join(dst, rel))


def ukrainian(out):
    """Fresh Ukrainian archives, made in a temporary folder."""
    with tempfile.TemporaryDirectory() as t:
        game, uk = os.path.join(t, 'game'), os.path.join(t, 'uk')
        os.makedirs(game)
        for c in COBS:
            shutil.copyfile(os.path.join(GAME, c), os.path.join(game, c))
        shutil.copytree(os.path.join(ROOT, '_work', 'uk'), uk)
        for name, pairs in TEXTS.items():
            p = os.path.join(uk, name)
            with open(p, encoding='utf8', newline='') as f:
                s = f.read()
            for a, b in pairs:
                assert s.count(a) == 1, (name, a)
                s = s.replace(a, b)
            with open(p, 'w', encoding='utf8', newline='') as f:
                f.write(s)
        r = subprocess.run(['node', os.path.join(ROOT, 'tools', 'pack-uk.js'), game, uk,
                            os.path.join(ROOT, '_work', 'intro-uk.fnt'), 'full'], capture_output=True, text=True, encoding='utf8')
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
        for c in ('ASCUA00.COB', 'ASCUA01.COB', 'ASCUA02.COB'):
            put(os.path.join(game, c), os.path.join(out, c))


BAT = '''@echo off
rem {what}
cd /d "%~dp0"
start "" engine\\AscendancyHD.exe --data data\\{data} --hd hd --save-dir saves --fixes{more}
'''

README = '''ASCENDANCY HD
=============

Это Ascendancy (1995) в высокой чёткости: новый движок для Windows и графика
в 4 раза подробнее (2560x1920 вместо 640x480). DOSBox не нужен.

Запуск
------
  Играть HD.bat                              - на украинском
  Играть HD - Antagonizer (сильный ИИ).bat   - на украинском, новые игры с
                                               усиленным ИИ Antagonizer
  Играть HD - Antagonizer+ (самый сильный ИИ).bat
                                             - то же с исправленной ошибкой
                                               авторов: соперники вовремя меняют
                                               старые корабли и намного сильнее
  Play HD (English).bat                      - оригинальный английский текст

Переведено всё: меню, справка, обучение, истории рас, дипломатия, титры
вступления. По-английски остаются имена звёзд и кораблей в старых сохранениях
и в уроках: они записаны внутри сохранений. В новых играх звёзды украинские.

Уровень ИИ действует на новые игры, сохранение помнит свой. Его можно выбрать
и в игре: "Налаштування" -> "Варіант гри".

Исправленные ошибки авторов
---------------------------
Во всех вариантах, и в старых сохранениях тоже:
  - проект "Гостинність до чужинців" теперь правда улучшает отношения;
  - способность расы Унгума возвращает все корабли с трасс, а не часть;
  - сила расы считается по размеру её флота, а не по числу кораблей.
Вернуть правила 1995 года: уберите --fixes из файла запуска (.bat).

Подсказки
---------
На экране исследований наведите указатель на технологию: рядом появится
подсказка, что она даёт и к чему ведёт. Справа, под словом "Відкриває",
наведите на здание или устройство: подсказка назовёт его действие и цену.
На экране корабля то же самое: наведите на устройство в списке справа,
в ячейке корабля или вверху, где показано выбранное.

Экран
-----
Игра открывается на весь экран. Её картинка имеет форму 4:3, а экран шире,
поэтому она растянута до краёв. Без растяжения (с полосами по бокам):
"Налаштування" -> "Екран" -> "Екран 4:3". Там же можно выбрать окно.

Клавиши
-------
  F12            HD-графика / графика 1995 года, в любой момент
  Alt+Enter      окно / весь экран
  Alt+L, Alt+S   загрузить, сохранить
  Alt+M, Alt+N   музыка, звуки: выключить / включить
  Alt+G          снимок экрана (папка saves)
  Alt+X          выход
  Shift+клик     справка о том, на что нажали
  Колёсико мыши прокручивает списки.

Громкость, окно и графика меняются в главном меню: "Налаштування" / "Options".

Сохранения
----------
Лежат в папке saves, общие для всех вариантов запуска. Сохранения DOS-версии
уже скопированы туда; оригиналы в папке Ascendancy не меняются.

Своя графика
------------
Любую картинку можно заменить своей: положите PNG в
  hd\\override\\<файл>\\<номер кадра>.png
Например hd\\override\\raceflag_shp\\0.png. Размер: ровно в 4 раза больше
оригинального кадра. Список всех кадров и размеров: hd\\manifest.json.

Что внутри
----------
  engine\\   движок OpenAscendance (лицензия MIT) с добавленным HD-режимом
  hd\\       HD-графика, шрифты и вступительный фильм
  data\\     данные игры, украинские и английские
  lang\\     перевод собственных текстов движка
  saves\\    сохранения и настройки

HD-графика сделана нейросетью Real-ESRGAN из вашей копии игры и лежит только
на этом компьютере. Её и файлы игры нельзя выкладывать в общий доступ: права
на Ascendancy принадлежат The Logic Factory.

Папку AscendancyHD можно переносить куда угодно. DOS-версия (папка
Ascendancy) от неё не зависит и работает как раньше.
'''


def main():
    exe = os.path.join(HD, 'build', 'release', 'src', 'app', 'open_ascendance.exe')
    put(exe, os.path.join(OUT, 'engine', 'AscendancyHD.exe'))
    put(os.path.join(HD, 'engine', 'LICENSE'), os.path.join(OUT, 'engine', 'LICENSE.txt'))
    put(os.path.join(HD, 'deps', 'fonts', 'robotocondensed_OFL.txt'),
        os.path.join(OUT, 'hd', 'fonts', 'LICENSE - Roboto Condensed (OFL).txt'))
    for lang in ('en', 'ua'):
        out = os.path.join(OUT, 'data', lang)
        put(os.path.join(GAME, 'LOGIC.FLC'), os.path.join(out, 'LOGIC.FLC'))
        names = COBS if lang == 'en' else ('ASCUA00.COB', 'ASCUA01.COB', 'ASCUA02.COB')
        text(os.path.join('data', lang, 'COB.CFG'), '\n'.join(names) + '\n', 'ascii')
    for c in COBS:
        put(os.path.join(GAME, c), os.path.join(OUT, 'data', 'en', c))
    ukrainian(os.path.join(OUT, 'data', 'ua'))
    put(os.path.join(HD, 'lang', 'uk.txt'), os.path.join(OUT, 'lang', 'uk.txt'))
    for part in ('frames', 'film'):
        tree(os.path.join(HD, 'pack', part), os.path.join(OUT, 'hd', part))
    for n in os.listdir(os.path.join(HD, 'pack', 'fonts')):
        put(os.path.join(HD, 'pack', 'fonts', n), os.path.join(OUT, 'hd', 'fonts', n))
    put(os.path.join(HD, 'pack', 'manifest.json'), os.path.join(OUT, 'hd', 'manifest.json'))
    os.makedirs(os.path.join(OUT, 'hd', 'override'), exist_ok=True)
    saves = os.path.join(OUT, 'saves')
    if not os.path.isdir(saves):
        os.makedirs(saves)
        for n in os.listdir(GAME):
            if n.lower().endswith('.sav') or n.lower() == 'resume.gam':
                shutil.copy2(os.path.join(GAME, n), os.path.join(saves, n))
    uk = ' --strings lang\\uk.txt'
    text('Играть HD.bat', BAT.format(what='Ascendancy HD in Ukrainian', data='ua', more=uk), 'ascii')
    text('Играть HD - Antagonizer (сильный ИИ).bat',
         BAT.format(what='Ascendancy HD in Ukrainian, new games with the Antagonizer AI', data='ua',
                    more=uk + ' --variant antagonizer'), 'ascii')
    text('Играть HD - Antagonizer+ (самый сильный ИИ).bat',
         BAT.format(what='Ascendancy HD in Ukrainian, new games with the corrected Antagonizer AI', data='ua',
                    more=uk + ' --variant antagonizer-plus'), 'ascii')
    text('Play HD (English).bat', BAT.format(what='Ascendancy HD, original English text', data='en', more=''), 'ascii')
    text('КАК ИГРАТЬ HD.txt', README)
    total = sum(os.path.getsize(os.path.join(f, n)) for f, _, ns in os.walk(OUT) for n in ns)
    print(OUT, round(total / 1e6), 'MB')


if __name__ == '__main__':
    main()
