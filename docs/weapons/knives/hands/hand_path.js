// Where the hand is in the view: the keys of KnifeMoves.inl, and the weight FKnifeHands gives them
const C = require('./core.js'), { fs, add, sub, mul, dot, len, unit, lerp, clamp, Q, X, D } = C;
const LEFT = { left: [47, -9, -10.8], left_fingers: [.68, .62, .30], left_thumbs: [-.25, .72, -.34], left_thumb: [9.2, 7.2, 3.8], left_curl: [.10, .17, .25, .33], left_wide: 1.1 };
function read(file) {
	const out = {}; let k = null, m = null; for (let l of fs.readFileSync(file, 'utf8').split(/\r?\n/)) { l = l.replace(/#.*/, '').trim(); const w = l.split(/\s+/)[0], r = l.slice(w.length).trim(), n = r.split(/\s+/).map(Number); if (!w || w.startsWith('R"') || w.startsWith(')KM')) continue;
		if (w === 'knife') { k = out[r] = out[r] || { hold: { ...(out.any ? out.any.hold : { at: [38, 9, -12], fingers: [.6, -.7, .2], thumbs: [.3, 0, 1], lean: 16, size: 1, slim: 1, ring: .85, in: [0, 0, 0], ...LEFT }) }, moves: {} }; m = null; continue; }
		if (w === 'move') { const [name, L] = r.split(/\s+/); m = k.moves[name] = { L: +L, keys: {} }; continue; }
		if (!m) { k.hold[w === 'in_hand' ? 'in' : w] = n.length > 1 ? n : n[0]; continue; }
		if (w === 'weight') { m.weight = n; continue; }
		if (w === 'smooth') { m.smooth = true; continue; } if (w === 'baked') { m.baked = true; continue; }
		m.keys[w] = r.split('|').map(x => x.trim().split(/\s+/).map(y => y === 'hold' ? 'hold' : +y)); }
	return out;
}
/** Through all keys in one go, the change of speed without a jump either: at rest at both ends */
function spline(T, V) { const n = T.length, m = new Float64Array(n); if (n > 2) { const a = [], b = [], c = [], d = []; for (let i = 1; i < n - 1; i++) { const h0 = T[i] - T[i - 1], h1 = T[i + 1] - T[i]; a.push(h1); b.push(2 * (h0 + h1)); c.push(h0); d.push(3 * (h1 * (V[i] - V[i - 1]) / h0 + h0 * (V[i + 1] - V[i]) / h1)); } for (let i = 1; i < b.length; i++) { const w = a[i] / b[i - 1]; b[i] -= w * c[i - 1]; d[i] -= w * d[i - 1]; } for (let i = b.length - 1; i >= 0; i--) m[i + 1] = (d[i] - (i < b.length - 1 ? c[i] * m[i + 2] : 0)) / b[i]; }
	return t => { if (t <= T[0]) return V[0]; if (t >= T[n - 1]) return V[n - 1]; let i = 0; while (T[i + 1] < t) i++; const h = T[i + 1] - T[i], u = (t - T[i]) / h, u2 = u * u, u3 = u2 * u; return (2 * u3 - 3 * u2 + 1) * V[i] + (u3 - 2 * u2 + u) * h * m[i] + (3 * u2 - 2 * u3) * V[i + 1] + (u3 - u2) * h * m[i + 1]; }; }
function weight(arm = 9, wrist = 6.2) { // FKnifeHands::FWeight
	const w = { on: false }, by = (b, e, a) => [e / (Math.PI * b), 1 / (2 * Math.PI * b) ** 2, a * e / (2 * Math.PI * b)], between = (a, b) => Q.vec(Q.mul(a, Q.inv(b)));
	w.arm = arm; w.wrist = wrist;
	w.follow = (p, q, dt) => { if (!w.on) { Object.assign(w, { on: true, p, q, v: [0, 0, 0], s: [0, 0, 0], gp: p, gq: q }); return; } const gv = mul(sub(p, w.gp), 1 / dt), gs = mul(between(q, w.gq), 1 / dt), n = Math.ceil(dt * 480 - 1e-6), h = dt / n, [A0, B0, C0] = by(w.arm, .72, 1.5), [A1, B1, C1] = by(w.wrist, .58, 1.15); for (let i = 1; i <= n; i++) { const u = i / n; w.p = add(w.p, mul(w.v, h)); w.v = add(w.v, mul(sub(add(lerp(w.gp, p, u), mul(gv, C0)), add(w.p, mul(w.v, A0))), h / B0)); w.q = Q.unit(Q.mul(Q.ofVec(mul(w.s, h)), w.q)); w.s = add(w.s, mul(sub(add(between(Q.slerp(w.gq, q, u), w.q), mul(gs, C1)), mul(w.s, A1)), h / B1)); } w.gp = p; w.gq = q; }; return w; }
/** goals of a move at any time */
function goals(knife, move) { const h = knife.hold, k = move.keys, hold6 = [...h.fingers, ...h.thumbs], ch = (keys, i, f) => spline(keys.map(x => x[0]), keys.map(x => f(x, i))); const at = [0, 1, 2].map(i => k.at ? ch(k.at, i, (x, i) => x[i + 1]) : () => 0), aim = [0, 1, 2, 3, 4, 5].map(i => k.aim ? ch(k.aim, i, (x, i) => x[1] === 'hold' ? 0 : x[i + 1] - hold6[i]) : () => 0);
	return t => ({ p: add(h.at, at.map(f => f(t))), q: Q.fromXY(add(h.fingers, aim.slice(0, 3).map(f => f(t))), add(h.thumbs, aim.slice(3).map(f => f(t)))) }); }
/** The hand at every row, with the steel pulling at it. rel: row -> knife in hand (may be absent). middle: of the closed hand's handle */
function run(knife, move, rows, rate, middle, rel) { const g = goals(knife, move), w = weight(...(move.weight || [])), out = [], dt = 1 / rate; let last = null, was = [0, 0, 0];
	for (let i = 0; i < rows; i++) { const a = g(i * dt); let pull = [0, 0, 0]; if (rel && w.on) { const now = rel(i), r = last ? Q.vec(Q.mul(now.q, Q.inv(last.q))) : [0, 0, 0], big = len(r) / dt / D, s = mul(r, Math.min(1, 2400 / Math.max(big, 1e-6)) / dt), view = Q.rot(w.q, sub(s, was)); w.s = sub(w.s, mul(view, now.free ? 0 : .2)); was = s; last = now; pull = mul(Q.rot(w.q, Q.rot(now.q, [0, 1, 0])), now.free ? 0 : Math.min(big / 1100, 1) * 1.1); } else if (rel) last = rel(i);
		w.follow(add(a.p, pull), a.q, dt); out.push({ q: w.q, p: sub(w.p, Q.rot(w.q, middle)) }); }
	return out; }
/** All channels of a move as FKnifeMoves::At has them, how far from the hold. The names of KnifeChannel */
const CH = [['at', 3], ['turn', 3], ['aim', 6], ['view', 3], ['left', 3], ['left_aim', 6], ['left_curl', 4], ['left_thumb', 3], ['left_wide', 1]];
function slow(T, V) { const n = T.length, m = new Float64Array(n), L = k => Math.max(T[k + 1] - T[k], 1e-4), s = k => (V[k + 1] - V[k]) / L(k); for (let k = 1; k < n - 1; k++) m[k] = (s(k - 1) * L(k) + s(k) * L(k - 1)) / (L(k - 1) + L(k));   // not smooth: Slopes() without bSmooth
	return t => { if (t <= T[0]) return V[0]; if (t >= T[n - 1]) return V[n - 1]; let i = 0; while (T[i + 1] < t) i++; const h = L(i), u = (t - T[i]) / h, u2 = u * u, u3 = u2 * u; return (2 * u3 - 3 * u2 + 1) * V[i] + (u3 - 2 * u2 + u) * h * m[i] + (3 * u2 - 2 * u3) * V[i + 1] + (u3 - u2) * h * m[i + 1]; }; }
function channels(hold, move) { const base = { aim: [...hold.fingers, ...hold.thumbs], left_aim: [...hold.left_fingers, ...hold.left_thumbs], left_curl: hold.left_curl, left_thumb: hold.left_thumb, left_wide: [hold.left_wide] }, F = [];
	for (const [name, n] of CH) { const k = move && move.keys[name], b = base[name]; for (let i = 0; i < n; i++) F.push(k ? (move.smooth ? spline : slow)(k.map(x => x[0]), k.map(x => x[1] === 'hold' ? 0 : x[i + 1] - (b ? b[i] : 0))) : () => 0); }
	return t => F.map(f => f(t)); }
/** Where both hands want to be. V: channels(...)(t) */
function hands(hold, V) { const a = (b, i) => [b[0] + V[i], b[1] + V[i + 1], b[2] + V[i + 2]], mir = v => [v[0], -v[1], v[2]], turn = Q.rotator(V[3], V[4], V[5]);
	return { p: a(hold.at, 0), q: Q.mul(turn, Q.fromXY(a(hold.fingers, 6), a(hold.thumbs, 9))), view: V.slice(12, 15),
		// the left one as a right hand in the mirror: y turned round
		left: { p: mir(a(hold.left, 15)), q: Q.fromXY(mir(a(hold.left_fingers, 18)), mir(a(hold.left_thumbs, 21))), curls: [0, 1, 2, 3].map(f => { const c = clamp(hold.left_curl[f] + V[24 + f], -.1, 1.15); return [62 * c, 78 * c, 44 * c, [3, 0, -2, -5][f] * (hold.left_wide + V[31])]; }), thumb: a(hold.left_thumb, 28) } }; }
const PALM_AT = [8, 0, 2];
module.exports = { read, spline, goals, run, weight, channels, hands, LEFT, PALM_AT };
