# Rifle bullets and the sniper. Safe to run again. What was there before: Saved/Backups/20261222_swarm/A/
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/set_bullets.py -nullrhi     (current C++ editor build)
import os
import shutil
import unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
BACKUP = os.path.join(ROOT, 'Saved', 'Backups', '20261222_swarm', 'A')
W = '/Game/BluePrints/Weapon/'
SPEED = 90000.   # cm/s, as fast as the real ones. The code uses this one number for every copy of the bullet and for the rewind check (AProjectileBullet)
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
def keep(path):
    part = os.path.join('Content', *path.replace('/Game/', '').split('/')) + '.uasset'
    copy = os.path.join(BACKUP, part)
    if os.path.exists(copy): return
    os.makedirs(os.path.dirname(copy), exist_ok=True)
    shutil.copy2(os.path.join(ROOT, part), copy)
def save(asset, what):
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    log(what, 'saved', unreal.EditorAssetLibrary.save_loaded_asset(asset, False))

# ---------------------------------------------------------------- bullets: AR, AK, LMG. It was 200 m/s for the host and the bots, 450 for a player who had joined, and 150 in the check
for name in ('BP_ProjectileBullet', 'BP_ServerSideRewindProjectileBullet'):
    path = W + 'Projectile/' + name
    keep(path)
    asset = unreal.load_asset(path)
    bullet = unreal.get_default_object(asset.generated_class())
    bullet.set_editor_property('initial_speed', SPEED)
    move = bullet.get_component_by_class(unreal.ProjectileMovementComponent)
    # Only for whoever opens the blueprint: BeginPlay puts the number above in here
    for value in ('initial_speed', 'max_speed'): move.set_editor_property(value, SPEED)
    move.set_editor_property('projectile_gravity_scale', 0.)
    save(asset, '%s: %s cm/s' % (name, bullet.get_editor_property('initial_speed')))

# ---------------------------------------------------------------- sniper: the same damage at any distance, and what a joined player hits is a hit
path = W + 'BP_SniperRifle'
keep(path)
asset = unreal.load_asset(path)
gun = unreal.get_default_object(asset.generated_class())
log('BP_SniperRifle was: falloff', gun.get_editor_property('use_damage_falloff'), 'rewind', gun.get_editor_property('use_server_side_rewind'))
gun.set_editor_property('use_damage_falloff', False)
# The only gun without it: aimed at somebody who runs, the shot was judged a trip later, when he was somewhere else
gun.set_editor_property('use_server_side_rewind', True)
save(asset, 'BP_SniperRifle: %s body, %s head, no falloff, rewind on' % (gun.get_editor_property('damage'), gun.get_editor_property('head_shot_damage')))
