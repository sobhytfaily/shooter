# When the sounds and the knocks of every reload come. A file often starts softly and has its loudest click later: the start is placed so that this click falls on the moment the hand has it home
# (key times: HandShapes.inl; the clicks measured in the files). Knocks: above 0 from above, below 0 from underneath, as a magazine or a shell is driven in. Safe to run again.
import unreal
E, W = unreal.EditorAssetLibrary, '/Game/BluePrints/Weapon/'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
G, M4 = '/Game/Sound/Guns/SW_', '/Game/Sound/GunShots/M4/SW_M4_'
# at, file, volume, knock, only with an empty magazine
SHARED = {
 'BP_AK': [(.485, 'AK_MagOut', .85), (.52, None, 0, 4.5), (.975, 'AK_Pouch', .7), (1.465, 'AK_MagIn', .95), (1.64, None, 0, -11.), (1.892, 'AK_Bolt', .9, 0, 1), (2.02, None, 0, 3., 1), (2.08, None, 0, 9., 1)],
 'BP_AssualtRifle': [(.482, 'AR_MagOut', .85), (.52, None, 0, 4.), (.955, 'AR_Pouch', .7), (1.4, 'AR_MagIn', .95), (1.595, None, 0, -10.), (1.88, 'AR_Bolt', .95, 0, 1), (1.955, None, 0, 7., 1)],
 'BP_SMG': [(.03, 'SMG_MagOut', .85), (.07, None, 0, 3.), (.44, 'SMG_Pouch', .7), (.84, 'SMG_MagIn', .95), (1.0, None, 0, -8.), (1.24, 'SMG_Bolt', .9, 0, 1), (1.43, None, 0, 3., 1), (1.482, None, 0, 7., 1)],
 'BP_Pistol': [(.05, 'Pistol_MagOut', .85), (.065, None, 0, 2.5), (.48, 'Pistol_Pouch', .7), (1.297, 'Pistol_MagIn', .95), (1.335, None, 0, -7.), (1.52, 'Pistol_Slide', .9, 0, 1), (1.55, None, 0, 7., 1)],
 'BP_SniperRifle': [(.45, 'Sniper_MagOut', .85), (.565, None, 0, 5.), (.98, 'Sniper_Pouch', .7), (1.312, 'Sniper_MagIn', .95), (1.475, None, 0, -12.), (1.77, 'Sniper_Bolt', .9), (2.05, None, 0, 6.), (2.215, None, 0, 7.), (2.33, None, 0, 7.)],
 'BP_GranadeLuncher': [(.45, 'Launcher_Open', .9), (.47, None, 0, 5.), (.99, 'Launcher_Pouch', .7), (1.563, 'Launcher_Shell', .9), (1.745, None, 0, -12.), (1.765, 'Launcher_Shut', .85), (1.92, None, 0, 6.)],
 'BP_RocketLuncher': [(.30, 'Rocket_Grab', .8), (.645, 'Rocket_Slide', .85), (.805, None, 0, 6.), (.655, 'Rocket_Lock', .95), (.86, None, 0, 13.)],
 'BP_DesertEagle': [(.085, 'Deagle_MagOut', .9), (.11, None, 0, 3.), (.47, 'Deagle_Pouch', .7), (1.365, 'Deagle_MagIn', 1.), (1.445, None, 0, -10.), (2.045, 'Deagle_Slide', 1., 0, 1), (2.095, None, 0, 12., 1)],
 'BP_Dragunov': [(.425, 'Dragunov_MagOut', .9), (.565, None, 0, 4.5), (1.0, 'Dragunov_Pouch', .7), (1.575, 'Dragunov_MagIn', 1.), (1.71, None, 0, -11.), (2.36, 'Dragunov_Bolt', .55, 0, 1), (2.485, 'Dragunov_Home', 1., 0, 1), (2.53, None, 0, 9., 1)],
}
# What the hands do round it (docs/sound/make_hands.py): the gun comes up, and where the hand is back at its hold (it lands .06 s into the file). The sniper's stays as it was: it is the measure
HANDS = '/Game/Sound/Hands/SW_'
ROUND = {
 'BP_AK': [(.03, 'Lift_AK_1', .8), (1.96, 'Pat_AK_1', .8), (2.13, 'Pat_AK_1', .9, 0, 1)],
 'BP_AssualtRifle': [(.03, 'Lift_AR_1', .8), (2.11, 'Pat_AR_1', .9)],
 'BP_SMG': [(.10, 'Lift_SMG_1', .7), (1.25, 'Pat_SMG_1', .9), (1.60, 'Pat_SMG_1', .9, 0, 1)],
 'BP_Pistol': [(.12, 'Lift_Pistol_1', .7), (1.60, 'Rest_Pistol_1', .8)],
 'BP_GranadeLuncher': [(.03, 'Lift_Launcher_1', .8), (2.09, 'Pat_Launcher_1', .9)],
 'BP_RocketLuncher': [(.03, 'Lift_Rocket_1', .8)],
 'BP_DesertEagle': [(.16, 'Lift_Deagle_1', .7), (1.79, 'Pat_Deagle_1', .85), (2.49, 'Rest_Deagle_1', .8, 0, 1)],
 'BP_Dragunov': [(.03, 'Lift_Dragunov_1', .8), (2.05, 'Pat_Dragunov_1', .85), (2.84, 'Rest_Dragunov_1', .7, 0, 1)],
}
# the same for those that count in shares of their own reload
SHARES = {'BP_Glock': [(.07, 'Lift_Glock_1', .7), (.885, 'Rest_Glock_1', .8)], 'BP_shotgun': [(.01, 'Lift_Shotgun_1', .8)], 'BP_LMG': [(.004, 'Lift_LMG_1', .9), (.893, 'Pat_LMG_1', .9)]}
def cue(at, sound, volume=0., jolt=0., empty=0):
    c = unreal.ReloadCue(); s = unreal.load_asset(sound) if sound else None
    if sound and not s: raise Exception('no ' + sound)
    for k, v in dict(at=at, sound=s, volume=volume, jolt=jolt, empty_only=bool(empty)).items(): c.set_editor_property(k, v)
    return c
