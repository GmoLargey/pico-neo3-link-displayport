# Writes what SteamVR needs to know about bare hands as devices of their own: input profile, bindings, and a small pointer as their model. Run from the project root.
import json, math, os, sys
sys.path.insert(0, 'tools'); from gen_controller import more_points
R = 'package/pc/n3ldp/resources/'; hands = ('left', 'right'); T = 'n3ldp_hand'
def put(f, j): os.makedirs(os.path.dirname(R + f), exist_ok=True); json.dump(j, open(R + f, 'w', newline='\n'), indent=1)
u = lambda h, p: '/user/hand/%s/%s' % (h, p)
trigger = lambda x, y, n: dict(type='trigger', value=True, binding_image_point=[x, y], order=n); pose = dict(type='pose', binding_image_point=[14, 16])
src = {'/input/index_pinch': trigger(15, 25, 1), '/input/middle_pinch': trigger(20, 25, 2), '/input/ring_pinch': trigger(25, 25, 3), '/input/pinky_pinch': trigger(30, 25, 4), '/input/grip': trigger(24, 60, 5),
       '/input/system': dict(type='button', click=True, binding_image_point=[24, 86], order=6), '/input/menu_click': trigger(15, 25, 7), '/input/menu_rightclick': trigger(20, 25, 8)} # the last two follow the gestures chosen in the window
for h in hands: src['/input/skeleton/' + h] = dict(type='skeleton', side=h, skeleton='/skeleton/hand/' + h, binding_image_point=[24, 40])
for p in ('raw', 'tip', 'grip', 'handgrip', 'base'): src['/pose/' + p] = pose
put('input/n3ldp_hand_profile.json', dict(jsonid='input_profile', controller_type=T, device_class='TrackedDeviceClass_Controller', resource_root='n3ldp', driver_name='n3ldp', hand_priority=-1, legacy_binding='{n3ldp}/input/legacy_bindings_n3ldp_hand.json',
    remapping='{n3ldp}/input/n3ldp_hand_remapping.json', input_bindingui_mode='controller_handed', should_show_binding_errors=True, input_bindingui_left=dict(image='{vrlink}/icons/handtracking_left.svg'), input_bindingui_right=dict(image='{vrlink}/icons/handtracking_right.svg'),
    default_bindings=[dict(app_key='openvr.component.vrcompositor', binding_url='menu_bindings_n3ldp_hand.json')], input_source=src))
# Games with a layout for the hands of Steam Link or Virtual Desktop get that one, others their Touch layout.
def remap(kind, prio, pairs, **more): return dict(priority=prio, from_controller_type=kind, autoremappings=[{'from': u('right', 'input/' + a), 'to': u('right', 'input/' + b)} for a, b in pairs], **more)
same = [(x, x) for x in ('index_pinch', 'middle_pinch', 'ring_pinch', 'pinky_pinch', 'grip', 'system')]; no = dict(simulate_controller_type=False, simulate_render_model=False, simulate_HMD=False); yes = dict(simulate_controller_type=True, simulate_render_model='full', simulate_HMD=True)
put('input/n3ldp_hand_remapping.json', dict(to_controller_type=T, layouts=[remap('svl_hand_interaction_augmented', 120, same, **no), remap('vd_hand_controller', 115, same, **no), remap('khr_generic_controller', 100, [('trigger', 'index_pinch'), ('grip', 'grip')], **no),
    remap('oculus_touch', 95, [('trigger', 'index_pinch'), ('grip', 'grip')], **yes), remap('knuckles', 90, [('trigger', 'index_pinch'), ('grip', 'grip')], **yes), remap('hand_interaction_ext', 70, [('grasp_ext', 'grip'), ('pinch_ext', 'index_pinch')], **no)]))
click = lambda h, p, out, on=None: dict(path=u(h, 'input/' + p), mode='button', inputs=dict(click=dict(output=out)), **({'parameters': dict(click_activate_threshold=on[0], click_deactivate_threshold=on[1], haptic_amplitude='0')} if on else {}))
put('input/menu_bindings_n3ldp_hand.json', dict(action_manifest_version=0, app_key='openvr.component.vrcompositor', category='steamvr_input', controller_type=T, name='Neo 3 Link hands, SteamVR', description='What each gesture does is set in the Neo 3 Link window', options={}, simulated_actions=[], bindings={
    '/actions/lasermouse': dict(poses=[dict(output='/actions/lasermouse/in/Pointer', path=u(h, 'pose/tip')) for h in hands], sources=[x for h in hands for x in (click(h, 'menu_click', '/actions/lasermouse/in/leftclick', ('0.65', '0.6')), click(h, 'menu_rightclick', '/actions/lasermouse/in/rightclick', ('0.65', '0.6')), *(click(h, p, '/actions/lasermouse/in/LockMousePosition', ('0.1', '0.05')) for p in ('menu_click', 'menu_rightclick')))]),
    '/actions/lasermouse_secondary': dict(sources=[click(h, 'menu_click', '/actions/lasermouse_secondary/in/switchlaserhand', ('0.7', '0.65')) for h in hands]),
    '/actions/system': dict(sources=[click(h, 'system', '/actions/system/in/ToggleDashboard') for h in hands])}))
