// Closes every finger on the gun it holds: joint by joint until the glove touches, never through it. Writes the hold the game uses.
//   1. a playtest run with "Shooter.Test.Grip <name>" for every gun (Saved/Grips/<name>.txt)
//      with a grip on the gun the name is BP_AK@DA_ForeGrip_01
//   2. node docs/weapons/fit_fingers.js <out.json> <name> [<name> ...]      what every hand does, for looking at (hand_view.html) and for make_holds.py
// Holds with a foregrip: HINTS=docs/weapons/finger_hints_grips.json; hand stops start from the fit in AGAIN=<dir>. The chosen fits are in Saved/Grips/fit, a new run may come out a little different.
// hints.json next to it: what a hand should do on a gun beyond "close on it" (trigger finger, thumb, how far the hand may move)
'use strict';
const fs = require('fs'), M = require('./hand_pose.js'), { add, sub, mul, dot, cross, len, unit, qmul, qrot, qaxis } = M, ROOT = __dirname + '/../../Saved/Grips/';
const HINTS = JSON.parse(fs.readFileSync(process.env.HINTS || __dirname + '/finger_hints.json', 'utf8'));
const LIMIT = [[-8, 92], [2, 106], [2, 72], [-9, 9], [0, 0]], THUMB = [[-35, 55], [-12, 58], [-12, 72], [-45, 30], [-35, 35]];   // how far a joint goes: a hand never bends the other way
const clamp = (x, a, b) => Math.min(b, Math.max(a, x));

