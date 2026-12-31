"""Makes server/unlocks.json: what each attachment and camo asks for, from docs/weapons/attachments.js. Plain Python.
Change GOALS, or the camos below, run it again, copy the file to the server and restart it. Nothing a player has earned is lost: only damage,
kills, headshots and XP are stored, what they open is worked out from this file."""
import json, os, string
HERE = os.path.dirname(os.path.abspath(__file__))
T = json.loads(open(os.path.join(HERE, '..', 'weapons', 'attachments.js'), encoding='utf-8').read().split('module.exports =')[1])
GUNS = {'ar': 'BP_AssualtRifle', 'ak': 'BP_AK', 'lmg': 'BP_LMG', 'shotgun': 'BP_shotgun', 'smg': 'BP_SMG', 'sniper': 'BP_SniperRifle', 'pistol': 'BP_Pistol', 'glock': 'BP_Glock', 'rocket': 'BP_RocketLuncher', 'launcher': 'BP_GranadeLuncher', 'deagle': 'BP_DesertEagle', 'marksman': 'BP_Dragunov'}
# One goal for each part, always with the gun it is for: D damage, K kills, H headshots. The user's ranges (2026-12-24): damage 2,500 to 15,000,
# kills 150 to 400, headshots 30 to 150; every kind of part has its own mix, one easy part each, the best by headshots. No double kills.
FREE = ['Irons_Own', 'Irons_01', 'Irons_02', 'Irons_LMG', 'Charm_Tags']
GOALS = '''
Reddot_01 D2500 Reddot_04 D5000 Reddot_05 D5000 Scope_13 D7500 Reddot_02 D10000 Scope_01 D12500 Scope_07 K150 Dot_Closed K175 Reddot_03 K200 Reflex_Wide K225 Scope_Prism K250 Scope_02 K300 Scope_11 K400
Dot_Tube H40 Holo_Armor H70 Scope_LPVO H100 Scope_03 H130 Magnifier H80 Canted_Dot D10000 Canted_Big K250 Canted_Reflex H60
Scope_SR_Ring D2500 Scope_SR_Mil D7500 Scope_04 D12500 Scope_SR_Prism K150 Scope_14 K225 Scope_SR_Tac K300 Scope_09 K400 Scope_SR_LPVO H60 Scope_15 H100
MuzzleBrake_02 D2500 Silencer_Can D7500 Breacher D10000 MuzzleBrake_01 D12500 Silencer_01 K150 Silencer_Slim K175 Comp_Linear K200 Silencer_Hex K300 MuzzleBrake_04 H30 Silencer_02 H60 Brake_Ported H100 Silencer_Fluted H150
ForeGrip_01 D2500 Grip_Stop D10000 ForeGrip_03 K150 Grip_Stub K200 ForeGrip_06 K275 Grip_Broom H50 Grip_Skeleton H90
Mag_AR_Ext D10000 Mag_AK_Ext D10000 Mag_SMG_Ext D10000 Mag_Pistol_Ext D10000 Mag_Glock_Ext D10000 Mag_Shotgun_Tube D10000 Mag_Sniper_Ext D10000 Mag_Deagle_Ext D10000 Mag_Dragunov_Ext D10000
Mag_AR_Drum K400 Mag_AK_Drum K400 Mag_SMG_Drum K400 Mag_Glock_Drum K400 Mag_LMG_Box K400
Laser_02 D5000 Flashlight_02 D10000 Light_Mini D10000 Laser_Green K200 Combo_Light H60
Stock_AR_Skeleton D5000 Stock_AK_Wire D5000 Stock_SMG_Wire D5000 Stock_SG_Collapse D5000 Stock_LMG_Skeleton D5000 Stock_SR_Light D5000 Stock_AR_Crane D15000 Stock_AK_Poly D15000
Stock_AR_Wire K200 Stock_SR_Wood K200 Stock_SMG_Brace K250 Stock_AR_None K300 Stock_AK_None K300 Stock_SG_None K300 Stock_AR_Heavy H100 Stock_AK_Heavy H100 Stock_SG_Heavy H100 Stock_LMG_Heavy H100 Stock_SR_Heavy H100
Bipod_03 D7500 Bipod_01 K150 Bipod_02 K300
Charm_Bullet D5000 Charm_Duck D15000 Charm_Grenade K150 Charm_Bolt K200 Charm_Dice K250 Charm_Star K350 Charm_Skull H30 Charm_Eight H60 Charm_Ace H100 Charm_Cat H150'''.split()
GOALS = {i: (g[0], int(g[1:])) for i, g in zip(GOALS[::2], GOALS[1::2])}
# Headshots come easily with the sniper and hardly with the shotgun
HEADS = {'sniper': 1.5, 'marksman': 1.2, 'shotgun': 0.6}
# No headshots with these, and only a few shots in a match
BLASTS = {'Charm_Bullet': ('D', 2500), 'Charm_Duck': ('D', 5000), 'Charm_Skull': ('D', 7500), 'Charm_Grenade': ('D', 10000), 'Charm_Eight': ('D', 15000),
          'Charm_Bolt': ('K', 75), 'Charm_Dice': ('K', 100), 'Charm_Ace': ('K', 150), 'Charm_Star': ('K', 200), 'Charm_Cat': ('K', 250)}
