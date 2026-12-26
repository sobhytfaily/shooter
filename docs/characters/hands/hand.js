// The hands seen in first person: a sculpted solid made into a mesh with its bone weights.
//   node docs/characters/hands/hand.js <bare|glove> <out, without its ending> [cell in cm]      docs/characters/hands/make_hands.py brings it into the game
// Axes of the right hand, origin at the wrist joint, cm: f to the fingers, a to the thumb's side, n out of the palm. The left hand is its mirror picture.
// The joints turn the way the game's animations know them; how far apart they are is that of a real hand (the bought characters have mittens).
'use strict';
const fs = require('fs');
const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const len = a => Math.hypot(a[0], a[1], a[2]), unit = a => mul(a, 1 / (len(a) || 1)), cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const clamp = (x, a = 0, b = 1) => x < a ? a : x > b ? b : x, lerp = (a, b, t) => a + (b - a) * t, step = (a, b, x) => { const t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t); };
const smin = (a, b, k) => { const h = Math.max(k - Math.abs(a - b), 0) / k; return Math.min(a, b) - h * h * h * k / 6; }, smax = (a, b, k) => -smin(-a, -b, k), bell = (x, w) => Math.exp(-(x * x) / (w * w));

// ---------------------------------------------------------------- the bones
const SHORT = .87;                                                       // a little shorter than real fingers: stronger, and it goes with the characters
const PALM = process.argv[2] === 'bare' || process.argv[2] === 'glove' ? 1 : .86;       // and the palm with them, or the hand looks stretched; the sculpt below is written for the long one
const chain = (at, ...legs) => { const out = [[at[0] * PALM, at[1], at[2]]], k = at[1] === 2.45 ? .87 : SHORT; for (const [l, d] of legs) out.push(add(out[out.length - 1], mul(unit(d), l * k))); return out; };
const FINGERS = {
	index: { P: chain([10.1, 2.62, -.15], [4.5, [.985, .13, .02]], [3.1, [.968, .11, .225]], [2.55, [.95, .10, .30]]), r: [1.06, 1.01, 1.04, .955, .92, .90, .76] },
	middle: { P: chain([10.35, .48, -.28], [4.85, [.988, -.02, .13]], [3.45, [.975, -.02, .20]], [2.7, [.95, -.02, .30]]), r: [1.09, 1.04, 1.07, .98, .94, .92, .78] },
	ring: { P: chain([9.95, -1.60, -.12], [4.45, [.985, -.09, .13]], [3.25, [.97, -.08, .20]], [2.6, [.95, -.07, .30]]), r: [1.03, .985, 1.01, .925, .885, .87, .74] },
	pinky: { P: chain([9.15, -3.42, .22], [3.55, [.98, -.15, .14]], [2.35, [.965, -.13, .22]], [2.3, [.94, -.11, .32]]), r: [.92, .87, .895, .82, .785, .77, .66] },
	thumb: { P: chain([2.7, 2.45, 1.15], [4.75, [.83, .52, .20]], [3.55, [.842, .30, .42]], [3.0, [.86, .24, .42]]), r: [1.50, 1.36, 1.24, 1.13, 1.18, 1.15, .94] } };
for (const [name, F] of Object.entries(FINGERS)) {
	F.name = name; F.K = [F.P[0][0] / PALM, F.P[0][1], F.P[0][2]]; F.L = [0, 1, 2].map(i => len(sub(F.P[i + 1], F.P[i]))); F.D = [0, 1, 2].map(i => unit(sub(F.P[i + 1], F.P[i])));
	const back = name === 'thumb' ? [-.1, .80, -.62] : [0, 0, -1];
	F.V = F.D.map(d => unit(sub(back, mul(d, dot(back, d))))); F.U = F.D.map((d, i) => cross(d, F.V[i]));   // V to the nail, U to the side
	F.J = [0, 1, 2].map(i => unit(add(F.D[Math.max(i - 1, 0)], F.D[i])));   // a joint's own plane: where it is measured from never jumps in the bend
	F.end = add(F.P[2], mul(F.D[2], F.L[2] - F.r[6]));                   // middle of the round tip
	F.S = [F.P[0], F.P[1], F.P[2], F.end]; F.l = [0, 1, 2].map(i => len(sub(F.S[i + 1], F.S[i])));
}
const ALL = Object.values(FINGERS), LONG = ALL.slice(0, 4);

