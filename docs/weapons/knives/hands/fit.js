// Where fingers can be: on the knife, out of its way, never in it
const C = require('./core.js'), Hd = require('./hand.js'), { add, sub, mul, dot, cross, len, unit, lerp, clamp, Q, X, D } = C;
/** The knife at one moment, in hand axes: place = {q,p,s}, joints = [a, b] degrees. d(x,y,z): how far a point is from its surface, cm */
function stand(N, place, joints = [0, 0]) {
	const turned = []; const parts = N.pieces.map((k, i) => { let own = X.of([0, 0, 0, 1], [0, 0, 0]); if (k.joint >= 0) { const q = Q.axis([1, 0, 0], joints[k.joint] * D); own = X.of(q, sub(k.pivot, Q.rot(q, k.pivot))); } if (k.on >= 0) own = X.mul(own, turned[k.on]); turned.push(own); const w = X.mul(own, place); return { F: k.F, G: k.G, w, m: matrix(w) }; });
	return { parts, d(p, only = -1) { let best = 1e9; for (let i = 0; i < parts.length; i++) { if (only >= 0 && only !== i) continue; const { F, m } = parts[i], x = p[0] - m[9], y = p[1] - m[10], z = p[2] - m[11]; const e = C.at(F, m[0] * x + m[1] * y + m[2] * z, m[3] * x + m[4] * y + m[5] * z, m[6] * x + m[7] * y + m[8] * z) * place.s; if (e < best) best = e; } return best; } };
}
function matrix(w) { const i = 1 / w.s, a = Q.rot(w.q, [i, 0, 0]), b = Q.rot(w.q, [0, i, 0]), c = Q.rot(w.q, [0, 0, i]); return [...a, ...b, ...c, ...w.p]; }
// loose and stretched fingers: base, middle, end, aside
const LOOSE = [[20, 30, 17, 3], [24, 38, 22, 0], [30, 44, 25, -2], [34, 46, 27, -6]], FLAT = [[-2, 12, 8, 6], [-5, 9, 7, 1], [-1, 14, 9, -4], [3, 19, 12, -10]];
const LOW = [-22, -4, -3, -16], HIGH = [92, 108, 72, 12], THUMB_LOOSE = [9.6, 6.6, 3.6], THUMB_OUT = [6.5, 10.2, 1.6];
function ballsOf(f, x) { // only this finger's: quick
	const a = Hd.AXIS[f], J = Hd.J[f], s = Q.axis([0, 0, 1], x[3] * D), out = []; let p = J[0], q = s, sum = 0, i = 0; const B = Hd.BALLS[f];
	for (let j = 0; j < 3; j++) { sum += x[j]; const n = Q.mul(s, Q.axis(a, sum * D)); if (j) p = add(p, Q.rot(q, sub(J[j], J[j - 1]))); q = n; for (; i < B.length && B[i].j === j; i++) out.push(add(p, Q.rot(q, sub(B[i].p, J[j])))); }
	return out;
}
/** What is wrong with this finger, now. want: { wrap, flat, press } 0..1 each, the rest of it is loose; press: point the tip presses on */
function fingerCost(f, x, K, want, o = {}) {
	const B = Hd.BALLS[f], P = ballsOf(f, x); let c = 0; const gap = [9, 9, 9]; let end = 9;
	for (let i = 0; i < P.length; i++) { const e = K.d(P[i]) - B[i].r - (o.more ? o.more[B[i].j] : 0); const over = e + (o.soft === undefined ? .04 : o.soft); if (over < 0) c += 2200 * over * over; if (e < gap[B[i].j]) gap[B[i].j] = e; if (i >= P.length - 2 && e < end) end = e; }
	const w = want.wrap || 0, g = want.flat || 0, r = Math.max(0, 1 - w - g);
	if (w > 0) { const cap = 2.2; for (let j = 0; j < 3; j++) { const e = clamp(gap[j], 0, cap); c += w * [5, 9, 7][j] * e * e; } c += w * .004 * ((x[2] - .55 * x[1] - 6) ** 2 * .35 + (x[1] - x[0] * .55 - 40) ** 2 * .12); }
	const near = (A, k) => { let s = 0; for (let j = 0; j < 3; j++) s += (x[j] - A[f][j]) ** 2; return k * s; };
	if (r > 0) c += r * near(LOOSE, .006); if (g > 0) c += g * near(FLAT, .006);
	const aside = LOOSE[f][3] * r + FLAT[f][3] * g + w * (o.aside ? o.aside[f] : 0); c += .06 * (x[3] - aside) ** 2;
	if (want.press) { const t = P[P.length - 1], e = len(sub(t, want.press)) - B[P.length - 1].r; c += 14 * Math.max(0, e) ** 2; }
	for (let j = 0; j < 4; j++) { if (x[j] < LOW[j]) c += .2 * (LOW[j] - x[j]) ** 2; if (x[j] > HIGH[j]) c += .2 * (x[j] - HIGH[j]) ** 2; }
	return c;
}
function thumbBalls(t) { const B = Hd.pose([[0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0]], t); return { P: Hd.BALLS[4].map(b => Hd.put(B[b.b], b.p)), B }; }
/** others: balls of the fingers it must not go through */
function thumbCost(t, K, want, others, o = {}) {
	const { P } = thumbBalls(t), B = Hd.BALLS[4]; let c = 0, end = 9, mid = 9;
	for (let i = 0; i < P.length; i++) { const e = K.d(P[i]) - B[i].r - (o.more ? o.more[B[i].j] : 0), over = e + .04; if (i > 1 && over < 0) c += 2200 * over * over; if (i >= P.length - 2) end = Math.min(end, e); else if (i >= 6) mid = Math.min(mid, e); if (i > 5 && others) for (const q of others) { const m = q.r + B[i].r * .92 - len(sub(P[i], q.p)); if (m > 0) c += 120 * m * m; if (o.over && i >= P.length - 2) end = Math.min(end, Math.max(0, -m)); } }
	for (let i = 6; i < P.length; i++) if (P[i][0] < 11 && P[i][1] < 3.4 && P[i][2] < 2.3) c += 40 * (2.3 - P[i][2]) ** 2;   // not through the palm
	{ const a = unit(sub(P[4], P[0])), b = unit(sub(P[8], P[5])), e = unit(sub(P[12], P[10])), bend = (m, n) => Math.acos(clamp(dot(m, n), -1, 1)) / D; c += .02 * Math.max(0, bend(a, b) - 38) ** 2 + .02 * Math.max(0, bend(b, e) - 42) ** 2; }
	const w = want.wrap || 0, g = want.flat || 0, r = Math.max(0, 1 - w - g), reach = len(sub(t, P[P.length - 1])) - .72; c += 1.5 * Math.max(0, reach) ** 2;
	if (w > 0) { c += w * (9 * clamp(end, 0, 3) ** 2 + 2 * clamp(mid, 0, 3) ** 2); if (o.thumb) c += w * (o.thumbPull || 1.2) * len(sub(t, o.thumb)) ** 2; }
	if (r > 0) c += r * .5 * len(sub(t, want.aside || THUMB_LOOSE)) ** 2; if (g > 0) c += g * .5 * len(sub(t, THUMB_OUT)) ** 2;
	return c;
}
/** Downhill, one number after the other, with ever smaller steps */
function down(fn, x, steps, ends) { x = x.slice(); let c = fn(x); for (let h = steps.slice(); h[0] > ends; h = h.map(s => s * .5)) for (let turn = 0, moved = true; moved && turn < 6; turn++) { moved = false; for (let j = 0; j < x.length; j++) for (const s of [h[j], -h[j]]) { const y = x.slice(); y[j] += s; const e = fn(y); if (e < c - 1e-9) { x = y; c = e; moved = true; break; } } } return { x, c }; }
function bestFinger(f, K, want, o) { let best = { c: 1e18 }; for (let a = -10; a <= 90; a += 10) for (let b = 0; b <= 104; b += 13) { const x = [a, b, b * .6, 0], c = fingerCost(f, x, K, want, o); if (c < best.c) best = { x, c }; } return down(y => fingerCost(f, y, K, want, o), best.x, [8, 8, 8, 3], .2); }
function bestThumb(K, want, others, o) { let best = { c: 1e18 }; for (let x = 4; x <= 14; x += 1.6) for (let y = -4; y <= 10; y += 1.75) for (let z = 1; z <= 9; z += 1.6) { const t = [x, y, z], c = thumbCost(t, K, want, others, o); if (c < best.c) best = { x: t, c }; } return down(y => thumbCost(y, K, want, others, o), best.x, [.8, .8, .8], .02); }
/** How deep the palm (and the cuff) is in the knife, and which way out is */
function palm(K, arm) { let worst = 0, sum = [0, 0, 0], n = 0; const go = (p) => { const e = K.d(p) + .02; if (e < 0) { const h = .12, g = unit([K.d(add(p, [h, 0, 0])) - K.d(add(p, [-h, 0, 0])), K.d(add(p, [0, h, 0])) - K.d(add(p, [0, -h, 0])), K.d(add(p, [0, 0, h])) - K.d(add(p, [0, 0, -h]))]); sum = sub(sum, mul(g, -e)); n -= e; worst = Math.max(worst, -e); } }; for (const p of Hd.PALM) go(p); if (arm) for (const p of Hd.CUFF) go(Q.rot(arm, p)); return { worst, out: n ? unit(sum) : [0, 0, 0] }; }
module.exports = { palm, stand, ballsOf, thumbBalls, fingerCost, thumbCost, bestFinger, bestThumb, down, LOOSE, FLAT, LOW, HIGH, THUMB_LOOSE, THUMB_OUT, matrix };
