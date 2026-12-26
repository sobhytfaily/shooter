# The shotgun's inspect pulls its handle: it needs the sound of a pull among its own sounds (FInspectMoves::FindSound looks only there).
# The entry itself never plays (its time is past every inspect); InspectMoves.inl plays it by name.
import unreal
SOUND = '/Game/Sound/GunShots/LMG/SW_LMG_Charge'
bp = unreal.load_asset('/Game/BluePrints/Weapon/BP_shotgun')
cdo = unreal.get_default_object(bp.generated_class())
cues = list(cdo.get_editor_property('inspect_cues_over'))
if any(c.get_editor_property('sound') and c.get_editor_property('sound').get_name() == 'SW_LMG_Charge' for c in cues):
    unreal.log_warning('[PY] already there')
else:
    c = unreal.ReloadCue()
    c.set_editor_property('at', 99.0); c.set_editor_property('sound', unreal.load_asset(SOUND)); c.set_editor_property('volume', 0.0)
    cues.append(c); cdo.set_editor_property('inspect_cues_over', cues)
    unreal.log_warning('[PY] saved %s, %d sounds' % (unreal.EditorAssetLibrary.save_loaded_asset(bp, False), len(cues)))
