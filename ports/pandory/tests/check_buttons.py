#!/usr/bin/env python3
"""check_buttons.py PROG GAMEDIR STATE [ki2]: every cabinet button in the real game, on the PC (build_host.sh made PROG).

GAMEDIR holds your ki-l15d.u98, sound ROMs, kinst.chd or .raw and ki1-code.so built for this PC (make_game.sh --host);
STATE is a save state in a fight at frame 2800. A key event with the cabinet's scancode goes through the whole front end;
the machine's state 80 frames later must equal, bit for bit, that of a run in which upstream's own --script pressed the
arcade's button directly, and must differ from a run with no button."""
import os, subprocess, sys, tempfile, concurrent.futures as cf
prog, game, state = map(os.path.abspath, sys.argv[1:4])
G = sys.argv[4] if len(sys.argv) > 4 else 'ki1'
ROM, SET = {'ki1': ('ki-l15d.u98', 'kinst'), 'ki2': ('ki2-l14.u98', 'kinst2')}[G]
tmp = tempfile.TemporaryDirectory()
env0 = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy', ULTRACOMBO_VBLANK='0',
            KI2_LOAD_MODULE=game + f'/{G}-code.so', KI2_NOCHECKPOINT='1', KI2_DSW='fffff1ff')
disk = next(p for p in (f'{game}/{SET}.raw', f'{game}/{SET}.chd') if os.path.exists(p))

def run(name, args, **env):
    d = f'{tmp.name}/{name}'
    os.makedirs(d + '/saves', exist_ok=True)
    try: r = subprocess.run([prog, '--game', G, '--data-dir', d, '--rom', f'{game}/{ROM}', '--sound', game, '--disk', disk,
                        '--settings', d + '/s', '--load', state] + args, env=dict(env0, **env), cwd=d, capture_output=True, text=True, timeout=25)
    except subprocess.TimeoutExpired: return 'timeout', '', d
    return r.returncode, r.stdout + r.stderr, d
def hash_of(out): return next((l.split('hash ')[1].split()[0] for l in out.splitlines() if 'hash ' in l), None)
def direct(name, script): return hash_of(run(name, ['--headless', '2900'] + (['--script', script] if script else []))[1])
def keys(name, k, end='2900'):
    e = dict(ULTRACOMBO_TEST_STEP='1', ULTRACOMBO_TEST_KEYS=k)
    if end: e['ULTRACOMBO_TEST_END'] = end
    return run(name, [], **e)
def tap(sc, at, n=8, w='g'): return f'{w}{at}:{sc}:d;{w}{at+n}:{sc}:u'

BUTTONS = [(4,'p1hq','A'),(5,'p1hm','B'),(6,'p1hf','C'),(7,'p1lq','D'),(8,'p1lm','E'),(9,'p1lf','F'),
    (82,'p1up','Up'),(81,'p1down','Down'),(80,'p1left','Left'),(79,'p1right','Right'),(12,'coin1','Select I'),
    (14,'p2hq','K'),(15,'p2hm','L'),(16,'p2hf','M'),(17,'p2lq','N'),(18,'p2lm','O'),(19,'p2lf','P'),
    (75,'p2up','PageUp'),(78,'p2down','PageDown'),(74,'p2left','Home'),(77,'p2right','End'),(38,'coin2','Select 9')]
fails = 0
def report(ok, what):
    global fails
    fails += not ok
    print('PASS' if ok else 'FAIL', what, flush=True)