def save(gun, prop, l):
    bp = unreal.load_asset(W + gun); unreal.get_default_object(bp.generated_class()).set_editor_property(prop, l); log(gun, len(l), E.save_loaded_asset(bp, False))
for gun, l in SHARED.items():
    c = [cue(at, G + s if s else None, *r) for at, s, *r in l] + [cue(at, HANDS + s, *r) for at, s, *r in ROUND.get(gun, [])]; save(gun, 'reload_sounds', sorted(c, key=lambda q: q.get_editor_property('at')))
# their own reloads count in shares. The shotgun: .60 s a shell, home at .70 and 1.30 of 1.80 s
s = lambda t: t / 1.8
def with_hands(gun, l):
    l = [q for q in l if not (q.get_editor_property('sound') and q.get_editor_property('sound').get_path_name().startswith('/Game/Sound/Hands/'))]
    return sorted(l + [cue(at, HANDS + s, *r) for at, s, *r in SHARES[gun]], key=lambda q: q.get_editor_property('at'))
save('BP_shotgun', 'reload_cues', with_hands('BP_shotgun', [cue(s(.26), M4 + 'Pouch', .7), cue(s(.62), M4 + 'Shell_1', .85), cue(s(.695), None, 0, -8.), cue(s(.89), M4 + 'Pouch', .6), cue(s(1.212), M4 + 'Shell_2', .85), cue(s(1.295), None, 0, -8.),
                                    cue(.8, M4 + 'BoltShut', .95, 4., 1), cue(.8611, M4 + 'Grab', .7, 1.5)]))
c = unreal.get_default_object(unreal.load_asset(W + 'BP_Glock').generated_class()); l = list(c.get_editor_property('reload_cues'))
for q in l:
    if q.get_editor_property('sound') is None and abs(q.get_editor_property('at') - .475) < .012: q.set_editor_property('at', .484); q.set_editor_property('jolt', -8.)
save('BP_Glock', 'reload_cues', with_hands('BP_Glock', l))
# The LMG only its knocks: the box goes in from below, and a slammed cover no longer pushes the whole gun out of the picture
c = unreal.get_default_object(unreal.load_asset(W + 'BP_LMG').generated_class()); l = list(c.get_editor_property('reload_cues'))
for q in l:
    at = q.get_editor_property('at')
    if abs(at - .586) < .004: q.set_editor_property('jolt', -9.)
    if abs(at - .815) < .004: q.set_editor_property('jolt', 13.)
save('BP_LMG', 'reload_cues', with_hands('BP_LMG', l))
