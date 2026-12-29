# Writes the button layout for older SteamVR games (package/pc/n3ldp/resources/input/legacy_bindings_pico_controller.json). It does the same as PICO's.
# And two more: as_vive_pico_controller.json for games that need a Vive (Foosball VR; the driver moves its hands, kHandFits in core.h),
# one of its own for Sneaky Bears, and one for Aircar.
import json
IN = 'package/pc/n3ldp/resources/input/'
# Sneaky Bears only gives hands and the right height to a headset called Vive (or Rift, with Oculus' own software); SteamVR's stand-in
# for Touch is called Quest2. Its hands are made for the wand's zero point, 10 cm in front of the fist, and 45 degrees down. So: a Vive,
# its zero point moved into the fist (openxr_grip in the controller's model), the barrel along openxr_aim, 39.4 degrees down.
def for_sneaky_bears(j):
    fist = {'offset_position': [0, -0.002, 0.102], 'offset_rotation': [5.6, 0, 0]}
    return dict(j, name='Neo 3 Link, Sneaky Bears', description='As a Vive, with the hands where yours are', app_key='steam.app.712240', category='legacy',
                options={'simulated_controller_type': 'vive_controller', 'simulate_rendermodel': 'full', 'simulate_hmd': True, 'device_offsets': [dict(fist, role=r) for r in ('left_hand', 'right_hand')]})
def as_vive(j):
    return dict(j, name='Neo 3 Link, as a Vive', description='For games that only know the HTC Vive', category='legacy', options={'simulated_controller_type': 'vive_controller', 'simulate_rendermodel': 'full', 'simulate_hmd': True})
# Aircar's own layout for Touch calls the sticks "thumbstick", which only Index has, so SteamVR drops them, and it has no button for the
# pause menu; its layout for Index has no turbo. This one is its Touch layout with working sticks, and the menu buttons as on its Vive.
# It passes for Index: with Touch the user got no buttons in the game either, though SteamVR hands them out; with Index and Vive it works.
def for_aircar():
    main = '/actions/main/'
    S = [('right', 'a', 'button', 'click', 'Menu Interaction'), ('left', 'y', 'button', 'click', 'Pause Music'), ('left', 'x', 'button', 'click', 'Turbo'),
         ('left', 'application_menu', 'button', 'click', 'Menu Button'), ('right', 'application_menu', 'button', 'click', 'Menu Button'),
         ('left', 'trigger', 'trigger', 'pull', 'Reverse axis'), ('right', 'trigger', 'trigger', 'pull', 'Thrust axis'),
         ('right', 'joystick', 'joystick', 'position', 'Pitch.Roll_X,Pitch.Roll_Y X Y_axis2d'), ('left', 'joystick', 'joystick', 'position', 'Vertical.Yaw_X,Vertical.Yaw_Y X Y_axis2d')]
    hands = ('left', 'right')
    return {'name': 'Neo 3 Link, Aircar', 'description': 'Working sticks, and the pause menu on the menu buttons', 'app_key': 'steam.app.1073390', 'category': 'steamvr_input', 'controller_type': 'pico_controller',
            'options': {'simulated_controller_type': 'knuckles', 'simulate_rendermodel': True, 'simulate_hmd': True},
            'bindings': {'/actions/main': {'sources': [{'path': '/user/hand/%s/input/%s' % (h, p), 'mode': m, 'inputs': {k: {'output': main + 'in/' + a}}} for h, p, m, k, a in S],
                                           'poses': [{'output': main + 'in/controller' + h, 'path': '/user/hand/%s/pose/raw' % h} for h in hands],
                                           'skeleton': [{'output': main + 'in/skeleton' + h, 'path': '/user/hand/%s/input/skeleton/%s' % (h, h)} for h in hands],
                                           'haptics': [{'output': main + 'out/vibrate' + h, 'path': '/user/hand/%s/output/haptic' % h} for h in hands]}}}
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
if __name__ == '__main__':
    for n, x in (('legacy_bindings', j), ('as_vive', as_vive(j)), ('sneaky_bears', for_sneaky_bears(j)), ('aircar', for_aircar())): json.dump(x, open(IN + n + '_pico_controller.json', 'w', newline='\n'), indent=1)
