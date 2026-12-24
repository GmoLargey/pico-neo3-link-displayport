#!/bin/bash
# Neo 3 Link on Linux: looks at how this computer sees the headset. It only reads. All it writes is the report, n3l-check.txt: next to this script,
# and a copy in the folder "NEO 3 LINK LINUX" of a USB drive if one with that folder is plugged in.
# Run it in Desktop Mode, with the headset on the DisplayPort cable and in its DisplayPort mode:   bash check.sh
# Serial numbers, your user name and the computer's name are left out of the report.
S=${N3L_SYS:-/sys}; O=${N3L_OUT:-"$(cd "$(dirname "$0")" && pwd)/n3l-check.txt"}; touch "$O" 2>/dev/null || O="$HOME/n3l-check.txt"
have() { command -v "$1" >/dev/null 2>&1; }
part() { echo; echo "== $1"; }
rd() { tr -d '\0' < "$1" 2>/dev/null | head -c "${2:-200}"; }

report() {
echo "Neo 3 Link check 1, $(date +%F)"
part "System"
( . /etc/os-release 2>/dev/null; echo "system: $PRETTY_NAME ${VERSION_ID:-} ${BUILD_ID:-} ${VARIANT_ID:-}" ); echo "kernel: $(uname -r)"; echo "machine: $(rd $S/class/dmi/id/sys_vendor) $(rd $S/class/dmi/id/product_name)"
echo "glibc: $(getconf GNU_LIBC_VERSION 2>/dev/null)"; echo "session: ${XDG_SESSION_TYPE:-?}, desktop: ${XDG_CURRENT_DESKTOP:-?}, game mode running: $(pgrep -x 'gamescope|gamescope-wl' >/dev/null 2>&1 && echo yes || echo no)"
have kwin_wayland && echo "window manager: $(kwin_wayland --version 2>/dev/null)"; have pacman && echo "mesa: $(pacman -Q mesa vulkan-radeon 2>/dev/null | tr '\n' ' ')"
echo "kernel options about displays: $(tr ' ' '\n' < /proc/cmdline 2>/dev/null | grep -iE 'drm|edid|amdgpu|video=' | tr '\n' ' ')"

part "USB: the headset"
f=0; for d in "$S"/bus/usb/devices/*; do [ "$(rd "$d/idVendor" 4)" = 2d40 ] || continue; f=1; echo "found 2d40:$(rd "$d/idProduct" 4) \"$(rd "$d/product")\", $(rd "$d/speed") Mbit/s"
  for i in "$d"/*:*; do [ -e "$i/bInterfaceClass" ] && echo "  interface $(rd "$i/bInterfaceNumber"): class $(rd "$i/bInterfaceClass"), used by $(basename "$(readlink "$i/driver" 2>/dev/null)" 2>/dev/null)"; done; done; [ $f = 1 ] || echo "no Pico device on USB"
echo "docks and hubs: $(for d in "$S"/bus/usb/devices/*; do [ "$(rd "$d/bDeviceClass" 2)" = 09 ] && echo "$(rd "$d/idVendor" 4):$(rd "$d/idProduct" 4)"; done | grep -v ^1d6b | sort | uniq -c | awk '{printf "%s(%s) ",$2,$1}')"
f=0; for h in "$S"/class/hidraw/*; do grep -qi '^HID_ID=.*:00002D40:' "$h/device/uevent" 2>/dev/null || continue; f=1; n=/dev/$(basename "$h"); echo "data channel $n: $(grep -i '^HID_ID' "$h/device/uevent"), this user may read: $([ -r $n ] && echo yes || echo no), write: $([ -w $n ] && echo yes || echo no), $(stat -c '%A %U %G' $n 2>/dev/null)"
  echo "  descriptor: $(od -An -v -tx1 "$h/device/report_descriptor" 2>/dev/null | tr -d ' \n' | head -c 400)"; done; [ $f = 1 ] || echo "no data channel (hidraw) from the headset"

part "Displays"
for c in "$S"/class/drm/card*-*; do [ -e "$c/status" ] || continue; e=$(od -An -v -tx1 "$c/edid" 2>/dev/null | tr -d ' \n')
  echo "$(basename "$c"): $(rd "$c/status"), $(rd "$c/enabled"), power $(rd "$c/dpms"), maker+product ${e:16:8}, description ${#e}/2 bytes, modes: $(head -4 "$c/modes" 2>/dev/null | tr '\n' ' ')"
  case ${e:16:8} in 41320800) echo "  THIS IS THE HEADSET. Description: $e";; esac; done

part "Displays, as the graphics driver describes them"
if have python3; then python3 -I - <<'PY' 2>&1
import array, ctypes as C, fcntl, glob, os, socket, struct, sys
def ioc(fd, nr, fmt, *v):  # drm ioctls that only read
    b = bytearray(struct.pack(fmt, *v)); fcntl.ioctl(fd, 3 << 30 | len(b) << 16 | 0x64 << 8 | nr, b, True); return list(struct.unpack(fmt, b))
def adr(a): return a.buffer_info()[0] if len(a) else 0
KIND = {1:'VGA',2:'DVI-I',3:'DVI-D',10:'DP',11:'HDMI-A',14:'eDP',15:'Virtual',18:'Writeback'}
def mode(m):  # struct drm_mode_modeinfo
    clk, hd, hs, he, ht, sk, vd, vs, ve, vt, vsc, vr, fl, ty = struct.unpack('<I10H3I', m[:36]); return '%dx%d at %.2f Hz (%.1f MHz)' % (hd, vd, clk * 1000 / max(1, ht * vt), clk / 1000)
ours = False
for node in sorted(glob.glob('/dev/dri/card*')):
    try: fd = os.open(node, os.O_RDWR | os.O_CLOEXEC)
    except OSError as e: print(node, 'cannot be opened:', e.strerror); continue
    try:
        R = '<4Q8I'; r = ioc(fd, 0xA0, R, *[0] * 12); crt = array.array('I', [0] * r[5]); con = array.array('I', [0] * r[6]); r = ioc(fd, 0xA0, R, 0, adr(crt), adr(con), 0, 0, r[5], r[6], 0, 0, 0, 0, 0)
        print(node, '%d picture generators, %d connectors, largest picture %dx%d' % (r[5], r[6], r[9], r[11]))
        for c in list(con)[:r[6]]:
            F = '<4Q12I'; one = C.create_string_buffer(68)
            g = ioc(fd, 0xA7, F, 0, C.addressof(one), 0, 0, 1, 0, 0, 0, c, 0, 0, 0, 0, 0, 0, 0)  # room for one mode: asks for what is known, starts no new detection
            nm, np = g[4], g[5]; ms = C.create_string_buffer(68 * max(1, nm)); pi = array.array('I', [0] * np); pv = array.array('Q', [0] * np)
            g = ioc(fd, 0xA7, F, 0, C.addressof(ms), adr(pi), adr(pv), max(1, nm), np, 0, 0, c, 0, 0, 0, 0, 0, 0, 0)
            if g[11] != 1: continue
            nm, props = min(g[4], max(1, nm)), {}
            for i, v in zip(pi, pv):
                q = ioc(fd, 0xAA, '<2QII32sII', 0, 0, i, 0, b'', 0, 0); props[q[4].split(b'\0')[0].decode()] = v
            print('  %s-%d: number %d, VR headset (non-desktop): %s, link %s' % (KIND.get(g[9], g[9]), g[10], c, {0: 'NO', 1: 'YES'}.get(props.get('non-desktop'), '?'), {0: 'good', 1: 'BAD'}.get(props.get('link-status'), '?')) + ''.join(', %s %s' % (k, props[k]) for k in ('max bpc', 'vrr_capable') if k in props) + (', behind a hub (MST)' if props.get('PATH') else ''))
            for i in range(min(nm, 4)): print('    mode', mode(ms.raw[68 * i:68 * i + 68]))
            if g[7]:
                try:
                    enc = ioc(fd, 0xA6, '<5I', g[7], 0, 0, 0, 0)
                    if enc[2]:
                        k = ioc(fd, 0xA1, '<Q7I68s', 0, 0, enc[2], 0, 0, 0, 0, 0, b''); print('    running now:', mode(k[8]) if k[7] else 'off')
                except OSError as e: print('    running now: unknown,', e.strerror)
    except OSError as e: print('  stopped:', e.strerror)
    os.close(fd)

print('\n== Displays the desktop lends to VR programs')
def way():
    p = os.environ.get('WAYLAND_DISPLAY') or 'wayland-0'; p = p if p[0] == '/' else os.path.join(os.environ.get('XDG_RUNTIME_DIR', '/run/user/%d' % os.getuid()), p)
    s = socket.socket(socket.AF_UNIX); s.settimeout(3)
    try: s.connect(p)
    except OSError as e: print('no Wayland desktop to ask (%s)' % e.strerror); return
    buf = bytearray(); fds = []; nxt = [4]
    text = lambda t: (lambda b: struct.pack('<I', len(b)) + b + b'\0' * (-len(b) % 4))(t.encode() + b'\0')
    send = lambda o, op, d=b'': s.sendall(struct.pack('<II', o, (len(d) + 8) << 16 | op) + d)
    def events(until):
        while True:
            while len(buf) >= 8:
                o, x = struct.unpack_from('<II', buf); n = x >> 16
                if n < 8: raise ValueError('unexpected answer')
                if len(buf) < n: break
                d = bytes(buf[8:n]); del buf[:n]; yield o, x & 0xffff, d
                if o == until and (x & 0xffff) == 0: return
            a, f, *_ = socket.recv_fds(s, 65536, 8); fds.extend(f)
            if not a: raise ValueError('the desktop closed the connection')
            buf.extend(a)
    st = lambda d, a=0: d[a + 4:a + 4 + struct.unpack_from('<I', d, a)[0] - 1].decode('utf-8', 'replace')
    send(1, 1, struct.pack('<I', 2)); send(1, 0, struct.pack('<I', 3)); glob_ = []
    for o, op, d in events(3):
        if o == 2 and op == 0: n = st(d, 4); glob_.append((struct.unpack_from('<I', d)[0], n))
    dev = [n for n, i in glob_ if i == 'wp_drm_lease_device_v1']; print('the desktop can lend displays (wp_drm_lease_device_v1):', 'yes, %d graphics card(s)' % len(dev) if dev else 'NO')
    own = {}
    for n in dev: send(2, 0, struct.pack('<I', n) + text('wp_drm_lease_device_v1') + struct.pack('<II', 1, nxt[0])); own[nxt[0]] = n; nxt[0] += 1
    if dev:
        cb = nxt[0]; send(1, 0, struct.pack('<I', cb)); cn = {}; ended = False
        for o, op, d in events(cb):
            if o == 1 and op == 0: print('the desktop answered with an error:', st(d, 8)); return
            if o in own and op == 1: cn[struct.unpack('<I', d)[0]] = ['', '', 0]
            elif o in cn and op in (0, 1): cn[o][op] = st(d)
            elif o in cn and op == 2: cn[o][2] = struct.unpack('<I', d)[0]
        for a, b, c in cn.values(): print('  offered: %s, "%s", number %d' % (a, b, c))
        if not cn: print('  offered: none')
    for f in fds: os.close(f)
    s.close()
try: way()
except Exception as e: print('could not ask the desktop:', e)
PY
else echo "python3 is missing, skipped"; fi

part "The desktop's own list"
if have kscreen-doctor; then timeout 5 kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | grep -E '^ *Output:|enabled|disabled|connected|Geometry|Scale|Rotation' | cut -c1-160 | head -40; fi
if [ "$XDG_SESSION_TYPE" = x11 ] && have xrandr; then timeout 5 xrandr --prop 2>/dev/null | grep -E '^[^[:space:]].*connected|non-desktop|\*' | head -40; fi

part "SteamVR"
f=0; L=$({ for r in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do [ -d "$r" ] && echo "$r"; sed -n 's/.*"path"[^"]*"\([^"]*\)".*/\1/p' "$r/steamapps/libraryfolders.vdf" 2>/dev/null; done; } | while read -r r; do readlink -f "$r"; done | sort -u)
while read -r r; do m="$r/steamapps/appmanifest_250820.acf"; v="$r/steamapps/common/SteamVR"; [ -e "$m" ] || [ -d "$v" ] || continue; f=1
  echo "found in $v: version $(cat "$v/bin/version.txt" 2>/dev/null | head -1), build $(sed -n 's/.*"buildid"[^"]*"\([^"]*\)".*/\1/p' "$m" 2>/dev/null), beta: $(sed -n 's/.*"[Bb]eta[Kk]ey"[^"]*"\([^"]*\)".*/\1/p' "$m" 2>/dev/null | head -1)"
  echo "  programs: $(cd "$v/bin/linux64" 2>/dev/null && ls -d vrserver vrcompositor vrcompositor-launcher vrpathreg vrpathreg.sh 2>/dev/null | tr '\n' ' ')$(ls "$v"/bin/vrpathreg.sh 2>/dev/null)"; echo "  drivers: $(ls "$v/drivers" 2>/dev/null | tr '\n' ' ')"
  have getcap && echo "  rights: $(getcap "$v/bin/linux64/vrcompositor-launcher" 2>/dev/null)"; done <<< "$L"; [ $f = 1 ] || echo "SteamVR is not installed"
