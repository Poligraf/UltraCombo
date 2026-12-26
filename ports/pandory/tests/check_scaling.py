#!/usr/bin/env python3
"""check_scaling.py PROG GAMEDIR STATE [WxH ...]: the picture at each screen size, in a PC build (software renderer)."""
import os, subprocess, sys, tempfile, concurrent.futures as cf
prog, game, state = map(os.path.abspath, sys.argv[1:4])
sizes = sys.argv[4:] or ['640x480', '1280x720', '1024x600', '384x224', '336x240']
disk = next(p for p in (game + '/kinst.raw', game + '/kinst.chd') if os.path.exists(p))
def one(size):
    W, H = map(int, size.split('x'))
    with tempfile.TemporaryDirectory() as d:
        os.mkdir(d + '/saves')
        env = dict(os.environ, SDL_VIDEODRIVER='offscreen', SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy', ULTRACOMBO_VBLANK='0',
                   KI2_LOAD_MODULE=game + '/ki1-code.so', ULTRACOMBO_TEST_STEP='1', ULTRACOMBO_TEST_END='2850', ULTRACOMBO_TEST_SIZE=size,
                   ULTRACOMBO_TEST_SHOT='2840:' + d + '/shot')
        r = subprocess.run([prog, '--game', 'ki1', '--data-dir', d, '--rom', game + '/ki-l15d.u98', '--sound', game, '--disk', disk,
                            '--settings', d + '/s', '--load', state], env=env, cwd=d, capture_output=True, text=True, timeout=50)
        line = next((l for l in r.stderr.splitlines() if l.startswith('display: ') and 'game 320x240' in l), 'no display line')
        try: shot, src = open(d + '/shot', 'rb').read(), open(d + '/shot.src', 'rb').read()
        except OSError as e: return False, f'{size}: {e}'
    px = lambda b, i: b[i * 4:i * 4 + 3]
    if len(set(px(src, i) for i in range(0, 76800, 7))) < 50: return False, f'{size}: the game\'s picture is empty'
    if len(shot) != W * H * 4: return False, f'{size}: the window is not that size'
    if 'integer' not in line: return None, f'{line} (not a whole factor: not compared)'
    n = int(line.split('integer ')[1].split('x')[0]); x0, y0 = (W - 320 * n) // 2, (H - 240 * n) // 2
    for y in range(H):
        for x in range(W):
            inside = x0 <= x < x0 + 320 * n and y0 <= y < y0 + 240 * n
            want = px(src, (y - y0) // n * 320 + (x - x0) // n) if inside else b'\0\0\0'
            if px(shot, y * W + x) != want: return False, f'{line}: pixel {x},{y} differs'
    return True, f'{line}: every pixel an exact {n}x{n} block, centred'
bad = 0
with cf.ThreadPoolExecutor(5) as ex:
    for ok, what in ex.map(one, sizes):
        print({True: 'PASS', False: 'FAIL', None: 'NOTE'}[ok], what); bad += ok is False
sys.exit(bad)
