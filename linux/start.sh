#!/bin/bash
# Neo 3 Link Community DisplayPort driver for Linux, by GmoLargey. Experimental.
# Installs the driver for this user, marks the headset as a VR display, starts SteamVR and keeps the logs.
#   bash start.sh          do all that
#   bash start.sh 90       switch the headset to 90 Hz (or 72)
#   bash start.sh smooth   start with SteamVR's smoothing of late frames (async reprojection). It distorted the picture on a Steam Deck
#   bash start.sh remove   take everything away again
# Your password (sudo) is needed to tell the graphics driver that this display is a VR headset. That lasts until the computer restarts.
# "smooth" also asks whether SteamVR may use the graphics chip with high priority, which it needs for that. A normal start takes this back.
S=${N3L_SYS:-/sys}; HERE="$(cd "$(dirname "$0")" && pwd)"; T="$HOME/.local/share/n3ldp"; STEAM="$(readlink -f "$HOME/.local/share/Steam")"; REG="$HOME/.config/openvr/openvrpaths.vrpath"
V=; while read -r r; do [ -x "$r/steamapps/common/SteamVR/bin/linux64/vrserver" ] && V="$r/steamapps/common/SteamVR"; done < <(echo "$STEAM"; sed -n 's/.*"path"[^"]*"\([^"]*\)".*/\1/p' "$STEAM/steamapps/libraryfolders.vdf" 2>/dev/null)
stop() { echo; echo "STOPPED: $1"; exit 1; }
case "$1" in ""|72|90|smooth|remove) ;; *) sed -n "2,9s/^# //p" "$0"; exit 1;; esac
[ "$(id -u)" = 0 ] && [ -z "$N3L_TEST" ] && stop "start it without sudo. It asks for your password itself when it needs it."
[ -n "$V" ] || stop "SteamVR is not installed. Install it in Steam first (Library, Tools)."
command -v python3 >/dev/null || stop "python3 is missing."
pgrep -x 'vrserver|vrmonitor|vrcompositor' >/dev/null && stop "SteamVR is running. Close it and start this again."