// Where a point is along a finger: t 0..3 (joint to joint), u to the side, v to the nail, d to the bone
function along(F, p) {
	let best = { d: 1e9 };
	for (let i = 0; i < 3; i++) {
		const q = sub(p, F.S[i]), h = clamp(dot(q, F.D[i]) / F.l[i], i === 0 ? -.25 : 0, 1), c = sub(q, mul(F.D[i], h * F.l[i])), d = len(c);
		if (d < best.d) best = { d, i, t: i + h, u: dot(c, F.U[i]), v: dot(c, F.V[i]), x: dot(q, F.D[i]) };
	}
	return best;
}
const width = (F, t) => { const x = clamp(t * 2, 0, 6), i = Math.min(5, Math.floor(x)); let h = x - i; h = h * h * (3 - 2 * h); return lerp(F.r[i], F.r[i + 1], h); };
const cone = (p, a, b, ra, rb) => { const q = sub(p, a), e = sub(b, a), h = clamp(dot(q, e) / dot(e, e)); return len(sub(q, mul(e, h))) - lerp(ra, rb, h); };
const egg = (p, c, r) => { const q = sub(p, c), k0 = Math.hypot(q[0] / r[0], q[1] / r[1], q[2] / r[2]), k1 = Math.hypot(q[0] / r[0] ** 2, q[1] / r[1] ** 2, q[2] / r[2] ** 2); return k0 < 1e-6 ? -Math.min(...r) : k0 * (k0 - 1) / k1; };
const oval = p => { const h = step(-7, 1.5, p[0]), a = lerp(3.5, 2.78, h), n = lerp(2.95, 1.86, h), x = (p[1] + .05) / a, y = (p[2] - .02) / n, k = Math.hypot(x, y), g = Math.hypot(x / a, y / n) || 1; return Math.max(k < 1e-6 ? -n : k * (k - 1) / g, -7.2 - p[0]); };   // forearm and wrist
const noise = (() => {                                                   // smooth, -1..1
	const h = (x, y, z) => { let n = Math.imul(x, 374761393) ^ Math.imul(y, 668265263) ^ Math.imul(z, 1274126177); n = Math.imul(n ^ (n >>> 13), 1103515245); return ((n ^ (n >>> 16)) >>> 0) / 2147483648 - 1; };
	return (x, y, z) => { const i = Math.floor(x), j = Math.floor(y), k = Math.floor(z), s = t => t * t * (3 - 2 * t), u = s(x - i), v = s(y - j), w = s(z - k); let o = 0; for (let c = 0; c < 8; c++) o += h(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2)) * (c & 1 ? u : 1 - u) * (c & 2 ? v : 1 - v) * (c & 4 ? w : 1 - w); return o; };
})();

