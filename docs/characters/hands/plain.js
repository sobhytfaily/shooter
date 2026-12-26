// The glove of the game: the sculpted hand (hand.js) drawn with clean flat faces, so it goes with the characters and still has every knuckle and finger.
//   node docs/characters/hands/plain.js <out, without its ending>        make_hands.py brings it into the game
// Axes as in hand.js: f to the fingers, a to the thumb's side, n out of the palm, cm from the wrist
'use strict';
const M = require('./hand.js'), { FINGERS, ALL, BONES, PALM: SQ, write, add, sub, mul, dot, len, unit, cross, lerp, clamp, step, smin } = M, LONG = ALL.slice(0, 4);
const DARK = 0, FRAME = 1, PAD = 2, PALM = 3, CAP = 4;
const SKIN = .13, BOX = .50, SOFT = .22;                                  // the glove's thickness; how square a finger is; how much the light runs over the edges between faces
const V = [], T = [];
const skin = w => { const s = Object.entries(w).filter(x => x[1] > .004), t = s.reduce((a, x) => a + x[1], 0); return s.map(([b, x]) => [BONES.indexOf(b), x / t]); };
// Glove and sleeve share one wrist: how much a point goes with the hand depends only on how far up the arm it is, so nothing opens or cuts through when it bends
const bendy = f => step(-4.8, 1.3, f), atWrist = f => skin({ hand: bendy(f), lowerarm: 1 - bendy(f) });
const byPlace = p => { if (p[0] < 1.3) return atWrist(p[0]); const w = M.weights(p, ALL.map(F => M.along(F, p))), s = [...w].map((x, i) => [i, x]).sort((a, b) => b[1] - a[1]).slice(0, 4).filter(x => x[1] > .02), t = s.reduce((a, x) => a + x[1], 0); return s.map(([i, x]) => [i, x / t]); };
function face(P, Wt, kind, from) {                                       // from: a spot behind it, so it always looks outwards
	const m = mul(P.reduce(add, [0, 0, 0]), 1 / P.length); let n = [0, 0, 0]; P.forEach((p, i) => { n = add(n, cross(sub(p, m), sub(P[(i + 1) % P.length], m))); }); if (len(n) < 1e-6) return; n = unit(n);
	const flip = dot(n, sub(m, from)) < 0; if (flip) n = mul(n, -1); const at = V.length;
	P.forEach((p, i) => V.push({ p, n, ao: 1, cav: 1, tip: 0, uv: [kind, 0, 0, 0, 0, 0, 0, 0], w: Wt[i] }));
	for (let i = 1; i < P.length - 1; i++) T.push(flip ? [at, at + i + 1, at + i] : [at, at + i, at + i + 1]);
}
const middle = R => mul(R.P.reduce(add, [0, 0, 0]), 1 / R.P.length);
function loft(R, kind, close = [1, 1]) {
	for (let i = 0; i + 1 < R.length; i++) { const A = R[i], B = R[i + 1], c = mul(add(middle(A), middle(B)), .5), n = A.P.length; for (let j = 0; j < n; j++) { const k = (j + 1) % n; face([A.P[j], A.P[k], B.P[k], B.P[j]], [A.w[j], A.w[k], B.w[k], B.w[j]], kind(i, j), c); } }
	if (close[0]) face(R[0].P, R[0].w, kind(0, -1), middle(R[1])); if (close[1]) { const L = R[R.length - 1]; face(L.P, L.w, kind(R.length - 2, -1), middle(R[R.length - 2])); }
}
// From far outside to the skin
function hit(f, from, way, far) { let t = 0; for (let i = 0; i < 90 && t < far; i++) { const d = f(add(from, mul(way, t))); if (d < .002) return t; t += Math.max(d * .55, .004); } return null; }
const hand = p => M.bare(p, true).d - SKIN;
const body = p => { let d = M.palm(p); for (const F of LONG) d = smin(d, len(sub(p, add(F.P[0], [-.1, 0, -.12]))) - .90 * F.r[0], .9); return d - SKIN; };
// Something laid on: outline points on the skin, up over bevels to its top. steps: [how far in (0..1 to the middle), how high]
function plate(O, up, steps, kinds, wt = byPlace, solid = hand) {
	const on = O.map(p => { const t = hit(solid, add(p, mul(up, 3)), mul(up, -1), 5); return t === null ? p : add(p, mul(up, 3 - t)); }), c = mul(on.reduce(add, [0, 0, 0]), 1 / on.length);
	const rings = steps.map(([inn, high]) => ({ P: on.map(p => { const q = add(p, mul(sub(c, p), inn)); const t = inn > .02 ? hit(solid, add(q, mul(up, 3)), mul(up, -1), 6) : null, s = t === null ? q : add(q, mul(up, 3 - t)); return add(s, mul(up, high)); }) })); rings.forEach(R => { R.w = R.P.map(wt); });
	loft(rings, i => kinds[i], [0, 0]); const L = rings[rings.length - 1], mid = middle(L), sunk = hit(solid, add(c, mul(up, 4)), mul(up, -1), 7), high = sunk === null ? mid : add(c, mul(up, 4 - sunk + steps[steps.length - 1][1])), top = add(dot(sub(high, mid), up) > 0 ? high : mid, mul(up, .04)), w = wt(top), below = add(c, mul(up, -2)); L.P.forEach((p, i) => { const k = (i + 1) % L.P.length; face([p, L.P[k], top], [L.w[i], L.w[k], w], kinds[steps.length - 1], below); });
}
const octagon = (x0, x1, half, cut, narrow = 1) => [[x0 + cut, half * narrow], [x1 - cut, half], [x1, half - cut], [x1, -half + cut], [x1 - cut, -half], [x0 + cut, -half * narrow], [x0, -half * narrow + cut], [x0, half * narrow - cut]];

