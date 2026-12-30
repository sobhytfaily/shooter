"""What each attachment is for, what it gives and what it costs. Read by attachment_stats.py, which puts it into the game. Run it by itself
with plain Python (python attachment_numbers.py) to check the balance.

Shares of the gun's own numbers. Less is better: up, side (recoil), crouch (both again, while crouched), spread (aiming), hip (from the hip).
More is better: aim (speed of aiming), move (walking and running), reach (damage range), reload (speed), rounds (magazine).

The rules, taken from how the big shooters do it (Call of Duty's gunsmith gives about 5-10% for 5-10%, a removed stock 30% more recoil for 17% faster aiming):
 1. Every attachment has one job. Its line says it in a few words, without saying its name again.
 2. What helps also costs, usually in the opposite thing: control against speed, rounds against speed, range against speed.
 3. Among those that fit the same place of a gun none is better than another in everything. check() proves it.
 4. FAttachSum::Close keeps the sum of everything within limits, so a gun stays that gun."""
Q = dict(quiet=1)
A = {
 # sights: a small window is quick, a big or zoomed one is slow
 'Reddot_01': ('Quick to aim. Small window', dict(aim=1.05)),
 'Reddot_02': ('Aim with the tip of the triangle', dict(aim=1.03, spread=.99)),
 'Reddot_03': ('Steady at short and medium range', dict(aim=1.0, spread=.96)),
 'Reddot_04': ('Green dot, easy to see on dark maps', dict(aim=1.04, spread=.995)),
 'Reddot_05': ('Big dot you find fast', dict(aim=1.02, spread=.97)),
 'Scope_07': ('Sits low. The tip of the arrow shows the hit', dict(aim=1.02, spread=.98)),
 'Reflex_Wide': ('Lets you see more around the target', dict(aim=1.01, spread=.97)),
 'Holo_Armor': ('The steadiest sight without zoom', dict(aim=.97, spread=.94)),
 'Dot_Tube': ('Big clear view, steady aim', dict(aim=.99, spread=.95)),
 'Dot_Closed': ('The fastest dot. Smallest window', dict(aim=1.06, spread=1.01)),
 'Irons_01': ('Fastest aim, nothing glows', dict(aim=1.08, spread=1.03)), 'Irons_02': ('Fast aim through a round opening', dict(aim=1.07, spread=1.02)), 'Irons_Own': ('The sights this gun was built with. Fastest aim', dict(aim=1.08, spread=1.03)),
 'Scope_13': ('2x zoom for medium range', dict(aim=.95, spread=.97)),
 'Scope_01': ('3x zoom, quick for a scope', dict(aim=.92, spread=.95)),
 'Scope_Prism': ('3x zoom with a wide view', dict(aim=.93, spread=.96)),
 'Scope_02': ('4x zoom with marks for long shots', dict(aim=.88, spread=.92)),
 'Scope_03': ('4x zoom with a ring for moving targets', dict(aim=.89, spread=.93)),
 'Scope_LPVO': ('Switch between 2x, 4x and 6x while aiming', dict(aim=.86, spread=.93)), 'Scope_11': ('4x and 8x for long range', dict(aim=.83, spread=.90)),
 # on the sniper rifle, whose own scope has 4x, 8x and 14x: less zoom is quicker, more is slower
 'Scope_SR_Ring': ('3x zoom. The fastest to aim', dict(aim=1.20, up=1.06)), 'Scope_SR_Prism': ('3x zoom with a wide view', dict(aim=1.17)),
 'Scope_SR_Mil': ('4x zoom with marks for long shots', dict(aim=1.13)), 'Scope_SR_LPVO': ('2x, 4x and 6x for close and medium range', dict(aim=1.09)),
 'Scope_SR_Tac': ('4x and 8x. A little quicker to aim', dict(aim=1.05)), 'Scope_04': ('One 4x zoom. Light and quick', dict(aim=1.11, move=1.02)),
 'Scope_14': ('6x and 12x. The cross glows in the dark', dict(aim=.96)), 'Scope_09': ('Up to 20x. Sees the furthest', dict(aim=.92)),
 'Scope_15': ('4x, 8x and 14x with less kick, slower to aim', dict(aim=.91, up=.88, side=.92)),
 'Magnifier': ('3x zoom behind your red dot. Folds to the side', dict(aim=.92)),
 'Canted_Dot': ('Second dot on the side for close range', dict(aim=.97)),
 'Canted_Reflex': ('Second dot, wide window, a bit heavier', dict(aim=.98, move=.99)),
 'Canted_Big': ('Second dot you find fast', dict(aim=.96, hip=.97)),
 # muzzle
 'Silencer_Can': ('Quiet and quick, but short range', dict(Q, reach=.85, aim=.99)),
 'Silencer_01': ('Quiet at a small cost', dict(Q, up=.97, side=.97, reach=.95, aim=.95)),
 'Silencer_02': ('Quiet, with much less climb', dict(Q, up=.90, side=.94, aim=.90, move=.99)),
 'Silencer_Hex': ('Quiet, with less sideways kick', dict(Q, side=.89, reach=.96, aim=.93)),
 'Silencer_Fluted': ('Quiet, and hits harder at long range', dict(Q, reach=1.12, aim=.89, move=.98)),
 'Silencer_Slim': ('Quiet, and keeps most of the range', dict(Q, reach=.96, aim=.95)),
 'MuzzleBrake_01': ('Less sideways kick', dict(side=.85, aim=.96)),
 'MuzzleBrake_02': ('Less climb', dict(up=.90, aim=.96)),
 'MuzzleBrake_04': ('Enemies do not see you shoot', dict(flash=1, up=.98, aim=.985)),
 'Comp_Linear': ('Tighter shots while aiming', dict(spread=.88, aim=.95)),
 'Brake_Ported': ('The most recoil control. Poor from the hip', dict(up=.87, side=.87, hip=1.12, aim=.93)),
 'Breacher': ('Keeps the pellets close together', dict(spread=.88, hip=.90, aim=.94)),
 # grips
 'ForeGrip_01': ('Less climb in long bursts', dict(up=.90, aim=.94)),
 'ForeGrip_06': ('Less sideways kick', dict(side=.85, aim=.95)),
 'ForeGrip_03': ('Aim faster', dict(aim=1.07, up=1.04)),
 'Grip_Stop': ('Move faster', dict(move=1.025, up=1.04, side=1.04)),
 'Grip_Stub': ('Tighter shots from the hip', dict(hip=.82, aim=.97)),
 'Grip_Skeleton': ('A little less recoil, still quick', dict(up=.95, side=.95, aim=.98)),
 'Grip_Broom': ('The most control, but heavy', dict(up=.85, side=.93, aim=.90, move=.98)),
 'Bipod_01': ('Crouch and stand still for much less recoil', dict(crouch=.65, aim=.92)),
 'Bipod_02': ('The most control when crouched. Heavy', dict(crouch=.50, aim=.88, move=.97)),
 'Bipod_03': ('Light. Helps a bit when crouched', dict(crouch=.78, aim=.96)),
 # lasers and lights
 'Laser_02': ('Much tighter from the hip. Enemies see the beam', dict(laser=1, aim=.98)),
 'Laser_Green': ('Aim faster, tighter from the hip. Enemies see it', dict(laser=1, hip=1.3, aim=1.04)),
 'Combo_Light': ('Laser and light together. Blinds enemies up close', dict(laser=1, light=1, aim=.95)),
 'Flashlight_02': ('Blinds enemies up close', dict(light=1, aim=.99)), 'Light_Mini': ('Blinds enemies up close', dict(light=1, aim=.99)),
 # magazines
 'Mag_AR_Ext': ('More rounds before you reload', dict(rounds=4/3, reload=.90, aim=.97, move=.99)), 'Mag_AK_Ext': ('More rounds before you reload', dict(rounds=4/3, reload=.90, aim=.97, move=.99)),
 'Mag_SMG_Ext': ('More rounds before you reload', dict(rounds=1.4, reload=.90, aim=.97, move=.99)), 'Mag_Pistol_Ext': ('More rounds before you reload', dict(rounds=1.5, reload=.90, aim=.97, move=.99)),
 'Mag_Glock_Ext': ('More rounds before you reload', dict(rounds=1.5, reload=.90, aim=.97, move=.99)), 'Mag_Sniper_Ext': ('More rounds before you reload', dict(rounds=1.6, reload=.88, aim=.96, move=.99)),
 'Mag_AR_Drum': ('Twice the rounds. Heavy, slow to reload', dict(rounds=2, reload=.76, aim=.89, move=.96)), 'Mag_AK_Drum': ('Twice the rounds. Heavy, slow to reload', dict(rounds=2, reload=.76, aim=.89, move=.96)),
 'Mag_SMG_Drum': ('Twice the rounds. Heavy, slow to reload', dict(rounds=2, reload=.76, aim=.89, move=.96)), 'Mag_Glock_Drum': ('Twice the rounds. Heavy, slow to reload', dict(rounds=2, reload=.76, aim=.87, move=.96)),
 'Mag_Deagle_Ext': ('More rounds before you reload', dict(rounds=10/7, reload=.90, aim=.97, move=.99)), 'Mag_Dragunov_Ext': ('More rounds before you reload', dict(rounds=1.5, reload=.88, aim=.96, move=.99)),
 'Mag_LMG_Box': ('Longest fire without reloading. Very heavy', dict(rounds=1.5, reload=.82, aim=.93, move=.96)), 'Mag_Shotgun_Tube': ('More shells before you reload', dict(rounds=1.25, aim=.95, move=.98)),
 # stocks: they replace the gun's own
 'Stock_AR_None': ('Fastest M4 there is, but it kicks hard', dict(aim=1.17, move=1.04, up=1.26, side=1.22)),
 'Stock_AR_Wire': ('Fast and light, more kick', dict(aim=1.10, move=1.025, up=1.13, side=1.10)),
 'Stock_AR_Skeleton': ('A bit faster, a bit more kick', dict(aim=1.05, move=1.01, up=1.06, side=1.04)),
 'Stock_AR_Crane': ('Steadier aim, less sideways kick', dict(side=.92, spread=.94, aim=.96)),
 'Stock_AR_Heavy': ('The most control. Slow to aim and move', dict(up=.87, side=.88, spread=.92, aim=.87, move=.96)),
 'Stock_AK_None': ('Fastest AK there is, but it kicks hard', dict(aim=1.17, move=1.04, up=1.25, side=1.24)),
 'Stock_AK_Wire': ('Fast and light, more kick', dict(aim=1.09, move=1.02, up=1.10, side=1.12)),
 'Stock_AK_Poly': ('Steadier aim, less climb', dict(up=.93, spread=.94, aim=.96)),
 'Stock_AK_Heavy': ('The most control. Slow to aim and move', dict(up=.87, side=.88, spread=.92, aim=.87, move=.96)),
 'Stock_SMG_Wire': ('Less kick, still quick', dict(up=.91, side=.92, aim=.94, move=.99)),
 'Stock_SMG_Brace': ('Much less kick, slower', dict(up=.82, side=.84, spread=.94, aim=.87, move=.97)),
 'Stock_SG_None': ('Fastest shotgun there is, but it kicks hard', dict(aim=1.17, move=1.04, up=1.28, hip=1.08)),
 'Stock_SG_Collapse': ('Aim faster, more kick', dict(aim=1.08, move=1.015, up=1.12)),
 'Stock_SG_Heavy': ('Takes most of the kick', dict(up=.82, side=.85, aim=.91, move=.98)),
 'Stock_LMG_Skeleton': ('Makes it lighter and faster', dict(aim=1.10, move=1.03, up=1.10, side=1.08)),
 'Stock_LMG_Heavy': ('Holds long fire on target', dict(up=.86, side=.85, aim=.90, move=.97)),
 'Stock_SR_Light': ('Aim and move faster', dict(aim=1.09, move=1.03, up=1.12, hip=1.10)),
 'Stock_SR_Wood': ('Steadier when you aim, a bit slower', dict(spread=.88, up=.92, aim=.96, move=.98)),
 'Stock_SR_Heavy': ('Much less kick, slower to aim', dict(up=.80, side=.82, aim=.91, move=.97)),
}
CHARM = 'Hangs on your gun. Only for looks'
LESS, MORE = ('up', 'side', 'crouch', 'spread', 'hip'), ('aim', 'move', 'reach', 'reload', 'rounds', 'quiet', 'flash', 'laser', 'light')

