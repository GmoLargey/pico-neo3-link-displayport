# Our own controller model for SteamVR, built from formulas: package/pc/n3ldp/resources/rendermodels/neo3_l and neo3_r. Run from the project root, takes about 20 seconds.
# The sizes are those of the real controller (the ring has to sit where the real one is), the zero point and the pose points are those of SteamVR's Touch controllers, seen from the hand. No part of PICO's mesh or textures is used.
import json, math, os, struct, sys, zlib
OUT = sys.argv[1] if len(sys.argv) > 1 and __name__ == '__main__' else 'package/pc/n3ldp/resources/rendermodels'; CELL = 2. # mm
sub = lambda a, b: (a[0] - b[0], a[1] - b[1], a[2] - b[2]); add = lambda a, b, k=1.: (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k); dot = lambda a, b: a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
cross = lambda a, b: (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def unit(a): l = math.sqrt(dot(a, a)) or 1; return (a[0] / l, a[1] / l, a[2] / l)
def smin(a, b, k): h = max(k - abs(a - b), 0) / k; return min(a, b) - h * h * k / 4
def smax(a, b, k): return -smin(-a, -b, k)
def table(t, x): # smooth curve through (x, y...) rows
    i = 0
    while i < len(t) - 2 and x > t[i + 1][0]: i += 1
    f = min(1, max(0, (x - t[i][0]) / (t[i + 1][0] - t[i][0]))); o = []; L = lambda k: t[max(0, min(len(t) - 1, k))]; w = t[i + 1][0] - t[i][0]
    for c in range(1, len(t[0])): a, b = L(i)[c], L(i + 1)[c]; m, n = ((L(j + 1)[c] - L(j - 1)[c]) / (L(j + 1)[0] - L(j - 1)[0]) * w for j in (i, i + 1)); o.append((2 * f ** 3 - 3 * f * f + 1) * a + (f ** 3 - 2 * f * f + f) * m + (3 * f * f - 2 * f ** 3) * b + (f ** 3 - f * f) * n)
    return o

# --- the shape, in millimetres, right hand. x right, y up, z towards the user
M = unit((-.076, .952, -.298)); PLATE = 19.0; AWAY = unit(cross(M, (1, 0, 0))); RIGHT = cross(AWAY, M) # the plate with the buttons: its normal, height and directions
def on(x, z, h=0): return add((x, (PLATE - M[0] * x - M[2] * z) / M[1], z), M, h) # a place on the plate
MID = on(2.3, 30)
N, U, W = (.136, -.208, .969), (.990, 0, -.139), (.029, .978, .206) # the ring: axis, right, up
GROW = 3.9 # a real ring is 98 mm wide by the ruler. It grows to both sides and upwards, its lower edge stays on the head
RING = [r + GROW for r in (44.7, 46.6, 47.4, 44.9, 41.6, 41.4, 44.5, 47.4, 47.0, 44.6, 43.8, 44.0, 44.5, 44.6, 44.6, 44.6, 44.5, 44.3)] # outer radius every 20 degrees from -180
def ring(across=22, around=108): # swept once around
    def radius(turn):
        t = turn * 18; i = int(t) % 18; f = t - int(t); w = [RING[(i + k) % 18] for k in (-1, 0, 1, 2)]
        return w[1] + .5 * f * (w[2] - w[0] + f * (2 * w[0] - 5 * w[1] + 4 * w[2] - w[3] + f * (3 * (w[1] - w[2]) + w[3] - w[0])))
    def at(turn, s): # s: once around the cross-section, a rounded bar that bulges outwards
        q = math.tau * s; x, y = math.cos(q), math.sin(q); e = 2 / 5; x, y = abs(x) ** e * (1 if x > 0 else -1), abs(y) ** e * (1 if y > 0 else -1); c = 13.35 * y; r = radius(turn % 1) - 3.4 + 3.4 * x - (1.5 if x > 0 else -.2) * y * y * abs(x); g = (turn - .5) * math.tau
        a, b = r * math.cos(g) - 2.9, r * math.sin(g) + 39.7 + GROW + .17 * c; return add(add(tuple(a * k for k in U), W, b), N, c - 16.1)
    V, F = [], []
    for i in range(around):
        for j in range(across): t, s = i / around, (j + .5) / across; n = cross(sub(at(t + .002, s), at(t - .002, s)), sub(at(t, s + .004), at(t, s - .004))); V.append((at(t, s), unit(n))); F.append([i * across + j, i * across + (j + 1) % across, (i + 1) % around * across + (j + 1) % across, (i + 1) % around * across + j])
    return V, F
GRIP = [(40, 8.0, 17.5, 17.6, 15.6), (58, 9.0, 20.6, 17.2, 17.1), (76, 9.3, 19.0, 15.4, 17.7), (92, 8.9, 16.5, 14.8, 17.7), (108, 8.7, 14.0, 13.3, 17.0), (124, 8.1, 11.8, 11.7, 15.6), (138, 7.6, 10.5, 10.6, 14.2)] # z, middle x y, half width, half height
def handle(p):
    x, y, a, b = table(GRIP, p[2]); u, v = (p[0] - x) / a, (p[1] - y) / b; u *= 1 + .10 * v; q = (abs(u) ** 2.3 + abs(v) ** 2.3) ** (1 / 2.3); return smax(smax((q - 1) * min(a, b), p[2] - 136, 14), 38 - p[2], 6)
def head(p):
    d = sub(p, MID); h = dot(M, d); r = math.sqrt(max(0, dot(d, d) - h * h)); R = 27.6 if h > -4 else 27.6 - .0165 * (-4 - h) ** 2 - .12 * (-4 - h); return smax(smax((r - R + .25) * .9, h + .4, 2.6), -34 - h, 9)
def slab(p): # between the head and the ring
    t = min(1, max(0, (10 - p[2]) / 24)); x, y = 3 - 6 * t, 13.5 - 8.2 * t; a, b, c = abs(p[0] - x) - 10.5, abs(p[1] - y) - .8, abs(p[2] + 1) - 9; return math.sqrt(max(a, 0) ** 2 + max(b, 0) ** 2 + max(c, 0) ** 2) + min(max(a, b, c), 0) - 1.9
def poly(q, P): # distance to a polygon
    d, s = 1e9, 1
    for i in range(len(P)):
        a, b = P[i - 1], P[i]; e = (b[0] - a[0], b[1] - a[1]); w = (q[0] - a[0], q[1] - a[1]); t = min(1, max(0, (w[0] * e[0] + w[1] * e[1]) / (e[0] ** 2 + e[1] ** 2))); d = min(d, (w[0] - e[0] * t) ** 2 + (w[1] - e[1] * t) ** 2)
        if (a[1] > q[1]) != (b[1] > q[1]) and q[0] < (b[0] - a[0]) * (q[1] - a[1]) / (b[1] - a[1]) + a[0]: s = -s
    return s * math.sqrt(d)
PULL, HINGE = 13., (12., 18.) # the trigger turns by this many degrees around y z
def trigger(p, hollow=True): # seen from the side, hollowed in front for the finger
    z, y = p[2], p[1]; d = poly((z, y), [(14, 13), (15.5, 7), (27.5, -11), (35.5, -4.5), (36, 13)]) - 1.6; w = 12.4 + .12 * (y + 10)
    if hollow: d = smax(d, 18 - math.hypot(z - 6.8, y + 10.5), 3)
    return smax(d, abs(p[0] - 4.3) - w, 5)
def pulled(p, k): a = math.radians(PULL * k); y, z = p[1] - HINGE[0], p[2] - HINGE[1]; return (p[0], HINGE[0] + y * math.cos(a) - z * math.sin(a), HINGE[1] + y * math.sin(a) + z * math.cos(a)) # where this place was before the pull
def way(p): # everything the trigger passes on its way, and the hollow in front of it
    if not (-14 < p[0] < 23 and -18 < p[1] < 20 and 6 < p[2] < 48): return 9.
    a, b, c = (trigger(pulled(p, k), False) for k in (0, .5, 1)); return smin(smin(a, b, 1.5), c, 1.5)
GAP = .8
def body(p): return smin(smax(smin(head(p), handle(p), 9), dot(M, p) - PLATE + .4, 2.6), slab(p), 6)
def shell(p): return smax(body(p), GAP - way(p), 3.2) # with the opening the trigger moves in
A, B = (62.5, 9.5), (75.5, 22.) # the grip button on the side of the handle, from z y to z y
def side(p):
    w = (p[2] - A[0], p[1] - A[1]); e = (B[0] - A[0], B[1] - A[1]); t = min(1, max(0, (w[0] * e[0] + w[1] * e[1]) / (e[0] ** 2 + e[1] ** 2))); s = math.hypot(w[0] - e[0] * t, w[1] - e[1] * t) - 7.4; h = smin(handle(p), head(p), 9); return max(smax(s, h - 2.8, 3), -h - 2.5, p[0] - 6)

# --- from the shape to triangles: one point per cell on the border, pulled onto the surface
def steps(a, b, cell, fine): # places along one direction, closer together between fine[0] and fine[1]
    o = [a]
    while o[-1] < b + cell: o.append(o[-1] + (fine[2] if fine and fine[0] <= o[-1] < fine[1] else cell))
    return o
def mesh(f, lo, hi, cell=CELL, fine=(None,) * 3):
    G = [steps(a, b, cell, c) for a, b, c in zip(lo, hi, fine)]; n = [len(a) for a in G]; at = lambda i, j, k: (G[0][i], G[1][j], G[2][k]); g = [[[f(at(i, j, k)) for k in range(n[2])] for j in range(n[1])] for i in range(n[0])]; ids, V, F = {}, [], []
    def grad(p, e=.05): return ((f(add(p, (e, 0, 0))) - f(add(p, (-e, 0, 0)))) / (2 * e), (f(add(p, (0, e, 0))) - f(add(p, (0, -e, 0)))) / (2 * e), (f(add(p, (0, 0, e))) - f(add(p, (0, 0, -e)))) / (2 * e))
    C = [(a, b, c) for a in (0, 1) for b in (0, 1) for c in (0, 1)]; E = [(a, b) for a in C for b in C if sum(b) - sum(a) == 1 and all(y >= x for x, y in zip(a, b))]
    for i in range(n[0] - 1):
        for j in range(n[1] - 1):
            for k in range(n[2] - 1):
                v = {c: g[i + c[0]][j + c[1]][k + c[2]] for c in C}; m = [x < 0 for x in v.values()]
                if all(m) or not any(m): continue
                s, c = (0, 0, 0), 0
                for a, b in E:
                    if (v[a] < 0) != (v[b] < 0): t = v[a] / (v[a] - v[b]); s = add(s, tuple(x + (y - x) * t for x, y in zip(a, b))); c += 1
                p = o = tuple(G[a][q] + s[a] / c * (G[a][q + 1] - G[a][q]) for a, q in enumerate((i, j, k)))
                for _ in range(3): d = grad(p); p = add(p, d, -f(p) / max(dot(d, d), .05))
                if math.dist(p, o) > 1.6 * cell: p = o
                ids[i, j, k] = len(V); V.append((p, unit(grad(p, .3))))
    for (i, j, k) in ids:
        for ax in range(3):
            q = [i, j, k]; e = [0, 0, 0]; e[ax] = 1; a, b = g[i][j][k] < 0, None
            if min(q[(ax + 1) % 3], q[(ax + 2) % 3]) < 1: continue
            b = g[i + e[0]][j + e[1]][k + e[2]] < 0
            if a == b: continue
            c = []
            for x, y in ((0, 0), (1, 0), (1, 1), (0, 1)): r = [i, j, k]; r[(ax + 1) % 3] -= x; r[(ax + 2) % 3] -= y; c.append(ids[tuple(r)])
            F.append(c if a else c[::-1])
    return V, F
def turned(c, prof, S=28): # a profile (radius, height) turned around the plate's normal; hard edges where a point is there twice
    X, Y = RIGHT, AWAY; V, F = [], []
    P = [(*prof[i], (prof[min(i + 1, len(prof) - 1)][1] - prof[max(i - 1, 0)][1], prof[max(i - 1, 0)][0] - prof[min(i + 1, len(prof) - 1)][0])) for i in range(len(prof))] # with the direction outwards
    for r, h, (nr, nh) in P:
        l = math.hypot(nr, nh) or 1
        for s in range(S): w = math.tau * s / S; d = add(tuple(x * math.cos(w) for x in X), Y, math.sin(w)); V.append((add(add(c, d, r), M, h), unit(add(tuple(x * nr / l for x in d), M, nh / l))))
    for i in range(len(P) - 1):
        if P[i][:2] == P[i + 1][:2]: continue
        for s in range(S): a, b, c_, d = i * S + s, i * S + (s + 1) % S, (i + 1) * S + (s + 1) % S, (i + 1) * S + s; F.append([a, b, c_, d])
    return V, F

# --- colours and symbols: a 4 x 4 sheet
SHEET = dict(body=(0, 0, (58, 63, 72)), ring=(1, 0, (58, 63, 72)), plate=(2, 0, (20, 22, 26)), key=(3, 0, (86, 93, 104)), trigger=(0, 1, (38, 42, 49)), accent=(1, 1, (40, 150, 124)), stick=(2, 1, (30, 33, 39)), a=(0, 2), b=(1, 2), x=(2, 2), y=(3, 2), menu=(0, 3), system=(1, 3), rest=(2, 3)); Q = 64
LINES = dict(a=[(-.5, -.6, 0, .65), (0, .65, .5, -.6), (-.28, -.15, .28, -.15)], x=[(-.45, -.6, .45, .6), (-.45, .6, .45, -.6)], y=[(-.45, .6, 0, 0), (.45, .6, 0, 0), (0, 0, 0, -.62)], menu=[(-.5, .4, .5, .4), (-.5, 0, .5, 0), (-.5, -.4, .5, -.4)])
LINES['b'] = [(-.38, -.6, -.38, .6)] + [(-.38 + .0, y, .1, y) for y in (-.6, .0, .6)] + [(.1 + .3 * math.cos(t), s + .3 * math.sin(t), .1 + .3 * math.cos(t + .4), s + .3 * math.sin(t + .4)) for s in (-.3, .3) for t in [-math.pi / 2 + i * .4 for i in range(8)]]
LINES['system'] = [(.5 * math.cos(t), .5 * math.sin(t), .5 * math.cos(t + .3), .5 * math.sin(t + .3)) for t in [i * .3 for i in range(21)]]
def sheet(): # the pixels
    px = bytearray(4 * Q * 4 * Q * 3)
    for name, c in SHEET.items():
        col = c[2] if len(c) > 2 else (24, 27, 32) if name == 'rest' else SHEET['key'][2]
        shaded = name not in LINES and name not in ('rest', 'plate')
        for y in range(Q):
            for x in range(Q):
                k = 0; b_ = .30 + 1.5 * min(1, max(0, (1 - (y + .5) / Q - .02) / .96)) if shaded else 1; u, v = (x + .5) / Q * 3.2 - 1.6, 1.6 - (y + .5) / Q * 3.2
                if name in LINES:
                    d = 9
                    for a, b, e, f in LINES[name]: w = (e - a, f - b); t = min(1, max(0, ((u - a) * w[0] + (v - b) * w[1]) / (w[0] ** 2 + w[1] ** 2 or 1))); d = min(d, math.hypot(u - a - w[0] * t, v - b - w[1] * t))
                    k = min(1, max(0, (.12 - d) / .04 + .5))
                if name == 'rest': k = .55 * min(1, max(0, (.06 - abs(math.hypot(u, v) - .8)) / .04 + .5))
                o = ((c[1] * Q + y) * 4 * Q + c[0] * Q + x) * 3; px[o:o + 3] = bytes(min(255, round((a + (b - a) * k) * b_)) for a, b in zip(col, (235, 240, 245)))
    return px
def png(w, h, px, ch=3): # ch: 3 = colour, 4 = with transparency
    part = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d)); raw = b''.join(b'\0' + bytes(px[y * w * ch:(y + 1) * w * ch]) for y in range(h))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2 if ch == 3 else 6, 0, 0, 0)) + part(b'IDAT', zlib.compress(raw, 9)) + part(b'IEND', b'')