with cf.ThreadPoolExecutor(6) as ex:
    none = direct('none', None)
    assert none, 'the reference run printed no hash'
    print('no button:', none)
    def button(b):
        sc, arcade, name = b
        a, (rc, out, _) = direct('d' + arcade, f'2821:{arcade}:8'), keys('k' + arcade, tap(sc, 2821))
        return rc == 0 and a is not None and a != none and hash_of(out) == a, f'{name} = {arcade}: {hash_of(out)} / {a}'
    def start(p):
        a = direct(f'ds{p}', f'2827:coin{p}:6,2839:start{p}:6')
        rc, out, _ = keys(f'ks{p}', tap(29 + p, 2821))
        return rc == 0 and a != none and hash_of(out) == a, f'Start {p}: a coin, then Start: {hash_of(out)} / {a}'
    def nothing(k, what):
        def f(_):
            rc, out, _ = keys('n' + what.replace(' ', '')[:20], k)
            return rc == 0 and hash_of(out) == none, f'{what}: the game sees nothing'
        return f
    def menu(name, chord, close):
        def f(_):
            rc, out, _ = keys('m' + name, f'{chord};m4:{close}:d;m6:{close}:u')
            return rc == 0 and 'menu=1' in out and hash_of(out) == none, f'{name}: opens the menu, {close} closes it, the game sees nothing'
        return f
    rel = lambda *s: ';'.join(f'm2:{x}:u' for x in s)
    M = f'g2821:30:d;g2823:31:d;{rel(30, 31)}'
    def steps(ks, t=4):
        r = []
        for k in ks: r += [f'm{t}:{k}:d', f'm{t+1}:{k}:u']; t += 3
        return ';'.join(r)
    def path(name, k, want, end='2900'):
        def f(_):
            rc, out, d = keys('p' + name.replace(' ', '')[:24], k, end)
            return rc == 0 and 'bye' in out and want(out, d), name
        return f
    # a save by Start + A, another button's press, then Start + B brings the saved moment back
    has = lambda n: lambda out, d: os.path.exists(f'{d}/saves/{G}-slot{n}.state')
    jobs = [lambda _, b=b: button(b) for b in BUTTONS] + [lambda _: start(1), lambda _: start(2)] + [
        nothing('g2821:10:d;g2829:10:u;g2830:44:d;g2835:44:u;g2836:40:d;g2840:40:u', 'keys without a use'),
        menu('1+2', f'g2821:30:d;g2823:31:d;{rel(30,31)}', 30), menu('2+1', f'g2821:31:d;g2824:30:d;{rel(30,31)}', 31),
        menu('Start+Select P1', f'g2821:30:d;g2823:12:d;{rel(30,12)}', 12), menu('Start+Select P2', f'g2821:31:d;g2823:38:d;{rel(31,38)}', 38),
        path('menu: Up to Quit, A leaves with code 0', M + ';' + steps([82, 4]), lambda o, d: 'sel=13' in o, None),
        path('menu, player 2: PageUp to Quit, K leaves', M + ';' + steps([75, 14]), lambda o, d: 'sel=13' in o, None),
        path('menu: Save, then Load state', M + ';' + steps([81]) + ';m7:4:d;g2826:4:u;g2850:30:d;g2852:31:d;m2:30:u;m2:31:u;' + steps([81, 81]) + ';m10:4:d;g2826:4:u',
             lambda o, d: 'slot 1 loaded, frame 2823' in o and f'{G}-slot1.state written' in o and hash_of(o) == none),
        path('menu: B, C, E and F do nothing', M + ';' + steps([5, 6, 8, 9, 30]), lambda o, d: hash_of(o) == none and 'sel=0' in o and not any(f'sel={i}' in o for i in range(1, 14))),
        path('menu: Save state', M + ';' + steps([81, 4]), lambda o, d: has(1)(o, d) and hash_of(o) == none),
        path('menu: slot 2 by Right, then Save state', M + ';' + steps([81, 81, 81, 79, 82, 82, 4]), lambda o, d: has(2)(o, d)),
        path('menu: Blood by Left', M + ';' + steps([81] * 7 + [80, 30]), lambda o, d: 'blood=2' in o),
        path('hold Start, D: quit', 'g2821:30:d;g2838:7:d', lambda o, d: True, None),
        path('hold Start 2, N: quit', 'g2821:31:d;g2838:17:d', lambda o, d: True, None),
        path('hold Start, A saves; B loads', 'g2821:30:d;g2838:4:d;g2840:4:u;g2841:30:u;g2850:30:d;g2867:5:d;g2869:5:u;g2869:30:u',
             lambda o, d: has(1)(o, d) and 'slot 1 loaded, frame 2838' in o and o.count('frame 2847 ') == 2),
    ]
    for ok, what in ex.map(lambda j: j(0), jobs): report(ok, what)
print('buttons:', 'ALL PASS' if not fails else f'{fails} FAILED')
sys.exit(fails != 0)