BY = {'D': 'damage', 'K': 'kills', 'H': 'heads'}
def goal(gun, i):
    by, need = (BLASTS if gun in ('rocket', 'launcher') else GOALS)[i]
    return by, min(150, max(30, 5 * round(need * HEADS.get(gun, 1) / 5))) if by == 'H' else need
# The 30 camos to grind: only looks, so they may take very long (the user, 2026-12-24). The first are quick, the last ones are months. The names and which
# of them only come out of packs, or only fit one gun, are in ../weapons/camos/looks.txt
CAMOS = '''forest D1500 desert K25 winter K50 city D7500 midnight H10 tiger K100 contour K150 splinter D20000 redline H30 artdeco K200 dusk K300 carbon H60 patina D40000 marble K400 circuit H100
damascus K500 kintsugi H150 chrome D75000 gold K750 opal H200 ruby K1000 ember H250 frostbite D150000 lastdrop K1250 heartbeat H325 bloodline K1500 deepsea H400 nebula K1750 own K2000'''.split()
CAMOS = {i: (g[0], int(g[1:])) for i, g in zip(CAMOS[::2], CAMOS[1::2])}
LOOKS = [[x.strip() for x in line[3:].split('|')][:3] for line in open(os.path.join(HERE, '..', 'weapons', 'camos', 'looks.txt'), encoding='utf-8') if line.startswith('== ')]
# What the user took off a gun (2026-12-24). What nobody wants on any gun is no longer in looks.txt
NOT_ON = {'ar': 'bubblegum stainedglass', 'ak': 'snakeskin stainedglass', 'smg': 'circuit stainedglass', **{g: 'stainedglass' for g in 'shotgun sniper pistol glock rocket launcher deagle marksman'.split()}}
# To grind for on this gun instead of out of packs, so that everyone keeps its 30
INSTEAD = {'smg': {'tigereye': 'circuit'}}
RARE = ('common', 'rare', 'epic', 'legendary')
def tidy(n):                                     # 37.5 is no goal
    step = 5 if n < 100 else 10 if n < 500 else 50 if n < 2000 else 500
    return max(5, step * round(n / step))
