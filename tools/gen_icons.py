# Our own pictures for SteamVR: the status icons of headset and controllers, and the two controllers on SteamVR's button page, drawn from our own model. Run from the project root after a change to gen_controller.py, takes about 20 seconds.
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_controller import *
RES = 'package/pc/n3ldp/resources/'; os.makedirs(RES + 'icons', exist_ok=True)

# --- the controllers on the button page: seen from the inner side, from behind and above
TW, TH, S = 440, 380, 2; YAW, EL, MM = math.radians(48), math.radians(40), 2.62 # pixels per mm
EYE = (-math.sin(YAW) * math.cos(EL), math.sin(EL), math.cos(YAW) * math.cos(EL)); RX = unit(cross((0, 1, 0), EYE)); UP = cross(EYE, RX); AT = (0, 24, 54); KEY = unit((-.35, .9, .35))
def place(p): d = sub(p, AT); return TW / 2 + 22 + dot(RX, d) * MM, TH / 2 + 39 - dot(UP, d) * MM, dot(EYE, d)
def picture(P, side):
    W_, H_ = TW * S, TH * S; z = [-1e9] * (W_ * H_); col = [None] * (W_ * H_); tex = sheet(); m = 1 if side == 'r' else -1
    for faces in P.values():
        for V, F, c, flat in faces:
            sx, sy = SHEET[{'a': 'x', 'b': 'y'}.get(c, c) if side == 'l' else c][:2]; pts = []
            for p, n in V:
                x, y, d = place(p); u, w = spot(c, p, n, flat, m); l = 1.05 + .75 * (1 - max(0, dot(n, EYE))) ** 3; g = 45 * max(0, dot(n, unit(add(KEY, EYE)))) ** 28; pts.append((x * S, y * S, d, u, w, l, g))
            for f in F:
                for t in ((f[0], f[1], f[2]), (f[0], f[2], f[3])):
                    a, b, c_ = (pts[i] for i in t); area = (b[0] - a[0]) * (c_[1] - a[1]) - (b[1] - a[1]) * (c_[0] - a[0])
                    if abs(area) < 1e-6: continue
                    for y in range(max(0, math.ceil(min(a[1], b[1], c_[1]) - .5)), min(H_, math.floor(max(a[1], b[1], c_[1]) - .5) + 1)):
                        for x in range(max(0, math.ceil(min(a[0], b[0], c_[0]) - .5)), min(W_, math.floor(max(a[0], b[0], c_[0]) - .5) + 1)):
                            X, Y = x + .5, y + .5; g = ((X - a[0]) * (c_[1] - a[1]) - (Y - a[1]) * (c_[0] - a[0])) / area; h = ((b[0] - a[0]) * (Y - a[1]) - (b[1] - a[1]) * (X - a[0])) / area; k = 1 - g - h
                            if g < -1e-9 or h < -1e-9 or k < -1e-9: continue
                            q = [k * i + g * j + h * l for i, j, l in zip(a, b, c_)]; o = y * W_ + x
                            if q[2] <= z[o]: continue
                            z[o] = q[2]; o3 = (int((sy + .5 - q[4] * .48) * Q) * 4 * Q + int((sx + .5 + q[3] * .48) * Q)) * 3; col[o] = [min(255, 1.15 * v * q[5] + q[6]) for v in tex[o3:o3 + 3]]
    px = bytearray(TW * TH * 4)
    for y in range(TH):
        for x in range(TW):
            c = [v for v in (col[(y * S + j) * W_ + x * S + i] for i in range(S) for j in range(S)) if v]
            if c: o = (y * TW + (x if m > 0 else TW - 1 - x)) * 4; px[o:o + 4] = bytes([round(sum(v[i] for v in c) / len(c)) for i in range(3)] + [round(255 * len(c) / S / S)])
    return png(TW, TH, px, 4)