// ---------------------------------------------------------------- the bare hand
const WRIST = [[.1, 1.25, -.15], [0, .45, -.25], [0, -.40, -.2], [.2, -1.25, .0]];
function palm(p) {
	if (p[0] > 0) p = [p[0] / PALM, p[1], p[2]];
	let d = 1e9;
	LONG.forEach((F, i) => { d = smin(d, cone(p, WRIST[i], add(F.K, [-.15, 0, .22]), 1.42, 1.02), i ? 1.5 : .01); });
	d = smin(d, egg(p, [8.5, -.35, .85], [2.5, 3.85, 1.02]), .9);        // under the knuckles
	d = smin(d, egg(p, [4.4, -2.35, .95], [4.0, 1.45, 1.25]), 1.0);      // heel of the little finger
	d = smin(d, egg(p, [4.1, 2.35, 1.45], [3.1, 1.60, 1.28]), 1.1);      // ball of the thumb
	d = smin(d, cone(p, [4.6, 3.0, .7], [8.7, 2.9, .30], .95, .72), 1.4);   // the skin between thumb and first finger
	d = smax(d, -egg(p, [6.0, .10, 3.05], [3.4, 1.55, 1.55]), 1.2);      // the hollow
	d = smin(d, smax(oval(p), p[0] - 2.6, 3.2), 2.2);
	return d;
}
function finger(F, p, w, glove) {
	let d = w.d - width(F, w.t);
	const back = step(.05, .55, w.v / (w.d + .01)), front = step(.05, .6, -w.v / (w.d + .01)), thumb = F.name === 'thumb', s = F.r[2];
	// The pad of the tip and the flesh between the joints on the palm's side
	for (let i = 0; i < 3; i++) {                                            // each in its own bone's axes, or there is a crack where one ends and the next begins
		const q = sub(p, F.P[i]), x = dot(q, F.D[i]); if (x < -.6 || x > F.L[i] + .6) continue;
		const u = dot(q, F.U[i]), v = dot(q, F.V[i]); d = smin(d, i === 2 ? egg([x, u, v], [F.L[2] * .52, 0, -.16 * s], [F.L[2] * .40, .80 * s, .86 * s]) : egg([x, u, v], [F.l[i] * (i ? .5 : .60), 0, -.22 * s], [F.l[i] * .40, .84 * s, .90 * s]), .3);
	}
	d += .055 * back * step(2.05, 2.5, w.t);                                  // flat under the nail
	if (!glove) {
		const k = thumb ? [1.98] : [1.0, 1.98];
		for (const j of k) { const x = dot(sub(p, F.P[Math.ceil(j)]), F.J[Math.ceil(j)]) + (j < 2 && j > 1 ? .06 : 0); if (Math.abs(x) > 2) continue; d += front * (.075 * bell(x, .115) + .04 * bell(x + .36, .10)); d -= back * .06 * bell(x, .62); for (const o of [-.42, -.14, .14, .42]) d += back * .020 * bell(x - o + .10 * w.u * w.u * Math.sign(o), .085) * step(.95, .25, Math.abs(w.u)); }
	}
	return d;
}
function nail(F, w) {                                                    // how far inside the nail, in cm; its bed is a little shield
	if (w.i !== 2 || w.v < 0) return -1;
	const s = F.name === 'thumb' ? 1.16 : F.r[4], x = w.x - (F.L[2] - .80 * s - .04), y = Math.atan2(w.u, w.v) * F.r[5], L = .72 * s, W = .60 * s;
	return .5 * (1 - (Math.abs(x) / L) ** 2.6 - (Math.abs(y) / W) ** 2.6) * W;
}
function bare(p, glove) {
	const W = ALL.map(F => along(F, p)); let d = palm(p), fingers = 1e9, near = 0, nd = 1e9;
	ALL.forEach((F, i) => {
		const e = finger(F, p, W[i], glove); if (e < nd) { nd = e; near = i; }
		if (i < 4) fingers = smin(fingers, e, .10);                           // fingers touch, they don't grow together
	});
	d = smin(d, fingers, .75);
	d = smin(d, finger(FINGERS.thumb, p, W[4], glove), 1.0);
	for (const F of LONG) d = smin(d, len(sub(p, add(F.P[0], [-.1, 0, -.18]))) - .90 * F.r[0], .95);   // the knuckles
	if (!glove) {
		// Tendons from the knuckles to the wrist, and the lines of the palm
		LONG.forEach((F, i) => { const a = F.P[0], b = [2.2, lerp(.3, F.P[0][1], .28), 0], h = clamp((p[0] - b[0]) / (a[0] - b[0])), c = lerp(b[1], a[1], h); if (p[2] < 0) d -= .055 * bell(p[1] - c, .34) * step(0, .35, h) * step(1.06, .82, h); });
		if (p[2] > .4) {
			const L1 = 8.05 + .16 * (p[1] - .5) - .035 * (p[1] + 1.2) ** 2, L2 = 6.55 + .55 * (p[1]) - .10 * p[1] * p[1];
			d += .07 * bell(p[0] - L1, .13) * step(-4.2, -3.2, p[1]) * step(2.7, 1.7, p[1]); d += .07 * bell(p[0] - L2, .13) * step(-3.0, -1.6, p[1]) * step(3.4, 2.6, p[1]);
			const q = Math.hypot(p[0] - 3.2, (p[1] - 3.1) * 1.25); d += .075 * bell(q - 3.55, .14) * step(3.4, 2.4, p[1]) * step(7.4, 6.4, p[0]) * step(.8, 1.8, p[0]);
		}
		for (const x of [-.55, -.95]) d += .035 * bell(p[0] - x, .11) * step(.2, .8, p[2]);
		const q = nail(ALL[near], W[near]); d += .060 * bell(q + .06, .075) - .035 * step(-.02, .10, q);
	}
	return { d, W, near, nd };
}