def camos(gun):
    out, blast = [], gun in ('rocket', 'launcher')
    looks = [l for l in LOOKS if l[0] not in NOT_ON.get(gun, '').split()]
    for key, name, group in looks:
        swap = INSTEAD.get(gun, {}).get(key)
        if swap or group == 'grind' and key != 'legend' or group == 'only ' + gun:
            by, need = CAMOS['own' if group.startswith('only') else swap or key]
            if blast: by, need = ('K', need * .8 if by == 'H' else need * .2) if by != 'D' else ('D', need * .3)   # no headshots with these, and few shots in a match
            elif by == 'H': need = tidy(need * HEADS.get(gun, 1))
            out.append((need * {'D': .01, 'K': 1, 'H': 5}[by] + (1e6 if group.startswith('only') else 0), {'id': key, 'name': string.capwords(name), 'by': BY[by], 'need': tidy(need)}))
    out = [c for _, c in sorted(out, key=lambda c: c[0])] + [{'id': 'legend', 'name': 'Legend', 'by': 'all', 'need': 0}]
    packs = [{'id': k, 'name': string.capwords(n), 'by': 'pack', 'need': 0, 'rarity': RARE.index(g.split()[1])} for k, n, g in looks if g.startswith('pack') and k not in INSTEAD.get(gun, {})]
    return out + sorted(packs, key=lambda c: c['rarity'])
used = {i for g in GUNS.values() for m in T['guns'][g]['mounts'] for f in m['fits'] for i in T['sets'].get(f, [f])}
print('on guns but without a goal:', sorted(used - set(FREE) - set(GOALS)), 'goal but on no gun:', sorted(set(GOALS) - used))
out = {}
for gun, blueprint in GUNS.items():
    fits = {i for m in T['guns'][blueprint]['mounts'] for f in m['fits'] for i in T['sets'].get(f, [f])}
    # In the order they come: a headshot is worth about five kills, a kill about 100 damage
    mine = sorted(((*goal(gun, i), i) for i in fits - set(FREE)), key=lambda g: (g[1] * {'D': .01, 'K': 1, 'H': 5}[g[0]], g[2]))
    out[gun] = {'attachments': [{'id': i, 'name': T['items'][i]['label'], 'by': 'kills', 'need': 0} for i in FREE if i in fits] + [{'id': i, 'name': T['items'][i]['label'], 'by': BY[by], 'need': need} for by, need, i in mine],
                'camos': camos(gun)}
    print(gun, len(fits), 'attachments:', ', '.join(f"{sum(a['by'] == b and a['need'] > 0 for a in out[gun]['attachments'])} {b}" for b in BY.values()), '|', len(out[gun]['camos']), 'camos')
# The knives: only out of packs, above legendary. Every finish on every knife is one of them; the plain field knife is everybody's
KNIVES = 'field Field Knife,bayonet Bayonet,karambit Karambit,butterfly Butterfly,kukri Kukri,stiletto Stiletto,tanto Tanto,dagger Dagger'.split(',')   # as in Source/Shooter/Knife/KnifeLook.cpp
FINISHES = [[x.strip() for x in line[3:].split('|')] for line in open(os.path.join(HERE, '..', 'weapons', 'knives', 'finishes.txt'), encoding='utf-8') if line.startswith('== ')]
out['knife'] = {'attachments': [], 'camos': [{'id': f'{k.split()[0]}.{f}', 'name': string.capwords(k.split(' ', 1)[1] + ' ' + name), 'by': 'pack', 'need': 0, 'rarity': 4} for k in KNIVES for f, name in FINISHES]}
print('knife', len(out['knife']['camos']))
# The gloves, the same way: every pair in docs/characters/gloves/skins.cpp
GLOVES = 'cognac oxblood noir baroque riviera emerald volt sakura heatwave fjord redline hornet bengal porcelain'.split()   # as in Source/Shooter/ShooterComponent/Gloves.cpp
out['gloves'] = {'attachments': [], 'camos': [{'id': g, 'name': g.capitalize(), 'by': 'pack', 'need': 0, 'rarity': 5} for g in GLOVES]}
print('gloves', len(out['gloves']['camos']))
with open(os.path.join(HERE, 'server', 'unlocks.json'), 'w', encoding='utf-8', newline='\n') as f: json.dump(out, f, indent=1)