old = lambda h, p, axis: [dict(path=u(h, 'input/' + p), mode='trigger', inputs=dict(click=dict(output='/actions/legacy/in/%s_%s_press' % (h, axis)), pull=dict(output='/actions/legacy/in/%s_%s' % (h, 'axis1_value' if axis == 'axis1' else 'axis2_value1'))), parameters=dict(haptic_amplitude='0'))]
put('input/legacy_bindings_n3ldp_hand.json', dict(name='Neo 3 Link hands, older games', description='Pinch and fist for games made before SteamVR Input', controller_type=T, options=dict(simulated_controller_type='oculus_touch', simulate_rendermodel=True), bindings={'/actions/legacy': dict(
    sources=[x for h in hands for x in old(h, 'index_pinch', 'axis1') + old(h, 'grip', 'axis2') + [dict(path=u(h, 'input/grip'), mode='button', inputs=dict(click=dict(output='/actions/legacy/in/%s_grip_press' % h)))]], poses=[dict(output='/actions/legacy/in/%s_Pose' % h.capitalize(), path=u(h, 'pose/raw')) for h in hands])}))
# The model: a small ball where thumb and index finger meet (measured on real pinches). The laser starts there and points where PICO's ray goes, which the driver tells SteamVR; tip in the file is for SteamVR versions that cannot take it.
N = 12; ball = [(math.sin(math.pi * i / 6) * math.cos(2 * math.pi * k / N), math.cos(math.pi * i / 6), math.sin(math.pi * i / 6) * math.sin(2 * math.pi * k / N)) for i in range(7) for k in range(N)]
f = [t for i in range(6) for k in range(N) for a, b, c, d in [(i * N + k + 1, i * N + (k + 1) % N + 1, (i + 1) * N + (k + 1) % N + 1, (i + 1) * N + k + 1)] for t in ([(a, b, c)] if i else []) + ([(a, c, d)] if i < 5 else [])]
for h in hands:
    m = 'hand_' + h[0]; s = 1 if h == 'right' else -1; tip = dict(origin=[s * -0.030, -0.004, 0.070], rotate_xyz=[-21.3, s * 3.0, 0.0])
    xr = dict(openxr_grip=dict(component_local=dict(origin=[s * -.007, -.0018, .1019], rotate_xyz=[20.6, 0.0, 0.0])), openxr_aim=dict(component_local=tip), openxr_handmodel=dict(component_local=dict(origin=[s * .0112, -.0018, .1019], rotate_xyz=[-39.4, 0.0, 0.0]))); xr.update(more_points(xr, s)) # OpenXR games: the hand as it holds a controller
    put('rendermodels/%s/%s.json' % (m, m), dict(components=dict(body=dict(filename='pointer.obj', component_local=tip), tip=dict(component_local=tip), handgrip=dict(component_local=dict(origin=[0, 0.003, 0.097], rotate_xyz=[5.0, 0, 0])), base=dict(component_local=dict(origin=[0, -0.014, 0.174], rotate_xyz=[-0.8, -180, 0])), **xr)))
    d = R + 'rendermodels/%s/' % m
    open(d + 'pointer.obj', 'w', newline='\n').write('mtllib pointer.mtl\n' + ''.join('v %.5f %.5f %.5f\n' % tuple(q * 0.005 + o for q, o in zip(p, tip['origin'])) for p in ball) + 'vt 0.5 0.5\n' + ''.join('vn %.4f %.4f %.4f\n' % p for p in ball) + 'usemtl pointer\n' + ''.join('f %s\n' % ' '.join('%d/1/%d' % (i, i) for i in t) for t in f)) # SteamVR draws the points where the file says, component_local is only what it tells games
    open(d + 'pointer.mtl', 'w', newline='\n').write('newmtl pointer\nKd 1 1 1\nmap_Kd pointer.tga\n')
    open(d + 'pointer.tga', 'wb').write(bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 4, 0, 24, 0]) + bytes([165, 201, 53]) * 16)