settings() { python3 -I - "$1" "$REG" "$V" "$T" <<'PY'
# adds or removes the headset's screen in SteamVR's list of headset screens (maker 0x3241, product 8)
import json, os, shutil, sys
what, reg, vr, mine = sys.argv[1:]
try: conf = json.load(open(reg))['config'][0]
except Exception: sys.exit('SteamVR has not been started before')
f = os.path.join(conf, 'steamvr.vrsettings'); j = json.load(open(f, encoding='utf-8-sig')) if os.path.exists(f) else {}
base = json.load(open(vr + '/resources/settings/default.vrsettings', encoding='utf-8-sig')).get('direct_mode', {}); d = j.setdefault('direct_mode', {}); n = d.get('count', base.get('count', 0))
at = [i for i in range(n) if (d.get('edidVid%d' % i), d.get('edidPid%d' % i)) == (12865, 8)]
if what == 'add' and not at: d.update({'edidVid%d' % n: 12865, 'edidPid%d' % n: 8, 'count': n + 1})
elif what == 'remove' and at and at[0] == n - 1:
    del d['edidVid%d' % at[0]], d['edidPid%d' % at[0]]; d['count'] = at[0]
    if d['count'] == base.get('count', 0): del d['count']
else: sys.exit(0)
if not d: del j['direct_mode']
if os.path.exists(f) and what == 'add' and not os.path.exists(mine + '/steamvr.before-n3ldp.vrsettings'): shutil.copy2(f, mine + '/steamvr.before-n3ldp.vrsettings')
json.dump(j, open(f + '.new', 'w', encoding='utf-8'), indent=3); os.replace(f + '.new', f)
PY
}
ini() { python3 -I - "$1" "$2" "$3" <<'PY'
# $1 = settings made before, $2 = this version's file, $3 = where the result goes. New settings are added, chosen values stay. The same rules as the installer for Windows
import re, sys
L = re.compile(r'\s*([A-Za-z]\w*)\s*=\s*(.*?)\s*$'); mine = {m[1]: m[2] for m in map(L.match, open(sys.argv[1], encoding='utf-8-sig')) if m}
if mine.get('minHapticMs') == '50': del mine['minHapticMs']
def same(k, v):
    try: return float(mine[k]) == v
    except (KeyError, ValueError): return False
old = dict(controllerPitch=24, controllerYaw=1, controllerRoll=4, controllerX=.007, controllerY=-.02, controllerZ=-.086) # drew the controllers 3 cm too far forward
if all(same(k, v) for k, v in old.items()):
    for k in [*old, 'gameGrip']: mine.pop(k, None)
out, known = [], set()
for l in open(sys.argv[2], encoding='utf-8-sig').read().splitlines():
    m = re.match(r'([A-Za-z]\w*)\s*=', l)
    if m: known.add(m[1]); l = '%s = %s' % (m[1], mine[m[1]]) if m[1] in mine else l
    out.append(l)
open(sys.argv[3], 'w', encoding='utf-8').write('\n'.join(out + ['%s = %s' % x for x in mine.items() if x[0] not in known]) + '\n')
PY
}
room() { python3 -I - "$REG" <<'PY'
# takes the driver's room (5124940) out of SteamVR's list of rooms, and its page out of SteamVR's settings
import json, os, sys
d = json.load(open(sys.argv[1]))['config'][0]
def change(name, f):
    p = os.path.join(d, name)
    if os.path.exists(p):
        j = json.load(open(p, encoding='utf-8-sig'))
        if f(j): json.dump(j, open(p + '.new', 'w', encoding='utf-8'), indent=3); os.replace(p + '.new', p)
def rooms(j):
    u = j.get('universes') or []; j['universes'] = [x for x in u if str(x.get('universeID')) != '5124940']; return len(j['universes']) < len(u)
change('chaperone_info.vrchap', rooms); change('steamvr.vrsettings', lambda j: j.pop('driver_n3ldp', None) is not None)
PY
}
reg() { python3 -I - "$1" "$REG" "$T" <<'PY'
# SteamVR's own list of drivers
import json, os, sys
what, f, mine = sys.argv[1:]; j = json.load(open(f)); l = [x for x in j.get('external_drivers') or [] if os.path.realpath(x) != os.path.realpath(mine)]; l += [mine] if what == 'add' else []
j['external_drivers'] = l; json.dump(j, open(f + '.new', 'w'), indent=1); os.replace(f + '.new', f)
PY
}
prefs() { python3 -I - "$REG" "$T/prefs.json" "$@" <<'PY'
# SteamVR's refresh rate, smoothing and background. Without the first, SteamVR for Linux times everything for 90 Hz even if the screen runs at 72. The values from before are kept for "remove".
# Lighter for a Steam Deck, only where nobody has chosen anything: a picture as background instead of the aurora, which is drawn anew for every frame, and a sparse grid for the boundary
import json, os, sys
reg, keep, what = sys.argv[1:4]; f = os.path.join(json.load(open(reg))['config'][0], 'steamvr.vrsettings')
j = json.load(open(f, encoding='utf-8-sig')) if os.path.exists(f) else {}; names = {'preferredRefreshRate': 'steamvr', 'enableLinuxVulkanAsync': 'steamvr', 'environmentMode': 'steamvr', 'CollisionBoundsStyle': 'collisionBounds'}; now = lambda k: j.get(names[k], {}).get(k)
if what == 'show':
    for k, v in [*j.get('steamvr', {}).items(), *j.get('collisionBounds', {}).items()]:
        if k in names or any(x in k.lower() for x in ('supersample', 'resolution', 'motion', 'refresh', 'reproj')): print(k, '=', v)
    sys.exit()
if what == 'set':
    old = json.load(open(keep)) if os.path.exists(keep) else {}
    json.dump({k: old[k] if k in old else now(k) for k in names}, open(keep, 'w'))
    new = {'preferredRefreshRate': float(sys.argv[4]), 'enableLinuxVulkanAsync': sys.argv[5] == 'on', **{k: v for k, v in (('environmentMode', 0), ('CollisionBoundsStyle', 3)) if now(k) is None}}
else: new = json.load(open(keep)) if os.path.exists(keep) else {}
for k, v in new.items():
    d = j.setdefault(names[k], {})
    if v is None: d.pop(k, None)
    else: d[k] = v
    if not d: del j[names[k]]
json.dump(j, open(f + '.new', 'w', encoding='utf-8'), indent=3); os.replace(f + '.new', f)
PY
}
# The part that needs the password: $1 = connector, $2 = number of the graphics card, $3 = file with the corrected description, or "reset"
mark() { sudo bash -c 'for d in "$4/kernel/debug/dri/$2/$1" "$4"/kernel/debug/dri/*/"$1"; do [ -e "$d/edid_override" ] && break; done
  [ -e "$d/edid_override" ] || { echo "the graphics driver offers no way to correct the description"; exit 1; }
  if [ "$3" = reset ]; then printf reset > "$d/edid_override"; else cat "$3" > "$d/edid_override"; fi || exit 1
  [ -e "$d/trigger_hotplug" ] && echo 1 > "$d/trigger_hotplug"; exit 0' _ "$1" "$2" "$3" "$S"; }

C=; for c in "$S"/class/drm/card*-*; do [ "$(od -An -v -tx1 -j8 -N4 "$c/edid" 2>/dev/null | tr -d ' \n')" = 41320800 ] && C="$(basename "$c")"; done
NUM=${C%%-*}; NUM=${NUM#card}; NAME=${C#*-}

LAUNCH="$V/bin/linux64/vrcompositor-launcher"
if [ "$1" = 72 ] || [ "$1" = 90 ]; then # the message PICO Link sends for this. The headset remembers it and leaves DisplayPort mode
  H=; for h in "$S"/class/hidraw/*; do grep -qi '^HID_ID=.*:00002D40:00000016' "$h/device/uevent" 2>/dev/null && H="${N3L_DEV:-/dev}/$(basename "$h")"; done; [ -n "$H" ] && [ -n "$C" ] || stop "the headset is not there. Connect it and put it in DisplayPort mode first."
  python3 -I - "$H" "$1" <<'PY' || stop "the headset did not take the message."
import os, sys
f = os.open(sys.argv[1], os.O_WRONLY); m = bytes([0xAA, 0x64, 0x64, 0x72, 0x72, int(sys.argv[2])]).ljust(64, b'\0'); sys.exit(os.write(f, m) != 64)
PY
  sleep "${N3L_WAIT:-2}"; echo "Your password, to forget the display's old description:"; mark "$NAME" "$NUM" reset || stop "could not be reset. Restart the computer before the next start."
  echo "The headset is set to $1 Hz. Start its DisplayPort mode again, then run start.sh as usual."; exit
fi
if [ "$1" = remove ]; then
  [ -f "$T/priority" ] && grep -qx y "$T/priority" && [ -n "$(getcap "$LAUNCH" 2>/dev/null)" ] && { echo "Your password, to take back SteamVR's high priority:"; sudo setcap -r "$LAUNCH"; }
  [ -f "$REG" ] && { settings remove; prefs undo; room; reg remove; }; case "$T" in */.local/share/n3ldp) rm -rf "$T";; esac
  [ -n "$C" ] && { echo "Your password, to take back the mark on the display:"; mark "$NAME" "$NUM" reset; }; echo "Removed. SteamVR is as it was before."; exit
fi

echo "Here be dragons: this has only run on one Steam Deck so far. \"bash start.sh remove\" takes everything away again."; echo
echo "1. Installing the driver"
[ -f "$HERE/n3ldp/bin/linux64/driver_n3ldp.so" ] || stop "the folder n3ldp is missing next to this script."
[ -f "$REG" ] || stop "start SteamVR once from Steam, close it, then start this again."
python3 -I -c 'import ctypes,sys; ctypes.CDLL(sys.argv[1])' "$HERE/n3ldp/bin/linux64/driver_n3ldp.so" 2>/dev/null || stop "the driver does not load here. It needs a 64 bit PC and glibc 2.38 or newer, this system has $(getconf GNU_LIBC_VERSION 2>/dev/null)."
mkdir -p "$T" || stop "could not make a folder for the driver."; K=; [ -s "$T/n3ldp.ini" ] && { cp "$T/n3ldp.ini" "$T/n3ldp.before.ini" && K=1 || stop "could not keep your settings."; }
case "$T" in */.local/share/n3ldp) rm -rf "$T/resources";; esac # models and icons of an earlier version
cp -r "$HERE/n3ldp/." "$T/" || stop "could not copy the driver."
[ -z "$K" ] || ini "$T/n3ldp.before.ini" "$HERE/n3ldp/n3ldp.ini" "$T/n3ldp.ini" || { cp "$T/n3ldp.before.ini" "$T/n3ldp.ini"; echo "   Your settings from before were kept as they are."; }
chmod +x "$T/bin/linux64/driver_n3ldp.so" 2>/dev/null; settings add && reg add || stop "could not tell SteamVR about the driver."

