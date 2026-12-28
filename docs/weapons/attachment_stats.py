"""Puts what each attachment is for, gives and costs (attachment_numbers.py) and the reticle of every sight into the game. Run in the editor's
Python with nothing else of this project open; safe to run again. Has to run after every run of make_attachments.py."""
import importlib, os, sys, unreal
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import attachment_numbers; importlib.reload(attachment_numbers)
from attachment_numbers import A, CHARM
R, E = '/Game/BluePrints/Weapon/Attachments/', unreal.EditorAssetLibrary
# What glows in each sight (Source/Shooter/HUD/SightReticle.cpp). No two sights have the same
RED, GREEN, AMBER = (1, .035, .02), (.06, 1, .12), (1, .40, .03)
RETICLES = {
 # long scopes: the tone is that of the middle dot; the digital one glows all over
 'Scope_04': ('LongDuplex', RED), 'Scope_09': ('LongTree', RED), 'Scope_14': ('LongDigital', (.25, 1, .45)), 'Scope_15': ('LongGerman', RED), 'Scope_11': ('LongFloat', AMBER), 'Scope_SR_Tac': ('LongFloat', AMBER),
 'Scope_LPVO': ('LongRing', RED), 'Scope_SR_LPVO': ('LongRing', RED), 'Scope_SR_Ring': ('ScopeHorseshoe', RED), 'Scope_SR_Prism': ('ScopeRing', RED), 'Scope_SR_Mil': ('ScopeMil', RED),
 'Reddot_01': ('Fine', RED), 'Reddot_02': ('Delta', AMBER), 'Reddot_03': ('Holo', RED), 'Reddot_04': ('Halo', GREEN), 'Reddot_05': ('Bold', RED),
 'Scope_06': ('Cross', RED), 'Scope_07': ('Chevron', RED), 'Scope_08': ('Bars', AMBER), 'Scope_10': ('Post', GREEN), 'Scope_12': ('Drops', RED),
 'Reflex_Wide': ('Horseshoe', GREEN), 'Holo_Armor': ('Quarters', AMBER), 'Dot_Tube': ('Orbit', RED), 'Dot_Closed': ('Diamond', GREEN),
 'Canted_Dot': ('Cross', RED), 'Canted_Reflex': ('Bars', GREEN), 'Canted_Big': ('Drops', AMBER),
 'Scope_13': ('ScopeHorseshoe', RED), 'Scope_01': ('ScopeChevron', RED), 'Scope_02': ('ScopeMil', GREEN), 'Scope_03': ('ScopeRing', RED), 'Scope_Prism': ('ScopeTee', AMBER),
}
# The sights the guns come with. The machine gun's keeps its horseshoe
GUNS = {'BP_AssualtRifle': ('Wings', RED), 'BP_AK': ('Arrow', RED), 'BP_SMG': ('Corners', GREEN), 'BP_Pistol': ('None', RED)}
NAMES = {'recoil': 'up', 'side_recoil': 'side', 'crouch_recoil': 'crouch', 'spread': 'spread', 'hip': 'hip', 'aim': 'aim', 'move': 'move', 'reach': 'reach', 'reload': 'reload', 'rounds': 'rounds'}
none, changed = [], 0
for path in sorted(E.list_assets(R, recursive=False)):
    name = path.split('/')[-1].split('.')[0]
    if not name.startswith('DA_'): continue
    a, (note, want) = unreal.load_asset(path), A.get(name[3:], (CHARM if name.startswith('DA_Charm_') else '', {}))
    if not note: none.append(name[3:])
    new = {n: float(want.get(k, 1)) for n, k in NAMES.items()}
    new['note'] = note
    now = {n: v for n, v in new.items() if (a.get_editor_property(n) != v if n == 'note' else abs(a.get_editor_property(n) - v) > 1e-4)}
    look = RETICLES.get(name[3:])
    s = a.get_editor_property('sight')
    if look and str(s.get_editor_property('reticle')) != look[0]:
        s.set_editor_property('reticle', look[0]); s.set_editor_property('reticle_tone', unreal.LinearColor(*look[1], 1)); a.set_editor_property('sight', s)
        now['look'] = look
    if not now: continue
    for n, v in now.items():
        if n != 'look': a.set_editor_property(n, v)
    changed += 1
    if not E.save_loaded_asset(a, False): unreal.log_warning('[PY] NOT SAVED: ' + name)
unreal.log_warning('[PY] %d changed; no longer given out or without a line: %s' % (changed, ' '.join(none)))
for name, (style, tone) in GUNS.items():
    o = unreal.get_default_object(unreal.load_object(None, '/Game/BluePrints/Weapon/%s.%s_C' % (name, name)))
    if str(o.get_editor_property('reticle')) == style: continue
    o.set_editor_property('reticle', style); o.set_editor_property('reticle_tone', unreal.LinearColor(*tone, 1))
    E.save_asset('/Game/BluePrints/Weapon/' + name, False)
    unreal.log_warning('[PY] %s %s dot %s' % (name, style, o.get_editor_property('optic_reticle')))