# --- the parts
def key(c, r, h): return turned(c, [(r + .5, -1.5), (r + .5, -1.5), (r + .2, h - .9), (r - .3, h - .3), (r - 1, h), (r * .5, h + .15), (0, h + .2)])
STICK = on(15.2, 25.1); KEYS = dict(a=on(1.1, 36.2), b=on(-4.6, 24.8), menu=on(16.2, 39.6), system=on(7.0, 47.7)); REST = on(-14.4, 35.6)
def parts():
    P = {}
    V, F = mesh(shell, (-32, -12, -20), (38, 46, 140), fine=((-11, 20, 1.2), (-9, 14, 1.2), (11, 43, 1.2))); P['body'] = [(V, F, 'body', None), ring() + ('ring', None)]
    P['body'] += [turned(MID, [(25.9, -.5), (25.9, -.5), (25.8, .45), (25.8, .45), (25.2, .6), (0, .6)], 48) + ('plate', None), turned(MID, [(26.5, .2), (26.4, .75), (26.1, .85), (25.7, .75), (25.6, .3)], 64) + ('accent', None), turned(MID, [(24.5, -4.6), (27.4, -4.2), (28.0, -3.6), (28.2, -2), (27.9, -.6), (27.4, .3), (26.7, .6), (26.3, .3)], 64) + ('ring', None)]
    P['body'] += [turned(add(REST, M, .62), [(6.4, 0), (0, 0)]) + ('rest', (REST, 8))]; P['body'] += [turned(add(STICK, M, .6), [(8.6, 0), (8.4, .5), (7.8, .6), (7.4, .1)]) + ('key', None)]
    for n in 'a', 'b': P[n] = [key(add(KEYS[n], M, .6), 4.5, 1.7) + (n, (KEYS[n], 6))]
    for n in 'menu', 'system': P[n] = [key(add(KEYS[n], M, .6), 3.6, .8) + (n, (KEYS[n], 4.8))]
    P['stick'] = [turned(STICK, [(7.2, 0), (6.6, 1.8), (4.6, 3.2), (3.8, 4.6), (4.2, 5.6), (6.6, 6.2), (7.3, 7.0), (7.3, 7.8), (6.8, 8.6), (6.0, 8.8), (4.6, 8.2), (2, 7.9), (0, 7.9)]) + ('stick', None)]
    P['trigger'] = [mesh(trigger, (-13, -17, 12), (22, 18, 42), 1.9) + ('trigger', None)]; P['grip'] = [mesh(side, (-14, -2, 52), (8, 34, 86), 1.5) + ('trigger', None)]
    return P