// ---------------------------------------------------------------- fingers: ten sides, a flat back and a flat belly, a ring wherever the shape turns
const SIDES = 10;
function finger(F) {
	const thumb = F.name === 'thumb', names = [1, 2, 3].map(i => F.name + '_0' + i), rings = [], tags = [];
	const own = p => M.finger(F, p, M.along(F, p), true) - SKIN, mix = (p, q, t) => ({ [p]: 1 - t, [q]: t });
	const ring = (i, x, w, { k = 1, crease = 0, tag = '', flat = 0 } = {}) => {
		const joint = i > 0 && Math.abs(x) < .3 ? 1 : 0, v = joint ? unit(add(F.V[i - 1], F.V[i])) : F.V[i], at = add(F.P[i], mul(F.D[i], x)), P = [];
		for (let j = 0; j < SIDES; j++) {
			const a = j * Math.PI * 2 / SIDES, c = Math.cos(a), s = Math.sin(a), way = add(mul(F.U[i], c), mul(v, s)), t = hit(own, add(at, mul(way, 3.4)), mul(way, -1), 3.4), r = (t === null ? .4 : 3.4 - t) * lerp(1, 1 / (c ** 4 + s ** 4) ** .25, BOX) * k;
			P.push(add(at, mul(way, r * (s < -.5 ? 1 - crease : s > .5 ? 1 - flat : 1))));
		}
		rings.push({ P, w: Array(SIDES).fill(skin(w)) }); tags.push(tag);
	};
	const [A, B, C] = names, L = F.L, bend = (i, a, b, c = .10) => { ring(i, L[i] - .62, { [a]: 1 }); ring(i, L[i] - .26, mix(a, b, .20), { crease: c * .45, tag: 'joint' }); ring(i + 1, .24, mix(a, b, .80), { crease: c, tag: 'joint' }); ring(i + 1, .60, { [b]: 1 }, { tag: 'joint' }); };
	if (thumb) { ring(0, -1.6, { hand: 1 }, { k: .72 }); ring(0, -.3, mix('hand', A, .35), { k: .94 }); ring(0, 1.3, mix('hand', A, .8)); ring(0, 2.7, { [A]: 1 }); }
	else { ring(0, -1.5, { hand: 1 }, { k: .55 }); ring(0, -.6, mix('hand', A, .22), { k: .90 }); ring(0, .35, mix('hand', A, .68), { k: .97 }); ring(0, 1.2, { [A]: 1 }, { k: 1 }); ring(0, L[0] * .60, { [A]: 1 }); }
	bend(0, A, B); ring(1, L[1] * .52, { [B]: 1 }); bend(1, B, C, .08);
	ring(2, L[2] * .56, { [C]: 1 }); ring(2, L[2] * .80, { [C]: 1 }, { flat: .10 }); ring(2, L[2] - .22, { [C]: 1 }, { flat: .14 }); ring(2, L[2] - .03, { [C]: 1 }, { flat: .10 });
	const last = rings.length - 2, first = thumb ? 3 : 4;
	loft(rings, (i, j) => {
		if (j < 0) return DARK; const back = j <= 4 || j === 9, belly = j >= 6 && j <= 8;
		if (back && (thumb ? i === 2 || i === 3 : i <= first)) return FRAME;
		return belly && tags[i + 1] !== 'joint' && i > (thumb ? 2 : 1) ? PALM : DARK;
	});
	const on = (i, outline, steps, kinds) => plate(outline.map(([x, u]) => add(add(F.P[i], mul(F.D[i], x)), mul(F.U[i], u))), F.V[i], steps, kinds, () => skin({ [names[i]]: 1 }), own);
	const w = F.r[2];
	if (!thumb) {
		on(0, octagon(L[0] * .37, L[0] * .82, w * .62, .22), [[0, -.12], [0, .16], [.22, .25]], [PAD, PAD, PAD]);
		on(1, octagon(L[1] * .27, L[1] * .78, w * .55, .18), [[0, -.12], [0, .08], [.20, .14]], [DARK, DARK, DARK]);
	} else {
		on(0, octagon(L[0] * .50, L[0] * .86, .80, .24), [[0, -.12], [0, .15], [.22, .24]], [PAD, PAD, PAD]);
		on(1, octagon(L[1] * .27, L[1] * .78, .66, .20), [[0, -.12], [0, .09], [.20, .15]], [DARK, DARK, DARK]);
	}
}

