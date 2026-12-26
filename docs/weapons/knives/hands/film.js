// node film.js knife out.mp4 "slash_left@0.3 slash_right@0.72 stab@1.4 inspect@2.4" [seconds]: plays moves one after the other as FKnifeHands::Tick does and films them, both hands.
// A mark behind the time: ! it meets a body, # it meets a wall. env: W, H, FPS, SLOW (2 = half as fast), EVERY + SHEET (picture strip instead), FROM, TO, COLS, ZOOM, AX, AY, NOTE=1 prints what is wrong
const C = require('./core.js'), Kn = require('./knives.js'), Hd = require('./hand.js'), Fit = require('./fit.js'), Pa = require('./hand_path.js'), V = require('./view.js'), cp = require('child_process'), { fs, add, sub, mul, dot, len, lerp, clamp, Q, X, D } = C;
const DIR = __dirname + '/../../../../Saved/Knives/', FF = 'C:/Program Files/Topaz Labs LLC/Topaz Video/ffmpeg.exe', HIT = { slash_left: .13, slash_right: .13, stab: .2, backstab: .33 }, NEXT = { slash_left: .42, slash_right: .42, stab: .85, backstab: 1.05 };
const smooth = (a, b, x) => { const u = clamp((x - a) / (b - a)); return u * u * (3 - 2 * u); };
/** Everything about every picture: hands, knife, fingers. seq: [{ t, move, met }] */
function play(knife, seq, seconds, fps = 60) {
	const M = require('./make.js'), H = M.holdOf(knife), any = M.ALL.any, own = M.ALL[knife] || { moves: {} }, hold = H.h, held = { at: H.place.p, q: H.place.q, j: [0, 0], curls: H.curls, thumb: H.thumb, free: false }, N = H.N;
	const find = m => { const base = m.replace(/\d$/, ''), o = own.moves[base] ? own : any; return o.moves[m] || o.moves[base]; }, plans = {}, chans = {};
	const rows = m => plans[m] === undefined ? plans[m] = fs.existsSync(`${DIR}plans/${knife}_${m}.json`) ? JSON.parse(fs.readFileSync(`${DIR}plans/${knife}_${m}.json`)) : null : plans[m];
	const count = m => { const o = own.moves[m] ? own : any; let n = 1; while (o.moves[m + (n + 1)]) n++; return n; }, turns = {};
	const mix = (a, b, u) => ({ at: lerp(a.at, b.at, u), q: Q.slerp(a.q, b.q, u), j: a.j.map((x, i) => x + (b.j[i] - x) * u), curls: a.curls.map((c, f) => c.map((x, i) => x + ((b.curls[f][i] || 0) - x) * u)), thumb: lerp(a.thumb, b.thumb, u), free: b.free });
	const at = (m, t) => { const V = m ? (chans[m] || (chans[m] = Pa.channels(hold, find(m))))(t) : new Array(32).fill(0), R = m && rows(m); let g = held; if (R && R.length > 1) { const x = clamp(t * 60, 0, R.length - 1), i = Math.min(Math.floor(x), R.length - 2); g = mix(R[i], R[i + 1], x - i); } return { V, g }; };
	const wr = Pa.weight(), wl = Pa.weight(7.5, 5.2), out = [], dt = 1 / fps; let shown = null, began = 0, since = 9, over = .1, now = at(null, 0), then = now, from = null, met = 9, hard = 0, steel = null, was = [0, 0, 0], k = 0;
	seq = seq.map(s => ({ ...s, move: /\d$/.test(s.move) ? s.move : (() => { const n = turns[s.move] = (turns[s.move] || 0) + 1, c = count(s.move), v = (n - 1) % c; return v ? s.move + (v + 1) : s.move; })() }));
	for (let i = 0; i < seconds * fps; i++) { const t = i * dt; let isNew = false;
		if (k < seq.length && t >= seq[k].t - 1e-6) { then = now; shown = seq[k]; began = shown.t; k++; isNew = true; const b = shown.move.replace(/\d$/, ''); over = b === 'draw' ? 0 : HIT[b] ? .07 : .16; met = 9; }
		else if (shown && t - began >= find(shown.move).L) { then = now; shown = null; isNew = true; over = .22; }
		const T = shown ? t - began : 0, base = shown && shown.move.replace(/\d$/, ''), mv = shown && find(shown.move);
		if (shown && shown.met && HIT[base] && T >= HIT[base] && T - dt < HIT[base]) { met = 0; hard = shown.met === '!' ? /stab/.test(base) ? .07 : .045 : .05; wr.v = mul(wr.v, shown.met === '!' ? .35 : -.25); wr.s = mul(wr.s, shown.met === '!' ? .4 : -.3); }
		met += dt; const late = hard * smooth(0, hard, met) * (1 - smooth(hard, hard + .22, met)), G = at(shown && shown.move, Math.max(0, T - late)); if (isNew) { const F = at(shown && shown.move, T); from = then.V.map((x, c) => x - F.V[c]); since = 0; } else since += dt;
		now = { V: G.V.slice(), g: G.g }; if (since < over) { const l = 1 - smooth(0, over, since); now.V = now.V.map((x, c) => x + from[c] * l); now.g = mix(then.g, now.g, 1 - l); }
		const h = Pa.hands(hold, now.V), g = now.g; if (isNew && base === 'draw') wr.on = wl.on = false; [wr.arm, wr.wrist] = mv && mv.weight || [9, 6.2];
		let pull = [0, 0, 0]; if (steel && !isNew && wr.on) { const r = Q.vec(Q.mul(g.q, Q.inv(steel.q))), big = len(r) / dt / D, s = mul(r, Math.min(1, 2400 / Math.max(big, 1e-6)) / dt); if (!g.free) { wr.s = sub(wr.s, mul(Q.rot(wr.q, sub(s, was)), .2)); pull = mul(Q.rot(wr.q, Q.rot(g.q, [0, 1, 0])), Math.min(big / 1100, 1) * 1.1); } was = s; } steel = g;
		wr.follow(add(h.p, pull), h.q, dt); wl.follow(h.left.p, h.left.q, dt);
		const R = { q: wr.q, p: sub(wr.p, Q.rot(wr.q, held.at)) }, L = { q: wl.q, p: sub(wl.p, Q.rot(wl.q, Pa.PALM_AT)), curls: h.left.curls, thumb: h.left.thumb };
		out.push({ t, move: shown && shown.move, T, R, L, g, view: h.view, bend: V.forearm(R).bend, bendLeft: V.forearm(L).bend }); }
	return { rows: out, N, H, hold };
}
/** Into the cell x0 y0 w h of a picture. A plain room behind it, so that what the view does is seen */
function shot(P, x0, y0, w, h, F, r, cam) {
	const f = w / 2 / Math.tan(37 * D), cx = x0 + w / 2 - Math.tan(r.view[1] * D) * f, cy = y0 + h / 2 + Math.tan(r.view[0] * D) * f, ro = r.view[2] * D, c = Math.cos(ro), s = Math.sin(ro);
	for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) { const X1 = (x - cx) * c + (y - cy) * s, Y = -(x - cx) * s + (y - cy) * c, i = (y * P.w + x) * 3; let v; if (Y < f * .05) { const a = X1 / f * 6, b = Y / f * 6; v = 92 - (Math.abs(a - Math.round(a)) < .012 || Math.abs(b - Math.round(b)) < .012 ? 14 : 0); } else { const z = 1 / (Y / f), a = X1 / f * z * 1.2; v = 74 + 10 * Math.min(1, z / 20) - (Math.abs(a - Math.round(a)) < .02 * Math.min(z / 4, 2) || Math.abs(z - Math.round(z)) < .04 ? 9 : 0); } P.c[i] = v * .93; P.c[i + 1] = v; P.c[i + 2] = v * 1.1; P.z[y * P.w + x] = 1e9; }
	const K = Fit.stand(F.N, { q: r.g.q, p: r.g.at, s: F.H.place.s }, r.g.j), n = P.tri; P.tri = (a, b, c, ...o) => { if (a[2] > 1 && b[2] > 1 && c[2] > 1) n.call(P, a, b, c, ...o); };
	V.drawLeft(P, x0, y0, w, h, { ...r.L, B: Hd.pose(r.L.curls, r.L.thumb) }, cam); V.draw(P, x0, y0, w, h, K, Hd.pose(r.g.curls, r.g.thumb, F.hold.slim || 1), r.R, { eye: true, fov: 66, ...cam }); P.tri = n;
}
module.exports = { play, shot };
if (require.main === module) {
	const [knife, out, text, secs] = process.argv.slice(2), E = process.env, seq = text.trim().split(/\s+/).filter(x => x !== '-').map(x => { const m = x.match(/^([a-z_0-9]+)@([\d.]+)([!#]?)$/); return { move: m[1], met: m[3], t: +m[2] }; }), fps = +(E.FPS || 60), F = play(knife, seq, +secs || seq[seq.length - 1].t + 1.6, fps), cam = { eye: true, zoom: +(E.ZOOM || 1), ax: +(E.AX || 0), ay: +(E.AY || 0) };
	const list = F.rows.filter(r => r.t >= +(E.FROM || 0) && r.t <= +(E.TO || 1e9)), W = +(E.W || 960), H = +(E.H || 540), bad = F.rows.filter(r => r.bend > 24.5 || r.bendLeft > 24.5);
	console.log(knife, F.rows.length, 'pictures; wrist most', Math.max(...F.rows.map(r => r.bend)).toFixed(0), 'left', Math.max(...F.rows.map(r => r.bendLeft)).toFixed(0), bad.length ? '(over 24 is taken up by the elbow in ' + bad.length + ' pictures)' : '');
	if (E.SHEET) { const n = +E.SHEET, cols = +(E.COLS || 8), P = new C.Picture(cols * W, Math.ceil(n / cols) * H); for (let i = 0; i < n; i++) shot(P, (i % cols) * W, Math.floor(i / cols) * H, W, H, F, list[Math.round(i * (list.length - 1) / (n - 1))], cam); P.save(out); }
	else { const ff = cp.spawn(FF, ['-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', `${W}x${H}`, '-r', String(fps / +(E.SLOW || 1)), '-i', '-', '-c:v', 'mpeg4', '-q:v', '3', '-pix_fmt', 'yuv420p', out], { stdio: ['pipe', 'inherit', 'inherit'] }); (async () => { for (const r of list) { const P = new C.Picture(W, H); shot(P, 0, 0, W, H, F, r, cam); if (!ff.stdin.write(Buffer.from(P.c.buffer))) await new Promise(d => ff.stdin.once('drain', d)); } ff.stdin.end(); })(); }
}
