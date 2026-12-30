"""The tasks of the day. Every day has a theme with a name and three tasks that belong to it: a warm-up, a real one and a hard one. Each gives XP, all three bring a pack, two at
the weekend and on special days. The server makes each day by itself the first time somebody asks for it and writes it down, so an update in the middle of a day changes nothing.
The same for everybody, new at midnight UTC. python quests.py 14 : shows how two weeks could look"""
import json, random

# A task: what is counted, the words, how much it can be. {n} the number; {s} {es} only when it is more than one.
# What is counted: kills heads damage assists wins matches minutes xp, ahead (more kills than deaths), guns (how many got a kill), of one gun ak.kills ak.heads ak.damage, or how it was done:
HOW = ('far', 'close', 'slide', 'air', 'lean', 'noscope', 'hurt', 'payback', 'first', 'leader', 'smoke', 'planted', 'streak', 'plants', 'defuses')   # the game reports these (Levels/KillHow.h)
# a+b: together. @sd: only in that mode. best: the best single match counts, not the sum. A bot counts as much as a player here: a day gives its pack once, whoever is online
BLAST = 'rocket.kills+launcher.kills+grenade.kills'
THEMES = [
    ('Headhunter', 'Aim a little higher', [('heads', 'Get {n} headshots', (5, 6)), ('kills', 'Get {n} kills', (20, 25))],
     [('ar.heads+ak.heads', 'Get {n} headshots with an assault rifle', (4, 5)), ('pistol.heads+glock.heads+deagle.heads', 'Get {n} headshots with a pistol', (2, 3)), ('sniper.heads', 'Get {n} headshots with the L96A1', (2, 3))],
     [('best:heads', 'Get {n} headshots in one match', (6, 7, 8))]),
    ('Untouchable', 'They cannot stop what they cannot hit', [('best:streak', 'Get {n} kills without dying', (3,)), ('kills', 'Get {n} kills', (20, 25))],
     [('ahead', 'Finish {n} matches with more kills than deaths', (2,)), ('hurt', 'Get {n} kill{s} while almost dead', (2, 3))], [('best:streak', 'Get {n} kills without dying', (6, 7, 8))]),
    ('Gunslinger', 'Leave the big guns at home', [('pistol.kills+glock.kills+deagle.kills', 'Get {n} kills with a pistol', (5, 6)), ('pistol.damage+glock.damage+deagle.damage', 'Deal {n} damage with a pistol', (500, 600))],
     [('pistol.kills', 'Get {n} kills with the M1911', (5, 6)), ('glock.kills', 'Get {n} kills with the G17', (5, 6)), ('pistol.heads+glock.heads+deagle.heads', 'Get {n} headshots with a pistol', (3, 4))],
     [('best:pistol.kills+glock.kills+deagle.kills', 'Get {n} pistol kills in one match', (7, 8, 10))]),
    ('Never stand still', 'Slide, jump, shoot', [('smg.kills', 'Get {n} kills with the MAC-10', (5, 6)), ('close', 'Get {n} kills from up close', (5, 6))],
     [('slide', 'Get {n} kills while sliding', (2, 3)), ('air', 'Get {n} kill{s} in mid-air', (1, 2))], [('slide+air', 'Get {n} kills while sliding or in mid-air', (6, 8)), ('air', 'Get {n} kills in mid-air', (4,))]),
    ('Long shot', 'Distance is a weapon', [('far', 'Get {n} kills from far away', (3, 4)), ('sniper.damage', 'Deal {n} damage with the L96A1', (500, 600))],
     [('sniper.kills', 'Get {n} kills with the L96A1', (6, 8)), ('far', 'Get {n} kills from far away', (6, 7))], [('noscope', 'Get {n} kill{s} with the L96A1 without aiming', (1, 2)), ('best:far', 'Get {n} kills from far away in one match', (6, 7))]),
    ('Too close', 'Look them in the eye', [('close', 'Get {n} kills from up close', (5, 6)), ('shotgun.kills', 'Get {n} kills with the M1014', (4, 5))],
     [('shotgun.damage+smg.damage', 'Deal {n} damage with the M1014 or the MAC-10', (900, 1200)), ('smg.kills', 'Get {n} kills with the MAC-10', (7, 8))],
     [('best:close', 'Get {n} kills from up close in one match', (8, 10)), ('best:shotgun.kills', 'Get {n} kills with the M1014 in one match', (8, 9))]),
    ('Payback', 'They started it', [('payback', 'Take revenge on your killer {n} times', (2, 3)), ('kills', 'Get {n} kills', (20, 25))],
     [('leader', 'Kill the player in first place {n} times', (3, 4)), ('payback', 'Take revenge on your killer {n} times', (5, 6))], [('first', 'Draw first blood in {n} match{es}', (1, 2)), ('best:payback', 'Take revenge {n} times in one match', (4, 5))]),
    ('Demolition', 'The bomb does the talking', [('minutes@sd', 'Play Search and Destroy for {n} minutes', (10, 12)), ('kills@sd', 'Get {n} kills in Search and Destroy', (5, 6))],
     [('plants+defuses', 'Plant or defuse the bomb {n} times', (2, 3)), ('planted', 'Get {n} kills while the bomb is ticking', (2, 3))], [('wins@sd', 'Win {n} Search and Destroy match{es}', (1, 2)), ('defuses', 'Defuse the bomb {n} time{s}', (1, 2))]),
    ('Big bang', 'Subtle is for others', [(BLAST, 'Blow up {n} enemies', (3, 4)), ('grenade.damage', 'Deal {n} damage with grenades', (200, 300))],
     [('launcher.kills', 'Get {n} kills with the XM25', (3, 4)), ('rocket.kills', 'Get {n} kills with the SMAW', (3, 4)), ('grenade.kills', 'Get {n} grenade kills', (2, 3))], [(BLAST, 'Blow up {n} enemies', (10, 12)), ('best:' + BLAST, 'Blow up {n} enemies in one match', (6, 7))]),
    ('Whole arsenal', 'Never marry one gun', [('best:guns', 'Get kills with {n} different guns in one match', (3,)), ('damage', 'Deal {n} damage', (2500, 3000))],
     [('lmg.kills', 'Get {n} kills with the M249', (6, 8)), ('shotgun.kills', 'Get {n} kills with the M1014', (5, 6)), ('ak.kills', 'Get {n} kills with the AK-47', (8, 10))], [('best:guns', 'Get kills with {n} different guns in one match', (5,))]),
    ('Brothers in arms', 'Nobody wins alone', [('assists', 'Get {n} assists with your team', (3, 4)), ('kills@tdm', 'Get {n} kills in Team Deathmatch', (15, 18))],
     [('wins@tdm', 'Win a Team Deathmatch', (1,)), ('damage', 'Deal {n} damage', (4000, 5000))], [('best:assists', 'Get {n} assists in one team match', (5, 6)), ('wins@tdm+wins@sd', 'Win {n} team matches', (3,))]),
    ('Last breath', 'It is not over yet', [('hurt', 'Get {n} kill{s} while almost dead', (1, 2)), ('damage', 'Deal {n} damage', (2500, 3000))],
     [('hurt', 'Get {n} kills while almost dead', (3, 4)), ('best:streak', 'Get {n} kills without dying', (4, 5))], [('best:hurt', 'Get {n} kills while almost dead in one match', (3, 4))]),
    ('Around the corner', 'Show them only your barrel', [('lean', 'Get {n} kills while leaning', (3, 4)), ('ar.kills+ak.kills', 'Get {n} kills with an assault rifle', (10, 12))],
     [('lean', 'Get {n} kills while leaning', (6, 7)), ('close', 'Get {n} kills from up close', (7, 8))], [('best:lean', 'Get {n} kills while leaning in one match', (6, 7)), ('best:streak', 'Get {n} kills without dying', (6, 7))]),
    ('Smoke and mirrors', 'They never saw it coming', [('smoke', 'Get a kill through smoke', (1,)), ('kills', 'Get {n} kills', (20, 25))],
     [('smoke', 'Get {n} kills through smoke', (2, 3)), ('payback', 'Take revenge on your killer {n} times', (4, 5))], [('best:kills', 'Get {n} kills in one match', (18, 20)), ('first', 'Draw first blood in {n} match{es}', (1, 2))]),
    ('Lone wolf', 'Everyone is a target', [('kills@ffa', 'Get {n} kills in Free for All', (12, 15)), ('minutes@ffa', 'Play Free for All for {n} minutes', (10, 12))],
     [('leader', 'Kill the player in first place {n} times', (3, 4)), ('best:kills@ffa', 'Get {n} kills in one Free for All', (14, 16))], [('wins@ffa', 'Win a Free for All', (1,)), ('best:streak@ffa', 'Get {n} kills without dying in Free for All', (5, 6))]),
    ('Heavy metal', 'Hold the trigger', [('lmg.damage', 'Deal {n} damage with the M249', (700, 900)), ('damage', 'Deal {n} damage', (2500, 3000))],
     [('lmg.kills', 'Get {n} kills with the M249', (8, 10)), (BLAST, 'Blow up {n} enemies', (4, 5))], [('best:lmg.kills', 'Get {n} kills with the M249 in one match', (10, 12)), ('best:damage', 'Deal {n} damage in one match', (2200, 2500))]),
    ('Old friends', 'The AK-47 and the M1911', [('ak.kills', 'Get {n} kills with the AK-47', (8, 10)), ('pistol.kills', 'Get {n} kills with the M1911', (3, 4))],
     [('ak.heads', 'Get {n} headshots with the AK-47', (3, 4)), ('pistol.kills', 'Get {n} kills with the M1911', (6, 7))], [('best:ak.kills', 'Get {n} kills with the AK-47 in one match', (14, 16))]),
    ('Special forces', 'The M4A1 and the G17', [('ar.kills', 'Get {n} kills with the M4A1', (8, 10)), ('glock.kills', 'Get {n} kills with the G17', (3, 4))],
     [('ar.heads', 'Get {n} headshots with the M4A1', (3, 4)), ('glock.kills', 'Get {n} kills with the G17', (6, 7))], [('best:ar.kills', 'Get {n} kills with the M4A1 in one match', (14, 16))]),
    ('Hand cannon', 'Seven rounds, no mercy', [('deagle.damage', 'Deal {n} damage with the Desert Eagle', (500, 600)), ('deagle.kills', 'Get {n} kills with the Desert Eagle', (4, 5))],
     [('deagle.heads', 'Get {n} headshots with the Desert Eagle', (2, 3)), ('deagle.kills', 'Get {n} kills with the Desert Eagle', (7, 8))], [('best:deagle.kills', 'Get {n} Desert Eagle kills in one match', (8, 10))]),
    ('Overwatch', 'Somebody has to watch their backs', [('marksman.damage', 'Deal {n} damage with the Dragunov', (600, 800)), ('far', 'Get {n} kills from far away', (3, 4))],
     [('marksman.kills', 'Get {n} kills with the Dragunov', (7, 8)), ('marksman.heads', 'Get {n} headshots with the Dragunov', (3, 4))], [('best:marksman.kills', 'Get {n} kills with the Dragunov in one match', (10, 12))]),
]
XP = (300, 600, 1000)
SPECIAL = {(12, 24), (12, 25), (12, 26), (12, 31), (1, 1), (10, 31)}   # month, day: two packs, as at the weekend
REST = 12                                                             # so many days before a theme comes back, then with other tasks