echo "2. Looking for the headset"
[ -n "$C" ] || stop "no picture connection to the headset. Is it plugged in and in DisplayPort mode?"
grep -qi '^HID_ID=.*:00002D40:00000016' "$S"/class/hidraw/*/device/uevent 2>/dev/null || stop "no data connection to the headset. Is the USB plug connected too?"
echo "   found on $NAME"

rate() { od -An -v -tu1 -j136 -N20 "$S/class/drm/$C/edid" 2>/dev/null | tr '\n' ' ' | awk '{c=($1+$2*256+$3*65536+1)*10000; h=($5+$6*256+1)+($7+$8*256+1); v=($13+$14*256+1)+($15+$16*256+1); if(h*v) printf "%.0f", c/h/v}'; }
offered() { N3L_OUT="$T/check.txt" bash "$HERE/check.sh" >/dev/null 2>&1; grep -q '^  offered: .*number' "$T/check.txt"; }
echo "3. Marking it as a VR headset"
if offered; then echo "   already done"; else
  [ "$(od -An -v -tx1 -j128 -N5 "$S/class/drm/$C/edid" | tr -d ' \n')" = 7012790000 ] && python3 -I - "$S/class/drm/$C/edid" "$T/edid.bin" <<'PY' || { [ -s "$T/edid.bin" ] || stop "the headset describes itself differently than expected. Nothing was changed."; }
import sys  # second half: DisplayID 1.2 without a purpose becomes 2.0 with the purpose "head mounted VR display"; both checksums follow
b = bytearray(open(sys.argv[1], 'rb').read()); assert len(b) == 256 and sum(b[:128]) % 256 == 0 and sum(b[128:]) % 256 == 0 and b[131] == 0
n = b[130]; b[129] = 0x20; b[131] = 7; e = 133 + n; b[e] = -sum(b[129:e]) & 255; b[255] = -sum(b[128:255]) & 255; open(sys.argv[2], 'wb').write(b)
PY
  echo "   This needs your password. It is only passed to sudo, and the change is gone after a restart."
  mark "$NAME" "$NUM" "$T/edid.bin" || stop "the mark could not be set. No password yet? Type  passwd  once to choose one, then start this again."
  ok=; for i in 1 2 3 4 5; do sleep 1; offered && { ok=1; break; }; done
  if [ -z "$ok" ]; then echo; read -rp "   Not taken over yet. Pull out the headset's DisplayPort plug, wait 3 seconds, plug it in again, make sure it is in DisplayPort mode, then press Enter: "; for i in 1 2 3 4 5 6; do offered && { ok=1; break; }; sleep 1; done; fi
  [ -n "$ok" ] && echo "   done, the desktop now offers it to SteamVR" || echo "   the desktop does not offer it to SteamVR. Trying anyway, the logs will tell why."
fi

SM=off; [ "$1" = smooth ] && SM=on; HAS="$(command -v getcap >/dev/null && getcap "$LAUNCH" 2>/dev/null)"
if [ $SM = on ] && [ -z "$HAS" ] && command -v setcap >/dev/null; then
  echo; echo "   For smoothing, SteamVR needs to use the graphics chip with high priority."; read -rp "   Allow it? It adds the right cap_sys_nice to SteamVR's vrcompositor-launcher and nothing else. (y/n): " A
  case "$A" in y|Y) sudo setcap CAP_SYS_NICE=eip "$LAUNCH" && { echo y > "$T/priority"; echo "   allowed"; } || echo "   this did not work, going on without it";; esac
elif [ $SM = off ] && [ -n "$HAS" ] && grep -qx y "$T/priority" 2>/dev/null; then echo "   Taking back SteamVR's high priority from the start with smoothing"; sudo setcap -r "$LAUNCH" && rm -f "$T/priority"; fi
HZ="$(rate)"; [ "$HZ" = 72 ] || [ "$HZ" = 90 ] || stop "the headset asks for a refresh rate I do not know ($HZ). Nothing was started."
prefs set "$HZ" $SM || stop "could not change SteamVR's settings."
echo "4. Starting SteamVR at $HZ Hz, smoothing $SM. Put the headset on."
# A line for every change of the headset's picture, data and sound connection and of the computer's power, looked at once a second: shows what went first if DisplayPort mode ends
state() {
  local p d=gone s=quiet h c w=; p="$(cat "$S/class/drm/$C/status" 2>/dev/null)"
  for h in "$S"/class/hidraw/*; do grep -qi '^HID_ID=.*:00002D40:00000016' "$h/device/uevent" 2>/dev/null && d=there; done
  for c in "${N3L_PROC:-/proc}"/asound/card[0-9]*; do grep -qi '^2d40:' "$c/usbid" 2>/dev/null || continue; grep -qs '^state: RUNNING' "$c"/pcm*p/sub*/status && s=playing; grep -qs '^state: RUNNING' "$c"/pcm*c/sub*/status && s="$s, microphone on"; done
  for c in "$S"/class/power_supply/*; do case "$(cat "$c/type" 2>/dev/null)" in Battery) w="$w, battery $(cat "$c/status" 2>/dev/null)";; Mains|USB) w="$w, charger $(cat "$c/online" 2>/dev/null)";; esac; done
  echo "picture ${p:-gone}, data $d, headset sound $s$w"
}
lost() { grep -c "disabling wait-for-present" "$L/vrcompositor.txt" 2>/dev/null; } # SteamVR for Linux gives up its exact picture timing after three late pictures in a row, until it is started again
watch() { local was= is n="$(lost)" m; echo "battery at the start: $(cat "$S"/class/power_supply/BAT*/capacity 2>/dev/null) %"; while :; do is="$(state)"; [ "$is" = "$was" ] || { echo "$(date +%T) $is"; was="$is"; }
  m="$(lost)"; [ "${m:-0}" -gt "${n:-0}" ] && { echo "$(date +%T) SteamVR gave up its exact picture timing"; echo "   $(date +%T) SteamVR has lost its exact picture timing, so the world may wobble when you move your head. To fix it, restart SteamVR." >&3; }; n="$m"; sleep 1; done; }
