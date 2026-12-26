# Neo 3 Link on Linux: asks the running SteamVR what games get from it and how evenly pictures reach the headset. It only reads. start.sh runs it.
# Usage: python3 measure.py <folder of SteamVR> <seconds>     Prints a line every 5 seconds.
import ctypes as C, glob, os, struct, subprocess, sys, time
WIN = os.name == 'nt'; F = C.WINFUNCTYPE if WIN else C.CFUNCTYPE; now = time.perf_counter if WIN else time.monotonic
vr, seconds = sys.argv[1], float(sys.argv[2]); err = C.c_int(); say = lambda *a: print(*a, flush=True)


class Mesh(C.Structure):  # SteamVR packs its structures to 4 bytes on Linux
    _layout_ = 'ms'; _pack_ = 8 if WIN else 4; _fields_ = [('p', C.POINTER(C.c_float)), ('n', C.c_uint32)]
class Frame(C.Structure):
    _layout_ = 'ms'; _pack_ = 4; _fields_ = [('size', C.c_uint32), ('no', C.c_uint32), ('shown', C.c_uint32), ('mis', C.c_uint32), ('dropped', C.c_uint32), ('flags', C.c_uint32), ('at', C.c_double),
        ('pre', C.c_float), ('post', C.c_float), ('gpu', C.c_float), ('own', C.c_float), ('cpu', C.c_float), ('idle', C.c_float), ('interval', C.c_float), ('present', C.c_float), ('wait', C.c_float),
        ('submit', C.c_float), ('asked', C.c_float), ('poses', C.c_float), ('ready', C.c_float), ('up0', C.c_float), ('up1', C.c_float), ('render', C.c_float), ('pose', C.c_ubyte * 80), ('free', C.c_uint32), ('first', C.c_uint32)]


def connect():
    lib = C.CDLL(os.path.join(vr, 'bin', 'vrclient_x64.dll') if WIN else os.path.join(vr, 'bin/linux64/vrclient.so')); lib.VRClientCoreFactory.restype = C.c_void_p; lib.VRClientCoreFactory.argtypes = [C.c_char_p, C.POINTER(C.c_int)]
    core = lib.VRClientCoreFactory(b'IVRClientCore_003', C.byref(err)); assert core, 'no client in SteamVR (%d)' % err.value
    v = C.cast(C.cast(core, C.POINTER(C.c_void_p))[0], C.POINTER(C.c_void_p)); e = F(C.c_int, C.c_void_p, C.c_int, C.c_char_p)(v[0])(core, 3, None); assert not e, 'SteamVR does not answer (%d)' % e  # 3: a program in the background, starts nothing
    def table(name, n):
        p = F(C.c_void_p, C.c_void_p, C.c_char_p, C.POINTER(C.c_int))(v[3])(core, b'FnTable:' + name, C.byref(err)); assert p, '%s is missing (%d)' % (name, err.value); return (C.c_void_p * n).from_address(p)
    return table(b'IVRSystem_022', 46), table(b'IVRCompositor_027', 40)


def lens(sy):  # to be compared with the driver's own lens profile
    f = [C.c_float() for _ in range(4)]; D = F(C.c_bool, C.c_int, C.c_float, C.c_float, C.POINTER(C.c_float))(sy[3])
    w, h = C.c_uint32(), C.c_uint32(); F(None, C.POINTER(C.c_uint32), C.POINTER(C.c_uint32))(sy[0])(w, h); say('picture for games: %dx%d per eye' % (w.value, h.value))
    for eye in (0, 1):
        F(None, C.c_int, *[C.POINTER(C.c_float)] * 4)(sy[2])(eye, *f); say('eye %d: view %s' % (eye, ' '.join('%.4f' % x.value for x in f)))
        for u, v in ((.5, .5), (.1, .5), (.9, .5), (.5, .1), (.5, .9), (.2, .2), (.8, .8)):
            r = (C.c_float * 6)(); ok = D(eye, u, v, r); say('  lens %.1f %.1f: %s%s' % (u, v, ' '.join('%.5f' % x for x in r), '' if ok else ' refused'))
    for name, p in (('refresh rate', 2002), ('picture timing', 2001), ('eyes behind the tracked point', 2026)): say('%s: %.5f' % (name, F(C.c_float, C.c_uint32, C.c_int, C.POINTER(C.c_int))(sy[22])(0, p, C.byref(err))))


def mesh(sy):  # triangles and the share of the picture for the hidden part, the visible part, the outline
    r = []
    for eye in (0, 1):
        for kind in (0, 1, 2):
            m = F(Mesh, C.c_int, C.c_int)(sy[32])(eye, kind); n = m.n if m.p else 0; p = m.p[:n * 6] if kind < 2 and n else []
            r.append('%d (%.1f%%)' % (n, 50 * sum(abs((p[i + 2] - p[i]) * (p[i + 5] - p[i + 1]) - (p[i + 4] - p[i]) * (p[i + 3] - p[i + 1])) for i in range(0, len(p), 6))) if kind < 2 else str(n))
    return 'hidden area for games, hidden/visible/outline: left %s, right %s' % (' / '.join(r[:3]), ' / '.join(r[3:]))


