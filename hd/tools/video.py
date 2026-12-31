"""Films the packaged game: the window's picture and the game's own sound.

    python video.py take <name> [name..]   records the takes below into hd/work/video
    python video.py cut                    joins their best parts, with captions -> Ascendancy-HD.mp4 in the root

The film shows the game's own pictures: it stays on this PC, and git ignores it.

The input is the engine's own script (--keys, one step a pass), so the mouse stays free, but it has to stay
out of the game's window meanwhile. The sound goes to a file (SDL's disk driver), not to the speakers.
"""
import ctypes
import ctypes.wintypes as wt
import glob
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
GAME = os.path.join(ROOT, 'AscendancyHD')
WORK = os.path.join(ROOT, 'hd', 'work', 'video')
FFMPEG = glob.glob(os.path.join(ROOT, 'hd', 'toolchain', 'ffmpeg', 'imageio_ffmpeg', 'binaries', '*.exe'))[0]
W, H, X, Y = 1440, 1080, 200, 120
F12 = 0x7B


class Script:
    """Builds a --keys list with a pointer that glides."""

    def __init__(self):
        self.steps, self.at = ['move:600:440'], (600, 440)

    def wait(self, passes):
        self.steps.append(f'-{passes}')
        return self

    def to(self, x, y, passes=None):
        x0, y0 = self.at
        n = passes or max(8, min(26, int(((x - x0) ** 2 + (y - y0) ** 2) ** .5 / 14)))
        for i in range(1, n + 1):
            t = i / n
            t = t * t * (3 - 2 * t)
            self.steps.append(f'move:{round(x0 + (x - x0) * t)}:{round(y0 + (y - y0) * t)}')
        self.at = (x, y)
        return self

    def click(self, x, y, after=60, before=8):
        self.to(x, y).wait(before)
        self.steps.append(f'click:{x}:{y}')
        return self.wait(after)

    def drag(self, x1, y1, x2, y2, after=4):
        self.steps.append(f'drag:{x1}:{y1}:{x2}:{y2}')
        self.at = (x2, y2)
        return self.wait(after)

    def key(self, name, after=60):
        self.steps.append(name)
        return self.wait(after)

    def __str__(self):
        return ','.join(self.steps)


def takes():
    menu = 150
    intro = Script().wait(menu).click(318, 211, 3000)
    new = Script().wait(menu).click(318, 282, 60)
    for _ in range(4):
        new.click(627, 363, 14, 4)
    new.click(530, 100, 40).click(530, 160, 40).click(350, 400, 30).wait(30)
    play = Script().wait(menu).click(318, 317, 60)
    play.wait(20)
    play.click(520, 140, 80)
    for _ in range(3):
        play.click(618, 458, 12, 3)
    play.click(200, 120, 110).to(420, 330).wait(50).key('esc', 40).key('esc', 40)
    play.click(520, 180, 80).click(200, 120, 110).key('esc', 40).key('esc', 40)
    play.click(520, 217, 60)
    for _ in range(4):
        play.drag(300, 160, 170, 400)
    play.wait(50).key('esc', 50)
    play.click(490, 297, 80).click(370, 131, 130)
    chart = Script().wait(menu).click(318, 317, 60).to(495, 378)
    for _ in range(9):
        chart.drag(495, 378, 560, 378, 1)
    chart.to(534, 378)
    for y in (330, 330, 420, 420):
        chart.drag(534, 378, 534, y, 1)
    chart.wait(30)
    war = Script().wait(menu).click(318, 317, 60).click(510, 67, 130).click(168, 350, 100)
    for _ in range(4):
        war.drag(300, 300, 250, 300)
    for _ in range(4):
        war.drag(250, 300, 300, 300)
    war.click(553, 252, 50)
    for gun in (180, 264, 348):
        war.click(553, gun, 14).click(283, 257, 130).click(553, 252, 40)
    war.wait(60)
    old = Script().wait(menu).click(318, 317, 60).click(520, 140, 60).click(200, 120, 700)
    return {'intro': (intro, 75, []), 'new': (new, 24, []), 'chart': (chart, 22, []), 'play': (play, 58, []), 'war': (war, 50, []),
            'old': (old, 34, [(t, F12) for t in (15, 18, 21, 24)])}


def client(h):
    r, p = wt.RECT(), wt.POINT()
    u.GetClientRect(h, ctypes.byref(r))
    u.ClientToScreen(h, ctypes.byref(p))
    return p.x, p.y, r.right, r.bottom


def window_of(pid):
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def each(h, _):
        q = wt.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(q))
        if q.value == pid and u.IsWindowVisible(h):
            found.append(h)
        return True

    u.EnumWindows(each, 0)
    return found[0] if found else None


