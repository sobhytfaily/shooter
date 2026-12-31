#!/usr/bin/env python3
"""Urban Assault levels: keeps everybody's XP. Plain Python and SQLite, nothing to install.

Who counts: every player's game reports the numbers of everybody in the match. A player gets XP only when all reports about
them are the same. If half of the people or more left before the end, it counts like a match with bots only. Time is taken from this machine's own clock.
A game says /v1/join again every minute, so it is known who is still there: a report alone never ends a match for the others.
Listens on this machine only (in a container: for its neighbours only); the web server in front of it does the encryption. Settings: rules.json next to it, secrets
from the environment (STEAM_KEY, BACKUP_KEY). See docs/levels/README.md.
"""
import argparse, collections, datetime, gzip, hmac, json, os, re, secrets, shutil, sqlite3, sys, threading, time, urllib.parse, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import quests, shop
from shop import Refused

APP = 4797420
IDENTITY = 'urban-assault-levels'
HERE = os.path.dirname(os.path.abspath(__file__))
RULES = {
    'kill': 100, 'headshot': 50, 'assist': 50, 'win': 500, 'draw': 250, 'minute': 50,   # what gives XP
    'bots_share': [0.30, 0.50, 0.70, 0.80],   # what a kill of a bot is worth: recruit, regular, veteran, elite. Damage and headshots too. Real players: all of it
    'most_per_minute': 600,     # nobody earns faster than this
    'most_damage_per_minute': 2000, 'most_kills_per_minute': 15,   # the second one is for the tasks of the day
    'most_per_minute_bots': 450, 'most_damage_per_minute_bots': 1000, 'most_kills_per_minute_bots': 8,   # alone or by two nobody else can say whether it is true: what a very good player does, not more
    'most_assists_per_minute': 8,
    'most_per_day': 40000, 'most_per_day_bots': 40000,   # only the XP of the player stops there: kills, camos, gun levels and tasks go on (2026-12-28: an evening with one friend was over after six matches)
    'shortest_match': 120,      # seconds
    'agree': 'all',             # all: one different report about a player and they get nothing. most: the majority counts
    'wait': 20,                 # seconds for the slow ones, once most of those who are still there have reported
    'gone': 150,                # seconds without a word: this player has left
    'matches_a_day': 80,       # one player opens no more than this
    'first_packs': 1, 'pack_every_levels': 5,   # a pack to begin with, and one for every so many levels of the player. All others are bought with brass
    'level_coins': 0,           # brass for every level of the player
    'gun_level_coins': 0, 'gun_level_coins_every': 10,   # and for every so many levels of a gun
    'task_coins': [20, 30, 50],   # brass for each task of the day, twice as much on days that are worth two packs
    # What brass buys. Only this list says what there is, what it costs and what the chances are: common, rare, epic, legendary
    'crates': {'standard': {'name': 'Standard', 'price': 100, 'odds': [62, 27, 8, 3], 'knife': 0.4, 'gloves': 0.4}, 'match': {'name': 'Match Grade', 'price': 250, 'odds': [10, 62, 20, 8], 'knife': 1.0, 'gloves': 1.0},
               'custom': {'name': 'Custom Shop', 'price': 400, 'odds': [5, 47, 33, 15], 'knife': 2.0, 'gloves': 2.0, 'pick': True}},   # pick: the player says for which gun. knife, gloves: per cent, out of the biggest of the others, always the same: nothing makes it more or less
    'brass_back': 0.6,          # a pack that lands on a rarity they have all of pays back this share of its price. The chances stay what they are: whoever opens many is no nearer to a legendary one with the next
    'shop': shop.RULES,
    'days_for_sure': 7,         # so many finished days, not in a row: the next pack is an epic or better
    'sure_after': 10,           # an epic or better is in every tenth pack of a kind at the latest. Each kind counts for itself: nobody fills it up with cheap ones and opens a dear one
    'first_level': 3000, 'level_step': 500, 'top_level': 50,   # XP for the second level, and how much more for each one after it. A match brings about 1,500. Whoever plays already keeps their level when this changes
    'first_gun_level': 500, 'gun_level_step': 100, 'top_gun_level': 30,   # each gun has its own level, from its own kills and headshots
}
EXTRAS = ('knife', 'gloves')   # what else comes out of packs, above legendary: rarity 4 and 5. A game says which of them it knows; older ones never get one
GUNS = ('ar', 'ak', 'lmg', 'smg', 'shotgun', 'sniper', 'pistol', 'glock', 'rocket', 'launcher', 'deagle', 'marksman', 'grenade', 'other')   # the last two have no level
WORDS = dict(zip(GUNS, ('M4A1', 'AK-47', 'M249', 'MAC-10', 'M1014', 'L96A1', 'M1911', 'G17', 'SMAW', 'XM25', 'Desert Eagle', 'Dragunov')))
SCHEMA = '''
create table if not exists players(id text primary key, xp integer not null default 0, matches integer not null default 0, wins integer not null default 0,
 kills integer not null default 0, heads integer not null default 0, assists integer not null default 0, deaths integer not null default 0, since real not null, seen real not null,
 counted real not null default 0);
create table if not exists guns(player text not null, gun text not null, xp integer not null default 0, kills integer not null default 0, heads integer not null default 0, damage real not null default 0, primary key(player, gun));
create table if not exists sessions(token text primary key, player text not null, until real not null);
create table if not exists matches(id text primary key, host text not null, mode text not null, map text not null, started real not null, first_report real, settled real, people text);
create index if not exists matches_by on matches(host, started);
create table if not exists joined(match text not null, player text not null, at real not null, seen real not null, primary key(match, player));
create table if not exists reports(match text not null, player text not null, body text not null, at real not null, primary key(match, player));
create table if not exists earned(match text not null, player text not null, xp integer not null, bots integer not null, why text not null, news text not null, at real not null, primary key(match, player));
create index if not exists earned_by on earned(player, at);
create table if not exists packs(player text primary key, have integer not null default 0, opened integer not null default 0, dry integer not null default 0, days integer not null default 0);
create table if not exists won(player text not null, gun text not null, camo text not null, rarity integer not null, n integer not null, at real not null, primary key(player, gun, camo));
create table if not exists tasks(player text not null, day integer not null, kind text not null, done real not null default 0, primary key(player, day, kind));
create table if not exists finished(match text not null, player text not null, at integer not null, name text not null, xp integer not null, primary key(match, player, at));
create table if not exists coins(player text not null, why text not null, what text not null, amount integer not null, at real not null, primary key(player, why));
create table if not exists crates(player text not null, crate text not null, have integer not null default 0, dry integer not null default 0, primary key(player, crate));
create table if not exists plan(day integer primary key, body text not null);
'''
LUCK = secrets.SystemRandom()   # nobody can guess what comes next
MODES = {'ffa', 'tdm', 'sd', 'ctf'}