// ---------------------------------------------------------------- the glove over it, after a photograph of a combat glove
const KNUCKLES = LONG.map(F => F.P[0]);
const arc = a => { const t = clamp((a + 3.42) / 6.04, -.2, 1.2); return 9.35 + 1.85 * t - 1.22 * t * t; };   // the row of knuckles seen from above
function glove(p) {
	const B = bare(p, true), w = B.W[B.near], F = ALL[B.near], thumb = B.near === 4, m = { shell: -9, leather: -9, rib: -9, band: -9, vent: -9, seam: 9, run: 0, tab: -9 };
	const onFinger = w.t > (thumb ? .55 : .30), backside = w.v / (w.d + .01); let d = B.d - .15;
	// Cloth gives at the joints
	const cloth = noise(p[0] * .9, p[1] * .9, p[2] * .9 + 7) * .5 + noise(p[0] * 2.1 + 5, p[1] * 2.1, p[2] * 2.1) * .28; d -= .055 * cloth;
	if (onFinger) for (const j of thumb ? [2] : [1, 2]) { const q = dot(sub(p, F.P[j]), F.J[j]) / F.L[1]; d += .075 * step(.1, .7, -backside) * (bell(q, .045) + .7 * bell(q - .13, .04) + .7 * bell(q + .13, .04)) - .05 * step(-.2, .5, -backside) * (bell(q - .055, .03) + bell(q + .055, .03)); }
	if (p[0] < 2.6 && p[0] > -.8) d += .05 * Math.sin(p[0] * 5.2 + p[1] * .7) * step(2.6, 1.6, p[0]) * step(-.8, 0, p[0]);
	const top = -p[2], body = d;
	// Seams: along both sides of each finger, round the thumb, down the edge of the hand
	const seam = (dist, run, deep = .055) => { if (Math.abs(dist) < Math.abs(m.seam)) { m.seam = dist; m.run = run; } d += deep * bell(dist, .055) - .022 * (bell(Math.abs(dist) - .13, .06)); };
	if (onFinger && w.t < 2.93) seam((Math.abs(Math.atan2(w.u, w.v)) - 1.62) * w.d, w.t * 4 + (w.u > 0 ? 9 : 0));
	if (!onFinger || thumb) { const q = along(FINGERS.thumb, p), e = len(sub(p, [3.3, 2.7, 2.6])) - 3.35; if (p[2] > .9 && p[0] < 7.2 && p[0] > -.3) seam(e * .9, Math.atan2(p[1] - 2.7, p[0] - 3.3) * 3.35); }
	// Leather: a patch over the palm, the insides of thumb, first and middle finger tips
	{
		const u = Math.hypot(Math.max(Math.abs(p[0] - 5.4 + .22 * p[1]) - 2.0, 0), Math.max(Math.abs(p[1] + 2.0 - .16 * (p[0] - 5.4)) - .85 - .07 * (p[0] - 5.4), 0)) - .85;
		if (p[2] > .6 && p[1] < 2.2) m.leather = -u;
		if (onFinger && B.near !== 2 && B.near !== 3) m.leather = Math.max(m.leather, Math.min((w.t - 2.12) * F.L[2], (-backside + .30) * .9));
		if (onFinger && !thumb && w.t < .95) { const q = Math.hypot(Math.max(Math.abs(w.t - .69) * F.L[0] - .55, 0), Math.max(Math.abs(w.u) - .22, 0)); if (w.v < 0) m.leather = Math.max(m.leather, .48 - q); }
		d -= .055 * step(-.03, .05, m.leather); if (m.leather > -.3) { const q = m.leather - .14; if (Math.abs(q) < Math.abs(m.seam)) { m.seam = q; m.run = p[0] * 1.3 + p[1]; } d += .03 * bell(q, .05); }
	}
	// Ribbed panels on the backs of the fingers, over the middle joint
	if (onFinger) {
		const a = thumb ? 1.05 : .86, b = thumb ? 1.75 : 1.72; m.rib = Math.min((w.t - a) * F.L[1], (b - w.t) * F.L[1], (backside - .25) * .9);
		const x = w.t * F.L[1]; d -= step(0, .09, m.rib) * (.035 + .042 * Math.cos(x * Math.PI * 2 / .30));
		// The little oval vents behind them
		if (!thumb) { const e = .36 - Math.hypot((w.t - .60) * F.L[0] * .62, w.u); if (w.v > 0) { m.vent = e; d -= .17 * step(-.02, .10, e) - .20 * step(.13, .22, e); } }
	}
	// The hard shell over the knuckles: one piece, four domes
	if (top > -.4) {
		let dome = 0; for (const K of KNUCKLES) dome = Math.max(dome, bell(p[1] - K[1] - .06 * (p[0] - K[0]) * Math.sign(K[1] + .6), .72) * step(-2.6, -.9, p[0] - K[0]) * step(1.35, .1, p[0] - K[0]));
		const c = arc(p[1]), x = p[0] - c + .85, half = 1.62 + .20 * dome, ax = half - Math.abs(x), ay = Math.min(p[1] + 4.55, 3.70 - p[1]), R = .85;
		m.shell = ax < R && ay < R ? R - Math.hypot(R - ax, R - ay) : Math.min(ax, ay);
		const h = .17 + .36 * dome * (1 - .16 * bell(p[0] - c - .02, .30)) - .075 * bell(x + .72 + .12 * dome, .13), shell = smax(body - h, -m.shell, .24);
		if (m.shell > -.6) d = smin(d, shell, .05);
	}
	// The knitted band round the wrist, and its strap
	{
		m.band = Math.min(p[0] + 3.5, -1.0 - p[0]); d -= step(-.03, .10, m.band) * (.10 + .028 * Math.cos(Math.atan2(p[2], p[1]) * 74));
		const x = p[0] + .1 - .10 * p[1], tab = Math.min(1.45 - Math.hypot(Math.max(Math.abs(p[1] + .2) - 1.1, 0), x * .92), 9); if (top > 0) { m.tab = tab; d -= .16 * step(-.04, .10, tab); if (Math.abs(tab - .20) < Math.abs(m.seam)) { m.seam = tab - .20; m.run = p[1] * 1.2 + p[0]; } d += .03 * bell(tab - .20, .05); }
		if (p[0] < -3.5) d += .30 * step(-3.5, -3.75, p[0]);                    // under the sleeve
	}
	return { d, W: B.W, near: B.near, m };
}