def check(table, dead=()):
    """table: attachments.js as a dictionary. Says what is wrong; nothing is fine"""
    bad, used = [], set()
    score = lambda d: [1 - d.get(k, 1) for k in LESS] + [d.get(k, 0 if k in ('quiet', 'flash', 'laser', 'light') else 1) for k in MORE]
    for gun, g in table['guns'].items():
        places = {}
        for m in g['mounts']:
            for f in m['fits']: places.setdefault(m['slot'], set()).update(table['sets'].get(f, [f]))
        for slot, ids in places.items():
            used |= ids
            ids = [i for i in sorted(ids) if not i.startswith('Charm_')]
            bad += ['%s: %s has no line or numbers' % (gun, i) for i in ids if i not in A]
            ids = [i for i in ids if i in A]
            for i in ids:
                s, plain = score(A[i][1]), score({})
                if slot not in ('Optic', 'Magnifier', 'Canted') and (all(a >= b for a, b in zip(s, plain)) or all(a <= b for a, b in zip(s, plain))): bad.append('%s: %s only %s' % (gun, i, 'gives' if s > plain else 'costs'))
                for j in ids:
                    t = score(A[j][1])
                    zoom = lambda n: (tuple(table['items'][n].get('times', [])), tuple(table['items'][n].get('zoom', []))) if n in table['items'] else None
                    if i != j and zoom(i) == zoom(j) and all(a >= b for a, b in zip(s, t)) and s != t: bad.append('%s: %s is better than %s in everything' % (gun, i, j))
    return bad + ['%s: nobody uses it' % i for i in A if i not in used]

if __name__ == '__main__':
    import json, os
    here = os.path.dirname(os.path.abspath(__file__))
    T = json.loads(open(os.path.join(here, 'attachments.js'), encoding='utf-8').read().split('module.exports =')[1])
    said = check(T)
    print('\n'.join(said) or 'balanced: %d attachments' % len(A))