class Levels(shop.Shop):
    asking = threading.BoundedSemaphore(20)   # logins waiting for Steam at the same time

    def __init__(self, folder, steam_key='', dev=False, rules=None, unlocks=None):
        os.makedirs(os.path.join(folder, 'backups'), exist_ok=True)
        self.folder, self.steam_key, self.dev = folder, steam_key, dev
        self.rules = {**RULES, **(rules or {})}
        self.rules['shop'] = {**shop.RULES, **self.rules['shop']}
        self.unlocks = unlocks or {}
        self.lock, self.backing = threading.RLock(), threading.Lock()
        self.db = sqlite3.connect(os.path.join(folder, 'levels.db'), check_same_thread=False, isolation_level=None)
        self.db.execute('pragma journal_mode=wal'); self.db.execute('pragma synchronous=full')
        self.db.execute('pragma max_page_count=100000')   # 400 MB, room for a million players: it can never fill the disk
        self.db.executescript(SCHEMA + shop.SCHEMA)
        if 'damage' not in {c[1] for c in self.db.execute('pragma table_info(guns)')}: self.db.execute('alter table guns add column damage real not null default 0')
        if 'coins' not in {c[1] for c in self.db.execute('pragma table_info(finished)')}: self.db.execute('alter table finished add column coins integer not null default 0')
        if 'dry' not in {c[1] for c in self.db.execute('pragma table_info(crates)')}: self.db.execute('alter table crates add column dry integer not null default 0')
        if 'people' not in {c[1] for c in self.db.execute('pragma table_info(matches)')}: self.db.execute('alter table matches add column people text')
        if 'asked' not in {c[1] for c in self.db.execute('pragma table_info(orders)')}: self.db.execute('alter table orders add column asked real not null default 0')
        self.same_levels()
        self.broken = {}   # matches that could not be settled, and when they are tried again
        self.db.execute('update joined set seen=? where match in (select id from matches where settled is null)', (time.time(),))   # nobody left only because this was off

    # ------------------------------------------------------------ levels
    def same_levels(self):
        """Levels got dearer or cheaper: everybody keeps the level they have, and how far they are in it"""
        now, was = [self.rules['first_level'], self.rules['level_step']], self.db.execute("select body from notes where name='curve'").fetchone()
        was = json.loads(was[0]) if was else [1000, 250]   # as it was before this was written down
        if was == now: return
        self.db.execute('begin')
        try:
            for player, xp in self.db.execute('select id,xp from players').fetchall():
                rest, need, n, new, dear = xp, was[0], 1, 0, now[0]
                while n < self.rules['top_level'] and rest >= need: rest -= need; new += dear; n += 1; need += was[1]; dear += now[1]
                if n < self.rules['top_level']: new += int(rest / need * dear)
                self.db.execute('update players set xp=? where id=?', (new, player))
            self.db.execute("insert or replace into notes values('curve',?)", (json.dumps(now),))
            self.db.execute('commit')
        except BaseException: self.db.execute('rollback'); raise

    def level(self, xp, kind=''):
        """(level, XP inside it, XP it needs). kind '' is the player, 'gun_' a gun"""
        n, need, step, top = 1, self.rules[f'first_{kind}level'], self.rules[f'{kind}level_step'], self.rules[f'top_{kind}level']
        while n < top and xp >= need: xp -= need; n += 1; need += step
        return (n, 0, 0) if n >= top else (n, xp, need)

    def opened(self, gun, has):
        """What this gun has opened. has: its (xp, kills, heads, damage). Each attachment and camo asks for one of them, the last camo for all the others"""
        table, done = self.unlocks.get(gun, {}), dict(zip(('kills', 'heads', 'damage'), has[1:4]))
        reached = lambda each: done[each['by']] + 1e-6 >= each['need']
        earn = [c for c in table.get('camos', []) if c['by'] not in ('all', 'pack')]
        camos = [c for c in earn if reached(c)]
        camos += [c for c in table.get('camos', []) if c['by'] == 'all' and len(camos) >= len(earn)]
        camos += [c for c in table.get('camos', []) if c['by'] == 'pack' and c['id'] in (has[4] if len(has) > 4 else ())]
        return {('attachment', a['id'], a['name']) for a in table.get('attachments', []) if reached(a)} | {('camo', c['id'], c['name']) for c in camos}

    def left(self, player, alone):
        """XP this player can still get today"""
        got = lambda more='': self.db.execute('select coalesce(sum(xp),0) from earned where player=? and at>?' + more, (player, time.time() - 86400)).fetchone()[0]
        left = self.rules['most_per_day'] - got()
        return max(0, min(left, self.rules['most_per_day_bots'] - got(' and bots=1')) if alone else left)

    def has(self, player):
        """gun: (xp, kills, heads, damage, its camos out of packs). Whoever took their money back and owes brass has none of these until it is paid"""
        won = collections.defaultdict(list)
        if self.purse(player)[0] >= 0:
            for gun, camo in self.db.execute('select gun,camo from won where player=? order by n', (player,)): won[gun].append(camo)
        out = {gun: (*has, won.pop(gun, [])) for gun, *has in self.db.execute('select gun,xp,kills,heads,damage from guns where player=?', (player,))}
        return {**out, **{gun: (0, 0, 0, 0, camos) for gun, camos in won.items()}}

    # ------------------------------------------------------------ packs
    @staticmethod
    def today(): return int(time.time() // 86400)

    def plan(self, day):
        """The theme and the tasks of a day (quests.py). Made when first asked for, then it stays"""
        row = self.db.execute('select body from plan where day=?', (day,)).fetchone()
        if not row:
            before = [json.loads(b) for b, in self.db.execute('select body from plan where day<? order by day desc limit 60', (day,))]
            self.db.execute('insert or ignore into plan values(?,?)', (day, json.dumps(quests.make(datetime.date(1970, 1, 1) + datetime.timedelta(day), before, LUCK))))
            row = self.db.execute('select body from plan where day=?', (day,)).fetchone()
        return json.loads(row[0])

    def day(self, player, day=None):
        """The plan with how far this player is"""
        day = self.today() if day is None else day
        plan, done = self.plan(day), dict(self.db.execute('select kind,done from tasks where player=? and day=?', (player, day)))
        for i, t in enumerate(plan['tasks']):
            t['done'] = round(min(t['need'], done.get(quests.key(i, t['kind']), 0)), 2)
            t['coins'] = self.rules['task_coins'][i] * plan['packs']
        return plan

    def waiting(self, player):
        """The packs a player has not opened, by kind. The standard ones are counted where they always were"""
        have = dict(self.db.execute('select crate,have from crates where player=?', (player,)))
        return {**{c: 0 for c in self.rules['crates']}, **have, 'standard': (self.db.execute('select have from packs where player=?', (player,)).fetchone() or (0,))[0]}

    def give(self, player, n, crate='standard'):
        if crate != 'standard': self.db.execute('insert into crates(player,crate,have) values(?,?,?) on conflict(player,crate) do update set have=have+excluded.have', (player, crate, n)); return
        self.db.execute('insert into packs(player,have) values(?,?) on conflict(player) do update set have=have+excluded.have', (player, n))

    def work(self, player, did):
        """Adds what a match did for the tasks of today: [(which, name, XP, brass) of those now done]. Each one pays brass, once. Every seventh day with all three makes the next pack a good one"""
        day, before = self.today(), self.day(player)
        for i, t in enumerate(before['tasks']):
            more = quests.gained(t['kind'], did)
            if more > 0: self.db.execute('insert or replace into tasks values(?,?,?,?)', (player, day, quests.key(i, t['kind']), quests.after(t['kind'], t['done'], more)))
        ready, now = lambda t: t['done'] + 1e-6 >= t['need'], self.day(player)
        new = [(i, b['name'], b['xp'], b['coins']) for i, (a, b) in enumerate(zip(before['tasks'], now['tasks'])) if ready(b) and not ready(a)]
        for i, name, _, coins in new: self.db.execute('insert or ignore into coins values(?,?,?,?,?)', (player, f'task/{day}/{i}', name, coins, time.time()))   # the key holds the day and the task: no task pays twice
        if not new or not all(map(ready, now['tasks'])): return new
        self.give(player, 0)
        self.db.execute('update packs set days=days+1 where player=?', (player,))
        self.db.execute('update packs set dry=max(dry,?) where player=? and days%?=0', (self.rules['sure_after'] - 1, player, self.rules['days_for_sure']))
        return new

    def purse(self, player):
        """(the brass a player has, how often they bought packs). There is no number to change: it is the sum of everything that ever came and went"""
        return self.db.execute("select coalesce(sum(amount),0), count(case when why like 'crate/%' then 1 end) from coins where player=?", (player,)).fetchone()

    def unseen(self, player, crate):
        """How many camos such a pack can still bring, besides those in the packs that wait to be opened"""
        odds = self.rules['crates'][crate]['odds']
        got = set(self.db.execute('select gun,camo from won where player=?', (player,)))
        all_ = {(gun, c['id']) for gun, table in self.unlocks.items() if gun not in EXTRAS for c in table.get('camos', []) if c['by'] == 'pack' and odds[c['rarity']] > 0}   # whoever has every camo is not sold a sure knife or pair of gloves
        return max(0, len(all_ - got) - sum(self.waiting(player).values()))

    def camos(self):
        return {(gun, c['id']): c for gun, table in self.unlocks.items() for c in table.get('camos', []) if c['by'] == 'pack'}

    def chances(self, player, crate, gun=None, sure=False, mine=None, extras=0, without=()):
        """(what such a pack holds for this player: per cent of each rarity, and of a knife and of gloves if the game knows them (extras: how many of the two); what is left of each). Always the same, also for a rarity they have all of: that one pays brass back. A sure epic takes the place of the common and rare ones and makes no legendary likelier"""
        odds, left = self.rules['crates'][crate]['odds'], [[] for _ in range(4 + len(EXTRAS))]
        if mine is None: mine = set(self.db.execute('select gun,camo from won where player=?', (player,)))
        for key, c in self.camos().items():
            if key[0] in EXTRAS: left[4 + EXTRAS.index(key[0])] += [key] if key not in mine else []
            elif key[0] in without: pass   # a gun their game does not have
            elif key not in mine and gun in (None, key[0]) and odds[c['rarity']] > 0: left[c['rarity']].append(key)
        out = list(odds) if any(left[:4]) else [0] * 4
        if sure: out = [0, 0, sum(out[:3]), out[3]]
        some, most = sum(out), out.index(max(out))
        for i, extra in enumerate(EXTRAS[:extras]):   # to the hundredth, and the common ones make room for it
            out.append(self.rules['crates'][crate].get(extra, 0) if some and left[4 + i] else 0)
            out[most] = round(out[most] - out[-1], 2)
        return out, left   # what is shown is what is drawn

    def dry(self, player, crate):
        """Packs of this kind since the last epic or better"""
        row = self.db.execute('select dry from packs where player=?', (player,)) if crate == 'standard' else self.db.execute('select dry from crates where player=? and crate=?', (player, crate))
        return (row.fetchone() or (0,))[0]

    def buy(self, player, body):
        """Brass for packs, up to ten of a kind in one go: all of them or none. What it costs and whether there is enough is looked up here; the game only says which one, how many, the price it showed, and how often it bought so far: asked twice, it is paid once"""
        have, bought = self.purse(player)
        crate, known = self.rules['crates'].get(body.get('crate')) if isinstance(body.get('crate'), str) else None, body.get('bought')
        if not crate: raise Refused(404, 'no such pack')
        many = body.get('many', 1)
        if type(known) is not int or type(many) is not int or not 1 <= many <= 10: raise Refused(400, 'bad number')
        if not (bought and known == bought - 1):   # else the answer never arrived
            if known != bought or body.get('price') != crate['price']: raise Refused(409, 'look again')
            if have < crate['price'] * many: raise Refused(409, 'not enough')
            if self.unseen(player, body['crate']) < many: raise Refused(409, 'you have it all')   # nothing left for it to hold
            self.db.execute('begin')
            try:
                self.db.execute('insert into coins values(?,?,?,?,?)', (player, f'crate/{bought + 1}', body['crate'], -crate['price'] * many, time.time()))
                self.give(player, many, body['crate'])
                self.db.execute('commit')
            except BaseException: self.db.execute('rollback'); raise
        return self.show(player)

    def packs(self, player):
        opened, days = self.db.execute('select opened,days from packs where player=?', (player,)).fetchone() or (0, 0)
        (coins, bought), waiting = self.purse(player), self.waiting(player)
        crates, mine, left = [], set(self.db.execute('select gun,camo from won where player=?', (player,))), collections.defaultdict(collections.Counter)
        for key, c in self.camos().items(): left[key[0]][c['rarity']] += key not in mine
        for extra in EXTRAS: left.pop(extra, None)
        full = lambda odds, left: [r for r in range(4) if odds[r] and not left[r]]
        for i, c in self.rules['crates'].items():
            sure = self.dry(player, i) >= self.rules['sure_after'] - 1
            crates.append({'id': i, **c, 'odds': self.chances(player, i, None, sure, mine)[0], 'have': waiting[i], 'unseen': self.unseen(player, i), 'until': max(1, self.rules['sure_after'] - self.dry(player, i))})
            for extra in EXTRAS: crates[-1].pop(extra, None)
            crates[-1]['back'] = round(c['price'] * self.rules['brass_back']); crates[-1]['full'] = full(c['odds'], sum(left.values(), collections.Counter()))   # rarities they have all of
            if c.get('pick'): crates[-1]['guns_full'] = {g: full(c['odds'], left[g]) for g in self.unlocks if g not in EXTRAS}
            crates[-1]['odds5'], crates[-1]['odds6'] = (self.chances(player, i, None, sure, mine, n)[0] for n in (1, 2))   # for a game that knows knives, and one that knows gloves too. The others are shown, and get, what is in 'odds'
            for name, known in (('guns', 0), ('guns5', 1), ('guns6', 2)):
                if c.get('pick'): crates[-1][name] = {g: odds for g in self.unlocks if g not in EXTRAS and sum(odds := self.chances(player, i, g, sure, mine, known)[0])}   # a gun that is not there has them all
        return {'coins': coins, 'bought': bought, 'crates': crates, 'shop': self.offers(player), 'have': sum(waiting.values()), 'opened': opened, 'day': self.day(player), 'days': days, 'days_for_sure': self.rules['days_for_sure'],
                'day_left': int(86400 - time.time() % 86400)}

    def open_pack(self, player, body):
        """What is inside is decided here, now, and written down before the answer leaves. The game says how many it has opened so far: asked twice, it gets the same one"""
        known, crate = body.get('opened'), body.get('crate', 'standard')
        if not isinstance(crate, str) or crate not in self.rules['crates']: raise Refused(404, 'no such pack')
        have, dry, looks = self.waiting(player)[crate], self.dry(player, crate), self.camos()
        opened = (self.db.execute('select opened from packs where player=?', (player,)).fetchone() or (0,))[0]
        if opened and known == opened - 1:   # the answer never arrived
            won = self.db.execute('select gun,camo,rarity from won where player=? and n=?', (player, opened)).fetchone()
            if won: (gun, camo, rarity), brass = won, 0
            else:
                what, brass = self.db.execute('select what,amount from coins where player=? and why=?', (player, f'pack/{opened}')).fetchone()
                gun, camo, rarity = 'brass', '', int(what.split('/')[1])
        else:
            if known != opened: raise Refused(409, 'look again')
            if self.purse(player)[0] < 0: raise Refused(409, 'in debt')
            if have < 1: raise Refused(409, 'no pack')
            for_gun = body.get('gun') if self.rules['crates'][crate].get('pick') else None
            if self.rules['crates'][crate].get('pick') and (not isinstance(for_gun, str) or for_gun not in self.unlocks or for_gun in EXTRAS): raise Refused(400, 'for which gun')
            odds, left = self.chances(player, crate, for_gun, dry >= self.rules['sure_after'] - 1, None, 0 if body.get('knives') is not True else 2 if body.get('gloves') is True else 1, () if body.get('new_guns') is True else ('deagle', 'marksman'))   # an older game could not show one
            if not sum(odds): raise Refused(409, 'you have it all')
            rarity = LUCK.choices(range(len(odds)), odds)[0]
            often = {g for g, in self.db.execute('select gun from guns where player=? and kills>0 order by kills desc limit 3', (player,))}   # the three guns they play most come up more
            gun, camo = LUCK.choices(left[rarity], [3 if g in often else 1 for g, _ in left[rarity]])[0] if left[rarity] else ('brass', '')
            brass = 0 if left[rarity] else round(self.rules['crates'][crate]['price'] * self.rules['brass_back'])
            self.db.execute('begin')
            try:
                if left[rarity]: self.db.execute('insert into won values(?,?,?,?,?,?)', (player, gun, camo, rarity, opened + 1, time.time()))
                else: self.db.execute('insert into coins values(?,?,?,?,?)', (player, f'pack/{opened + 1}', f'{crate}/{rarity}', brass, time.time()))
                self.give(player, 0)   # so that there is a line to count in
                self.give(player, -1, crate)
                self.db.execute('update packs set opened=opened+1 where player=?', (player,))
                now = 0 if rarity >= 2 else dry + 1
                if crate == 'standard': self.db.execute('update packs set dry=? where player=?', (now, player))
                else: self.db.execute('update crates set dry=? where player=? and crate=?', (now, player, crate))
                self.db.execute('commit')
            except BaseException: self.db.execute('rollback'); raise
        if gun == 'brass' and body.get('back') is not True: raise Refused(409, 'brass back')   # written down and paid, but an older game cannot show it
        return {'won': {**({'brass': brass} if gun == 'brass' else {}), 'gun': gun, 'id': camo, 'name': looks[gun, camo]['name'] if (gun, camo) in looks else camo, 'rarity': rarity}, **self.show(player)}

    def show(self, player):
        row = self.db.execute('select xp,matches,wins,kills,heads,assists,deaths from players where id=?', (player,)).fetchone() or (0,) * 7
        n, into, need = self.level(row[0])
        guns = {}
        for gun, has in self.has(player).items():
            level = self.level(has[0], 'gun_')
            guns[gun] = {'xp': has[0], 'level': level[0], 'into': level[1], 'need': level[2], 'kills': has[1], 'heads': has[2], 'damage': has[3], 'won': has[4], 'open': sorted(i for _, i, _ in self.opened(gun, has))}
        return {'xp': row[0], 'level': n, 'into': into, 'need': need, 'stats': dict(zip(('matches', 'wins', 'kills', 'heads', 'assists', 'deaths'), row[1:])), 'guns': guns, 'packs': self.packs(player), 'left': self.left(player, False), 'left_bots': self.left(player, True)}

    # ------------------------------------------------------------ who is it
    def ask_steam(self, ticket):
        if self.dev and re.fullmatch(r'dev:[0-9]{1,20}', ticket): return ticket[4:]
        if not self.steam_key: raise Refused(503, 'no steam key')
        if not re.fullmatch(r'[0-9A-Fa-f]{40,5000}', ticket): raise Refused(400, 'bad ticket')
        asked = urllib.parse.urlencode({'key': self.steam_key, 'appid': APP, 'ticket': ticket, 'identity': IDENTITY})
        try:
            with urllib.request.urlopen('https://partner.steam-api.com/ISteamUserAuth/AuthenticateUserTicket/v1/?' + asked, timeout=10) as answer:
                said = json.load(answer)['response']
        except Exception as e:
            print('steam did not answer:', type(e).__name__, flush=True)   # never the address: the key is in it
            raise Refused(503, 'steam does not answer') from None
        said = said.get('params') or {}
        if said.get('result') != 'OK' or said.get('publisherbanned'): raise Refused(403, 'steam says no')
        return str(said['steamid'])

    def login(self, ticket):
        if not self.asking.acquire(blocking=False): raise Refused(503, 'busy')
        try: player = self.ask_steam(ticket)   # outside the lock: it can take a while
        finally: self.asking.release()
        now, token = time.time(), secrets.token_urlsafe(32)
        with self.lock:
            self.db.execute('insert into players(id,since,seen) values(?,?,?) on conflict(id) do update set seen=excluded.seen', (player, now, now))
            self.db.execute('insert or ignore into packs(player,have) values(?,?)', (player, self.rules['first_packs']))
            self.db.execute('delete from sessions where until<?', (now,))
            self.db.execute('insert into sessions values(?,?,?)', (token, player, now + 24 * 3600))
            r = self.rules   # so the game can show what a kill opens at once. What counts is decided here, at the end of the match
            return {'token': token, **self.show(player), 'unlocks': self.unlocks, 'rules': {k: r[k] for k in ('kill', 'headshot', 'bots_share', 'first_gun_level', 'gun_level_step', 'top_gun_level')}}

    def who(self, token):
        row = self.db.execute('select player from sessions where token=? and until>?', (token or '', time.time())).fetchone()
        if not row: raise Refused(401, 'log in first')
        return row[0]

    # ------------------------------------------------------------ a match
    def start(self, player, body):
        mode, place = str(body.get('mode', '')), str(body.get('map', ''))
        if mode not in MODES or not re.fullmatch(r'\w{1,40}', place): raise Refused(400, 'unknown match')
        now, match = time.time(), secrets.token_hex(12)
        if self.db.execute('select count(*) from matches where host=? and started>?', (player, now - 86400)).fetchone()[0] >= self.rules['matches_a_day']: raise Refused(429, 'enough for today')
        self.elsewhere(player, match)
        self.db.execute('insert into matches(id,host,mode,map,started) values(?,?,?,?,?)', (match, player, mode, place, now))
        self.name(match, player, body)
        self.db.execute('insert into joined values(?,?,?,?)', (match, player, now, now))
        return {'match': match}

    def find(self, match):
        row = self.db.execute('select started,first_report,settled,mode from matches where id=?', (str(match),)).fetchone()
        if not row: raise Refused(404, 'no such match')
        return row

    def elsewhere(self, player, match):
        """One player is in one match: they have left all others"""
        self.db.execute('update joined set seen=0 where player=? and match!=? and match in (select id from matches where settled is null)', (player, match))

    def name(self, match, player, body, who='who'):
        """The host says who is in its game, again and again. Accounts that only know the number of the match do not count then"""
        row, more = self.db.execute('select people from matches where id=? and host=?', (match, player)).fetchone(), body.get(who)
        if not row or not isinstance(more, list): return
        people = set(json.loads(row[0] or '[]')) | {player} | {p for p in more[:40] if isinstance(p, str) and re.fullmatch(r'[0-9]{1,20}', p)}
        if len(people) <= 200: self.db.execute('update matches set people=? where id=?', (json.dumps(sorted(people)), match))

    def inside(self, match):
        """Who is or was in this match: those who said so, if the host has seen them too. A host of an older version does not say it"""
        joined, row = {p for p, in self.db.execute('select player from joined where match=?', (match,))}, self.db.execute('select people from matches where id=?', (match,)).fetchone()
        return joined & set(json.loads(row[0])) if row and row[0] else joined

    def join(self, player, body):
        """Also said again every minute by those who are in: they are still there"""
        settled, now = self.find(body.get('match'))[2], time.time()
        at, waiting = self.there(body['match'])
        if settled or at and len(at) > len(waiting): raise Refused(409, 'over')
        self.name(body['match'], player, body)
        if self.db.execute('update joined set seen=? where match=? and player=?', (now, body['match'], player)).rowcount: return {}
        named = self.db.execute('select people from matches where id=?', (body['match'],)).fetchone()[0]
        if player not in json.loads(named or '[]') and self.db.execute('select count(*) from joined where match=?', (body['match'],)).fetchone()[0] >= (100 if named else 40): raise Refused(409, 'full')
        self.elsewhere(player, body['match'])
        self.db.execute('insert into joined values(?,?,?,?)', (body['match'], player, now, now))
        return {}

    def guns(self, player, body):
        """What the players of this match have done with each gun. The host asks before it lets their attachments in, and every other game before it shows somebody's camo.
        With an id only that one and only for the host, as versions before 0.11 ask"""
        match, other = str(body.get('match')), str(body.get('id'))
        self.find(match)
        if 'id' not in body:
            people = self.inside(match)
            if player not in people: raise Refused(403, 'not in this match')
            return {'players': {p: {g: {'xp': x, 'kills': k, 'heads': h, 'damage': d, 'won': w} for g, (x, k, h, d, w) in self.has(p).items()} for p in people}}
        if not self.db.execute('select 1 from matches where id=? and host=?', (match, player)).fetchone(): raise Refused(403, 'not your match')
        if not self.db.execute('select 1 from joined where match=? and player=?', (match, other)).fetchone(): raise Refused(404, 'not in it yet')
        return {'guns': {g: {'xp': x, 'kills': k, 'heads': h, 'damage': d, 'won': w} for g, (x, k, h, d, w) in self.has(other).items()}}

    def there(self, match):
        """(when the reports came, who is still in the match and has not reported)"""
        at = [a for a, in self.db.execute('select at from reports where match=? order by at', (match,))]
        return at, self.inside(match) & {p for p, in self.db.execute('select player from joined where match=? and seen>? and player not in (select player from reports where match=?)', (match, time.time() - self.rules['gone'], match))}

    @staticmethod
    def clean(body):
        """The report with nothing in it but the numbers we know"""
        def number(value, top):
            if isinstance(value, bool) or not isinstance(value, int) or not 0 <= value <= top: raise Refused(400, 'bad number')
            return value
        def hurt(by):
            if not isinstance(by, dict) or set(by) - set(GUNS) or any(not isinstance(n, list) or len(n) != 5 for n in by.values()): raise Refused(400, 'bad damage')
            return by.items()
        people = body.get('people')
        if not isinstance(people, list) or not 1 <= len(people) <= 40: raise Refused(400, 'bad report')
        out = {}
        for each in people:
            if not isinstance(each, dict) or not re.fullmatch(r'[0-9]{1,20}', str(each.get('id', ''))): raise Refused(400, 'bad player')
            how = each.get('how', {})   # for the tasks of the day
            if not isinstance(how, dict) or set(how) - set(quests.HOW): raise Refused(400, 'bad how')
            out[str(each['id'])] = one = [number(each.get('kills'), 500), number(each.get('assists'), 500), number(each.get('deaths'), 500), number(each.get('won'), 2), None, {}, {k: number(n, 500) for k, n in how.items()}]
            for gun, by in hurt(each.get('damage', {})): one[5][gun] = [number(n, 200000) for n in by]
            guns = each.get('guns')   # left out by those who did not see the whole match
            if guns is None: continue
            if not isinstance(guns, dict) or set(guns) - set(GUNS): raise Refused(400, 'bad guns')
            one[4] = {}
            for gun, pair in guns.items():
                # Kills and headshots, each by who it was: a player, then the bots from recruit to elite
                if not isinstance(pair, list) or len(pair) != 2 or any(not isinstance(n, list) or len(n) != 5 for n in pair): raise Refused(400, 'bad guns')
                one[4][gun] = [[number(n, 500) for n in by] for by in pair]
                if any(h > k for k, h in zip(*pair)): raise Refused(400, 'bad guns')
            if sum(sum(k) for k, _ in one[4].values()) != one[0]: raise Refused(400, 'bad guns')
        bots = body.get('bots')   # how many of each kind
        if not isinstance(bots, list) or len(bots) != 4: raise Refused(400, 'bad bots')
        return {'people': out, 'bots': [number(n, 40) for n in bots]}

    def report(self, player, body):
        match = str(body.get('match'))
        _, first, settled, _ = self.find(match)
        if settled: raise Refused(409, 'over')
        if not self.db.execute('select 1 from joined where match=? and player=?', (match, player)).fetchone(): raise Refused(403, 'not in this match')
        said = self.clean(body)
        if self.db.execute('select people from matches where id=?', (match,)).fetchone()[0]: self.name(match, player, {'who': list(said['people'])})   # the last ones who came
        joined = self.inside(match)
        if player not in joined: raise Refused(403, 'not in this match')
        said['people'] = {p: n for p, n in said['people'].items() if p in joined}   # nobody we do not know
        self.db.execute('insert or ignore into reports values(?,?,?,?)', (match, player, json.dumps(said, sort_keys=True), time.time()))   # the first word counts
        if not first: self.db.execute('update matches set first_report=? where id=?', (time.time(), match))
        self.ready(match)
        return {}

    def ready(self, match):
        """Settles it when everybody who is still there has spoken, or a while after most of them have"""
        at, waiting = self.there(match)
        if not at: return
        people, reports = self.seen(match)
        if len(at) > len(waiting): due = at[(len(at) + len(waiting)) // 2] + self.rules['wait'] * (.3 if people <= set(reports) else 1)
        else: due = at[0] + 3600   # somebody spoke too early, or somebody stays silent on purpose
        everybody = self.inside(match) <= set(reports)
        if everybody or time.time() >= due: self.settle(match)

    def seen(self, match):
        """(the people most reports speak of, the reports)"""
        reports = {p: json.loads(b) for p, b in self.db.execute('select player,body from reports where match=?', (match,))}
        joined = self.inside(match)
        reports = {p: r for p, r in reports.items() if p in joined}
        return {p for p in joined if sum(p in r['people'] for r in reports.values()) * 2 > len(reports)}, reports

    def settle(self, match):
        _, first, settled, mode = self.find(match)
        if settled: return
        at = self.there(match)[0]
        if at: first = at[len(at) // 2]   # the end of the match is when most said so
        now, rules = time.time(), self.rules
        people, reports = self.seen(match)
        enough = len(set(reports) & people) * 2 > len(people)
        kinds = [sorted(n)[len(n) // 2] for n in zip(*(r['bots'] for r in reports.values()))] or [0] * 4
        bots, worth = sum(kinds), rules['bots_share']
        bot = sum(n * w for n, w in zip(kinds, worth)) / bots if bots else worth[0]
        others = max(len(people) - 1 + bots, 1)
        share = bot + (1 - bot) * (len(people) - 1) / others   # for what is not a kill: assists, winning, time
        # Most others left before the end: nobody can confirm it, so it is worth what a match alone with bots is. Nothing to gain by faking it
        alone = len(people) == 1 or not enough
        if alone: share = bot
        worth = [bot if alone else 1., *worth]
        valued = lambda by: sum(n * w for n, w in zip(by, worth))
        few = alone or len(people) < 3   # two friends could invent it all: the smaller limits
        most = lambda what: rules[f'most_{what}per_minute_bots' if few else f'most_{what}per_minute']
        self.db.execute('begin')
        try:
            for player in people:
                told = [r['people'][player] for r in reports.values() if player in r['people']]
                said = collections.Counter(tuple(n[:4]) for n in told)
                numbers, votes = said.most_common(1)[0]
                armed = collections.Counter(json.dumps(n[4], sort_keys=True) for n in told if n[4] is not None and sum(sum(k) for k, _ in n[4].values()) == numbers[0])
                guns = json.loads(armed.most_common(1)[0][0]) if armed and (len(armed) == 1 or armed.most_common(1)[0][1] * 2 > sum(armed.values())) else {}
                if not few and sum(armed.values()) < 2: guns = {}   # nobody else saw it
                hurt = {}   # the damage comes a moment late to some, so it is not compared: the lower one of the two in the middle counts
                for gun in {g for n in told for g in n[5]}:
                    said_so = sorted((n[5].get(gun, [0] * 5) for n in told), key=sum)
                    if few or len(said_so) > 1: hurt[gun] = said_so[(len(said_so) - 1) // 2]
                how = {k: sorted(n[6].get(k, 0) for n in told)[(len(told) - 1) // 2] for k in quests.HOW}   # as with the damage
                came, counted = self.db.execute('select j.at, p.counted from joined j join players p on p.id=j.player where j.match=? and j.player=?', (match, player)).fetchone()
                there = max(0., first - max(came, counted))   # the same minute never counts for two matches
                xp, why, part, news = 0, 'ok', 0., []
                if not enough and player not in reports: why = 'left'
                elif len(said) > 1 and (rules['agree'] == 'all' or votes * 2 <= sum(said.values())): why = 'no match'
                elif len(armed) > 1 and (rules['agree'] == 'all' or not guns): why = 'no match'
                elif there < rules['shortest_match']: why = 'too short'
                else:
                    kills, assists, deaths, won = numbers
                    assists = 0 if mode == 'ffa' else min(assists, int(there / 60 * rules['most_assists_per_minute']))   # no teams, no assists
                    heads = sum(sum(h) for _, h in guns.values())
                    shot = sum(valued(k) * rules['kill'] + valued(h) * rules['headshot'] for k, h in guns.values()) if guns else kills * rules['kill'] * share
                    whole = shot + (assists * rules['assist'] + there / 60 * rules['minute'] + (0, rules['draw'], rules['win'])[won] * min(1., there / 120)) * share
                    xp = min(whole, there / 60 * most(''))
                    part = xp / whole if whole > 0 else 0.   # what the pace of the match left of it; the guns get no more
                    left = self.left(player, few)
                    if xp > left: why = 'day is full'
                    elif not enough: why = 'unconfirmed'
                    xp = int(max(0, min(xp, left)))
                    count = lambda n: int(n * part + 1e-6)
                    self.db.execute('update players set matches=matches+1, wins=wins+?, kills=kills+?, heads=heads+?, assists=assists+?, deaths=deaths+?, counted=max(counted,?) where id=?',
                                    (int(won == 2), count(kills), count(heads), count(assists), deaths, first, player))
                    paid = []   # brass for levels: (why, what it is called, how much). The reason is the key, so no level pays twice
                    done = sum(sum(d) for d in hurt.values())
                    fair = min(1., there / 60 * most('damage_') / done) if done else 0.
                    for gun in sorted(set(guns) | set(hurt)):
                        k, h = (valued(n) for n in guns.get(gun, ([0], [0])))
                        old = self.db.execute('select xp,kills,heads,damage from guns where player=? and gun=?', (player, gun)).fetchone() or (0, 0, 0, 0)
                        new = (old[0] + int((k * rules['kill'] + h * rules['headshot']) * part + 1e-6), *(round(was + now * part, 2) for was, now in zip(old[1:], (k, h, valued(hurt.get(gun, [0])) * fair))))
                        self.db.execute('insert into guns(player,gun,xp,kills,heads,damage) values(?,?,?,?,?,?) on conflict(player,gun) do update set xp=excluded.xp, kills=excluded.kills, heads=excluded.heads, damage=excluded.damage', (player, gun, *new))
                        if gun in GUNS[-2:]: continue
                        a, b = self.level(old[0], 'gun_')[0], self.level(new[0], 'gun_')[0]
                        every = rules['gun_level_coins_every']
                        paid += [(f'gun/{gun}/{n}', f'{WORDS.get(gun, gun)} level {n}', rules['gun_level_coins']) for n in range(a + 1, b + 1) if n % every == 0]
                        opened = sorted(self.opened(gun, new) - self.opened(gun, old))
                        if new[0] > old[0] or opened: news.append({'gun': gun, 'xp': new[0] - old[0], 'from': a, 'level': b, 'opened': [{'kind': x, 'id': i, 'name': n} for x, i, n in opened]})
                    if part > 0:   # the tasks of the day: every kill is a whole one here, whoever it was
                        real = min(1., there / 60 * most('kills_') / kills) if kills else 0.   # nobody is that fast: a game that lies does not finish the day in one match
                        did = {**{k: int(min(n, kills) * real) if k not in ('plants', 'defuses') else min(n, 30) for k, n in how.items()}, 'mode': mode, 'xp': xp, 'assists': assists, 'wins': int(won == 2), 'matches': 1, 'minutes': there / 60,
                               'ahead': int(kills > deaths), 'guns': sum(sum(k) > 0 for g, (k, _) in guns.items() if g != 'other'), 'kills': int(kills * real), 'heads': int(heads * real), 'damage': done * fair}
                        for gun in set(guns) | set(hurt): did.update({f'{gun}.kills': int(sum(guns.get(gun, [[]])[0]) * real), f'{gun}.heads': int(sum(guns.get(gun, [[], []])[1]) * real), f'{gun}.damage': sum(hurt.get(gun, [])) * fair})
                        new = self.work(player, did)
                        self.db.executemany('insert or replace into finished(match,player,at,name,xp,coins) values(?,?,?,?,?,?)', [(match, player, *n) for n in new])
                        xp += sum(n[2] for n in new)
                    was = self.db.execute('select xp from players where id=?', (player,)).fetchone()[0]
                    a, b = self.level(was)[0], self.level(was + xp)[0]
                    packs = b // rules['pack_every_levels'] - a // rules['pack_every_levels']
                    if packs > 0: self.give(player, packs)
                    paid += [(f'level/{n}', f'Level {n}', rules['level_coins']) for n in range(a + 1, b + 1)]
                    for i, (key, name, coins) in enumerate(reversed(paid)):
                        if coins and self.db.execute('insert or ignore into coins values(?,?,?,?,?)', (player, key, name, coins, now)).rowcount:
                            self.db.execute('insert or replace into finished(match,player,at,name,xp,coins) values(?,?,?,?,0,?)', (match, player, 10 + i, name, coins))   # the end screen lists it below the tasks
                self.db.execute('insert or ignore into earned values(?,?,?,?,?,?,?)', (match, player, xp, int(few), why, json.dumps(news), now))
                self.db.execute('update players set xp=xp+?, seen=? where id=?', (xp, now, player))
            self.db.execute('update matches set settled=?, first_report=? where id=?', (now, first, match))
            self.db.execute('delete from reports where match=?', (match,))   # they are big, and nobody asks for them again
            self.db.execute('commit')
        except BaseException:
            self.db.execute('rollback'); raise
        print('match', match[:6], mode, 'people', len(people), 'bots', bots, 'reports', len(reports), [w for _, w in self.db.execute('select player,why from earned where match=?', (match,))], flush=True)

    def result(self, player, match):
        if not self.find(match)[2]: return {'ready': False}
        row = self.db.execute('select xp,why,news from earned where match=? and player=?', (match, player)).fetchone()
        return {'ready': True, 'earned': row[0] if row else 0, 'why': row[1] if row else 'not in it', 'news': json.loads(row[2]) if row else [],
                'finished': [{'name': n, 'xp': x, 'coins': c} for n, x, c in self.db.execute('select name,xp,coins from finished where match=? and player=? order by at', (match, player))], **self.show(player)}

    # ------------------------------------------------------------ housekeeping
    def backup(self):
        """A whole copy while everything goes on. The last two days by the hour, then one a day for two months"""
        with self.backing:   # one at a time
            folder = os.path.join(self.folder, 'backups')
            name = os.path.join(folder, time.strftime('levels-%Y%m%d-%H.db.gz', time.gmtime()))
            plain = name[:-3] + '.part'
            for left in os.listdir(folder):
                if left.endswith('.part'): os.remove(os.path.join(folder, left))   # from one that did not finish
            if shutil.disk_usage(folder).free < 2 << 30: raise Refused(507, 'no room for a backup')
            with self.lock:
                copy = sqlite3.connect(plain)
                try: self.db.backup(copy); copy.execute('pragma secure_delete=on'); copy.execute('delete from sessions'); copy.commit(); copy.execute('pragma journal_mode=delete')
                finally: copy.close()
            with open(plain, 'rb') as a, gzip.open(name + '.part', 'wb') as b: shutil.copyfileobj(a, b)
            os.replace(name + '.part', name); os.remove(plain)
            days = set()
            for i, each in enumerate(sorted((f for f in os.listdir(folder) if re.fullmatch(r'levels-\d{8}-\d\d\.db\.gz', f)), reverse=True)):
                day = each[7:15]
                if i >= 48 and (day in days or len(days) >= 60): os.remove(os.path.join(folder, each))
                days.add(day)
            return name

    def tidy(self):
        """The XP itself stays. What people said goes after two days, matches nobody reported after one, the rest after two months"""
        with self.lock:
            now = time.time()
            self.db.execute('delete from reports where match in (select id from matches where started<?)', (now - 2 * 86400,))
            self.db.execute('delete from matches where started<? or (started<? and first_report is null)', (now - 60 * 86400, now - 86400))
            self.db.execute('delete from joined where match not in (select id from matches)')
            self.db.execute('delete from earned where at<?', (now - 60 * 86400,))
            self.db.execute('delete from tasks where day<?', (self.today() - 7,))
            self.db.execute('begin')   # brass from tasks long ago becomes one line per player. What they have stays the same
            try:
                old = now - 60 * 86400
                self.db.execute("insert into coins select player,'before','',sum(amount),max(at) from coins where why like 'task/%' and at<? group by player on conflict(player,why) do update set amount=amount+excluded.amount, at=excluded.at", (old,))
                self.db.execute("delete from coins where why like 'task/%' and at<?", (old,))
                self.db.execute('commit')
            except BaseException: self.db.execute('rollback'); raise
            self.db.execute('delete from plan where day<?', (self.today() - 90,))
            self.db.execute('delete from finished where match not in (select id from matches)')

    def look_round(self):
        last = 0
        while True:
            time.sleep(1)
            try:
                with self.lock:
                    for match, in self.db.execute('select id from matches where settled is null and first_report is not null').fetchall():
                        if self.broken.get(match, 0) > time.time(): continue
                        try: self.ready(match)
                        except Exception as e: self.broken[match] = time.time() + 3600; print('match', match[:6], repr(e), flush=True)   # the others go on
            except Exception as e: print('look round:', repr(e), flush=True)
            if int(time.time() // 3600) == last: continue
            last = int(time.time() // 3600)
            for job in self.tidy, self.backup:
                try: job()
                except Exception as e: print(job.__name__, repr(e), flush=True)


class Door(BaseHTTPRequestHandler):
    levels, backup_key = None, ''
    server_version, sys_version, protocol_version, timeout = 'levels', '', 'HTTP/1.0', 15
    calls, calls_lock = {}, threading.Lock()   # who called how often, by minute and by day

    def log_message(self, *_): pass

    def answer(self, code, body):
        data = json.dumps(body).encode()
        self.send_response(code); self.send_header('Content-Type', 'application/json'); self.send_header('Content-Length', str(len(data)))
        if code >= 400: self.send_header('Connection', 'close'); self.close_connection = True
        self.end_headers(); self.wfile.write(data)

    def calm(self, most, seconds=60):
        """At most so many calls a minute (or a day) from one address"""
        who, now = self.headers.get('X-Real-IP') or self.client_address[0], int(time.time() // seconds)
        with Door.calls_lock:
            if Door.calls.get(seconds, {}).get('now') != now: Door.calls[seconds] = {'now': now}
            calls = Door.calls[seconds]
            calls[who, most] = calls.get((who, most), 0) + 1
            if calls[who, most] > most: raise Refused(429, 'slow down')

    def handle_one(self, work):
        try: self.answer(200, work())
        except Refused as e: self.answer(e.code, {'error': str(e)})
        except (BrokenPipeError, ConnectionError, TimeoutError): self.close_connection = True
        except UnicodeError: self.answer(400, {'error': 'bad text'})
        except Exception as e:
            print('error', self.path.split('?')[0], repr(e), flush=True); self.answer(500, {'error': 'sorry'})

    def token(self): return (self.headers.get('Authorization') or '').removeprefix('Bearer ')

    def do_POST(self):
        def work():
            self.calm(120)
            size = int(self.headers.get('Content-Length') or 0)
            if not 0 < size <= 16384: raise Refused(413, 'too much')
            try: body = json.loads(self.rfile.read(size))
            except (ValueError, RecursionError): raise Refused(400, 'not json') from None
            if not isinstance(body, dict): raise Refused(400, 'not json')
            if self.path == '/v1/login':
                self.calm(20); self.calm(500, 86400)   # Steam answers only so many a day
                return self.levels.login(str(body.get('ticket', '')))
            if self.path in ('/v1/order', '/v1/paid'):   # they wait for Steam: not while everybody else has to wait too
                with self.levels.lock: player = self.levels.who(self.token())
                return (self.levels.order if self.path == '/v1/order' else self.levels.paid)(player, body)
            job = {'/v1/start': self.levels.start, '/v1/join': self.levels.join, '/v1/report': self.levels.report, '/v1/guns': self.levels.guns, '/v1/open': self.levels.open_pack, '/v1/buy': self.levels.buy}.get(self.path)
            if not job: raise Refused(404, 'nothing here')
            with self.levels.lock: return job(self.levels.who(self.token()), body)
        self.handle_one(work)

    def do_GET(self):
        if self.path == '/v1/backup': return self.send_backup()
        def work():
            self.calm(120)
            if self.path == '/v1/health': return {'ok': True}
            with self.levels.lock:
                player = self.levels.who(self.token())
                if self.path == '/v1/me': return self.levels.show(player)
                if self.path.startswith('/v1/result/'): return self.levels.result(player, self.path[11:])
            raise Refused(404, 'nothing here')
        self.handle_one(work)

    def send_backup(self):
        try:
            self.calm(6)
            if len(self.backup_key) < 32 or not hmac.compare_digest(self.token().encode(), self.backup_key.encode()): raise Refused(403, 'no')
            name = self.levels.backup()
        except Refused as e: return self.answer(e.code, {'error': str(e)})
        with open(name, 'rb') as f:
            self.send_response(200); self.send_header('Content-Type', 'application/gzip'); self.send_header('Content-Length', str(os.path.getsize(name)))
            self.end_headers(); shutil.copyfileobj(f, self.wfile)


class House(ThreadingHTTPServer):
    daemon_threads, request_queue_size = True, 128

    def handle_error(self, request, client_address):   # somebody closed their game: nothing to write home about
        if not isinstance(sys.exc_info()[1], (ConnectionError, TimeoutError)): super().handle_error(request, client_address)


def check(rules):
    """A slip in rules.json is found when the server starts, not when somebody buys something"""
    for name, c in rules['crates'].items():
        odds = c['odds']
        if len(odds) != 4 or min(odds) < 0 or abs(sum(odds) - 100) > 1e-6: sys.exit(f'crate {name}: four chances, together 100')
        if type(c['price']) is not int or c['price'] < 1: sys.exit(f'crate {name}: a price above 0')
    if min(rules['level_coins'], rules['gun_level_coins']) < 0 or rules['gun_level_coins_every'] < 1 or rules['pack_every_levels'] < 1: sys.exit('level_coins')
    if 'standard' not in rules['crates'] or len(rules['task_coins']) != 3 or min(rules['task_coins']) < 0: sys.exit('crates or task_coins')
    if not 0 < rules['brass_back'] < 1: sys.exit('brass_back: a share of the price, more than nothing and less than all of it')
    offers = rules['shop']['offers']
    if any(type(o[k]) is not int or o[k] < 1 for o in offers for k in ('id', 'brass', 'cents')) or len({o['id'] for o in offers}) != len(offers): sys.exit('shop: offers')


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--data', default=os.environ.get('LEVELS_DATA', os.path.join(HERE, 'data'))); a.add_argument('--port', type=int, default=8377)
    a.add_argument('--host', default='127.0.0.1', help='0.0.0.0 inside a container whose port is not published')
    a.add_argument('--rules', default=os.path.join(HERE, 'rules.json')); a.add_argument('--dev', action='store_true', help='tests: lets anybody in as dev:<number>')
    a = a.parse_args()
    if a.dev and os.name != 'nt' and not os.environ.get('LEVELS_TEST'): sys.exit('--dev is for tests on a PC')
    rules = json.load(open(a.rules, encoding='utf-8')) if os.path.exists(a.rules) else {}
    if set(rules) - set(RULES): sys.exit('unknown rules: %s' % (set(rules) - set(RULES)))
    unlocks = os.path.join(HERE, 'unlocks.json')
    unlocks = json.load(open(unlocks, encoding='utf-8')) if os.path.exists(unlocks) else {}
    Door.levels, Door.backup_key = Levels(a.data, os.environ.get('STEAM_KEY', ''), a.dev, rules, unlocks), os.environ.get('BACKUP_KEY', '')
    check(Door.levels.rules)
    threading.Thread(target=Door.levels.look_round, daemon=True).start()
    threading.Thread(target=Door.levels.shop_round, daemon=True).start()
    print('levels on port', a.port, '(TEST: anybody may log in)' if a.dev else '', flush=True)
    House((a.host, a.port), Door).serve_forever()


if __name__ == '__main__': main()
