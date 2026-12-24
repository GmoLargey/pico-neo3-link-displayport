# Writes the button layout for older SteamVR games (package/pc/n3ldp/resources/input/legacy_bindings_pico_controller.json). It does the same as PICO's.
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
json.dump(j, open('package/pc/n3ldp/resources/input/legacy_bindings_pico_controller.json', 'w', newline='\n'), indent=1)
