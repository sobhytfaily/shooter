"""Brass for money out of the Steam wallet. Steam asks the player, takes the money and tells us; no card and no address ever comes here.
Closed until rules.json says otherwise. With 'sandbox' Steam only pretends, so then nobody but the testers sees it.
https://partner.steamgames.com/doc/features/microtransactions/implementation"""
import contextlib, json, re, secrets, threading, time, urllib.parse, urllib.request

APP = 4797420
RULES = {
    'open': False, 'sandbox': True, 'testers': [],   # testers: Steam numbers of those who see it before everybody else
    'offers': [{'id': 1, 'brass': 500, 'cents': 199}, {'id': 2, 'brass': 1100, 'cents': 399}, {'id': 3, 'brass': 3000, 'cents': 999}, {'id': 4, 'brass': 6500, 'cents': 1999}],
    'currency': 'USD',
    'not_in': ['BE', 'BR', 'NL'],   # brass opens packs with a random camo: not sold for money where that is forbidden or in doubt
    'orders_a_day': 10,
}
SCHEMA = '''
create table if not exists orders(id integer primary key, player text not null, offer integer not null, brass integer not null, cents integer not null, state text not null, made real not null, done real, asked real not null default 0);
create index if not exists orders_by on orders(player, made);
create table if not exists notes(name text primary key, body text not null);
'''
BACK = {'Refunded', 'PartialRefund', 'Chargedback', 'RefundedSuspectedFraud', 'RefundedFriendlyFraud'}


class Refused(Exception):
    def __init__(self, code, text):
        super().__init__(text); self.code = code