class Screen:  # the headset's display as the graphics driver counts it: number and moment of the last picture change
    def __init__(self):
        self.fd = None
        if WIN: return
        import fcntl
        for node in sorted(glob.glob('/dev/dri/card*')):
            try: fd = os.open(node, os.O_RDWR | os.O_CLOEXEC)
            except OSError: continue
            for pipe in range(6):
                self.ask = lambda fd=fd, pipe=pipe: (lambda b: (fcntl.ioctl(fd, 0xC018643A, b, True), struct.unpack('<IIqq', b))[1])(bytearray(struct.pack('<IIQQ', 1 | pipe << 1, 0, 0, 0)))
                try: a = self.ask(); time.sleep(.5); b = self.ask()
                except OSError: continue
                n = (b[1] - a[1]) & 0xffffffff; t = b[2] - a[2] + (b[3] - a[3]) * 1e-6
                if n and 65 < n / t < 100 : self.fd, self.period = fd, t / n; say('headset display: generator %d, %.3f Hz' % (pipe, n / t)); return
        say('headset display: its rhythm cannot be read')
    def last(self): r = self.ask(); return r[2] + r[3] * 1e-6


def chip():  # load, clock and power of the graphics chip
    out = []
    for name, pat, unit, div in (('load', 'device/gpu_busy_percent', '%', 1), ('clock', 'device/hwmon/hwmon*/freq1_input', 'MHz', 1e6), ('power', 'device/hwmon/hwmon*/power1_average', 'W', 1e6)):
        for p in glob.glob('/sys/class/drm/card*/' + pat):
            try: out.append('%s %.0f %s' % (name, int(open(p).read()) / div, unit)); break
            except (OSError, ValueError): pass
    return ', '.join(out)


mid = lambda l, q=.5: sorted(l)[min(len(l) - 1, int(len(l) * q))] if l else float('nan')
try: sy, co = connect()
except (OSError, AssertionError) as e: sys.exit('no measurement: %s' % e)
if 'mesh' in sys.argv: print(mesh(sy)); sys.exit()
lens(sy); shown = ''; screen = Screen(); sizes = C.sizeof(Frame); end = now() + seconds; seen = None; start = now()
timings = F(C.c_uint32, C.POINTER(Frame), C.c_uint32)(co[9]); vsync = F(C.c_bool, C.POINTER(C.c_float), C.POINTER(C.c_uint64))(sy[5]); game = F(C.c_uint32)(co[22])
event, bye = F(C.c_bool, C.c_void_p, C.c_uint32)(sy[29]), F(None)(sy[43]); box = C.create_string_buffer(64)
if sizes != 184: sys.exit('no measurement: wrong size %d' % sizes)
turn = 0
while now() < end:
    if turn == 0 or seconds <= 60 and turn % 3 == 0:  # by a new program, as a game that starts now: SteamVR answers a running one the same every time
        m = subprocess.run([sys.executable, '-I', __file__, vr, '0', 'mesh'], stdout=subprocess.PIPE, text=True).stdout.strip()
        if m != shown: say('%s %s' % (time.strftime('%H:%M:%S'), m)); shown = m
    turn += 1
    fr, off, until = {}, [], now() + 5
    while now() < until:
        while event(box, 64):
            if C.c_uint32.from_buffer(box).value == 700: bye(); say('SteamVR closes'); sys.exit()
        a = (Frame * 60)(); a[0].size = sizes
        for x in a[:timings(a, 60)]:
            if seen is None or x.no > seen: fr[x.no] = x
        s, k = C.c_float(), C.c_uint64(); t = now()
        if vsync(C.byref(s), C.byref(k)) and screen.fd is not None: off.append(((t - s.value - screen.last()) / screen.period + .5) % 1 * screen.period * 1000 - screen.period * 500)
        time.sleep(.1)
    l = [fr[k] for k in sorted(fr)][:-3]  # the newest are not finished
    if not l: say('%s no pictures' % time.strftime('%H:%M:%S')); continue
    seen = l[-1].no; n = [sum(1 for x in l if x.shown == i) for i in (1, 2)]; span = l[-1].at - l[0].at
    say('%s %s: %d pictures, %.0f a second | shown once %d, twice %d, longer %d | not shown in time %d, dropped %d, flags %x | graphics ms: game %.1f, SteamVR %.1f (slow ones %.1f) | processor ms: SteamVR %.1f, idle %.1f, present %.1f, wait %.1f | poses ready %.1f, drawing starts %.1f, first seen after %s refreshes%s | %s' % (
        time.strftime('%H:%M:%S'), 'game' if game() else 'no game', len(l), (len(l) - 1) / span if span > 0 else 0, *n, len(l) - sum(n), sum(x.mis for x in l), sum(x.dropped for x in l), __import__('functools').reduce(lambda a, x: a | x.flags, l, 0),
        mid([x.pre + x.post for x in l]), mid([x.own for x in l]), mid([x.own for x in l], .95), mid([x.cpu for x in l]), mid([x.idle for x in l]), mid([x.present for x in l]), mid([x.wait for x in l]), mid([x.poses for x in l]), mid([x.render for x in l]),
        '/'.join('%d:%d' % (k, sum(1 for x in l if x.first == k)) for k in sorted({x.first for x in l})), ' | SteamVR\'s rhythm is off by %.2f ms (%.2f to %.2f)' % (mid(off), mid(off, .05), mid(off, .95)) if off else '', chip()))