LIGHT = unit((-.25, .85, .45))
def spot(c, p, n, flat, m): # where in its field a point takes its colour from: symbols by place, the rest by how much light falls on it, since SteamVR itself draws controllers without any light
    if flat: d = sub(p, flat[0]); return max(-1, min(1, dot(d, RIGHT) * m / flat[1])), max(-1, min(1, dot(d, AWAY) / flat[1])) # the right way round on both hands
    l = .5 + .5 * dot(n, LIGHT); l = .12 + .62 * l * l + .20 * max(0, dot(n, unit((.8, .1, .5)))) ** 3 + .35 * max(0, dot(n, unit((-.15, .75, .65)))) ** 18
    if c == 'body': l *= min(1, max(.45, .55 + .02 * abs(p[2] - 6)) if p[2] < 28 and p[1] < 17 else 1) * min(1, max(.12, .12 + .55 * (way(p) - GAP - .1))) # darker where ring, trigger and head meet, dark in the trigger's opening
    return 0, max(-1, min(1, 2 * l - 1))
# Games hold things the way a hand holds a Touch controller: they know its handle's place from the tracked point. So the model's zero point is moved until our handle, grip button and trigger lie where Touch has them (src/tests/grip_match.py). The driver turns the pose the other way (kTouchTurn, kTouchMove), so the drawing stays with the real controller.
TURN, MOVE = math.radians(-11), (-6.5, -40., 25.) # right hand, mm
def lean(v): return (v[0], v[1] * math.cos(TURN) - v[2] * math.sin(TURN), v[1] * math.sin(TURN) + v[2] * math.cos(TURN))
def place(p): return add(lean(p), MOVE)
def turned_xyz(e): # the same for SteamVR's rotate_xyz (x first, then y, then z)
    x, y, z = (math.radians(a) for a in e); cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    c = [lean((cz * cy, sz * cy, -sy)), lean((cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx)), lean((cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx))]
    return [round(math.degrees(a), 3) for a in (math.atan2(c[1][2], c[2][2]), math.asin(max(-1, min(1, -c[0][2]))), math.atan2(c[0][1], c[0][0]))]