// ---------------------------------------------------------------- skin to bones
const BONES = ['lowerarm', 'hand', ...ALL.flatMap(F => [1, 2, 3].map(i => F.name + '_0' + i))];
function weights(p, W) {
	const out = new Float64Array(BONES.length), arm = step(.3, -1.9, p[0]); let left = 1 - arm; out[0] = arm;
	// Each finger's share, and how much of it already moves with the finger
	const near = ALL.map((F, i) => W[i].d - width(F, W[i].t)), low = Math.min(...near); let sum = 0; const share = near.map((x, i) => { const v = Math.exp(-(x - low) * 7); sum += v; return v; });
	ALL.forEach((F, i) => {
		const q = sub(p, F.P[0]), x = dot(q, F.D[0]), w = W[i], s = share[i] / sum * left, front = step(.2, -.8, w.v);
		let on;
		if (i === 4) on = step(-1.6, 1.9, x) * step(2.4, .6, w.d - width(F, w.t));
		else on = step(-.95, 1.05 + .9 * front, x) * step(1.5, .7, w.d - width(F, w.t));
		const j1 = step(-.17, .17, (w.t - 1)), j2 = step(-.20, .20, (w.t - 2));
		const a = s * on; out[2 + i * 3] += a * (1 - j1); out[3 + i * 3] += a * j1 * (1 - j2); out[4 + i * 3] += a * j2; out[1] += s - a;
	});
	return out;
}