function solve(name, side, grip, hint) {
	const H = M.makeSide(side, grip); let at = M.handAt(H, hint.like_on ? M.readGrip(ROOT + hint.like_on + '.txt').bones['hand_' + side] : grip.bones['hand_' + side]); const start = at;
	const c = add(at.p, qrot(at.q, sub(H.spot([6, 0, 1.5]), H.hand.p))), parts = grip.parts.filter(p => !(hint.without || []).includes(p.name));
	const D = M.field(parts, c.map(x => x - 15), c.map(x => x + 15), .22, 3.8), FREE = grip.avoid && grip.avoid[side].length ? M.field(grip.avoid[side], c.map(x => x - 15), c.map(x => x + 15), .24, 1.3) : null, IN = p => FREE ? Math.min(D(p), FREE(p)) : D(p);   // FREE: what else can be on the gun; nothing to lean on, only to keep out of
	// What belongs to which bone. Belly: what lies on the gun
	const palm = H.verts.filter(v => v.w.some(([b, w]) => b === 1 && w > .5) && v.f[0] > .4), low = palm.filter(v => v.f[2] > .8 && v.f[0] > .6 && v.f[0] < 9.4), seen = new Set();
	const thin = (L, step) => { seen.clear(); return L.filter(v => { const k = v.p.map(x => Math.round(x / step)).join(); if (seen.has(k)) return false; seen.add(k); return true; }); };
	const PALM = thin(palm, .3), LOW = thin(low, .6);
	const BONE = H.F.map((F, i) => [0, 1, 2].map(k => { const all = thin(H.verts.filter(v => v.w.some(([b, w]) => b === 2 + i * 3 + k && w > .55)), .26).map(v => { const q = sub(v.p, F.J[k]), x = dot(q, F.D[k]) / F.L[k]; return { q, x, belly: dot(v.n, F.V[k]) < (i === 4 ? .15 : -.45) && x > (i === 4 && !k ? .3 : .12) && x < .95 }; }); return all; }));
	const R = H.F.map((F, i) => [0, 1, 2, 3].map(k => M.HAND.radius ? M.HAND.radius[i][k] : [.99, .95, .88, .80][k] * (i === 3 ? .87 : i === 4 ? 1.22 : 1)));

	const ALONG = [[0, .55, 1], [0, 1, 1.2], [1, .5, 1.2], [1, 1, 1], [2, .5, 1], [2, .85, .8]], got = H.F.map(() => null), P = H.F.map(() => null);
	const SOFT = hint.soft || 0;
	const palmCost = a => {
		let deep = 0, touch = 0, n = 0; for (const v of PALM) { const p = M.place(H, a, v.p), d = Math.min(D(p) + SOFT, FREE ? FREE(p) : 9); if (d < .02) deep += (.02 - d) ** 2; } for (const v of LOW) { const d = D(M.place(H, a, v.p)); const x = Math.max(d, 0), w = v.f[0] > 5.5 || v.f[1] > 1 ? 1.5 : 1; touch += w * x * x / (x + .5); n += w; }
		let web = 0, wd = 9; if (hint.web) for (const v of WEB) { const d = D(M.place(H, a, v.p)); if (d < .02) deep += (.02 - d) ** 2; wd = Math.min(wd, Math.max(0, d)); }
		if (hint.web) web = hint.web * wd * wd / (wd + .5);
		return web + deep * (hint.press || 140) + touch / n * (hint.palm || 7);
	};
	// One finger at some angles: how deep in the gun, how far each bone's belly is off it
	const look = (i, ang, a) => {
		const F = H.F[i], B = M.bend(F, ang), out = { deep: 0, off: [2.4, 2.4, 2.4], P: B.P.map(p => M.place(H, a, p)) };
		for (let k = 0; k < 3; k++) { const q = qmul(a.q, B.Q[k]); for (const v of BONE[i][k]) { const p = add(out.P[k], qrot(q, v.q)), d = D(p), e = Math.min(d + SOFT, FREE ? FREE(p) : 9); if (e < .03) out.deep += (.03 - e) ** 2; if (v.belly && d < out.off[k]) out.off[k] = d; } }
		return out;
	};
	const apart = (A, B, i, j) => {                                           // two fingers never share a place
		let s = 0; for (let k = 0; k < 3; k++) for (let m = 0; m < 3; m++) { const p1 = A[k], d1 = sub(A[k + 1], A[k]), p2 = B[m], d2 = sub(B[m + 1], B[m]), r = sub(p1, p2), a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r), cc = dot(d1, r), b = dot(d1, d2), den = a * e - b * b; let u = den > 1e-6 ? clamp((b * f - cc * e) / den, 0, 1) : 0, t = clamp((b * u + f) / e, 0, 1); u = clamp((b * t - cc) / a, 0, 1); const d = len(sub(add(p1, mul(d1, u)), add(p2, mul(d2, t)))), w = R[i][k] + (R[i][k + 1] - R[i][k]) * u + R[j][m] + (R[j][m + 1] - R[j][m]) * t - .10; if (d < w) s += (w - d) ** 2; }
		return s;
	};
	const A = hint.angles ? H.F.map((F, i) => hint.angles[F.name] ? [...hint.angles[F.name], 0, 0].slice(0, 5) : null) : H.F.map(() => null);
	const cost = (i, ang, a, others) => {
		const L = look(i, ang, a), F = H.F[i], h = (hint.fingers || {})[F.name] || {}; let s = L.deep * 110;
		const W = h.touch || (i === 4 ? hint.lay || [.0, .5, 1.6] : [.35, .9, 1.5]); L.off.forEach((d, k) => { const x = Math.max(d, 0); s += W[k] * (x * x / (x + .4)) * 1.4; });
		if ((i || hint.all) && i < 4 && hint.wrap) s += .00012 * Math.min(0, ang[0] + ang[1] + ang[2] - hint.wrap) ** 2;
		if (i < 4) { s += .00032 * (ang[2] - .55 * ang[1]) ** 2 + .004 * ang[3] ** 2 + .00006 * (ang[0] - 45) ** 2; }
		else s += (h.close || .0009) * (ang[3] - 0) ** 2 + .0007 * ang[4] ** 2 + .0004 * (ang[0] - 10) ** 2 + .0005 * (ang[1] - 18) ** 2 + .0005 * (ang[2] - 20) ** 2;
		if (i < 4 && hint.together) for (const j of [i - 1, i + 1]) if (j >= 0 && j < 4 && got[j] && P[j]) s += hint.together * ((ang[0] - got[j][0] - (hint.stagger || 0) * (i - j)) ** 2 + (ang[1] - got[j][1] - (hint.stagger || 0) * .6 * (i - j)) ** 2);   // each closes a little more than the one before it: a loose hand is no flat row
		for (const [j, P] of others) s += apart(L.P, P, i, j) * 7;
		const gap = (p, j, k) => { const Q = P[j], d = sub(Q[k + 1], Q[k]), u = clamp(dot(sub(p, Q[k]), d) / dot(d, d), 0, 1); return [len(sub(p, add(Q[k], mul(d, u)))), R[j][k] + (R[j][k + 1] - R[j][k]) * u]; };
		if (i < 4 && hint.pack) for (const j of [i - 1, i + 1]) if (j >= 0 && j < 4 && P[j]) for (const k of [0, 1, 2]) { const p = mul(add(L.P[k], L.P[k + 1]), .5); let x = 9; for (const m of [0, 1, 2]) { const [d, q] = gap(p, j, m); x = Math.min(x, d - q - (R[i][k] + R[i][k + 1]) / 2); } x = Math.max(0, x - .05); s += hint.pack * x * x / (x + .4); }
		if (i < 4 && hint.fhug) for (const [k, f, w] of ALONG) { const x = Math.max(0, D(add(L.P[k], mul(sub(L.P[k + 1], L.P[k]), f))) - R[i][k] - (R[i][k + 1] - R[i][k]) * f); s += hint.fhug * w * x * x / (x + .4); }
		if (h.meet) { const p = add(L.P[2], mul(sub(L.P[3], L.P[2]), .6)); let x = 9; for (const j of h.on || [0, 1]) if (P[j]) for (const m of [1, 2]) { const [d, q] = gap(p, j, m); x = Math.min(x, d - q - R[4][2]); } x = Math.max(0, x); s += h.meet * x * x / (x + .5); }
		if (h.under && hint.plate) for (const k of [0, 1, 2, 3]) s += h.under * Math.max(0, L.P[k][2] + R[i][k] - hint.plate) ** 2;
		if (h.beside && hint.stop) { const x = Math.abs((L.P[0][1] + L.P[1][1]) / 2 + R[i][0] - hint.stop); s += h.beside * x * x / (x + .4); }
		if (h.tip) { const d = len(sub(mul(add(L.P[2], L.P[3]), .5), h.tip)); s += d * d * (h.pull || 1.2); }
		if (h.face) { const p = mul(add(L.P[2], L.P[3]), .5), e = .3, g = unit([0, 1, 2].map(k => { const v = [0, 0, 0]; v[k] = e; return D(add(p, v)) - D(sub(p, v)); })); s += (1 - dot(g, unit(h.face))) * (h.sided || 2); }
		if (h.hug) for (const [k, f, w] of ALONG) { const p = add(L.P[k], mul(sub(L.P[k + 1], L.P[k]), f)), x = Math.max(0, D(p) - R[i][k] - (R[i][k + 1] - R[i][k]) * f); s += h.hug * w * x * x / (x + .4); }
		if (h.flush) { const d = unit(sub(L.P[3], L.P[0])), e = unit(sub(L.P[3], L.P[1])); s += h.flush * (Math.max(0, d[0] - .02) ** 2 + Math.max(0, e[0] - .02) ** 2); }
		if (h.way) { const w = unit(h.way), d = unit(sub(L.P[3], L.P[1])); s += (1 - dot(w, d)) * (h.turn || 5); }
		if (h.near) for (let k = 0; k < 3; k++) s += .0010 * (ang[k] - h.near[k]) ** 2;
		return s;
	};
	const search = (i, from, a, others, steps = [16, 8, 4, 2, 1]) => {
		const lim = i === 4 ? THUMB : LIMIT, free = i === 4 ? [0, 1, 2, 3, 4] : [0, 1, 2, 3], h = (hint.fingers || {})[H.F[i].name] || {}; let x = from.map((v, k) => clamp(v, ...(h.limit && h.limit[k] || lim[k]))), best = cost(i, x, a, others);
		for (const st of steps) for (let turn = 0; turn < 12; turn++) {
			let better = false;
			for (const k of free) for (const s of [st, -st]) { const y = x.slice(); y[k] = clamp(y[k] + s * (k > 2 ? .6 : 1), ...(h.limit && h.limit[k] || lim[k])); const e = cost(i, y, a, others); if (e < best - 1e-6) { best = e; x = y; better = true; } }
			for (const [p, q] of [[0, 1], [1, 2], [0, 2]]) for (const s of [st, -st]) { const y = x.slice(); y[p] = clamp(y[p] + s, ...(h.limit && h.limit[p] || lim[p])); y[q] = clamp(y[q] - s, ...(h.limit && h.limit[q] || lim[q])); const e = cost(i, y, a, others); if (e < best - 1e-6) { best = e; x = y; better = true; } }
			if (!better) break;
		}
		return [x, best];
	};
	const order = [1, 2, 3, 0, 4], WEB = thin(H.verts.filter(v => v.w.some(([b, w]) => b === 1 && w > .1) && v.w.some(([b, w]) => b === 14 && w > .1) && v.n && v.f[1] > 1.5), .5);
	const allOf = (a, full) => {
		let s = 0;
		for (const i of order) {
			const others = order.filter(j => j !== i && P[j]).map(j => [j, P[j]]); let best = null;
			const from = full ? (i === 4 ? [-25, 5, 40].flatMap(x => [-35, 0, 25].flatMap(y => [[x, 10, 12, y, 0], [x, 35, 40, y, 0], [x, 15, 20, y, 25]])) : [[12, 25, 14, 0, 0], [35, 45, 25, 0, 0], [60, 60, 33, 0, 0], [70, 25, 14, 0, 0], [20, 80, 44, 0, 0]]) : [got[i]]; if (A[i]) { got[i] = A[i]; P[i] = look(i, A[i], a).P; s += cost(i, A[i], a, others); continue; }
			for (const f of from) { const r = search(i, f, a, others, full ? undefined : [4, 2, 1]); if (!best || r[1] < best[1]) best = r; }
			got[i] = best[0]; P[i] = look(i, best[0], a).P; s += best[1];
		}
		return s;
	};
	// The hand first: the palm lies on the gun; it may move a little from where it was, no further
	// The wrist: how far the hand is bent against the forearm, to the back or palm and to the sides. Little of it, or it looks broken
	const elbow = add(grip.bones['lowerarm_' + side].p, hint.elbow || [0, 0, 0]), F0 = unit(sub(H.spot([1, 0, 0]), H.spot([0, 0, 0]))), A0 = unit(sub(H.spot([0, 1, 0]), H.spot([0, 0, 0]))), N0 = unit(sub(H.spot([0, 0, 1]), H.spot([0, 0, 0])));
	const wrist = a => { const d = qrot(M.qinv(a.q), unit(sub(a.p, elbow))); return [Math.atan2(dot(d, N0), dot(d, F0)), Math.atan2(dot(d, A0), dot(d, F0))].map(x => x * 180 / Math.PI); };
	const natural = a => { const [n, s] = wrist(a), k = hint.wrist === undefined ? 1 : hint.wrist, x = Math.max(0, Math.abs(n) - 8), y = Math.max(0, Math.abs(s) - 5); return k * (.0035 * x * x + .006 * y * y); };
	if (hint.again) at = M.handAt(H, JSON.parse(fs.readFileSync((process.env.AGAIN || ROOT + 'fit') + '/' + name + '.json', 'utf8'))[name].bones['hand_' + side]); else if (hint.like_fit) at = M.handAt(H, JSON.parse(fs.readFileSync(ROOT + 'fit/' + hint.like_fit + '.json', 'utf8'))[hint.like_fit].bones['hand_' + side]);
	const reach = hint.reach === undefined ? 1.6 : hint.reach, swing = hint.swing === undefined ? 9 : hint.swing;
	const nudge = hint.nudge || [0, 0, 0], tilt = hint.tilt || [0, 0, 0]; let base = { p: add(at.p, nudge), q: at.q }; [[1, 0, 0], [0, 1, 0], [0, 0, 1]].forEach((x, k) => { base.q = qmul(qaxis(x, tilt[k]), base.q); });
	{ const mid = H.spot([5, 0, 1]), was = M.place(H, { p: base.p, q: at.q }, mid), now = M.place(H, base, mid); base.p = add(base.p, sub(was, now)); }   // turned about the palm, not the wrist
	const moved = m => { const q = qmul(qaxis([1, 0, 0], m[3]), qmul(qaxis([0, 1, 0], m[4]), qmul(qaxis([0, 0, 1], m[5]), base.q))), mid = H.spot([5, 0, 1]), a = { p: base.p, q }; a.p = add(add(base.p, sub(M.place(H, base, mid), M.place(H, a, mid))), [m[0], m[1], m[2]]); return a; };
	const held = m => (hint.stay || 1) * (.16 * (m[0] ** 2 + m[1] ** 2 + m[2] ** 2) + .006 * (m[3] ** 2 + m[4] ** 2 + m[5] ** 2));
	const improve = (f, m, steps) => { let best = f(m); for (const st of steps) for (let t = 0; t < 8; t++) { let better = false; for (let k = 0; k < 6; k++) for (const s of [st, -st]) { const y = m.slice(); y[k] = clamp(y[k] + s * (k > 2 ? 6 : 1), k > 2 ? -swing : -reach, k > 2 ? swing : reach); const e = f(y); if (e < best - 1e-5) { best = e; m = y; better = true; } } if (!better) break; } return m; };
	// From several places round the grip; the best one is kept. A thumb on the wrong side of a grip never finds its way over it on its own
	const own = base, B3 = [F0, A0, N0], poses = (hint.poses || [null]).map(o => { if (!o) return own; const n = unit(o.n), f = unit(sub(o.f, mul(n, dot(o.f, n)))), s = cross(n, f), sg = Math.sign(dot(cross(N0, F0), A0)) || 1, to = [f, mul(s, sg), n], X = [0, 1, 2].map(i => [0, 1, 2].map(j => B3.reduce((q, v, k) => q + to[k][i] * v[j], 0))), w = Math.sqrt(Math.max(0, 1 + X[0][0] + X[1][1] + X[2][2])) / 2; let q; if (w > .05) q = [(X[2][1] - X[1][2]) / 4 / w, (X[0][2] - X[2][0]) / 4 / w, (X[1][0] - X[0][1]) / 4 / w, w]; else { const x = Math.sqrt(Math.max(0, 1 + X[0][0] - X[1][1] - X[2][2])) / 2, y = Math.sqrt(Math.max(0, 1 - X[0][0] + X[1][1] - X[2][2])) / 2, z = Math.sqrt(Math.max(0, 1 - X[0][0] - X[1][1] + X[2][2])) / 2; q = x >= y && x >= z ? [x, (X[0][1] + X[1][0]) / 4 / x, (X[0][2] + X[2][0]) / 4 / x, (X[2][1] - X[1][2]) / 4 / x] : y >= z ? [(X[0][1] + X[1][0]) / 4 / y, y, (X[1][2] + X[2][1]) / 4 / y, (X[0][2] - X[2][0]) / 4 / y] : [(X[0][2] + X[2][0]) / 4 / z, (X[1][2] + X[2][1]) / 4 / z, z, (X[1][0] - X[0][1]) / 4 / z]; } const l = Math.hypot(...q), a = { p: [0, 0, 0], q: q.map(v => v / l) }; a.p = sub(o.at, M.place(H, a, H.spot(o.spot))); return a; });
	let kept = base;
	let m = null, least = 1e9; const clampM = y => y.map((v, k) => clamp(v, k > 2 ? -swing : -reach, k > 2 ? swing : reach));
	const sum = y => palmCost(moved(y)) + held(y) + natural(moved(y));
	for (const pose of poses) for (const from of hint.starts || [[0, 0, 0, 0, 0, 0]]) {
		base = pose;
		let x = clampM(from); if (reach > 0) x = improve(sum, x, [.6, .3, .15]);
		let best = sum(x) + allOf(moved(x), true);
		if (reach > 0) for (const st of [.8, .4, .2]) for (let t = 0; t < 4; t++) {   // the hand and the fingers together
			let better = false;
			for (let k = 0; k < 6; k++) for (const s of [st, -st]) { const y = x.slice(); y[k] += s * (k > 2 ? 6 : 1); const z = clampM(y), keep = [got.slice(), P.slice()], e = sum(z) + allOf(moved(z), false); if (e < best - .01) { best = e; x = z; better = true; } else { got.splice(0, 5, ...keep[0]); P.splice(0, 5, ...keep[1]); } }
			if (!better) break;
		}
		if (process.env.TALK) console.log('   from', poses.indexOf(pose), best.toFixed(1), x.map(v => v.toFixed(1)).join(' '), 'wrist', wrist(moved(x)).map(v => v.toFixed(0)).join('/')); if (best < least) { least = best; m = x; kept = base; }
	}
	base = kept; at = moved(m); allOf(at, true); allOf(at, false);
	// How well it went
	const rep = H.F.map((F, i) => { const L = look(i, got[i], at); let deep = 0; const B = M.bend(F, got[i]); for (let k = 0; k < 3; k++) for (const v of BONE[i][k]) deep = Math.min(deep, D(add(M.place(H, at, B.P[k]), qrot(qmul(at.q, B.Q[k]), v.q)))); return `${F.name} ${got[i].map(x => x.toFixed(0)).join('/')} off ${L.off.map(x => Math.max(0, x).toFixed(1)).join(' ')} deep ${(-deep).toFixed(1)}`; });
	let pd = 0, on = 0; for (const v of PALM) pd = Math.min(pd, D(M.place(H, at, v.p))); for (const v of LOW) if (D(M.place(H, at, v.p)) < .35) on++;
	console.log(`${name} ${side}: cost ${least.toFixed(1)}, hand moved ${len(sub(at.p, start.p)).toFixed(1)} [${m.map(x => x.toFixed(1)).join(' ')}], wrist ${wrist(start).map(x => x.toFixed(0)).join('/')} -> ${wrist(at).map(x => x.toFixed(0)).join('/')}, palm on ${(100 * on / LOW.length).toFixed(0)} %, deep ${(-pd).toFixed(1)}\n   ` + rep.join('\n   '));
	const bones = {}; bones['hand_' + side] = { q: qmul(at.q, H.hand.q), p: at.p };
	H.F.forEach((F, i) => { const B = M.bend(F, got[i]); for (let k = 0; k < 3; k++) bones[`${F.name}_0${k + 1}_${side}`] = { q: qmul(qmul(at.q, B.Q[k]), F.rest[k]), p: M.place(H, at, B.P[k]) }; });
	return { at, angles: got, bones, H };
}
function picture(grip, hands) {                                             // for hand_view.html
	const out = { gun: grip.parts.map(p => ({ name: p.name, T: p.T.flat().map(x => +x.toFixed(2)) })), hands: [], eye: grip.eye };
	for (const h of hands) { const elbow = grip.bones['lowerarm_' + h.H.side].p, V = M.posed(h.H, h.at, h.angles, elbow), K = h.H.verts.map(v => v.kind), T = M.HAND.T; out.hands.push({ side: h.H.side, V: V.map(([p, n]) => [...p, ...n].map(x => +x.toFixed(3))), K, T, wrist: h.at.p, palm: M.place(h.H, h.at, h.H.spot([6, 0, 1.5])) }); }
	return out;
}
module.exports = { solve, picture };
if (require.main === module) {
	const merge = (a, b) => { const o = { ...a }; for (const [k, v] of Object.entries(b || {})) o[k] = v && typeof v === 'object' && !Array.isArray(v) ? merge(o[k] || {}, v) : v; return o; };
	const [out, ...names] = process.argv.slice(2), all = {};
	for (const n of names) {
		const grip = M.readGrip(ROOT + n + '.txt'), [gun, kind] = n.split('@'), hint = kind ? merge({ r: { skip: true }, l: { like: /_(03|Stop|Wedge)$/.test(kind) ? 'l' : 'grip' } }, merge(HINTS['@' + kind.slice(3)], HINTS[n])) : HINTS[n] || {}, hands = [];   // BP_AK@DA_ForeGrip_01: only the left hand is another one
		if (HINTS.avoid !== false) { const P = require('./grip_parts.js'); P.loose(gun, grip); const of = s => P.TAB.guns[gun].mounts.filter(m => m.slot === s).flatMap(P.fitsOf).filter(i => P.TAB.items[i].pieces.length), on = L => L.flatMap(of).map(i => ({ name: i, T: P.place(gun, i).parts.flatMap(p => p.T) })), no = hint.no_avoid || []; grip.avoid = { l: on(['Side', 'Magazine', 'Bipod', 'Muzzle']).filter(p => !no.includes(p.name)), r: on(['Magazine']) }; const sl = { BP_Pistol: [1.4, 8.2, 11.6], BP_Glock: [1.5, 6.75, 9.9] }[gun]; if (sl) { const [w, a, b] = [sl[0] + .25, sl[1], sl[2]], q = (p, u, v) => { const k = [0, 1, 2].map(i => p[i] + u[i] + v[i]); return [[...p, ...p.map((x, i) => x + u[i]), ...k], [...p, ...k, ...p.map((x, i) => x + v[i])]]; }, X = [2 * w, 0, 0], Y = [0, 26, 0], Z = [0, 0, b - a], o = [-w, -7, a], m = d => o.map((x, i) => x + d[i]); grip.avoid.l.push({ name: 'slide', T: [...q(o, X, Y), ...q(o, X, Z), ...q(o, Y, Z), ...q(m(Z), X, Y), ...q(m(Y), X, Z), ...q(m(X), Y, Z)] }); } }
		if (kind) {
			const P = require('./grip_parts.js'), T = P.place(gun, kind.slice(3)).parts[0].T; let y0 = 1e9, y1 = -1e9, zt = -1e9; for (const v of T) for (let i = 0; i < 9; i += 3) { y0 = Math.min(y0, v[i + 1]); y1 = Math.max(y1, v[i + 1]); zt = Math.max(zt, v[i + 2]); }
			const f0 = JSON.parse(fs.readFileSync(ROOT + 'fit/' + gun + '.json', 'utf8'))[gun], Hr = M.makeSide('r', grip), V = M.posed(Hr, M.handAt(Hr, f0.bones.hand_r), f0.angles[0], grip.bones.lowerarm_r.p); grip.avoid.l.push({ name: 'the right hand', T: M.HAND.T.map(t => t.flatMap(i => V[i][0])) });
			const wall = (L, w) => { const T = []; for (const s of [-w, w]) for (let i = 1; i + 1 < L.length; i++) T.push([s, ...L[0], s, ...L[i], s, ...L[i + 1]]); for (let i = 0; i < L.length; i++) { const p = L[i], q = L[(i + 1) % L.length]; T.push([-w, ...p, w, ...p, w, ...q], [-w, ...p, w, ...q, -w, ...q]); } return T; }, mid = (y0 + y1) / 2, z = gun === 'BP_SMG' ? .84 : 1;
			if (/Skeleton$/.test(kind)) grip.parts.push({ name: 'filled', T: wall([[mid - 1.25 * z, zt - 2 * z], [mid + 1.25 * z, zt - 2 * z], [mid + 1.25 * z, zt - 10 * z], [mid - 1.25 * z, zt - 10 * z]], .95 * z) });
			if (/_03$/.test(kind)) grip.parts.push({ name: 'filled', T: wall([[y0 + 1, zt - 2], [y0 + 7, zt - 2], [y0 + 3.4, zt - 6.1], [y0 + 2.8, zt - 6.1]], 1.6) });
			const c = (y0 + y1) / 2, k = gun === 'BP_SMG' ? .84 : 1, rad = Math.PI / 180;
			if (/_03$/.test(kind)) hint.l.poses = [[0, -.62, .78], [.2, -.45, .87], [.35, -.25, .9]].flatMap(n => [[5, -.6], [6.5, 0]].flatMap(([x, y]) => [[-.9, .25, .35], [-.75, .5, .4]].map(f => ({ n, f, at: [0, y0 + 5.2, zt - 3.7], spot: [x, y, 1.9] }))));
			if (process.env.POSE) hint.l.poses = [hint.l.poses[+process.env.POSE]];
			if (hint.l.moreposes) hint.l.poses = hint.l.moreposes.map(o => ({ ...o, at: [o.at[0], o.at[1] + y0, o.at[2] + zt] }));
			if (/_03$/.test(kind)) ; else if (/Stop$/.test(kind)) { hint.l.stop = y0 + 1.5; if (!hint.l.starts && !hint.l.moreposes) { const b = f0.bones.index_01_l.p[1] + 1; hint.l.starts = [0, -1.2, 1.2].flatMap(d => [0, -14].map(z => [0, hint.l.stop - b + d, 0, 0, 0, z])); hint.l.reach = Math.max(3, Math.abs(hint.l.stop - b) + 2); hint.l.elbow = [0, (hint.l.stop - b) * .6, 0]; } }
			else hint.l.plate = zt - (gun === 'BP_SMG' ? 1.25 : 1.45), hint.l.poses = [15, 35, 55].flatMap(g => [6.6, 8].map(x => { const n = [-Math.cos(g * rad), -Math.sin(g * rad), 0]; return { n, f: [-Math.sin(g * rad), Math.cos(g * rad), .05], at: [-n[0] * 1.45 * k, c - n[1] * 1.45 * k, zt - 1.45 * k - 4.1], spot: [x, 0, 1.9] }; }));
		}
		for (const side of ['r', 'l']) { const h = merge(HINTS['any_' + (hint[side] && hint[side].like || side)] || {}, hint[side]); if (h.skip) { const H = M.makeSide(side, grip), last = h.keep && JSON.parse(fs.readFileSync(ROOT + 'fit/' + gun + '.json', 'utf8'))[gun], at = M.handAt(H, last ? last.bones['hand_' + side] : grip.bones['hand_' + side]); hands.push({ H, at, angles: last ? last.angles[side === 'r' ? 0 : 1] : H.F.map((F, i) => M.anglesFrom(H, at, grip, i)), bones: {} }); } else { hands.push(solve(n, side, grip, h)); } { if (side === 'r' && (hint.l || {}).both) { const V = M.posed(hands[0].H, hands[0].at, hands[0].angles, grip.bones.lowerarm_r.p); grip.parts.push({ name: 'the other hand', T: M.HAND.T.filter(t => t.every(i => M.HAND.V[i].p[0] > -1)).map(t => t.flatMap(i => V[i][0])) }); } } }
		grip.parts = grip.parts.filter(p => p.name !== 'the other hand' && p.name !== 'filled');
		all[n] = { gun: grip.name, kind: grip.kind, bones: Object.assign({}, ...hands.map(h => h.bones)), angles: hands.map(h => h.angles) };
		if (process.env.SHOW) { const P = require('./grip_parts.js'); for (const i of process.env.SHOW.split(',')) { const x = P.place(gun, i); if (x) for (const p of x.parts) grip.parts.push(p); } }
		fs.writeFileSync(out.replace('.json', '_' + n + '.view.json'), JSON.stringify(picture(grip, hands)));
	}
	fs.writeFileSync(out, JSON.stringify(all));
}