def more_points(c, m): # what OpenXR games ask for that know another controller: Index and Vive wand say grip, the wand has its right hand under names of its own. A point that is missing gives them the raw pose, 10 cm in front of the hand
    o = dict(grip=c['openxr_grip'], openxr_pinch=dict(component_local=dict(origin=[-.043 * m, -.0158, .0377], rotate_xyz=[-90.0, -39.4, -90.0])), openxr_poke=dict(component_local=dict(origin=[.0225 * m, -.0669, .0156], rotate_xyz=[-6.3, -45.1, -89.2]))) # thumb to finger and fingertip as SteamVR has them for Touch
    return {**o, **({'openxr_handmodel_r': c['openxr_handmodel'], 'openxr_pinch_r': o['openxr_pinch'], 'openxr_poke_r': o['openxr_poke']} if m > 0 else {})}
def move_all(j, m): # every place, axis and direction in the model's description; m: 1 right, -1 left
    at = lambda o: [round(o[0] + MOVE[0] * m / 1e3, 5)] + [round(a + b / 1e3, 5) for a, b in zip(lean(o)[1:], MOVE[1:])]
    for c in j['components'].values():
        l, o = c['component_local'], c.get('motion', {}); l['origin'], l['rotate_xyz'] = at(l["origin"]), turned_xyz(l['rotate_xyz'])
        for k in ('center', 'pivot'):
            if k in o: o[k] = at(o[k])
        for k in ('axis', 'press_translate'):
            if k in o: o[k] = [round(a, 6) for a in lean(o[k])]
        if 'rotate_xyz' in o: o['rotate_xyz'] = turned_xyz(o["rotate_xyz"])
    j['components']['body']['component_local'] = dict(origin=[0.0, 0.0, 0.0], rotate_xyz=[0.0, 0.0, 0.0])