[ -e "$HOME/.config/openvr/openvrpaths.vrpath" ] && echo "SteamVR has been started before: yes" || echo "SteamVR has been started before: no"

part "What the system log says about displays"
{ journalctl -k -b --no-pager -o cat 2>/dev/null || dmesg 2>/dev/null; } | grep -iE 'edid|non-desktop|mst|link training|dsc|\[drm.*(error|fail)|amdgpu.*(error|fail)|2d40' | grep -vi 'serial' | tail -40 | cut -c1-220
}

report 2>/dev/null | sed -E -e "s/SN:[A-Za-z0-9]+/SN:(hidden)/g" -e "s#${HOME:-/nohome}#~#g" -e "s#\b$(uname -n | sed 's/[^A-Za-z0-9-]/./g')\b#computer#g" > "$O"

say() { printf '%-34s %s\n' "$1" "$2"; }
[ -n "$N3L_OUT" ] && exit
echo; if grep -q 'THIS IS THE HEADSET' "$O"; then say "Headset picture connection:" found; else say "Headset picture connection:" "NOT FOUND. Is the headset in DisplayPort mode?"; fi
if grep -q '^data channel' "$O"; then say "Headset data connection:" "found"; else say "Headset data connection:" "NOT FOUND. Is the cable's USB plug connected too?"; fi
if grep -qE '^found in .*SteamVR' "$O"; then say "SteamVR:" installed; else say "SteamVR:" "not installed"; fi
echo; echo "Report written to: $O ($(wc -c < "$O") bytes)"
for d in "${N3L_MEDIA:-/run/media}"/{,*/}*/"NEO 3 LINK LINUX"; do [ -d "$d" ] || continue; t="$d/n3l-check.txt"; [ "$t" -ef "$O" ] || cp "$O" "$t" 2>/dev/null; cmp -s "$O" "$t" && echo "Also on the USB drive:  $t" || echo "Could not copy it to:   $d"; done; sync