// ---------------------------------------------------------------- the palm: columns over each knuckle and each gap, both sides of the hand
const COL = [-3.42, -2.50, -1.60, -.56, .48, 1.55, 2.62];
const arc = a => { const K = LONG.map(F => F.P[0]).sort((x, y) => x[1] - y[1]); if (a <= K[0][1]) return K[0][0] - .25 * (K[0][1] - a); for (let i = 0; i < 3; i++) if (a <= K[i + 1][1]) return lerp(K[i][0], K[i + 1][0], (a - K[i][1]) / (K[i + 1][1] - K[i][1])); return K[3][0] - .35 * (a - K[3][1]); };
function palm() {
	const rows = [[0, -1.3], [0, .4], [0, 2.4 * SQ], [0, 4.4 * SQ], [1, -4.0 * SQ], [1, -2.2 * SQ], [1, -.85], [1, .15], [1, 1.05]], rings = [];   // [0, f] straight across, [1, x] x beyond the row of knuckles
	for (const [bow, x] of rows) {
		const mid = a => bow ? arc(a) + x : x, edge = s => { const f = mid(s > 0 ? 3.3 : -4.0), n = s > 0 ? .25 : .55, t = hit(body, [f, s * 8, n], [0, -s, 0], 9); return [f, s * (8 - t), n]; }, lo = edge(-1), hi = edge(1), top = [], low = [];
		COL.forEach((c, i) => {
			const wide = clamp((c + 3.42) / 6.04), a = lerp(lo[1] + .62, hi[1] - .62, wide), f = mid(a), gap = i % 2 === 1, last = bow && x > 1;
			const up = hit(body, [f, a, -6], [0, 0, 1], 9), dn = hit(body, [f, a, 6], [0, 0, -1], 9); let t = up === null ? -.5 : -6 + up, b = dn === null ? .5 : 6 - dn;
			if (last) { t = lerp(t, .1, gap ? .55 : .28); b = lerp(b, .1, gap ? .35 : .15); }
			top.push([f + (last && gap ? .25 : 0), a, t]); low.push([f + (last && gap ? .35 : 0), a, b]);
		});
		if (bow && x > 1) { lo[1] += .45; hi[1] -= .45; }
		const P = [lo, ...top, hi, ...low.reverse()]; rings.push({ P, w: P.map(byPlace) });
	}
	loft(rings, (i, j) => j < 0 ? DARK : j >= 1 && j <= 6 ? FRAME : j === 0 || j === 7 ? FRAME : DARK, [0, 1]);

	// A hard cap on each knuckle: it bends with it
	for (const F of LONG) {
		const r = F.r[0], u = [0, 0, -1], along_ = unit([F.D[0][0], F.D[0][1], 0]), side = [-along_[1], along_[0], 0], O = octagon(-1.12, 1.02, r * .84, .34, .90).map(([x, s]) => add(add(F.P[0], mul(along_, x)), mul(side, s)));
		plate(O, u, [[0, -.15], [.02, .20], [.24, .36], [.55, .44]], [CAP, CAP, CAP, CAP]);
	}
	// The pad on the back, behind them
	plate([[-3.05, 7.0], [-1.6, 7.75], [.4, 8.2], [2.1, 7.95], [3.0, 7.1], [2.75, 4.6], [1.75, 2.35], [.2, 1.85], [-1.4, 2.25], [-2.65, 4.5]].map(([a, f]) => [f * SQ, a, 0]), [0, 0, -1], [[0, -.15], [0, .13], [.07, .13], [.15, .34], [.34, .42]], [DARK, DARK, PAD, PAD, PAD]);
	// Under it: a pad below each finger, the heel, the ball of the thumb
	const under = [[0, -.25], [0, .10], [.13, .19]], kinds = [PALM, PALM, PALM], down = [0, 0, 1];
	for (const F of LONG) { const [f, a] = F.P[0], w = F.r[0] * .78; plate(octagon(-1.75, -.10, w, .34).map(([x, u]) => [f + x, a + u, 0]), down, under, kinds, byPlace, body); }
	plate([[-3.05, 1.3], [-3.45, 2.6], [-3.6, 4.2], [-3.45, 5.6], [-2.5, 6.15], [-1.5, 5.9], [-.85, 5.1], [-.75, 3.8], [-.95, 2.4], [-1.4, 1.3], [-2.2, 1.0]].map(([a, f]) => [f * SQ, a, 0]), down, under, kinds, byPlace, body);
}
function wrist() {
	const oval = (f, a, n, arm, m = 16) => ({ P: Array.from({ length: m }, (_, i) => { const t = (i + .5) / m * Math.PI * 2, c = Math.cos(t), s = Math.sin(t), k = 1 / (c ** 4 + s ** 4) ** .08; return [f, c * a * k, s * n * k]; }), w: Array(m).fill(atWrist(f)) });
	loft([oval(-8, 3.2, 2.85), oval(-5, 3.1, 2.6), oval(-3.4, 3.02, 2.45), oval(-2.2, 2.95, 2.30), oval(-1.1, 2.84, 2.06), oval(-.2, 2.70, 1.80), oval(.6, 2.45, 1.40)], () => DARK);
	const strap = [oval(-2.6, 3.34, 2.72), oval(-1.72, 3.38, 2.66), oval(-1.0, 3.36, 2.54), oval(-.33, 3.30, 2.40), oval(-.18, 3.08, 2.18)]; loft(strap, () => FRAME);
	const O = [[-1.55, -1.65], [-1.55, 1.0], [-1.30, 1.4], [-.74, 1.4], [-.48, 1.0], [-.48, -1.65]].map(([f, a]) => [f, a, -2.60 + (f + 1.55) * .16 + .075 * a * a]), w = O.map(p => atWrist(p[0])), c = middle({ P: O });
	loft([{ P: O.map(p => add(p, [0, 0, .25])), w }, { P: O.map(p => add(p, [0, 0, -.14])), w }, { P: O.map(p => add(lerp3(p, c, .12), [0, 0, -.22])), w }], () => PAD, [0, 1]);
}
// ---------------------------------------------------------------- the sleeve: a cuff, folds, wider to the elbow. Its picture (camouflage, team colours) is taken from the bought one
const SLEEVE = [[-1.95, 3.40, 2.70], [-2.10, 3.56, 2.88], [-2.95, 3.64, 3.02], [-3.75, 3.72, 3.16], [-4.35, 3.78, 3.26], [-4.6, 3.60, 3.08], [-5.5, 3.98, 3.50], [-7.2, 3.86, 3.42], [-8.8, 4.34, 3.84], [-10.6, 4.14, 3.68], [-12.6, 4.72, 4.16], [-14.6, 4.52, 4.02], [-17.0, 5.14, 4.42], [-19.4, 5.06, 4.38], [-23.8, 5.95, 5.0]];
const sleeveAt = f => { const R = SLEEVE; let i = 0; while (i < R.length - 2 && f < R[i + 1][0]) i++; const h = clamp((f - R[i][0]) / (R[i + 1][0] - R[i][0])); return [lerp(R[i][1], R[i + 1][1], h), lerp(R[i][2], R[i + 1][2], h), lerp(0, -.9, clamp((-f - 3) / 20))]; };
function sleeve() {
	const N = 16;
	const rings = SLEEVE.map(([f, ra, rn], i) => { const [, , cn] = sleeveAt(f), loose = i < 6 || i > 13 ? 0 : 1, P = Array.from({ length: N }, (_, j) => { const t = (j + .5) / N * Math.PI * 2, r = 1 + loose * .050 * Math.sin(3 * t + i * 2.4), g = f + loose * .62 * Math.sin(2 * t + i * 1.9); return [g, Math.cos(t) * ra * r - .2 * clamp(-f / 20), Math.sin(t) * rn * r + cn]; }); return { P, w: P.map(p => atWrist(p[0])) }; });
	loft(rings, () => 0, [0, 0]);
}
function forearm() {                                                      // what ties sleeve and glove together: a strap and a pad in the glove's colours
	const L = () => skin({ lowerarm: 1 }), solid = p => { const [a, n, c] = sleeveAt(p[0]), x = p[1] / a, y = (p[2] - c) / n, k = Math.hypot(x, y); return (k - 1.03) * Math.min(a, n); };
	const loop = (f, up) => { const [ra, rn, c] = sleeveAt(f), P = Array.from({ length: 16 }, (_, j) => { const t = (j + .5) / 16 * Math.PI * 2; return [f, Math.cos(t) * (4.02 + up), Math.sin(t) * (3.52 + up) + c]; }); return { P, w: P.map(L) }; };
	loft([loop(-5.7, 0), loop(-5.85, .17), loop(-7.15, .20), loop(-7.3, .02)], () => FRAME, [0, 0]);
	plate([[-7.0, -1.5], [-7.0, 1.0], [-6.75, 1.35], [-6.25, 1.35], [-6.0, 1.0], [-6.0, -1.5]].map(([f, a]) => [f, a, 0]), [0, 0, -1], [[0, .10], [0, .40], [.14, .47]], [PAD, PAD, PAD], L, solid);
	plate([[-8.9, -1.5], [-8.9, 1.5], [-9.9, 2.35], [-13.5, 2.75], [-17.4, 2.55], [-18.6, 1.6], [-18.6, -1.6], [-17.4, -2.55], [-13.5, -2.75], [-9.9, -2.35]].map(([f, a]) => [f, a, 0]), [0, 0, -1], [[0, -.3], [0, .36], [.06, .36], [.14, .58], [.36, .66]], [DARK, DARK, PAD, PAD, PAD], L, solid);
}
const lerp3 = (a, b, t) => add(a, mul(sub(b, a), t));
palm(); wrist(); ALL.forEach(finger); forearm();
const SPLIT = [V.length, T.length]; sleeve();
// The light runs a little over the edges that are not sharp: flat faces, without the look of cut paper
{
	const key = p => p.map(x => Math.round(x * 500)).join(), at = new Map(), N = V.map(v => v.n); V.forEach((v, i) => { const k = key(v.p); if (!at.has(k)) at.set(k, []); at.get(k).push(i); });
	V.forEach((v, i) => { let s = [0, 0, 0]; for (const j of at.get(key(v.p))) if (dot(N[i], N[j]) > .62) s = add(s, N[j]); v.n = unit(add(mul(N[i], 1 - SOFT), mul(unit(s), SOFT))); });
}
const out = process.argv[2]; write({ V: V.slice(0, SPLIT[0]), T: T.slice(0, SPLIT[1]), sleeve: { V: V.slice(SPLIT[0]), T: T.slice(SPLIT[1]).map(t => t.map(x => x - SPLIT[0])) } }, out + '.hnd'); V.slice(SPLIT[0]).forEach(v => { v.uv = [1, 0, 0, 0, 0, 0, 0, 0]; }); require('fs').writeFileSync(out + '.json', JSON.stringify({ kind: 'plain', bones: BONES, joints: Object.fromEntries(ALL.map(F => [F.name, F.P])), dorsal: Object.fromEntries(ALL.map(F => [F.name, F.V])), V, T })); console.log('plain', V.length, 'points', T.length, 'triangles');