def write(name, faces, side):
    v, n, t, out, m = [], [], [], [], 1 if side == 'r' else -1
    for V, F, c, flat in faces:
        k = sum(dot(cross(sub(V[f[1]][0], V[f[0]][0]), sub(V[f[2]][0], V[f[0]][0])), V[f[0]][1]) > 0 for f in F); F = F if 2 * k > len(F) else [f[::-1] for f in F] # all seen from outside
        o = len(v); kind = {'a': 'x', 'b': 'y'}.get(c, c) if side == 'l' else c; sx, sy = SHEET[kind][:2]
        for p, q in V:
            g, r = place(p), lean(q); v.append((g[0] * m, g[1], g[2])); n.append((r[0] * m, r[1], r[2]))
            u, w = spot(c, p, q, flat, m); t.append(((sx + .5 + u * .48) / 4, 1 - (sy + .5 - w * .48) / 4))
        out += [[i + o + 1 for i in (f if m > 0 else f[::-1])] for f in F]
    tri = [t_ for f in out for t_ in ((f[0], f[1], f[2]), (f[0], f[2], f[3])) if len({v[i - 1] for i in t_}) == 3]
    open(name, 'w', newline='\n').write('mtllib c.mtl\n' + ''.join('v %.5f %.5f %.5f\n' % tuple(x / 1e3 for x in p) for p in v) + ''.join('vt %.4f %.4f\n' % p for p in t) + ''.join('vn %.3f %.3f %.3f\n' % p for p in n) + 'usemtl c\n' + ''.join('f %s\n' % ' '.join('%d/%d/%d' % (i, i, i) for i in f) for f in tri)); return len(tri)