// ---------------------------------------------------------------- the mesh: one point in each cell the skin goes through
function mesh(kind, cell) {
	const f = kind === 'glove' ? glove : p => bare(p, false), lo = [-7, -6.6, -3.4], hi = [21.6, 9.6, 7.4], n = lo.map((x, i) => Math.ceil((hi[i] - x) / cell) + 1), at = (i, j, k) => (k * n[1] + j) * n[0] + i, G = new Float32Array(n[0] * n[1] * n[2]).fill(9);
	// Coarse first: far from the skin nothing is worked out
	const B = 6, D = p => f(p).d;
	for (let k = 0; k < n[2]; k += B) for (let j = 0; j < n[1]; j += B) for (let i = 0; i < n[0]; i += B) {
		const c = [lo[0] + (i + B / 2) * cell, lo[1] + (j + B / 2) * cell, lo[2] + (k + B / 2) * cell], d = D(c), far = Math.abs(d) > B * cell * 1.25 + .5;
		for (let z = k; z < Math.min(k + B, n[2]); z++) for (let y = j; y < Math.min(j + B, n[1]); y++) for (let x = i; x < Math.min(i + B, n[0]); x++) G[at(x, y, z)] = far ? d : D([lo[0] + x * cell, lo[1] + y * cell, lo[2] + z * cell]);
	}
	const id = new Map(), P = [], T = [];
	const cellOf = (i, j, k) => {
		const key = at(i, j, k); if (id.has(key)) return id.get(key);
		const c = [0, 0, 0]; let m = 0;
		for (let e = 0; e < 12; e++) {
			const ax = e >> 2, u = (ax + 1) % 3, v = (ax + 2) % 3, a = [0, 0, 0]; a[u] = e & 1; a[v] = e >> 1 & 1; const b = a.slice(); b[ax] = 1;
			const ga = G[at(i + a[0], j + a[1], k + a[2])], gb = G[at(i + b[0], j + b[1], k + b[2])]; if ((ga < 0) === (gb < 0)) continue;
			const t = ga / (ga - gb); for (let q = 0; q < 3; q++) c[q] += lerp(a[q], b[q], t); m++;
		}
		P.push([lo[0] + (i + c[0] / m) * cell, lo[1] + (j + c[1] / m) * cell, lo[2] + (k + c[2] / m) * cell]); id.set(key, P.length - 1); return P.length - 1;
	};
	for (let k = 1; k < n[2] - 1; k++) for (let j = 1; j < n[1] - 1; j++) for (let i = 1; i < n[0] - 1; i++) for (let ax = 0; ax < 3; ax++) {
		const b = [i, j, k]; b[ax]++; const g0 = G[at(i, j, k)] < 0, g1 = G[at(...b)] < 0; if (g0 === g1) continue;
		const u = (ax + 1) % 3, v = (ax + 2) % 3, q = (x, y) => { const c = [i, j, k]; c[u] -= x; c[v] -= y; return cellOf(...c); }, Q = [q(1, 1), q(0, 1), q(0, 0), q(1, 0)]; if (!g0) Q.reverse(); T.push(Q);
	}
	// Onto the skin itself, evenly spread
	const E = .02, grad = p => { const g = [0, 0, 0]; for (let q = 0; q < 3; q++) { const a = p.slice(), b = p.slice(); a[q] += E; b[q] -= E; g[q] = (D(a) - D(b)) / (2 * E); } return g; };
	const ring = P.map(() => []); for (const Q of T) for (let q = 0; q < 4; q++) ring[Q[q]].push(Q[(q + 1) % 4], Q[(q + 3) % 4]);
	for (let pass = 0; pass < 3; pass++) {
		const N = P.map(p => { const g = grad(p), l2 = Math.max(dot(g, g), .3), d = D(p), s = clamp(d / l2, -cell, cell); return { p: sub(p, mul(g, s)), g: unit(g) }; });
		for (let i = 0; i < P.length; i++) {
			P[i] = N[i].p; if (pass === 2) continue;
			let c = [0, 0, 0]; for (const j of ring[i]) c = add(c, N[j].p); c = sub(mul(c, 1 / ring[i].length), N[i].p); P[i] = add(N[i].p, mul(sub(c, mul(N[i].g, dot(c, N[i].g))), .5));
		}
	}
	return { P, T, f, D, grad };
}