L="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["log"][0])' "$REG" 2>/dev/null)"; [ -d "$L" ] || L="$STEAM/logs"; touch "$T/begin"
watch 3>&1 > "$T/connection.txt" 2>/dev/null & W=$!; trap 'kill $W 2>/dev/null' EXIT; SINCE="$(date '+%F %T')"
${N3L_STEAM:-steam} steam://rungameid/250820 >/dev/null 2>&1 &
for i in $(seq 60); do pgrep -x vrcompositor >/dev/null && break; sleep "${N3L_WAIT:-2}"; done
if pgrep -x vrcompositor >/dev/null; then echo "   SteamVR's picture program is running"; else echo "   SteamVR's picture program did not start"; fi
sleep $(( ${N3L_WAIT:-2} * 7 )); N3L_OUT="$T/running.txt" bash "$HERE/check.sh" >/dev/null 2>&1
while :; do python3 -I "$HERE/measure.py" "$V" 14400; sleep 10; done > "$T/measure.txt" 2>&1 & M=$!; quit() { kill $W $M; pkill -P $M; } 2>/dev/null; trap quit EXIT # again after a restart of SteamVR
echo; read -rp "Try it out. When you are done, close SteamVR and press Enter here: "

O="$HERE/logs"; mkdir -p "$O" 2>/dev/null || { O="$HOME/n3l-logs"; mkdir -p "$O"; }; cp "$T/check.txt" "$O/check-before.txt"; cp "$T/running.txt" "$O/check-running.txt"
quit; cp "$T/connection.txt" "$O/connection.txt"; tail -c 400000 "$T/measure.txt" | sed "s#$HOME#~#g" > "$O/measure.txt"
for f in vrserver vrcompositor vrmonitor vrclient_vrcompositor vrdashboard; do [ "$L/$f.txt" -nt "$T/begin" ] && tail -c 400000 "$L/$f.txt" | sed -E -e "s#$HOME#~#g" -e "s/7656119[0-9]{10}/(steam id)/g" -e "s/SN:[A-Za-z0-9]+/SN:(hidden)/g" > "$O/$f.txt"; done
{ journalctl -k -b --no-pager -o short-precise --no-hostname 2>/dev/null | grep -iE 'drm|amdgpu|dsc|link' | tail -40; echo "== since the start, $SINCE"; journalctl -k --since "$SINCE" --no-pager -o short-precise --no-hostname 2>/dev/null | tail -400; } | sed -E -e 's/SN:[A-Za-z0-9]+/SN:(hidden)/g' -e 's/(SerialNumber: ).*/\1(hidden)/' > "$O/kernel.txt"; { echo "folder options: $(findmnt -no OPTIONS -T "$LAUNCH" 2>/dev/null)"; echo "rights: $(getcap "$LAUNCH" 2>/dev/null)"; echo "asked: $(cat "$T/priority" 2>/dev/null)"; echo "started at: $HZ Hz, smoothing $SM"; echo "SteamVR's settings now:"; prefs show; } > "$O/priority.txt"; sync
echo; tail -c 200000 "$O/vrcompositor.txt" 2>/dev/null | grep -E "Updated HMD Prop_DisplayFrequency" | tail -1 | sed -E "s/.*to ([0-9]+).*/SteamVR used \1 Hz./"
echo "Logs are in: $O ($(ls "$O" | wc -l) files). Use Safely Remove before you unplug the USB drive."