# --- the status icons
seg = lambda p, a, b: (lambda t: math.hypot(p[0] - a[0] - (b[0] - a[0]) * t, p[1] - a[1] - (b[1] - a[1]) * t))(min(1, max(0, ((p[0] - a[0]) * (b[0] - a[0]) + (p[1] - a[1]) * (b[1] - a[1])) / ((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2))))
def box(p, x, y, r): a, b = abs(p[0]) - x + r, abs(p[1]) - y + r; return math.hypot(max(a, 0), max(b, 0)) + min(max(a, b), 0) - r
def headset(p): # from the front, everything in units of 32
    x, y = p[0], p[1] - 2.5; d = max(box((x, y), 12.5, 7.5, 4.5), 3.2 - math.hypot(x, y - 8.5)); strap = abs(math.hypot(x / 1.13, y + 1) - 11.2) - 1.2; lens = math.hypot(abs(x) - 5.6, y + .3) - 2.9; return max(min(d, max(strap, y + 6.5)), -lens)
def pad(p): # the ring above the handle; as it is here, the handle leaning to the lower right, it is the LEFT one, as on PICO's own icons
    x, y = p; ring_ = abs(math.hypot(x, y + 5.5) - 8) - 1.5; return min(ring_, seg((x, y), (.5, 4.5), (4.2, 12)) - 3.1, math.hypot(x, y - 3) - 3.6)
OK, OFF, FIND, BAD, WARN = (53, 201, 165), (112, 120, 132), (86, 160, 235), (235, 84, 84), (245, 170, 60)
STATES = dict(off=(OFF, None), searching=(FIND, None), searching_alert=(FIND, 'alert'), ready=(OK, None), ready_alert=(OK, 'alert'), error=(BAD, 'alert'), standby=((62, 118, 106), None), ready_low=(OK, 'low'))
def icon(shape, state, size, flip):
    c, badge = STATES[state]; n = 4; px = bytearray()
    def at(x, y):
        X, Y = (x / size - .5) * 32, (y / size - .5) * 32; bx, by = X - (-9.5 if shape is pad and not flip else 9.5), Y - 9.5 # on the side the handle leaves free
        if badge:
            if badge == 'alert':
                if math.hypot(bx, by) < 6: return (255, 255, 255) if seg((bx, by), (0, -3), (0, .6)) < .95 or math.hypot(bx, by - 3.1) < 1.05 else BAD
                if math.hypot(bx, by) < 7.4: return None
            else:
                q = box((bx, by), 6.2, 4, 1.2); tip = box((bx - 6.6, by), 1, 1.7, .4)
                if min(q, tip) < 0: return WARN if q > -1.3 or tip < 0 or bx < -2 else (30, 30, 34)
                if min(q, tip) < 1.4: return None
        return c if shape((-X if flip else X, Y)) < 0 else None
    for y in range(size):
        for x in range(size): v = [q for q in (at(x + (i + .5) / n, y + (j + .5) / n) for i in range(n) for j in range(n)) if q]; px += bytes([round(sum(q[i] for q in v) / len(v)) for i in range(3)] + [round(255 * len(v) / n / n)]) if v else bytes(4)
    return png(size, size, px, 4)
if __name__ == '__main__':
    for name, shape, flip in (('hmd', headset, False), ('pad_left', pad, False), ('pad_right', pad, True)):
        for s in STATES:
            for size, end in ((32, ''), (64, '_2x')): open(RES + 'icons/%s_%s%s.png' % (name, s, end), 'wb').write(icon(shape, s, size, flip))
    if 'status' in sys.argv: sys.exit() # only these
    P = parts()
    for s, name in (('r', 'right'), ('l', 'left')): open(RES + 'icons/controller_%s.png' % name, 'wb').write(picture(P, s))
    f = RES + 'input/n3ldp_controller_profile.json'; j = json.load(open(f)); at = lambda p: [round(v) for v in place(p)[:2]] # SteamVR counts on the right one and mirrors for the left
    top = lambda k: add(KEYS[k], M, 2); where = {'joystick': add(STICK, M, 8), 'trigger': (-6, -7, 28), 'grip': (-8, 15.5, 69), 'a': top('a'), 'x': top('a'), 'b': top('b'), 'y': top('b'), 'application_menu': top('menu'), 'system': top('system'), 'thumbrest': REST, 'skeleton/right': (8, 12, 125), 'skeleton/left': (8, 12, 125)}
    for k, v in j['input_source'].items(): v['binding_image_point'] = at(where[k[7:]] if k.startswith('/input/') else (9, 14, 105) if k in ('/pose/handgrip', '/pose/openxr_grip') else (7.6, 12, 136) if k == '/pose/base' else (9, 32, 90) if k.startswith('/output') else (0, 5, -7))
    for s in 'left', 'right': j['input_bindingui_' + s] = {'image': '{n3ldp}/icons/controller_%s.png' % s}
    json.dump(j, open(f, 'w', newline='\n'), indent=2)