function build(kind, cell) {
	const M = mesh(kind, cell), V = M.P.map(p => {
		const r = M.f(p), g = unit(M.grad(p)), m = r.m || {}, w = r.W[r.near], F = ALL[r.near]; let ao = 0, s = 0; for (const [h, k] of [[.18, 1], [.45, .8], [.95, .6], [1.8, .4]]) { ao += k * clamp(M.D(add(p, mul(g, h))) / h); s += k; } const cav = clamp(.5 + (M.D(add(p, mul(g, .06))) - .06 + M.D(sub(p, mul(g, .06))) + .06) * 6);
		const W = [...weights(p, r.W)].map((x, i) => [x, i]).sort((a, b) => b[0] - a[0]).slice(0, 4).filter(x => x[0] > .02), S = W.reduce((t, x) => t + x[0], 0);
		return { p, n: g, ao: ao / s, cav, nail: kind === 'bare' ? nail(F, w) : -1, tip: clamp((w.t - 2) * (r.near === 4 || w.t > 0 ? 1 : 0)), uv: kind === 'glove' ? [m.shell, m.leather, m.rib, m.band, m.seam, m.run, m.vent, m.tab] : [w.t, w.u, w.v, p[0], nail(F, w), r.near, 0, 0], w: W.map(x => [x[1], x[0] / S]) };
	});
	const tris = []; for (const [a, b, c, d] of M.T) { const e = (x, y) => len(sub(V[x].p, V[y].p)); if (e(a, c) < e(b, d)) tris.push([a, b, c], [a, c, d]); else tris.push([a, b, d], [b, c, d]); }
	const good = tris.filter(([a, b, c]) => a !== b && b !== c && c !== a), k = good[Math.floor(good.length / 2)]; let out = 0; for (const [a, b, c] of good) out += dot(cross(sub(V[b].p, V[a].p), sub(V[c].p, V[a].p)), V[a].n) > 0 ? 1 : -1; if (out < 0) for (const t of good) t.reverse();
	return { V, T: good };                                                   // seen from outside the corners go against the clock; Unreal wants them with it, see write
}
module.exports = { write, build, finger, palm, bare, along, weights, smin, bell, FINGERS, ALL, BONES, PALM, add, sub, mul, dot, len, unit, cross, lerp, clamp, step };