def take(name, script, seconds, posts):
    folder = os.path.join(WORK, name)
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(os.path.join(GAME, 'saves'), os.path.join(folder, 'saves'))
    sound = os.path.join(folder, 'sound.raw')
    env = {**os.environ, 'SDL_AUDIO_DRIVER': 'disk', 'SDL_AUDIO_DISK_OUTPUT_FILE': sound}
    game = subprocess.Popen(
        [os.path.join(GAME, 'engine', 'AscendancyHD.exe'), '--data', r'data\ua', '--hd', 'hd', '--strings', r'lang\uk.txt',
         '--save-dir', os.path.join(folder, 'saves'), '--window', '--seed', '3', '--keys', str(script)],
        cwd=GAME, env=env, stderr=open(os.path.join(folder, 'game.log'), 'w'))
    try:
        h = None
        while h is None and game.poll() is None:
            time.sleep(.01)
            h = window_of(game.pid)
        x, y, w, g = client(h)
        r = wt.RECT()
        u.GetWindowRect(h, ctypes.byref(r))
        dw, dh = r.right - r.left - w, r.bottom - r.top - g
        u.SetWindowPos(h, wt.HWND(-1), X - (x - r.left), Y - (y - r.top), W + dw, H + dh, 0x10)
        x, y, w, g = client(h)
        assert (w, g) == (W, H), (x, y, w, g)
        began = time.time()
        film = subprocess.Popen(
            [FFMPEG, '-y', '-loglevel', 'error', '-f', 'lavfi', '-i',
             f'ddagrab=output_idx=0:draw_mouse=0:framerate=30:offset_x={x}:offset_y={y}:video_size={W}x{H},hwdownload,format=bgra',
             '-t', str(seconds), '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '14', '-pix_fmt', 'yuv420p',
             os.path.join(folder, 'film.mp4')], stderr=open(os.path.join(folder, 'film.log'), 'w'))
        for at, vk in posts:
            time.sleep(max(0, began + at - time.time()))
            u.PostMessageW(h, 0x100, vk, 1)
            time.sleep(.05)
            u.PostMessageW(h, 0x101, vk, 0xC0000001)
        film.wait(seconds + 30)
        ended = time.time()
        alive = game.poll() is None
        size = os.path.getsize(sound) if os.path.exists(sound) else 0
        made = os.path.getctime(sound) if size else 0
        with open(os.path.join(folder, 'times.txt'), 'w') as f:
            f.write(f'{began - made:.3f} {ended - made:.3f} {size}\n')
        print(name, 'film', os.path.getsize(os.path.join(folder, 'film.mp4')) >> 20, 'MB in', round(ended - began, 1), 's; sound',
              size, 'bytes in', round(ended - made, 1), 's; game', 'running' if alive else game.returncode)
    finally:
        game.kill()


# The times belong to one recording: a new take can run seconds earlier or later, so look at them again after it.
# Take, from, to (seconds), heading, text, and the part of the picture shown (none: all of it).
CLOSE = (800, 600, 240, 478)
TOWN = (640, 480, 640, 420)
WAR = ('Система и бой', 'Флот прибыл к чужой колонии и обстреливает её.')
F12_TEXT = 'Клавиша F12 переключает графику прямо в игре.'
CUT = [
    ('old', 0, 5.2, 'Ascendancy HD', 'Космическая стратегия 1995 года: новый движок, картинка 2560x1920, украинский язык.', None),
    ('intro', 9.5, 16, 'Вступление', 'Фильм 1995 года, увеличенный нейросетью кадр за кадром.', None),
    ('intro', 42, 48, 'Вступление', 'Фильм 1995 года, увеличенный нейросетью кадр за кадром.', None),
    ('intro', 66, 74, 'Вступление', 'Фильм 1995 года, увеличенный нейросетью кадр за кадром.', None),
    ('new', 7, 18, 'Новая игра', 'Выбор расы, плотности звёзд, числа соперников и их настроя.', None),
    ('chart', 8.2, 15, 'Звёздная карта', 'Вращается и наклоняется. Линии - звёздные пути между системами.', None),
    ('play', 10.6, 22, 'Планеты', 'Список своих планет и колония: здания на поверхности и на орбите.', None),
    ('play', 25.3, 31.8, 'Флот', 'Корабли, их оружие, ход, защита и место.', None),
    ('play', 35.5, 40.45, 'Исследования', 'Объёмное дерево технологий.', None),
    ('play', 43.2, 50.7, 'Расы', 'Знакомые расы и переговоры с ними.', None),
    ('war', 10, 20.5, *WAR, None),
    ('war', 24.6, 28.6, *WAR, CLOSE),
    ('war', 32.7, 36.6, *WAR, CLOSE),
    ('old', 12.75, 14.8, 'HD', F12_TEXT, TOWN),
    ('old', 14.87, 17.8, '1995', F12_TEXT, TOWN),
    ('old', 17.87, 20.8, 'HD', F12_TEXT, TOWN),
    ('old', 20.87, 23.8, '1995', F12_TEXT, TOWN),
    ('old', 23.87, 27.4, 'HD', F12_TEXT, TOWN),
]