if __name__ == '__main__':
    P = parts(); colours = png(4 * Q, 4 * Q, sheet()); r3 = lambda p, m: [round(p[0] * m / 1e3, 5), round(p[1] / 1e3, 5), round(p[2] / 1e3, 5)]
    for s, m in (('r', 1), ('l', -1)):
        d = '%s/neo3_%s/' % (OUT, s); os.makedirs(d, exist_ok=True); total = sum(write(d + k + '.obj', f, s) for k, f in P.items()); print(d, total, 'triangles')
        open(d + 'c.png', 'wb').write(colours); open(d + 'c.mtl', 'w', newline='\n').write('newmtl c\nKd 1 1 1\nmap_Kd c.png\n')
        still = lambda o, r: dict(component_local=dict(origin=o, rotate_xyz=r)); down = [round(-x * k, 4) for x, k in zip(M, (m, 1, 1))]; push = lambda path, b, k, mm: dict(filename=k + '.obj', motion=dict(type='translate', pressed_path='/input/%s/click' % path, controller_button=b, value_mapping=[0.0, mm], axis=down), component_local=dict(origin=r3(KEYS[k], m), rotate_xyz=[0.0, 0.0, 0.0]))
        j = dict(components=dict(body=dict(filename='body.obj', component_local=dict(origin=[0.0, 0.0, 0.0], rotate_xyz=[0.0, 0.0, 0.0])), button_a=push('a' if m > 0 else 'x', 2, 'a', .0012), button_b=push('b' if m > 0 else 'y', 1, 'b', .0012), button=push('application_menu', 1, 'menu', .0006), sys_button=push('system', 0, 'system', .0006),
            joystick=dict(filename='stick.obj', motion=dict(type='joystick', controller_axis=0, component_path='/input/joystick', center=r3(STICK, m), rotate_xyz=[0.0, 0.0, 0.0], joystick_rotation_x=[14, -14], joystick_rotation_y=[14, -14], press_translate=[round(x * .0012, 6) for x in down]), component_local=dict(origin=r3(STICK, m), rotate_xyz=[0.0, 0.0, 0.0])),
            trigger=dict(filename='trigger.obj', motion=dict(type='rotate', controller_axis=1, controller_axis_component=0, trigger_path='/input/trigger', value_mapping=[0.0, -PULL], pivot=[0.0, HINGE[0] / 1e3, HINGE[1] / 1e3], axis=[1.0, 0.0, 0.0]), component_local=dict(origin=[.0043 * m, -.005, .022], rotate_xyz=[0.0, 0.0, 0.0])),
            button_grip=dict(filename='grip.obj', motion=dict(type='translate', trigger_path='/input/grip', controller_axis=2, controller_axis_component=0, value_mapping=[0.0, .0014], axis=[1.0 * m, 0.0, 0.0]), component_local=dict(origin=[-.008 * m, .0155, .069], rotate_xyz=[0.0, 0.0, 0.0])),
            base=still([0.0, -.014, .174], [-.821, -180.0, 0.0]), tip=still([0.0, -.01, -.007], [-21.282, 3.0, 0.0]), front=still([0.0, -.01, -.007], [-55.0, 0.0, 0.0])))
        move_all(j, m); j['components'].update(gdc2015=still([0.0, 0.0, 0.0], [0.0, 0.0, 0.0]), handgrip=still([0.0, .003, .097], [5.037, 0.0, 0.0]), openxr_grip=still([-.007 * m, -.0018, .1019], [20.6, 0.0, 0.0]), openxr_aim=still([-.007 * m, -.0389, .0095], [-39.4, 0.0, 0.0]), openxr_handmodel=still([.0112 * m, -.0018, .1019], [-39.4, 0.0, 0.0])); j['components'].update(more_points(j['components'], m)) # as Touch
        json.dump(j, open(d + 'neo3_%s.json' % s, 'w', newline='\n'), indent=1)