// Both hands for the game: UShooterEditorUtils::FillHands reads this. Places are those of the bought characters' standing pose, where the arms point straight out
const WRISTS = { r: [-79.88, -3.73, 135.44], l: [79.89, -3.09, 135.39] };
function write(H, file) {
	const out = [], word = t => { const b = Buffer.alloc(4 + t.length); b.writeUInt32LE(t.length, 0); b.write(t, 4, 'latin1'); out.push(b); }, num = (...x) => { const b = Buffer.alloc(4 * x.length); x.forEach((v, i) => b.writeUInt32LE(v, i * 4)); out.push(b); }, real = (...x) => { const b = Buffer.alloc(4 * x.length); x.forEach((v, i) => b.writeFloatLE(v, i * 4)); out.push(b); };
	const place = (p, side) => [WRISTS[side][0] + (side === 'r' ? -p[0] : p[0]), WRISTS[side][1] + p[1], WRISTS[side][2] - p[2]];
	num(0x32444E48, BONES.length * 2);
	for (const side of ['r', 'l']) BONES.forEach((b, i) => { word(b + '_' + side); const F = ALL[Math.floor((i - 2) / 3)]; num(i < 2 ? 0 : 1); real(...(i < 2 ? [0, 0, 0] : place(F.P[(i - 2) % 3], side))); });
	num(1 + (H.sleeve ? 1 : 0));
	for (const [name, G] of [['Hand', H], ...(H.sleeve ? [['Sleeve', H.sleeve]] : [])]) {
	word(name); num(G.V.length * 2, G.T.length * 2);
	const each = Buffer.alloc(68 * G.V.length * 2); let o = 0; const byte = x => Math.round(clamp(x) * 255);
	for (const side of ['r', 'l']) for (const v of G.V) {
		for (const x of [...place(v.p, side), side === 'r' ? -v.n[0] : v.n[0], v.n[1], -v.n[2]]) o = each.writeFloatLE(x, o);
		for (const x of [v.ao, v.cav, v.tip, side === 'r' ? 1 : 0]) o = each.writeUInt8(byte(x), o); for (const x of v.uv) o = each.writeFloatLE(x, o);
		for (let i = 0; i < 4; i++) o = each.writeUInt8(v.w[i] ? v.w[i][0] + (side === 'l' ? BONES.length : 0) : 0, o); for (let i = 0; i < 4; i++) o = each.writeUInt8(v.w[i] ? byte(v.w[i][1]) : 0, o);
	}
	out.push(each); const tri = Buffer.alloc(12 * G.T.length * 2); o = 0; for (const side of [0, 1]) for (const [a, b, c] of G.T) for (const x of side ? [a, b, c] : [a, c, b]) o = tri.writeUInt32LE(x + side * G.V.length, o); out.push(tri);
	}
	fs.writeFileSync(file, Buffer.concat(out));
}
if (require.main === module) {
	const [kind, out, cell] = process.argv.slice(2), t = Date.now(), H = build(kind, +(cell || .13)); write(H, out + '.hnd'); fs.writeFileSync(out + '.json', JSON.stringify({ kind, bones: BONES, joints: Object.fromEntries(ALL.map(F => [F.name, F.P])), dorsal: Object.fromEntries(ALL.map(F => [F.name, F.V])), V: H.V.map(v => ({ ...v, p: v.p.map(x => +x.toFixed(4)), n: v.n.map(x => +x.toFixed(4)), uv: v.uv.map(x => +x.toFixed(3)) })), T: H.T }));
	const q = [0, 1, 2].map(i => [Math.min(...H.V.map(v => v.p[i])).toFixed(1), Math.max(...H.V.map(v => v.p[i])).toFixed(1)].join('..')); console.log(kind, H.V.length, 'points', H.T.length, 'triangles', q.join('  '), Date.now() - t, 'ms');
}