def words(text, n): return text.format(n=f'{n:,}', s='' if n == 1 else 's', es='' if n == 1 else 'es')


def make(date, before, luck=random):
    """One day. before: the days made earlier, the latest first"""
    lately = [d['theme'] for d in before[:REST]]
    name, line, *levels = luck.choice([t for t in THEMES if t[0] not in lately])
    last = next(({t['kind'] for t in d['tasks']} for d in before if d['theme'] == name), set())
    tasks, used = [], set()
    for level, xp in zip(levels, XP):
        bare = lambda q: q[0].split(':')[-1]
        fresh = [q for q in level if bare(q) not in used and q[0] not in last] or [q for q in level if bare(q) not in used] or level
        kind, text, needs = luck.choice(fresh); need = luck.choice(needs); used.add(kind.split(':')[-1])
        tasks.append({'kind': kind, 'name': words(text, need), 'need': need, 'xp': xp})
    return {'theme': name, 'line': line, 'packs': 2 if date.weekday() >= 5 or (date.month, date.day) in SPECIAL else 1, 'tasks': tasks}


def gained(kind, did):
    """How much a match did for it. did: what the match reported, with the mode under 'mode'. The game counts the same way during a match (LevelTasks.cpp)"""
    total = 0
    for part in kind.split(':')[-1].split('+'):
        what, _, mode = part.partition('@')
        if not mode or mode == did.get('mode'): total += did.get(what, 0)
    return total


def key(at, kind): return f'{at}/{kind}'   # the same thing may be asked for twice in one day, a little and a lot of it: each counts by itself
def after(kind, was, more): return max(was, more) if kind.startswith('best:') else was + more


if __name__ == '__main__':
    import datetime, sys
    day, made = datetime.datetime.now(datetime.timezone.utc).date(), []
    for _ in range(int(sys.argv[1]) if len(sys.argv) > 1 else 14):
        made.insert(0, make(day, made)); d = made[0]
        print(f"{day:%a %d %b}  {d['theme'].upper()}  ({d['line']})  {d['packs']} pack{'s' * (d['packs'] > 1)}"); day += datetime.timedelta(1)
        for t in d['tasks']: print(f"      {t['name']:<62} {t['xp']} XP")