class Shop:
    """Part of Levels. An order is new, then open (Steam asks the player), then paid or failed; paid ones can come back"""
    paying, busy = threading.BoundedSemaphore(10), set()

    def offers(self, player):
        shop = self.rules['shop']
        return [{**o, 'currency': shop['currency']} for o in shop['offers']] if player in shop['testers'] or shop['open'] and not shop['sandbox'] else []

    def steam(self, what, version, post=False, **say):
        """One question to Steam's billing. Refused when it says no, says nothing, or says something odd"""
        if not self.steam_key: raise Refused(503, 'no steam key')
        address = f"https://partner.steam-api.com/ISteamMicroTxn{'Sandbox' if self.rules['shop']['sandbox'] else ''}/{what}/v{version}/"
        say = urllib.parse.urlencode({'key': self.steam_key, 'appid': APP, **say})
        try:
            with urllib.request.urlopen(address if post else address + '?' + say, data=say.encode() if post else None, timeout=10) as answer: said = json.load(answer)['response']
            if said.get('result') == 'OK': return said.get('params') or {}
            print('steam says no to', what, (said.get('error') or {}).get('errorcode'), flush=True)
        except Exception as e:
            print('steam did not answer', what, type(e).__name__, flush=True)   # never the address: the key is in it
            raise Refused(503, 'steam does not answer') from None
        raise Refused(502, 'steam says no')

    def order(self, player, body):
        """Asks Steam to ask the player. What it costs and what it brings is our list, not what the game says"""
        with self.lock:
            offer = next((o for o in self.offers(player) if o['id'] == body.get('offer')), None)
            if not offer: raise Refused(404, 'not for sale')
            if body.get('cents') != offer['cents']: raise Refused(409, 'look again')
            now = time.time()
            if self.db.execute("select 1 from orders where player=? and state='back'", (player,)).fetchone(): raise Refused(403, 'an order was taken back')   # state 'forgiven' by hand lets them buy again
            if self.db.execute("select count(*) from orders where player=? and state in ('new','open') and made>?", (player, now - 600)).fetchone()[0] >= 3: raise Refused(429, 'one after the other')
            if self.db.execute('select count(*) from orders where player=? and made>?', (player, now - 86400)).fetchone()[0] >= self.rules['shop']['orders_a_day']: raise Refused(429, 'enough for today')
            number = secrets.randbits(62) + 1
            self.db.execute('insert into orders(id,player,offer,brass,cents,state,made) values(?,?,?,?,?,?,?)', (number, player, offer['id'], offer['brass'], offer['cents'], 'new', now))
        asked = False
        try:
            with self.turn():
                who = self.steam('GetUserInfo', 2, steamid=player)
                if str(who.get('status', '')).startswith('Locked'): raise Refused(403, 'steam does not let you buy')
                if not who.get('country') or who['country'] in self.rules['shop']['not_in']: raise Refused(451, 'not sold in your country')
                asked = True
                self.steam('InitTxn', 3, True, orderid=number, steamid=player, itemcount=1, language='en', currency=offer['currency'], usersession='client',
                           **{'itemid[0]': offer['id'], 'qty[0]': 1, 'amount[0]': offer['cents'], 'description[0]': f"{offer['brass']:,} brass", 'category[0]': 'brass'})
        except Refused as no:
            self.mark(number, 'open' if asked and no.code == 503 else 'failed'); raise   # no answer: Steam may still ask the player, so it is looked at later. Nobody is charged for an order that is never finished
        self.mark(number, 'open')
        return {'order': str(number)}

    @contextlib.contextmanager
    def turn(self):
        """Not everybody asks Steam at the same time, and nobody waits long for it"""
        if not self.paying.acquire(timeout=3): raise Refused(503, 'busy')
        try: yield
        finally: self.paying.release()

    def mark(self, number, state):
        with self.lock: self.db.execute("update orders set state=?, done=? where id=? and state in ('new','open')", (state, None if state == 'open' else time.time(), number))

    def paid(self, player, body):
        """The game asks how its order is doing"""
        number = body.get('order')
        if not isinstance(number, str) or not re.fullmatch(r'[0-9]{1,19}', number): raise Refused(400, 'bad order')
        with self.lock: row = self.db.execute('select id from orders where id=? and player=?', (int(number), player)).fetchone()
        if not row: raise Refused(404, 'no such order')
        state = self.finish(row[0])
        with self.lock: return {'state': state, **self.show(player)}

    def finish(self, number):
        """Looks what Steam says about an order. Only Steam's own word brings brass, and every order only once"""
        with self.lock:
            player, offer, brass, state, made = self.db.execute('select player,offer,brass,state,made from orders where id=?', (number,)).fetchone()
            if state != 'open' or number in self.busy: return state
            self.busy.add(number)
            self.db.execute('update orders set asked=? where id=?', (time.time(), number))
        try:
            with self.turn(): said = self.steam('QueryTxn', 3, orderid=number)
            items = said.get('items') or []
            if isinstance(items, dict): items = items.get('item') or []
            if isinstance(items, dict): items = [items]
            if str(said.get('orderid')) != str(number) or str(said.get('steamid')) != player or [(int(i['itemid']), int(i['qty'])) for i in items] != [(offer, 1)]:
                print('order', number, 'is not what steam knows', flush=True); return state
            status = said.get('status')
            if status == 'Approved':
                with self.turn(): self.steam('FinalizeTxn', 2, True, orderid=number)   # now the money moves. Should the answer get lost, the next look says Succeeded
                status = 'Succeeded'
            if status == 'Succeeded': self.bring(number, player, offer, brass); return 'paid'
            if status == 'Failed' or status in BACK or made < time.time() - 86400:   # Steam itself says that nothing was paid
                self.mark(number, 'failed'); return 'failed'
            return state
        except Refused as no:   # asked again later, unless Steam does not know it at all
            if no.code != 502 or made > time.time() - 86400: return state
            self.mark(number, 'failed'); return 'failed'
        finally:
            with self.lock: self.busy.discard(number)

    def bring(self, number, player, offer, brass):
        with self.lock:
            self.db.execute('begin')
            try:
                self.db.execute('insert or ignore into coins values(?,?,?,?,?)', (player, f'steam/{number}', str(offer), brass, time.time()))
                self.db.execute("update orders set state='paid', done=? where id=?", (time.time(), number))
                self.db.execute('commit')
            except BaseException: self.db.execute('rollback'); raise
        print('order', number, 'paid', brass, flush=True)

    def take_back(self):
        """Steam's own list. Refunds and stolen cards: the brass goes again, even if it is spent already. And what was paid but never arrived here, or was lost with an old copy, is made good"""
        with self.lock:
            since = self.db.execute("select body from notes where name='report'").fetchone()
            first = self.db.execute('select min(made) from orders').fetchone()[0]
            if not first: return
        since = since[0] if since else time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime(first - 3600))
        orders = self.steam('GetReport', 5, type='GAMESALES', time=since, maxresults=5000).get('orders') or []
        if isinstance(orders, dict): orders = orders.get('order') or []
        for each in orders:
            try: self.settle_with_steam(each)
            except Exception as e: print('an order in the report:', repr(e), flush=True)   # the others still count
        if orders:
            with self.lock: self.db.execute("insert or replace into notes values('report',?)", (max(str(o.get('time', '')) for o in orders),))

    def settle_with_steam(self, each):
        number, status = int(each['orderid']), each.get('status')
        with self.lock:
            row = self.db.execute('select player,offer,brass,state from orders where id=?', (number,)).fetchone()
            if status in BACK and row and row[3] == 'paid':
                self.db.execute('begin')
                try:
                    self.db.execute('insert or ignore into coins values(?,?,?,?,?)', (row[0], f'back/{number}', str(row[1]), -row[2], time.time()))
                    self.db.execute("update orders set state='back', done=? where id=?", (time.time(), number))
                    self.db.execute('commit')
                except BaseException: self.db.execute('rollback'); raise
                print('order', number, 'came back', flush=True)
            elif status == 'Succeeded' and (not row or row[3] in ('new', 'open', 'failed')):
                if not row:   # it was here once: Steam knows who and what
                    items = each.get('items') or []
                    if isinstance(items, dict): items = items.get('item') or []
                    if isinstance(items, dict): items = [items]
                    offer = next(o for o in self.rules['shop']['offers'] if o['id'] == int(items[0]['itemid'])); row = (str(int(each['steamid'])), offer['id'], offer['brass'], 'open')
                    self.db.execute('insert into orders(id,player,offer,brass,cents,state,made) values(?,?,?,?,?,?,?)', (number, *row[:3], offer['cents'], 'open', time.time()))
                self.bring(number, *row[:3])

    def look_at_orders(self):
        """Orders whose game was closed in between"""
        with self.lock:
            now = time.time()
            self.db.execute("update orders set state='failed', done=? where state='new' and made<?", (now, now - 3600))
            waiting = self.db.execute("select id from orders where state='open' and made<? order by asked limit 50", (now - 30,)).fetchall()
        for number, in waiting:   # whoever was not asked about for the longest time first
            try: self.finish(number)
            except Exception as e: print('order', number, repr(e), flush=True)

    def shop_round(self):
        hour = 0
        while True:
            time.sleep(20)
            try: self.look_at_orders()
            except Exception as e: print('shop round:', type(e).__name__, flush=True)
            if int(time.time() // 3600) == hour: continue
            hour = int(time.time() // 3600)
            try: self.take_back()
            except Exception as e: print('shop report:', type(e).__name__, flush=True)