def panel(path, heading, text):
    """The caption beside the picture, 480x1080."""
    im = Image.new('RGB', (480, H), (9, 14, 24))
    d = ImageDraw.Draw(im)
    fonts = os.path.join(ROOT, 'hd', 'deps', 'fonts', 'firasanscondensed_FiraSansCondensed-')
    big, small = ImageFont.truetype(fonts + 'Medium.ttf', 62), ImageFont.truetype(fonts + 'Regular.ttf', 34)
    d.rectangle((44, 402, 124, 407), fill=(232, 134, 40))
    d.text((44, 425), heading, font=big, fill=(244, 238, 226))
    lines, line = [], ''
    for word in text.split():
        if d.textlength(f'{line} {word}', font=small) > 390:
            lines, line = lines + [line], word
        else:
            line = f'{line} {word}'.strip()
    d.multiline_text((44, 520), '\n'.join(lines + [line]), font=small, fill=(158, 178, 196), spacing=12)
    im.save(path)


def part(i):
    name, a, b, heading, text, crop = CUT[i]
    folder, out = os.path.join(WORK, name), os.path.join(WORK, f'part{i:02}')
    panel(out + '.png', heading, text)
    # The disk driver plays about 1% slower than the clock: `rate` seconds of sound a second.
    began, ended, size = map(float, open(os.path.join(folder, 'times.txt')).read().split())
    rate = size / 176400 / ended
    n = b - a
    joined = [j for j in (i - 1, i + 1) if 0 <= j < len(CUT) and CUT[j][0] == name and abs(CUT[j][2 if j < i else 1] - (a if j < i else b)) < .2]
    ins, outs = (0 if i - 1 in joined else .25), (0 if i + 1 in joined else .25)
    fade = ''.join([f',fade=in:d={ins}' if ins else '', f',fade=out:st={n - outs}:d={outs}' if outs else ''])
    sound = f'atempo={rate:.5f},apad,atrim=0:{n},afade=in:d={ins or .02},afade=out:st={n - (outs or .02)}:d={outs or .02}'
    zoom = 'crop={}:{}:{}:{},'.format(*crop) if crop else ''
    subprocess.run(
        [FFMPEG, '-y', '-loglevel', 'error', '-ss', str(a), '-t', str(n), '-i', os.path.join(folder, 'film.mp4'),
         '-f', 's16le', '-ar', '44100', '-ac', '2', '-ss', f'{(began + .07 + a) * rate:.3f}', '-t', f'{n * rate:.3f}',
         '-i', os.path.join(folder, 'sound.raw'), '-loop', '1', '-framerate', '30', '-t', str(n), '-i', out + '.png', '-filter_complex',
         f'[0:v]{zoom}scale={W}:{H}:flags=lanczos,fps=30{fade},pad=1920:1080:480:0[g];[2:v]format=yuv420p[p];'
         f'[g][p]overlay=0:0,format=yuv420p,setsar=1[v];[1:a]{sound}[a]', '-map', '[v]', '-map', '[a]', '-t', str(n),
         '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '17', '-threads', '3', '-c:a', 'pcm_s16le', out + '.mkv'], check=True)
    return out + '.mkv'


def cut():
    with ThreadPoolExecutor(4) as pool:
        parts = list(pool.map(part, range(len(CUT))))
    names = os.path.join(WORK, 'parts.txt')
    with open(names, 'w') as f:
        f.writelines(f"file '{os.path.basename(p)}'\n" for p in parts)
    film = os.path.join(ROOT, 'Ascendancy-HD.mp4')
    subprocess.run([FFMPEG, '-y', '-loglevel', 'error', '-f', 'concat', '-i', names, '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k',
                    '-movflags', '+faststart', film], check=True)
    print(film, os.path.getsize(film) >> 20, 'MB', round(sum(c[2] - c[1] for c in CUT), 1), 's')


if __name__ == '__main__':
    u = ctypes.windll.user32
    u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    os.makedirs(WORK, exist_ok=True)
    if sys.argv[1] == 'take':
        u.SetCursorPos(u.GetSystemMetrics(0) - 5, u.GetSystemMetrics(1) // 2)
        all_takes = takes()
        for n in sys.argv[2:] or all_takes:
            print(n, 'script', len(str(all_takes[n][0])), 'characters')
            take(n, *all_takes[n])
    else:
        cut()
