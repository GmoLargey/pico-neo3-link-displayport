# Writes the button layout for older SteamVR games (linux/resources/input/legacy_bindings_pico_controller.json). Windows takes PICO's file instead.
import json
def src(hand, path, mode, prefix, **more):
    pick = {'trigger': ('click', 'pull', 'touch'), 'joystick': ('click', 'position', 'touch'), 'button': ('click', 'touch')}[mode]
    ending = {'click': 'press', 'pull': 'value', 'position': 'value', 'touch': 'touch'}
    out = {k: {'output': '/actions/legacy/in/%s_%s_%s' % (hand, prefix, more.get(k) or ending[k])} for k in pick}
    e = {'path': '/user/hand/%s/input/%s' % (hand, path), 'mode': mode, 'inputs': out}
    if path in ('trigger', 'grip'): e['parameters'] = {'haptic_amplitude': '0'}
    return e
S = []
for hand, lower, upper in (('left', 'x', 'y'), ('right', 'a', 'b')):
    S += [src(hand, 'trigger', 'trigger', 'axis1'), src(hand, 'joystick', 'joystick', 'axis0'), src(hand, 'grip', 'trigger', 'axis2', pull='value1'), src(hand, 'grip', 'button', 'grip'), src(hand, lower, 'button', 'a'), src(hand, upper, 'button', 'applicationmenu')]
hands = ('left', 'right')
j = {'name': 'Neo 3 Link, older games', 'description': 'Buttons for games made before SteamVR Input', 'controller_type': 'pico_controller', 'options': {'simulated_controller_type': 'oculus_touch', 'simulate_rendermodel': True},
     'bindings': {'/actions/legacy': {'sources': S, 'poses': [{'output': '/actions/legacy/in/%s_Pose' % h.capitalize(), 'path': '/user/hand/%s/pose/raw' % h} for h in hands], 'haptics': [{'output': '/actions/legacy/out/%s_haptic' % h, 'path': '/user/hand/%s/output/haptic' % h} for h in hands]}}}
json.dump(j, open('linux/resources/input/legacy_bindings_pico_controller.json', 'w', newline='\n'), indent=1)
pic = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 600"><g fill="none" stroke="#9ab" stroke-width="8"%s><circle cx="215" cy="170" r="120"/><path d="M160 270 L150 520 Q195 560 240 520 L262 280"/><circle cx="275" cy="200" r="22"/><circle cx="240" cy="240" r="10"/><circle cx="210" cy="210" r="10"/></g></svg>\n'
for h in hands: open('linux/resources/icons/controller_%s.svg' % h, 'w', newline='\n').write(pic % ('' if h == 'left' else ' transform="translate(400 0) scale(-1 1)"'))
