"""python test_levels.py : the rules, without a network and without a clock to wait for"""
import copy, gzip, json, os, shutil, sqlite3, tempfile, time, unittest
import levels, quests
from levels import Levels, Refused


BOTS = [0.6] * 4   # the older tests count with one share for all bots
MAKE = quests.make
quests.make = lambda *_: {'theme': 'Quiet', 'line': '', 'packs': 1, 'tasks': [{'kind': 'plants', 'name': 'x', 'need': 99 + i, 'xp': 0} for i in range(3)]}   # days that give nothing, unless a test plans one


def line(i, n, of=0):
    """One player's line of a report. of: whom they shot, 0 people, 1 to 4 the bots from recruit to elite"""
    out = dict(zip(('kills', 'assists', 'deaths', 'won', 'guns', 'damage'), n), id=i)
    if isinstance(out.get('guns'), dict): out['guns'] = {g: [[x if k == of else 0 for k in range(5)] for x in pair] if isinstance(pair, list) and all(isinstance(x, int) for x in pair) else pair for g, pair in out['guns'].items()}
    if out.get('guns', 0) is None: del out['guns']
    return out


class Rules(unittest.TestCase):
    def setUp(self):
        self.now = 1_000_000.; self.real = time.time; levels.time.time = lambda: self.now
        self.folder = tempfile.mkdtemp(); self.s = Levels(self.folder, dev=True, rules={'bots_share': BOTS, 'pack_every_levels': 1000, 'level_coins': 0, 'gun_level_coins': 0, 'gun_level_coins_every': 5, 'first_level': 1000, 'level_step': 250}, unlocks=json.load(open(os.path.join(levels.HERE, 'unlocks.json'), encoding='utf-8')))
        self.s.rules['crates'] = copy.deepcopy(self.s.rules['crates'])   # a test may change them

    def tearDown(self):
        levels.time.time = self.real; self.s.db.close(); shutil.rmtree(self.folder)

    def play(self, ids, minutes=10, bots=0, numbers=None, says=None, silent=(), late=None, of=0):
        """says: {who: {about: numbers}} for those who tell something else"""
        for i in ids: self.s.login('dev:%s' % i)
        m = self.s.start(ids[0], {'mode': 'tdm', 'map': 'Teams'})['match']
        for i in ids[1:]:
            if i != late: self.s.join(i, {'match': m})
        self.now += minutes * 30
        if late: self.s.join(late, {'match': m})
        self.now += minutes * 30
        for i in ids: self.s.join(i, {'match': m})   # still there
        true = {i: (numbers or {}).get(i, (10, 2, 5, 2)) for i in ids}
        for who in ids:
            if who in silent: continue
            told = {**true, **(says or {}).get(who, {})}
            self.s.report(who, {'match': m, 'bots': bots if isinstance(bots, list) else [0, bots, 0, 0], 'people': [line(i, n, of) for i, n in told.items() if n]})
        for x, in self.s.db.execute('select id from matches where settled is null').fetchall(): self.s.settle(x)
        return {i: self.s.result(i, m) for i in ids}

    def test_honest(self):
        r = self.play(['1', '2', '3'])
        self.assertEqual([x['earned'] for x in r.values()], [2100] * 3); self.assertEqual(r['1']['level'], 2); self.assertEqual(r['1']['into'], 1100)

    def test_liar_about_himself(self):
        r = self.play(['1', '2', '3'], says={'1': {'1': (90, 0, 0, 2)}})
        self.assertEqual((r['1']['earned'], r['1']['why']), (0, 'no match')); self.assertEqual(r['2']['earned'], 2100)

    def test_liar_about_others(self):
        lie = {'1': {'2': (0, 0, 9, 0)}}
        self.assertEqual(self.play(['1', '2', '3'], says=lie)['2']['why'], 'no match')
        self.s.rules['agree'] = 'most'
        self.assertEqual(self.play(['1', '2', '3'], says=lie)['2']['earned'], 2100)
        self.assertEqual(self.play(['1', '2'], says=lie)['2']['why'], 'no match')

    def test_silence(self):
        self.assertEqual(self.play(['1', '2', '3'], silent=['3'])['3']['earned'], 2100)
        r = self.play(['1', '2', '3'], silent=['2', '3'])   # the others left: worth no more than bots, and only for the one who stayed
        self.assertEqual([(r[i]['earned'], r[i]['why']) for i in '123'], [(1260, 'unconfirmed'), (0, 'left'), (0, 'left')])
        r = self.play(['1', '2', '3', '4'], silent=['3', '4'], says={'2': {'1': (99, 0, 0, 2)}})   # still no lying
        self.assertEqual((r['1']['why'], r['2']['why']), ('no match', 'unconfirmed'))

    def test_somebody_left_at_the_end(self):
        r = self.play(['1', '2', '3', '4'], silent=['4'], says={'1': {'4': None}, '2': {'4': None}})
        self.assertEqual([r[i]['earned'] for i in '123'], [2100] * 3); self.assertEqual(r['4']['earned'], 0)

    def test_host_leaves_others_out(self):
        r = self.play(['1', '2', '3'], says={'1': {'2': None, '3': None}})
        self.assertEqual((r['2']['earned'], r['3']['earned']), (2100, 2100))

    def test_bots(self):
        self.assertEqual(self.play(['1'], bots=11)['1']['earned'], 1260)
        self.assertEqual(self.play(['1', '2'], bots=1)['1']['earned'], 1680)

    def test_limits(self):
        self.assertEqual(self.play(['1'], bots=5, numbers={'1': (500, 0, 0, 2)})['1']['earned'], 4500)
        for _ in range(4): last = self.play(['1'], bots=5, numbers={'1': (500, 0, 0, 2)})
        self.assertEqual((last['1']['earned'], last['1']['xp']), (4500, 22500))
        for _ in range(4): last = self.play(['1'], bots=5, numbers={'1': (500, 0, 0, 2)})
        self.assertEqual((last['1']['earned'], last['1']['why'], last['1']['xp']), (4000, 'day is full', 40000))
        self.assertEqual(self.play(['1', '2'])['1']['why'], 'day is full')   # two could have made it up
        self.s.rules['most_per_day'] = 60000; self.assertEqual(self.play(['1', '2', '3'])['1']['earned'], 2100)   # people still count
        self.now += 86401; self.assertEqual(self.play(['1'], bots=5)['1']['earned'], 1260)
        self.assertEqual(self.play(['1', '2'], minutes=1)['1']['why'], 'too short')

    def test_full_day_takes_only_xp(self):
        self.s.rules['most_per_day_bots'] = 0; before = quests.make; quests.make = lambda *_: {'theme': 'Quiet', 'line': '', 'packs': 1, 'tasks': [{'kind': 'kills', 'name': 'x', 'need': 10, 'xp': 300}] + [{'kind': 'plants', 'name': 'y', 'need': 99 + i, 'xp': 0} for i in range(2)]}
        try: r = self.play(['1', '2'], numbers={'1': (10, 0, 5, 2, {'ak': [10, 3]}, {'ak': [1000, 0, 0, 0, 0]})})['1']
        finally: quests.make = before
        self.assertEqual(r['why'], 'day is full'); self.assertEqual([t['xp'] for t in r['finished']], [300]); self.assertEqual(r['earned'], 300)   # the task, nothing of the match
        self.assertEqual((r['guns']['ak']['kills'], r['guns']['ak']['heads'], r['guns']['ak']['damage']), (10, 3, 1000)); self.assertGreater(r['guns']['ak']['xp'], 0)

    def test_guns(self):
        r = self.play(['1', '2'], numbers={'1': (10, 2, 5, 2, {'ak': [7, 3], 'grenade': [3, 0]})})['1']
        self.assertEqual(r['earned'], 2250); self.assertEqual((r['stats']['heads'], r['stats']['kills'], r['stats']['assists'], r['stats']['wins']), (3, 10, 2, 1))
        ak = r['guns']['ak']; self.assertEqual((ak['level'], ak['into'], ak['need'], ak['kills'], ak['heads']), (2, 350, 600, 7, 3))
        self.assertEqual([(n['gun'], n['from'], n['level']) for n in r['news']], [('ak', 1, 2)]); self.assertEqual(ak['open'], ['Charm_Tags', 'Irons_Own'])   # a level alone opens nothing
        self.assertEqual(r['guns']['grenade']['kills'], 3)

    def test_nothing_lost_by_rounding(self):
        m = self.open_match('1'); self.now += 602.157; self.tell(m, '1', '1', bots=11, n=(32, 5, 10, 2, {'ar': [24, 6], 'glock': [7, 0], 'shotgun': [1, 1]}))
        r = self.s.result('1', m); self.assertEqual((r['stats']['kills'], r['stats']['heads'], r['stats']['assists']), (32, 7, 5))
        self.assertEqual({g: (v['kills'], v['heads']) for g, v in r['guns'].items()}, {'ar': (14.4, 3.6), 'glock': (4.2, 0), 'shotgun': (0.6, 0.6)})   # of bots

    def test_camos(self):
        for _ in range(11): r = self.play(['1', '2', '3'], numbers={'1': (30, 0, 5, 2, {'ar': [30, 10]})})['1']; self.now += 40000
        table = json.load(open(os.path.join(levels.HERE, 'unlocks.json'), encoding='utf-8'))['ar']['camos']; earn = [c for c in table if c['by'] in ('kills', 'heads')]
        due = {c['id'] for c in earn if c['need'] <= {'kills': 330, 'heads': 110}[c['by']]}
        self.assertGreater(len(due), 5); self.assertEqual({c['id'] for c in table} & set(r['guns']['ar']['open']), due)   # none out of a pack, not the last one
        self.assertEqual((r['guns']['ar']['kills'], r['guns']['ar']['heads']), (330, 110))

    # ---------------------------------------------------------------- knives
    def many_packs(self, crate, n, gun=None, **says):
        """n first packs of so many players: how often each rarity came"""
        seen, body = [0] * 6, {'opened': 0, 'crate': crate, 'knives': True, **({'gun': gun} if gun else {}), **says}
        self.s.login('dev:7'); self.s.give('7', n, crate)
        for _ in range(n):
            self.s.db.execute("delete from won where player='7'"); self.s.db.execute("update packs set opened=0,dry=0 where player='7'"); self.s.db.execute("update crates set dry=0 where player='7'")
            seen[self.s.open_pack('7', body)['won']['rarity']] += 1
        return seen

    def test_knives_come_as_often_as_it_says(self):
        for crate, rare, gun in (('standard', .4, None), ('match', 1., None), ('custom', 2., 'ar')):
            self.s.rules['crates'][crate]['knife'] = rare * 10   # often enough to be counted in a moment; the way it is drawn is the same
            seen = self.many_packs(crate, 700, gun); self.assertAlmostEqual(seen[4] / 700, rare / 10, delta=4 * (rare / 10 * (1 - rare / 10) / 700) ** .5, msg=(crate, seen))
            self.assertEqual(levels.RULES['crates'][crate]['knife'], rare)

    def test_an_older_game_gets_no_knife(self):
        self.s.rules['crates']['standard']['knife'] = 100
        for says in ({'knives': False}, {'knives': 1}, {'knives': 'true'}): self.assertEqual(self.many_packs('standard', 25, **says)[4], 0)
        self.assertEqual(len(self.s.packs('7')['crates'][0]['odds']), 4); self.assertEqual(self.many_packs('standard', 5)[4], 5)

    def test_knife_odds_are_told_and_never_grow(self):
        self.s.login('dev:1'); shown = lambda i: self.s.packs('1')['crates'][i]
        self.assertEqual([shown(i)['odds5'] for i in range(3)], [[61.6, 27, 8, 3, .4], [10, 61, 20, 8, 1], [5, 45, 33, 15, 2]]); self.assertEqual(shown(0)['odds'], [62, 27, 8, 3]); self.assertNotIn('knife', shown(0)); self.assertNotIn('knife', shown(2)['guns5']); self.assertNotIn('knife', shown(2)['guns'])
        self.s.give('1', 0); self.s.db.execute('update packs set dry=9'); self.assertEqual(shown(0)['odds5'][4], .4); self.assertEqual(shown(0)['odds5'][:2], [0, 0]); self.assertAlmostEqual(sum(shown(0)['odds5']), 100, 1)   # a sure epic is no better chance of a knife
        for gun, t in self.s.unlocks.items():   # all camos there are, and no knife: nothing is sold that could only be one
            if gun not in levels.EXTRAS: self.s.db.executemany("insert into won values('1',?,?,0,?,0)", [(gun, c['id'], 1000 + hash((gun, c['id'])) % 10 ** 9) for c in t['camos'] if c['by'] == 'pack'])
        self.assertEqual((shown(0)['odds5'], shown(0)['unseen']), ([0] * 5, 0)); self.pay(100)
        with self.assertRaises(Refused): self.buy()
        with self.assertRaises(Refused): self.s.open_pack('1', {'opened': 0, 'knives': True})

    def test_no_knife_twice_and_none_to_choose(self):
        self.s.login('dev:1'); self.s.rules['crates']['custom']['knife'] = 100; self.s.give('1', 90, 'custom'); got = set()
        with self.assertRaises(Refused): self.s.open_pack('1', {'opened': 0, 'crate': 'custom', 'gun': 'knife', 'knives': True})
        for i in range(88): got.add(self.s.open_pack('1', {'opened': i, 'crate': 'custom', 'gun': 'ar', 'knives': True})['won']['id'])
        self.assertEqual(len(got), 88); r = self.s.open_pack('1', {'opened': 88, 'crate': 'custom', 'gun': 'ar', 'knives': True}); self.assertEqual(r['won']['gun'], 'ar'); self.assertEqual(set(r['guns']['knife']['open']), got)

    # ---------------------------------------------------------------- gloves
    def test_gloves_come_as_often_as_it_says(self):
        for crate, rare, gun in (('standard', .8, None), ('match', 2., None), ('custom', 4., 'ar')):
            self.assertEqual(levels.RULES['crates'][crate]['gloves'], rare); self.s.rules['crates'][crate]['gloves'] = rare * 5
            seen = self.many_packs(crate, 700, gun, gloves=True); p = rare / 20; self.assertAlmostEqual(seen[5] / 700, p, delta=4 * (p * (1 - p) / 700) ** .5, msg=(crate, seen))

    def test_an_older_game_gets_no_gloves(self):
        self.s.rules['crates']['standard']['gloves'] = 50
        for says in ({}, {'gloves': 1}, {'gloves': 'true'}, {'gloves': True, 'knives': False}): self.assertEqual(self.many_packs('standard', 40, **says)[5], 0)
        self.assertGreater(self.many_packs('standard', 40, gloves=True)[5], 5)

    def test_glove_odds_are_told(self):
        self.s.login('dev:1'); shown = lambda i: self.s.packs('1')['crates'][i]
        self.assertEqual([shown(i)['odds6'] for i in range(3)], [[60.8, 27, 8, 3, .4, .8], [10, 59, 20, 8, 1, 2], [5, 41, 33, 15, 2, 4]])
        self.assertEqual([shown(i)['odds5'] for i in range(3)], [[61.6, 27, 8, 3, .4], [10, 61, 20, 8, 1], [5, 45, 33, 15, 2]])   # what older games show stays true for them
        for name in ('gloves', 'knife'): self.assertNotIn(name, shown(0)); self.assertNotIn(name, shown(2)['guns6']); self.assertNotIn(name, shown(2)['guns_full'])
        self.assertEqual(shown(2)['guns6']['ar'], [5, 41, 33, 15, 2, 4])
        self.s.give('1', 0); self.s.db.execute('update packs set dry=9'); self.assertEqual(shown(0)['odds6'][:2] + shown(0)['odds6'][3:], [0, 0, 3, .4, .8]); self.assertAlmostEqual(sum(shown(0)['odds6']), 100, 1)

    def test_no_gloves_twice_and_none_to_choose(self):
        self.s.login('dev:1'); self.s.rules['crates']['custom'].update(gloves=100, knife=0, odds=[0, 100, 0, 0]); self.s.give('1', 20, 'custom'); got = set(); says = {'crate': 'custom', 'gun': 'ar', 'knives': True, 'gloves': True}
        with self.assertRaises(Refused): self.s.open_pack('1', {**says, 'opened': 0, 'gun': 'gloves'})
        for i in range(14): won = self.s.open_pack('1', {**says, 'opened': i})['won']; self.assertEqual((won['gun'], won['rarity']), ('gloves', 5)); got.add(won['id'])
        self.assertEqual(len(got), 14); r = self.s.open_pack('1', {**says, 'opened': 14}); self.assertEqual(r['won']['gun'], 'ar'); self.assertEqual(set(r['guns']['gloves']['open']), got); self.assertEqual(r['packs']['crates'][2]['odds6'][5], 0)

    # ---------------------------------------------------------------- packs
    def rich(self, player='1', n=500): self.s.login('dev:' + player); self.s.db.execute('update packs set have=? where player=?', (n, player))
    def unpack(self, player='1'): return self.s.open_pack(player, {'opened': self.s.packs(player)['opened'], 'back': True})

    def test_first_pack(self):
        self.assertEqual(self.s.login('dev:1')['packs']['have'], 1); r = self.unpack(); self.s.login('dev:1')
        self.assertEqual((r['packs']['have'], r['packs']['opened']), (0, 1)); self.assertIn(r['won']['id'], r['guns'][r['won']['gun']]['open'])
        self.assertIn(r['won']['id'], self.s.login('dev:1')['guns'][r['won']['gun']]['won'])
        with self.assertRaises(Refused): self.unpack()

    def test_answer_got_lost(self):
        self.rich(); a = self.s.open_pack('1', {'opened': 0}); b = self.s.open_pack('1', {'opened': 0})
        self.assertEqual(a['won'], b['won']); self.assertEqual(b['packs']['have'], 499)
        for wrong in (5, -1, None, '0', 1.5):
            with self.assertRaises(Refused): self.s.open_pack('1', {'opened': wrong})

    def own(self, *rarities, but=0, player='1', gun=None):
        """All camos of these rarities are theirs, but for so many of each"""
        for r in rarities:
            for g, c in [k for k, c in self.s.camos().items() if c['rarity'] == r and k[0] != 'knife' and gun in (None, k[0])][but:]: self.n = getattr(self, 'n', 0) + 1; self.s.db.execute('insert into won values(?,?,?,?,?,0)', (player, g, c, r, -self.n))

    def test_all_of_them_once(self):
        """The last ones: no camo comes twice, what is a rarity they have all of pays brass, and then no more is opened"""
        self.rich(n=5000); self.own(0, 1, 2, 3, but=2); got, paid = [], 0
        while any(self.s.chances('1', 'standard')[1][:4]):
            w = self.unpack()['won']
            if w['gun'] == 'brass': paid += 1; self.assertEqual(w['brass'], 60)
            else: got.append((w['gun'], w['id']))
            self.s.db.execute('update packs set have=5000')
        self.assertEqual((len(set(got)), len(got)), (8, 8)); self.assertEqual(self.s.packs('1')['coins'], 60 * paid); self.assertGreater(paid, 0)
        with self.assertRaises(Refused): self.unpack()

    def test_many_packs_make_no_legendary_likelier(self):
        """Somebody who has every common and rare one, and opens and opens: three of a hundred, as on the first day"""
        for crate, share, back, gun in (('standard', .03, 60, None), ('match', .08, 150, None), ('custom', .15, 240, 'ar')):
            self.s.db.execute('delete from won'); self.s.db.execute('delete from coins'); self.s.db.execute('delete from packs'); self.s.db.execute('delete from crates'); self.s.login('dev:1'); self.own(0, 1); self.s.give('1', 700, crate); seen, coins = [0] * 4, 0
            for i in range(700):
                w = self.s.open_pack('1', {'opened': i, 'crate': crate, 'back': True, **({'gun': gun} if gun else {})})['won']; seen[w['rarity']] += 1; self.assertEqual(w['gun'] == 'brass', w['rarity'] < 2); coins += w.get('brass', 0)
                self.s.db.execute('delete from won where rarity>1')   # there is always one left
                self.assertIn(w.get('brass', back), (back,))
            self.assertAlmostEqual(seen[3] / 700, share, delta=.045, msg=(crate, seen)); self.assertEqual(self.s.purse('1')[0], coins); self.assertGreater(coins, 0)

    def test_the_tenth_is_epic_and_seldom_more(self):
        seen = [0] * 5; self.s.login('dev:1'); self.s.give('1', 900)
        for i in range(900): self.s.db.execute('update packs set dry=9'); self.s.db.execute('delete from won'); seen[self.s.open_pack('1', {'opened': i})['won']['rarity']] += 1
        self.assertEqual(seen[:2], [0, 0]); self.assertAlmostEqual(seen[3] / 900, .03, delta=.025)

    def test_brass_back_comes_once(self):
        """The answer got lost, or an older game cannot show it: it is paid all the same, and only once"""
        self.s.rules['crates']['standard']['odds'] = [99.999999, 0, 0, .000001]; self.s.login('dev:1'); self.s.give('1', 3); self.own(0); ask = {'opened': 0, 'back': True}; have = self.s.packs('1')['have']
        a, b = self.s.open_pack('1', ask), self.s.open_pack('1', ask); self.assertEqual(a['won'], {'gun': 'brass', 'id': '', 'name': '', 'rarity': 0, 'brass': 60}); self.assertEqual((a['won'], a['packs']['coins']), (b['won'], b['packs']['coins'])); self.assertEqual((b['packs']['coins'], b['packs']['have'], b['packs']['opened']), (60, have - 1, 1))
        for _ in range(3):
            with self.assertRaises(Refused): self.s.open_pack('1', {'opened': 1})
        p = self.s.packs('1'); self.assertEqual((p['coins'], p['have'], p['opened']), (120, have - 2, 2)); self.assertEqual(p['crates'][0]['full'], [0]); self.assertEqual(p['crates'][0]['back'], 60); self.assertEqual(p['bought'], 0)

    def test_luck(self):
        seen, dry, worst = [0] * 4, 0, 0
        for who in range(150):
            self.rich(str(who), 25); dry = 0
            for _ in range(25):
                r = self.unpack(str(who))['won']['rarity']; seen[r] += 1; dry = 0 if r >= 2 else dry + 1; worst = max(worst, dry)
        share = [n / sum(seen) for n in seen]; self.assertLessEqual(worst, 9)
        for is_, low, high in zip(share, (.50, .22, .09, .02), (.62, .31, .20, .06)): self.assertTrue(low < is_ < high, share)

    def plan(self, *tasks, packs=1):
        self.s.db.execute('insert or replace into plan values(?,?)', (self.s.today(), json.dumps({'theme': 'T', 'line': '', 'packs': packs, 'tasks': [{'kind': k, 'name': k, 'need': n, 'xp': x} for k, n, x in tasks]})))

    def test_a_pack_every_five_levels(self):
        self.s.rules.update(pack_every_levels=5); self.s.login('dev:1'); had = self.s.packs('1')['have']; seen = set()
        for _ in range(16):
            r = self.play(['1', '2', '3'], numbers={'1': (30, 0, 0, 2, {'ak': [30, 10]})}, minutes=10)['1']; self.now += 3600; seen.add(r['level'])
            self.assertEqual(r['packs']['have'], had + r['level'] // 5); self.assertEqual(r['packs']['coins'], 0); self.assertEqual(r['finished'], [])
        self.assertGreater(r['level'], 10); self.assertEqual(levels.RULES['pack_every_levels'], 5); self.assertEqual((levels.RULES['level_coins'], levels.RULES['gun_level_coins']), (0, 0))

    def test_dearer_levels_take_nobody_down(self):
        had = {}
        for i, xp in enumerate((0, 999, 1000, 7499, 7500, 10376, 40000, 343000, 900000)):
            self.s.login(f'dev:{i + 1}'); self.s.db.execute('update players set xp=? where id=?', (xp, str(i + 1))); had[str(i + 1)] = self.s.level(xp)
        self.s.db.close(); self.s = Levels(self.folder, dev=True)
        now = lambda: {p: self.s.level(x) for p, x in self.s.db.execute('select id,xp from players')}
        for p, (level, into, need) in now().items():
            self.assertEqual(level, had[p][0]); self.assertEqual(need, 0 if level == 50 else 3000 + 500 * (level - 1))
            if need: self.assertAlmostEqual(into / need, had[p][1] / had[p][2], 2)
        same = now(); self.s.db.close(); self.s = Levels(self.folder, dev=True); self.assertEqual(now(), same)   # once, not at every start
        self.s.login('dev:77'); self.s.db.close(); self.s = Levels(self.folder, dev=True); self.assertEqual(self.s.show('77')['level'], 1)

    def test_levels_pay_brass_once_and_no_packs(self):
        self.s.rules.update(level_coins=50, gun_level_coins=70); self.s.login('dev:1'); had = self.s.packs('1')['have']; total = 0
        for _ in range(12):
            was = self.s.show('1'); r = self.play(['1', '2', '3'], numbers={'1': (30, 0, 0, 2, {'ak': [30, 10]})}, minutes=10)['1']; self.now += 3600
            guns = r['guns']['ak']['level'] // 5 - (was['guns'].get('ak', {}).get('level', 1)) // 5; levels_ = r['level'] - was['level']; total += levels_ * 50 + guns * 70
            self.assertEqual(r['packs']['coins'], total); self.assertEqual(r['packs']['have'], had); self.assertEqual(sum(f['coins'] for f in r['finished']), levels_ * 50 + guns * 70)
        self.assertGreater(r['level'], 5); self.assertGreater(r['guns']['ak']['level'], 9); self.assertIn('AK-47 level 5', [w for w, in self.s.db.execute("select what from coins where player='1'")])
        # Winning a level a second time, after XP was taken away by hand, brings nothing
        self.s.db.execute("update players set xp=0 where id='1'"); self.play(['1', '2', '3'], numbers={'1': (30, 0, 0, 2, {'ak': [30, 10]})}, minutes=10); self.assertEqual(self.s.db.execute("select count(*) from coins where player='1' and why='level/2'").fetchone()[0], 1)

    def test_tasks_of_the_day(self):
        self.s.login('dev:1'); before = self.s.packs('1')['day']; self.assertEqual(len(before['tasks']), 3); self.assertEqual(before, self.s.day('2')); self.assertEqual(before, self.s.day('1'))
        self.plan(('heads', 5, 300), ('best:kills', 12, 600), ('best:kills', 20, 1000))
        one = lambda k, h: {'1': (k, 0, 0, 2, {'ak': [k, h]})}
        r = self.play(['1', '2'], numbers=one(12, 3), minutes=10)['1']; self.assertEqual([f['name'] for f in r['finished']], ['best:kills']); self.assertEqual([t['done'] for t in r['packs']['day']['tasks']], [3, 12, 12]); had = r['xp']
        r = self.play(['1', '2'], numbers=one(11, 2), minutes=10)['1']; self.assertEqual([t['done'] for t in r['packs']['day']['tasks']], [5, 12, 12]); self.assertEqual(r['earned'], 1100 + 100 + 500 + 500 + 300); self.assertEqual(r['xp'], had + r['earned']); have = r['packs']['have'], r['level'], r['guns']['ak']['level']
        r = self.play(['1', '2'], numbers=one(20, 0), minutes=10, of=1)['1']; self.assertEqual(r['packs']['days'], 1); self.assertEqual(r['packs']['coins'], 100); self.assertEqual(r['packs']['have'], have[0])   # tasks bring no packs
        r = self.play(['1', '2'], numbers=one(20, 9), minutes=10)['1']; self.assertEqual((r['finished'], r['packs']['days']), ([], 1))   # only once a day
        self.now += 86400; self.assertEqual([t['done'] for t in self.s.day('1')['tasks']], [0, 0, 0])

    def test_how(self):
        """The machines may differ by a kill or two at the end: the lower one of the two in the middle counts. Never more than there were kills"""
        self.plan(('slide+air', 9, 1), ('streak@tdm', 9, 1), ('smoke@sd', 9, 1))
        for i in '12': self.s.login('dev:' + i)
        m = self.s.start('1', {'mode': 'tdm', 'map': 'X'})['match']; self.s.join('2', {'match': m}); self.now += 600
        for who, slide in ('1', 400), ('2', 3):
            self.s.report(who, {'match': m, 'bots': [0, 9, 0, 0], 'people': [{**line('1', (8, 0, 0, 2, {'ak': [8, 0]}), 2), 'how': {'slide': slide, 'air': 2, 'streak': 90, 'smoke': 4}}, line('2', (0, 0, 8, 0))]})
        self.assertEqual([t['done'] for t in self.s.result('1', m)['packs']['day']['tasks']], [5, 8, 0])
        with self.assertRaises(Refused): self.s.clean({'bots': [0] * 4, 'people': [{**line('1', (0, 0, 0, 0)), 'how': {'magic': 1}}]})

    def test_seventh_day(self):
        self.s.login('dev:1')
        for day in range(7):
            self.assertEqual(self.s.packs('1')['crates'][0]['until'], 10); self.plan(('kills', 1, 0), packs=2); self.assertEqual(self.s.work('1', {'kills': 1}), [(0, 'kills', 0, 40)]); self.assertEqual(self.s.work('1', {'kills': 1}), []); self.now += 86400
        p = self.s.packs('1'); self.assertEqual((p['days'], p['crates'][0]['until'], p['have'], p['coins']), (7, 1, 1, 280)); self.assertGreaterEqual(self.unpack()['won']['rarity'], 2)

    def test_two_years_of_days(self):
        import datetime
        known = {'kills', 'heads', 'damage', 'assists', 'wins', 'matches', 'minutes', 'xp', 'ahead', 'guns', *quests.HOW}; made = []; day = datetime.date(2027, 1, 1)
        for _ in range(730):
            d = MAKE(day, made); self.assertNotIn(d['theme'], [m['theme'] for m in made[:12]]); self.assertEqual(d['packs'], 2 if day.weekday() > 4 or (day.month, day.day) in quests.SPECIAL else 1)
            self.assertEqual(len({t['name'] for t in d['tasks']}), 3); made.insert(0, d); day += datetime.timedelta(1)
            for t in d['tasks']:
                self.assertLess(len(t['name']), 56, t['name']); self.assertNotIn('{', t['name'])
                for part in t['kind'].split(':')[-1].split('+'):
                    what, _, mode = part.partition('@'); self.assertTrue(not mode or mode in levels.MODES)
                    if '.' in what: gun, what = what.split('.'); self.assertIn(gun, levels.GUNS); self.assertIn(what, ('kills', 'heads', 'damage'))
                    else: self.assertIn(what, known)
        self.assertEqual({m['theme'] for m in made}, {t[0] for t in quests.THEMES}); self.assertGreater(len({json.dumps(m) for m in made}), 250)

    # ---------------------------------------------------------------- brass
    def pay(self, amount, player='1', why='task/0/0'): self.s.login('dev:' + player); self.s.db.execute('insert into coins values(?,?,?,?,?)', (player, why, 'x', amount, self.now))
    def buy(self, player='1', **says):
        p = self.s.packs(player); return self.s.buy(player, {'crate': 'standard', 'price': 100, 'bought': p['bought'], **says})['packs']

    def test_several_at_once(self):
        self.pay(1000); had = self.s.packs('1')['have']; a = self.buy(many=3, bought=0); b = self.buy(many=3, bought=0)   # the answer got lost, the game asks again
        self.assertEqual((a['coins'], a['have'], a['bought']), (700, had + 3, 1)); self.assertEqual((b['coins'], b['have'], b['bought']), (700, had + 3, 1))
        for many in 0, -1, -5, 11, 10 ** 9, 1.5, True, '3', None, [2]:
            with self.assertRaises(Refused, msg=many): self.buy(many=many)
        with self.assertRaises(Refused): self.buy(many=8)   # brass for seven: none, not seven
        self.assertEqual((self.s.packs('1')['coins'], self.s.packs('1')['have']), (700, had + 3)); self.assertEqual(self.buy(many=7)['coins'], 0)

    def test_not_more_than_there_is(self):
        self.s.login('dev:1'); left = self.s.unseen('1', 'standard'); self.s.db.execute('update packs set have=have+? where player=?', (left - 2, '1')); self.pay(1000)
        with self.assertRaises(Refused): self.buy(many=3)
        self.assertEqual(self.buy(many=2)['coins'], 800)

    def test_every_task_pays(self):
        self.plan(('kills', 5, 300), ('heads', 2, 600), ('best:kills', 30, 1000))
        r = self.play(['1', '2'], numbers={'1': (6, 0, 0, 2, {'ak': [6, 3]}), '2': (0, 0, 6, 0)}, minutes=10)['1']
        self.assertEqual([(f['xp'], f['coins']) for f in r['finished']], [(300, 20), (600, 30)]); self.assertEqual(r['packs']['coins'], 50); self.assertEqual([t['coins'] for t in r['packs']['day']['tasks']], [20, 30, 50])
        with self.assertRaises(Refused): self.buy()   # half a pack
        self.assertEqual(self.s.packs('2')['coins'], 0)

    def test_a_day_is_worth_as_much_as_before(self):
        for worth in 1, 2:
            self.plan(('kills', 1, 0), ('kills', 1, 0), ('kills', 1, 0), packs=worth); self.assertEqual(sum(n[3] for n in self.s.work('1', {'kills': 1})), 100 * worth); self.now += 86400
        have = self.s.packs('1')['have']; self.assertEqual([self.buy()['coins'] for _ in range(3)], [200, 100, 0]); self.assertEqual(self.s.packs('1')['have'], have + 3)

    def test_buying_twice_by_accident(self):
        self.pay(250); a = self.buy(bought=0); b = self.buy(bought=0)   # the answer got lost, the game asks again
        self.assertEqual((a['coins'], a['have'], b['coins'], b['have'], b['bought']), (150, 2, 150, 2, 1)); self.assertEqual(self.buy()['coins'], 50)
        with self.assertRaises(Refused): self.buy()

    def test_nobody_gets_more_than_they_paid_for(self):
        self.pay(150); start = self.s.packs('1')
        for says in {'crate': 'golden'}, {'crate': 'match'}, {'crate': 'match', 'price': 250}, {'crate': None}, {'crate': ['standard']}, {'price': 0}, {'price': -100}, {'price': 1}, {'price': None}, {'bought': -1}, {'bought': 5}, {'bought': None}, {'bought': '0'}, {'bought': 0.0}, {'bought': True}:
            with self.assertRaises(Refused, msg=says): self.buy(**says)
        self.assertEqual(self.s.packs('1'), start)
        p = self.s.buy('1', {'crate': 'standard', 'price': 100, 'bought': 0, 'coins': 9999, 'have': 50, 'amount': -7, 'player': '2'})['packs']; self.assertEqual((p['coins'], p['have'], p['opened']), (50, 2, 0))   # what else the game claims does not matter
        self.s.login('dev:2'); self.assertEqual((self.s.packs('2')['coins'], self.s.packs('2')['have']), (0, 1))
        with self.assertRaises(Refused): self.s.buy('nobody', {'crate': 'standard', 'price': 100, 'bought': 0})

    def test_price_changes_while_they_look(self):
        self.pay(500); self.s.rules['crates'] = {'standard': {**self.s.rules['crates']['standard'], 'price': 200}}
        with self.assertRaises(Refused): self.buy(price=100)
        self.assertEqual(self.buy(price=200)['coins'], 300)

    def test_match_grade(self):
        """Few common ones, better than two of the others, and only for its own price"""
        seen = [0] * 4
        for who in range(300):
            who = str(who); self.pay(1250, player=who); self.s.db.execute('delete from packs where player=?', (who,))
            for _ in range(5): self.assertEqual(self.buy(who, crate='match', price=250)['crates'][0]['have'], 0)
            with self.assertRaises(Refused): self.unpack(who)   # it is not a standard one
            for i in range(5): seen[self.s.open_pack(who, {'opened': i, 'crate': 'match'})['won']['rarity']] += 1
            with self.assertRaises(Refused): self.s.open_pack(who, {'opened': 5, 'crate': 'match'})
        share = [n / sum(seen) for n in seen]
        for is_, low, high in zip(share, (.07, .56, .16, .055), (.13, .68, .25, .11)): self.assertTrue(low < is_ < high, share)
        one, two = (self.s.rules['crates'][c] for c in ('standard', 'match')); self.assertGreater(two['odds'][3] / two['price'], one['odds'][3] / one['price']); self.assertGreaterEqual(two['odds'][2] / two['price'], one['odds'][2] / one['price'])
        for c in one, two: self.assertEqual(sum(c['odds']), 100)

    def test_custom_shop(self):
        """For the gun they name and no other, few common ones, and nothing twice"""
        seen = [0] * 4
        for who in range(150):
            who, gun = str(who), 'smg' if who % 2 else 'ar'; self.pay(2500, player=who); self.s.db.execute('delete from packs where player=?', (who,))
            for _ in range(5): self.buy(who, crate='custom', price=400)
            for bad in None, 'spoon', 7, ['ar'], '':
                with self.assertRaises(Refused): self.s.open_pack(who, {'opened': 0, 'crate': 'custom', 'gun': bad})
            for i in range(5): won = self.s.open_pack(who, {'opened': i, 'crate': 'custom', 'gun': gun})['won']; self.assertEqual(won['gun'], gun); seen[won['rarity']] += 1
        share = [n / sum(seen) for n in seen]
        for is_, low, high in zip(share, (.025, .40, .27, .11), (.08, .53, .40, .20)): self.assertTrue(low < is_ < high, share)

    def test_new_guns_only_for_a_game_that_has_them(self):
        """An older game is never given a camo for a gun it cannot show"""
        self.pay(1000000); n = 0
        for new in False, True:
            guns = set()
            for _ in range(150): self.buy(crate='match', price=250); guns.add(self.s.open_pack('1', {'opened': n, 'crate': 'match', 'back': True, **({'new_guns': True} if new else {})})['won']['gun']); n += 1
            self.assertEqual(bool(guns & {'deagle', 'marksman'}), new, guns)

    def test_custom_shop_to_the_end(self):
        """All of one gun: what is used up pays brass, and the chances stay. Then that gun is refused"""
        self.pay(1000000); self.own(0, 1, 2, 3, but=1, gun='ar'); n, camos = 0, 0
        while 'ar' in (shown := self.s.packs('1')['crates'][2])['guns']:
            self.assertEqual(shown['guns']['ar'], [5, 47, 33, 15]); self.buy(crate='custom', price=400)
            w = self.s.open_pack('1', {'opened': n, 'crate': 'custom', 'gun': 'ar', 'back': True})['won']; n += 1; camos += w['gun'] == 'ar'; self.assertEqual(w.get('brass', 240), 240)
        self.assertEqual(camos, 4); self.buy(crate='custom', price=400)
        with self.assertRaises(Refused): self.s.open_pack('1', {'opened': n, 'crate': 'custom', 'gun': 'ar', 'back': True})
        self.assertEqual(self.s.open_pack('1', {'opened': n, 'crate': 'custom', 'gun': 'smg'})['won']['gun'], 'smg')

    def test_better_ones_hold_few_commons(self):
        self.s.login('dev:1'); self.own(1)
        self.assertEqual(self.s.chances('1', 'match')[0], [10, 62, 20, 8]); self.assertEqual(self.s.chances('1', 'standard')[0], [62, 27, 8, 3])   # what they have changes nothing
        self.assertEqual([c['full'] for c in self.s.packs('1')['crates']], [[1], [1], [1]]); self.assertEqual(self.s.packs('1')['crates'][2]['guns_full']['ak'], [1])

    def test_each_kind_counts_for_itself(self):
        """Nine cheap ones without luck do not make a dear one good"""
        self.pay(2000); self.s.db.execute('update packs set dry=9 where player=1') if self.s.db.execute('select 1 from packs').fetchone() else self.s.db.execute("insert into packs(player,have,dry) values('1',0,9)")
        a, b, c = self.s.packs('1')['crates']; self.assertEqual((a['until'], b['until'], c['until']), (1, 10, 10)); self.assertEqual((a['odds'], b['odds'], c['odds']), ([0, 0, 97, 3], [10, 62, 20, 8], [5, 47, 33, 15]))
        self.s.db.execute("insert into crates values('1','match',1,9)"); self.assertGreaterEqual(self.s.open_pack('1', {'opened': 0, 'crate': 'match'})['won']['rarity'], 2); self.assertEqual(self.s.packs('1')['crates'][1]['until'], 10); self.assertEqual(self.s.packs('1')['crates'][0]['until'], 1)

    # ---------------------------------------------------------------- brass for money
    def till(self, **shop):
        """A Steam of our own: what it was asked, and what it says"""
        self.s.rules['shop'] = {**levels.shop.RULES, 'testers': ['1', '2'], **shop}; self.asked, self.orders, self.country, self.status, self.down = [], {}, 'DE', 'Active', set()
        def steam(what, version, post=False, **say):
            self.asked.append(what)
            if what in self.down: raise Refused(503, 'down')
            if what == 'GetUserInfo': return {'country': self.country, 'currency': 'EUR', 'status': self.status}
            if what == 'InitTxn': self.orders[str(say['orderid'])] = {'orderid': str(say['orderid']), 'steamid': say['steamid'], 'status': 'Init', 'time': '2024-01-01T00:00:00Z', 'items': [{'itemid': say['itemid[0]'], 'qty': say['qty[0]'], 'amount': say['amount[0]']}]}; return {}
            if what == 'QueryTxn': return self.orders[str(say['orderid'])]
            if what == 'FinalizeTxn':
                o = self.orders[str(say['orderid'])]
                if o['status'] != 'Approved': raise Refused(502, 'no')
                o['status'] = 'Succeeded'
                if 'answer' in self.down: raise Refused(503, 'lost')
                return {}
            if what == 'GetReport': return {'orders': list(self.orders.values())}
        self.s.steam = steam
        for i in '123': self.s.login('dev:' + i)

    def test_shop_is_closed(self):
        self.s.login('dev:1'); self.assertEqual(self.s.packs('1')['shop'], [])
        with self.assertRaises(Refused): self.s.order('1', {'offer': 1, 'cents': 199})
        self.till(open=True); self.assertEqual((len(self.s.packs('1')['shop']), self.s.packs('3')['shop']), (4, []))   # Steam only pretends: never for everybody
        with self.assertRaises(Refused): self.s.order('3', {'offer': 1, 'cents': 199})
        self.till(open=True, sandbox=False); self.assertEqual(len(self.s.packs('3')['shop']), 4)

    def test_paying(self):
        self.till(); n = self.s.order('1', {'offer': 2, 'cents': 399, 'brass': 99999})['order']; r = self.s.paid('1', {'order': n}); self.assertEqual((r['state'], r['packs']['coins']), ('open', 0))
        self.orders[n]['status'] = 'Approved'
        with self.assertRaises(Refused): self.s.paid('2', {'order': n})   # somebody else's
        for _ in range(3): r = self.s.paid('1', {'order': n}); self.assertEqual((r['state'], r['packs']['coins']), ('paid', 1100))
        self.assertEqual(self.asked.count('FinalizeTxn'), 1); self.assertEqual(self.buy(crate='match', price=250)['coins'], 850)

    def test_not_paying(self):
        self.till()
        for says in {'offer': 9, 'cents': 199}, {'offer': 4, 'cents': 1}, {'offer': 4, 'cents': None}, {'offer': None}, {}:
            with self.assertRaises(Refused): self.s.order('1', says)
        for order in '1', 1, None, '', '-1', '9' * 30, "1' or 1=1":
            with self.assertRaises(Refused): self.s.paid('1', {'order': order})
        n = self.s.order('1', {'offer': 4, 'cents': 1999})['order']; self.orders[n]['status'] = 'Failed'; self.assertEqual(self.s.paid('1', {'order': n})['state'], 'failed')
        self.orders[n]['status'] = 'Approved'; self.assertEqual(self.s.paid('1', {'order': n})['packs']['coins'], 0); self.assertNotIn('FinalizeTxn', self.asked)
        m = self.s.order('1', {'offer': 1, 'cents': 199})['order']; self.orders[m].update(status='Approved', steamid='2'); self.assertEqual(self.s.paid('1', {'order': m})['packs']['coins'], 0)
        for self.country, self.status in ('BE', 'Active'), ('DE', 'Locked from purchasing'):
            with self.assertRaises(Refused): self.s.order('1', {'offer': 1, 'cents': 199})
        self.country, self.status = 'DE', 'Active'
        with self.assertRaises(Refused):
            for _ in range(11): self.s.order('1', {'offer': 1, 'cents': 199})

    def test_steam_goes_silent(self):
        """The money moved, the answer got lost, the game is closed: the brass still comes, once"""
        self.till(); n = self.s.order('1', {'offer': 1, 'cents': 199})['order']; self.orders[n]['status'] = 'Approved'; self.down = {'answer'}
        self.assertEqual(self.s.paid('1', {'order': n})['state'], 'open'); self.down = {'QueryTxn'}; self.assertEqual(self.s.paid('1', {'order': n})['packs']['coins'], 0)
        self.down = set(); self.now += 60; self.s.look_at_orders(); self.s.look_at_orders(); self.assertEqual(self.s.purse('1')[0], 500)
        n = self.s.order('2', {'offer': 1, 'cents': 199})['order']; self.now += 2 * 86400; self.s.look_at_orders(); self.orders[n]['status'] = 'Approved'; self.assertEqual(self.s.paid('2', {'order': n})['state'], 'failed')   # never answered: given up, never charged

    def test_money_back(self):
        self.till(); n = self.s.order('1', {'offer': 1, 'cents': 199})['order']; self.orders[n]['status'] = 'Approved'; self.s.paid('1', {'order': n}); [self.buy() for _ in range(4)]; self.s.take_back(); self.assertEqual(self.s.purse('1')[0], 100)
        self.orders[n]['status'] = 'Chargedback'; self.s.take_back(); self.s.take_back(); self.assertEqual(self.s.purse('1')[0], -400)
        with self.assertRaises(Refused): self.buy()

    def test_took_the_money_back(self):
        """Spent it all, then the bank took the money back: the camos sleep, the packs stay shut, nothing more is sold. Earned back, all of it returns"""
        self.till(); n = self.s.order('1', {'offer': 1, 'cents': 199})['order']; self.orders[n]['status'] = 'Approved'; self.s.paid('1', {'order': n}); [self.buy() for _ in range(4)]
        first = self.s.open_pack('1', {'opened': 0})['won']; has = lambda: [w for g in self.s.has('1').values() for w in g[4]]; self.assertEqual(has(), [first['id']])
        self.orders[n]['status'] = 'Chargedback'; self.s.take_back(); self.assertEqual(has(), [])
        self.assertEqual(self.s.open_pack('1', {'opened': 0})['won'], first)   # the answer that got lost still comes
        with self.assertRaises(Refused): self.s.open_pack('1', {'opened': 1})
        with self.assertRaises(Refused): self.s.order('1', {'offer': 1, 'cents': 199})
        self.pay(400, why='task/9/9'); self.assertEqual(has(), [first['id']]); self.s.open_pack('1', {'opened': 1})

    def test_paid_and_never_heard(self):
        """Steam took the money, but its answers got lost for a day, or our copy is older than the order"""
        self.till(); n = self.s.order('1', {'offer': 1, 'cents': 199})['order']; self.orders[n]['status'] = 'Approved'; self.down = {'answer'}; self.s.paid('1', {'order': n})
        self.down = {'QueryTxn'}; self.now += 2 * 86400; self.s.look_at_orders(); self.assertEqual(self.s.db.execute('select state from orders').fetchone()[0], 'open')
        self.s.db.execute('delete from orders'); self.s.db.execute("insert into orders(id,player,offer,brass,cents,state,made) values(5,'2',1,500,199,'failed',?)", (self.now,)); self.down = set()
        for _ in range(3): self.s.take_back()
        self.assertEqual(self.s.purse('1')[0], 500); self.assertEqual(self.s.purse('2')[0], 0)
        self.down = {'InitTxn'}
        with self.assertRaises(Refused): self.s.order('2', {'offer': 1, 'cents': 199})
        self.assertEqual(self.s.db.execute("select count(*) from orders where state='open'").fetchone()[0], 1)   # Steam may still ask them
        self.down = set(); self.country = None
        with self.assertRaises(Refused): self.s.order('2', {'offer': 1, 'cents': 199})

    def test_one_odd_order(self):
        self.till(); a, b = (self.s.order(i, {'offer': 1, 'cents': 199})['order'] for i in '12'); self.orders[a] = {'orderid': a, 'steamid': '1', 'items': [{}]}; self.orders[b]['status'] = 'Approved'
        self.now += 60; self.s.look_at_orders(); self.assertEqual(self.s.purse('2')[0], 500); self.orders[a]['status'] = 'Succeeded'; self.orders[b]['status'] = 'Refunded'; self.s.db.execute('delete from orders where id=?', (int(a),)); self.s.take_back(); self.assertEqual(self.s.purse('2')[0], 0)
        self.till(); [self.s.order('1', {'offer': 1, 'cents': 199}) for _ in range(2)]
        with self.assertRaises(Refused): self.s.order('1', {'offer': 1, 'cents': 199}); self.s.order('1', {'offer': 1, 'cents': 199})

    def test_helpers_from_outside(self):
        """Accounts that know the number of a match but are not in the game: they end nothing, take nothing and see nothing"""
        for i in ('1', '2', '3', '7', '8', '9', '10'): self.s.login('dev:' + i)
        m = self.s.start('1', {'mode': 'tdm', 'map': 'X', 'who': ['1', '2', '3']})['match']; crowd = ('7', '8', '9', '10')
        for i in ('2', '3', *crowd): self.s.join(i, {'match': m, 'who': ['7', '8']})   # only the host's word counts
        self.now += 300
        for i in ('1', '2', '3'): self.s.join(i, {'match': m})
        report = lambda ids: {'match': m, 'bots': [0] * 4, 'people': [line(i, (9, 0, 0, 2)) for i in ids]}
        for i in crowd:
            with self.assertRaises(Refused): self.s.report(i, report(crowd))
            with self.assertRaises(Refused): self.s.guns(i, {'match': m})
        self.assertEqual(set(self.s.guns('2', {'match': m})['players']), {'1', '2', '3'})
        for i in '123': self.s.report(i, report('123'))
        self.assertTrue(all(self.s.result(i, m)['earned'] > 0 for i in '123')); self.assertEqual(self.s.result('7', m)['why'], 'not in it'); self.assertEqual(self.s.db.execute('select count(*) from reports').fetchone()[0], 0)

    def test_two_places_at_once(self):
        for i in '12': self.s.login('dev:' + i)
        a = self.s.start('1', {'mode': 'ffa', 'map': 'X'})['match']; self.s.join('2', {'match': a}); b = self.s.start('2', {'mode': 'ffa', 'map': 'X'})['match']
        self.assertEqual(self.s.there(a)[1], {'1'}); self.assertEqual(self.s.there(b)[1], {'2'})

    def test_slips_in_the_rules(self):
        good = self.s.rules; levels.check(good)
        for bad in ({'crates': {'standard': {'name': 'x', 'price': 100, 'odds': [50, 50, 1, 0]}}}, {'crates': {'standard': {'name': 'x', 'price': 0, 'odds': [100, 0, 0, 0]}}}, {'task_coins': [1]}):
            with self.assertRaises(SystemExit): levels.check({**good, **bad})

    def test_no_brass_for_nothing(self):
        self.s.login('dev:1'); all_ = self.s.unseen('1', 'standard') + 1; self.s.db.execute('update packs set have=? where player=?', (all_ - 1, '1')); self.pay(1000)
        self.assertEqual(self.buy()['crates'][0]['unseen'], 0)
        with self.assertRaises(Refused): self.buy()
        self.assertEqual(self.s.packs('1')['coins'], 900)

    def test_a_day_in_one_match(self):
        """Alone with bots nobody else can tell what happened. A game that claims 500 kills in two minutes still gets no more than somebody very fast"""
        self.plan(('kills', 31, 300), ('ak.kills', 31, 600), ('heads', 31, 1000))
        r = self.play(['1'], bots=5, numbers={'1': (500, 0, 0, 2, {'ak': [500, 500]})}, minutes=2, of=1)['1']; self.assertEqual((r['finished'], r['packs']['coins']), ([], 0)); self.assertEqual([t['done'] for t in r['packs']['day']['tasks']], [16, 16, 16])

    def test_brass_of_long_ago(self):
        self.pay(70, why='task/1/0'); self.pay(60, why='task/1/1'); self.buy(); self.now += 61 * 86400; self.pay(20, why='task/62/0'); self.s.tidy(); self.assertEqual(self.s.purse('1'), (50, 1))
        self.now += 61 * 86400; self.s.tidy(); self.assertEqual(self.s.purse('1'), (50, 1)); self.assertEqual(self.s.db.execute('select count(*) from coins').fetchone()[0], 2)

    def test_older_data(self):
        self.s.db.execute('drop table finished'); self.s.db.execute('create table finished(match text not null, player text not null, at integer not null, name text not null, xp integer not null, primary key(match, player, at))'); self.s.db.execute('drop table coins')
        self.s.db.close(); self.s = Levels(self.folder, dev=True, unlocks=self.s.unlocks); self.plan(('kills', 1, 300)); self.assertEqual(self.play(['1', '2'])['1']['finished'][0]['coins'], 20)

    def test_nobody_wins_for_a_lie(self):
        r = self.play(['1', '2', '3'], says={'1': {'1': (90, 0, 0, 2)}})['1']; self.assertEqual((r['packs']['have'], r['packs']['day']['tasks'][0]['done']), (1, 0))

    def test_only_headshots_open_it(self):
        self.play(['1', '2'], numbers={'1': (40, 0, 5, 2, {'ak': [40, 29]})}, minutes=20); self.now += 100
        r = self.play(['1', '2'], numbers={'1': (10, 0, 5, 2, {'ak': [10, 0]})})['1']; self.assertNotIn('MuzzleBrake_04', r['guns']['ak']['open'])
        r = self.play(['1', '2'], numbers={'1': (10, 0, 5, 2, {'ak': [10, 1]})})['1']; self.assertIn('MuzzleBrake_04', r['guns']['ak']['open'])
        self.assertIn('MuzzleBrake_04', {o['id'] for n in r['news'] for o in n['opened']}); self.assertNotIn('Canted_Dot', r['guns']['ak']['open'])

    def test_host_asks_for_guns(self):
        self.play(['1', '2'], numbers={'1': (12, 0, 5, 2, {'ak': [12, 9]})})
        for i in '39': self.s.login('dev:' + i)
        m = self.s.start('3', {'mode': 'ffa', 'map': 'X'})['match']
        with self.assertRaises(Refused): self.s.guns('3', {'match': m, 'id': '1'})   # not in it yet
        self.s.join('1', {'match': m})
        self.assertEqual(self.s.guns('3', {'match': m, 'id': '1'})['guns']['ak']['heads'], 9)
        for who in '19':
            with self.assertRaises(Refused): self.s.guns(who, {'match': m, 'id': '1'})   # only the host
        with self.assertRaises(Refused): self.s.guns('3', {'match': 'x', 'id': '1'})

    def test_gun_liar(self):
        true = {'1': (10, 2, 5, 2, {'ak': [10, 1]})}
        r = self.play(['1', '2', '3'], numbers=true, says={'1': {'1': (10, 2, 5, 2, {'ak': [10, 10]})}})['1']
        self.assertEqual((r['earned'], r['why'], r['guns']), (0, 'no match', {}))
        r = self.play(['1', '2', '3'], numbers=true, says={'3': {'1': (10, 2, 5, 2)}})['1']   # came late, did not see every kill
        self.assertEqual((r['earned'], r['guns']['ak']['kills']), (2150, 10))

    def test_gun_limits(self):
        r = self.play(['1'], bots=5, numbers={'1': (500, 0, 0, 2, {'ar': [500, 500]})})['1']
        self.assertEqual(r['earned'], 4500); self.assertLess(r['guns']['ar']['kills'], 70)

    def test_late(self):
        r = self.play(['1', '2', '3'], late='3', numbers={'3': (2, 0, 1, 2)}); self.assertEqual(r['3']['earned'], 950)

    def test_strangers(self):
        self.s.login('dev:1'); self.s.login('dev:9'); m = self.s.start('1', {'mode': 'ffa', 'map': 'X'})['match']
        ok = {'match': m, 'bots': [0] * 4, 'people': [{'id': '1', 'kills': 1, 'assists': 0, 'deaths': 0, 'won': 0}]}
        with self.assertRaises(Refused): self.s.report('9', ok)
        for bad in ({'kills': -1}, {'kills': 1.5}, {'kills': True}, {'kills': 10 ** 9}, {'id': "1' or 1"}, {'won': 3}, {'guns': {'ak': [2, 0]}}, {'guns': {'ak': [1, 2]}}, {'guns': {'bfg': [1, 0]}}, {'guns': {'ak': 1}}, {'guns': []}):
            with self.assertRaises(Refused): self.s.report('1', {**ok, 'people': [{**ok['people'][0], **bad}]})
        self.now += 300; self.s.report('1', ok)
        with self.assertRaises(Refused): self.s.report('1', ok)      # only once
        with self.assertRaises(Refused): self.s.join('9', {'match': m})
        with self.assertRaises(Refused): self.s.who('nonsense')
        self.s.dev = False
        with self.assertRaises(Refused): self.s.login('dev:1')

    def test_backup(self):
        self.play(['1', '2']); open(os.path.join(self.folder, 'backups', 'old.db.part'), 'w').close(); token = self.s.login('dev:1')['token']; name = self.s.backup()
        self.assertEqual([f for f in os.listdir(self.folder + '/backups') if f.endswith('.part')], []); self.assertNotIn(token.encode(), gzip.open(name).read())
        with gzip.open(name) as a, open(self.folder + '/again.db', 'wb') as b: shutil.copyfileobj(a, b)
        c = sqlite3.connect(self.folder + '/again.db')
        self.assertEqual(c.execute('select id,xp from players order by id').fetchall(), [('1', 2100), ('2', 2100)])
        self.assertEqual(c.execute('select count(*) from sessions').fetchone()[0], 0); c.close()

    def test_backups_kept(self):
        start = levels.time.gmtime; levels.time.gmtime = lambda: start(self.now)
        try:
            for _ in range(24 * 70): self.now += 3600; open(os.path.join(self.folder, 'backups', levels.time.strftime('levels-%Y%m%d-%H.db.gz', start(self.now))), 'w').close()
            self.s.backup(); n = len(os.listdir(self.folder + '/backups')); self.assertTrue(100 <= n <= 110, n)
        finally: levels.time.gmtime = start

    def open_match(self, ids):
        for i in ids: self.s.login('dev:%s' % i)
        m = self.s.start(ids[0], {'mode': 'tdm', 'map': 'Teams'})['match']
        for i in ids[1:]: self.s.join(i, {'match': m})
        return m

    def pass_time(self, m, seconds, there):
        """Those in there say every minute that they are, and the server looks round"""
        for _ in range(int(seconds / 10)):
            self.now += 10
            if _ % 6 == 5:
                for i in there: self.s.join(i, {'match': m})
            for x, in self.s.db.execute('select id from matches where settled is null and first_report is not null').fetchall(): self.s.ready(x)

    def tell(self, m, who, about, bots=0, n=(10, 2, 5, 2)):
        self.s.report(who, {'match': m, 'bots': [0, bots, 0, 0], 'people': [line(i, n) for i in about]})

    def test_report_too_early(self):
        ids = list('12345678'); m = self.open_match(ids); self.pass_time(m, 300, ids)
        self.tell(m, '8', '8', n=(50, 0, 0, 2)); self.pass_time(m, 300, ids[:7])
        self.assertFalse(self.s.result('1', m)['ready']); self.s.login('dev:9'); self.s.join('9', {'match': m})   # it goes on for all others
        for i in ids[:7]: self.tell(m, i, ids[:7])
        self.pass_time(m, 30, []); self.assertEqual([self.s.result(i, m)['earned'] for i in ids], [2100] * 7 + [0])

    def test_two_friends_too_early(self):
        ids = list('123456'); m = self.open_match(ids); self.pass_time(m, 180, ids)
        for i in '56': self.tell(m, i, '56', n=(60, 0, 0, 2))
        self.pass_time(m, 420, ids[:4])
        for i in ids[:4]: self.tell(m, i, ids[:4])
        self.pass_time(m, 30, []); self.assertEqual([self.s.result(i, m)['earned'] for i in ids], [2100] * 4 + [0, 0])

    def test_most_have_left(self):
        ids = list('1234567'); m = self.open_match(ids); self.pass_time(m, 300, ids); self.pass_time(m, 300, '123')
        for i in '123': self.tell(m, i, '123')
        self.pass_time(m, 10, ''); self.assertEqual([self.s.result(i, m)['earned'] for i in '123'], [2100] * 3)   # at once, not an hour later
        m = self.open_match('12'); self.pass_time(m, 600, '12'); self.tell(m, '1', '12')
        self.pass_time(m, 100, ''); self.assertFalse(self.s.result('1', m)['ready']); self.pass_time(m, 60, '')
        self.assertEqual((self.s.result('1', m)['why'], self.s.result('2', m)['why']), ('unconfirmed', 'left'))

    def test_many_matches_at_once(self):
        all = [self.open_match('1') for _ in range(50)]; self.now += 600
        for m in reversed(all): self.tell(m, '1', '1', n=(500, 0, 0, 2)); self.now += 1
        r = self.s.show('1'); self.assertEqual((r['xp'], r['stats']['matches'], r['stats']['wins']), (4500, 1, 1))
        with self.assertRaises(Refused):
            for _ in range(200): self.open_match('1')

    def test_guns_nobody_else_saw(self):
        r = self.play(['1', '2', '3'], numbers={'1': (10, 2, 5, 2)}, says={'1': {'1': (10, 2, 5, 2, {'ak': [10, 10]})}})['1']
        self.assertEqual((r['earned'], r['why'], r['guns']), (2100, 'ok', {}))

        r = self.play(['1', '2'], numbers={'1': (10, 2, 5, 2)}, says={'1': {'1': (10, 2, 5, 2, {'ak': [10, 1]})}})['1']   # the other came late: as good as alone
        self.assertEqual((r['why'], r['guns']['ak']['kills']), ('ok', 10))

    def test_bots_liar(self):
        ids = list('12345'); m = self.open_match(ids); self.pass_time(m, 600, ids)
        for i in ids: self.tell(m, i, ids, bots=40 if i == '3' else 0)
        self.assertEqual(self.s.result('1', m)['earned'], 2100)

    def test_strangers_are_not_kept(self):
        everybody = ['1'] + [str(n) for n in range(100, 139)]; m = self.open_match('12'); self.tell(m, '1', everybody); self.assertLess(len(self.s.db.execute('select body from reports').fetchone()[0]), 100)
        self.s.db.execute('delete from reports'); self.s.db.execute('delete from joined'); self.s.db.execute('delete from matches')
        m = self.open_match('1'); self.now += 600; self.tell(m, '1', everybody); self.open_match('1'); self.now += 3 * 86400; self.s.tidy()
        self.assertEqual([self.s.db.execute('select count(*) from ' + x).fetchone()[0] for x in ('reports', 'matches', 'joined', 'earned')], [0, 1, 1, 1])

    def test_switched_off_meanwhile(self):
        ids = list('123'); m = self.open_match(ids); self.pass_time(m, 300, ids); self.tell(m, '3', '3'); self.now += 200
        self.s.db.close(); self.s = Levels(self.folder, dev=True, rules={'bots_share': BOTS}); self.pass_time(m, 100, '12'); self.assertFalse(self.s.result('1', m)['ready'])
        for i in '12': self.tell(m, i, '12')
        self.pass_time(m, 10, ''); self.assertEqual(self.s.result('1', m)['why'], 'ok')

    def test_bots_by_strength(self):
        self.s.rules['bots_share'] = levels.RULES['bots_share']; got = []
        for kind in range(4):
            r = self.play(['1'], bots=[8 * (k == kind) for k in range(4)], of=kind + 1, numbers={'1': (100, 0, 0, 0, {'ar': [100, 20]}, {'ar': [10000 * (k == kind + 1) for k in range(5)]})}, minutes=30)['1']
            g = r['guns']['ar']; got.append((round(g['kills'] - sum(x[0] for x in got)), round(g['heads'] - sum(x[1] for x in got)), round(g['damage'] - sum(x[2] for x in got)))); self.now += 90000
        self.assertEqual(got, [(30, 6, 3000), (50, 10, 5000), (70, 14, 7000), (80, 16, 8000)])
        r = self.play(['1', '2', '3'], bots=[0, 0, 0, 4], numbers={'1': (20, 0, 0, 0, {'ak': [[10, 0, 0, 0, 10], [0] * 5]})})['1']   # each kill for itself
        self.assertEqual(r['guns']['ak']['kills'], 18)

    def test_alone_nobody_is_a_player(self):
        self.s.rules['bots_share'] = levels.RULES['bots_share']
        r = self.play(['1'], bots=[8, 0, 0, 0], numbers={'1': (10, 0, 0, 0, {'ar': [10, 0]}, {'ar': [1000, 0, 0, 0, 0]})})['1']; self.assertEqual((r['guns']['ar']['kills'], r['guns']['ar']['damage']), (3, 300))

    def test_damage(self):
        hit = lambda n: (10, 2, 5, 2, {'ak': [10, 1]}, {'ak': [n, 0, 0, 0, 0], 'glock': [40, 0, 0, 0, 0]})
        r = self.play(['1', '2', '3'], numbers={'1': hit(2600)}, says={'2': {'1': hit(2550)}, '1': {'1': hit(150000)}})['1']   # one a moment late, one lying
        self.assertEqual((r['why'], r['guns']['ak']['damage'], r['guns']['glock']['damage'], r['guns']['glock']['kills']), ('ok', 2600, 40, 0))
        self.assertIn('Reddot_01', r['guns']['ak']['open']); self.assertNotIn('Reddot_04', r['guns']['ak']['open']); self.assertEqual([n['gun'] for n in r['news']], ['ak'])
        r = self.play(['1'], bots=5, numbers={'1': (0, 0, 0, 0, {}, {'ar': [0, 0, 200000, 0, 0]})})['1']; self.assertEqual(r['guns']['ar']['damage'], 6000)   # no more than anybody can do in the time
        for bad in ([], {'ak': 5}, {'ak': [1, 2]}, {'bfg': [0] * 5}, {'ak': [-1, 0, 0, 0, 0]}):
            m = self.open_match('4')
            with self.assertRaises(Refused): self.s.report('4', {'match': m, 'bots': [0] * 4, 'people': [{**line('4', (0, 0, 0, 0)), 'damage': bad}]})

    def test_older_file(self):
        self.play(['1', '2'], numbers={'1': (12, 0, 5, 2, {'ak': [12, 9]})}); self.s.db.execute('alter table guns drop column damage'); self.s.db.close()
        self.s = Levels(self.folder, dev=True); self.assertEqual((self.s.show('1')['guns']['ak']['kills'], self.s.show('1')['guns']['ak']['damage']), (12, 0))

    def test_curve(self):
        self.assertEqual(self.s.level(0), (1, 0, 1000)); self.assertEqual(self.s.level(999)[0], 1); self.assertEqual(self.s.level(1000), (2, 0, 1250)); self.assertEqual(self.s.level(10 ** 9), (50, 0, 0))


if __name__ == '__main__': unittest.main()
