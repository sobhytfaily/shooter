// The first-person hands outside the engine: poses the glove (docs/characters/hands/plain.js) on a gun written by Shooter.Test.Grip.
// Everything in the gun's axes, cm of the body: X left, Y barrel, Z up. Used by fit_fingers.js
'use strict';
const fs = require('fs');
const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], len = a => Math.hypot(a[0], a[1], a[2]), unit = a => mul(a, 1 / (len(a) || 1));
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const qinv = q => [-q[0], -q[1], -q[2], q[3]], qrot = (q, v) => { const t = mul(cross(q, v), 2); return add(add(v, mul(t, q[3])), cross(q, t)); }, qaxis = (a, deg) => { const h = deg * Math.PI / 360, s = Math.sin(h); return [a[0] * s, a[1] * s, a[2] * s, Math.cos(h)]; };
const qbetween = (a, b) => { a = unit(a); b = unit(b); const c = cross(a, b), w = 1 + dot(a, b), n = Math.hypot(...c, w); return [c[0] / n, c[1] / n, c[2] / n, w / n]; };
const WRISTS = { r: [-79.88, -3.73, 135.44], l: [79.89, -3.09, 135.39] }, NAMES = ['index', 'middle', 'ring', 'pinky', 'thumb'];
const HAND = JSON.parse(fs.readFileSync(process.env.HAND || __dirname + '/../../Saved/Hands/plain.json', 'utf8'));

function readGrip(file) {
	const g = { bones: {}, rest: {}, parts: [], eye: null, name: '', kind: '' }; let part = null;
	for (const l of fs.readFileSync(file, 'utf8').split('\n')) {
		const w = l.split(' ');
		if (l[0] === 'T') part.T.push(w.slice(1).map(Number));
		else if (l[0] === 'B') g.bones[w[1]] = { up: w[2], p: w.slice(3, 6).map(Number), q: w.slice(6, 10).map(Number) };
		else if (l[0] === 'R') g.rest[w[1]] = { p: w.slice(2, 5).map(Number), q: w.slice(5, 9).map(Number) };
		else if (l[0] === 'M') g.parts.push(part = { name: w.slice(1, -1).join(' '), T: [] });
		else if (l[0] === 'C') g.eye = { p: w.slice(1, 4).map(Number), x: w.slice(4, 7).map(Number), z: w.slice(7, 10).map(Number), fov: +w[10] };
		else if (l[0] === 'G') { g.name = w[1]; g.kind = w[2] || 'None'; }
	}
	return g;
}

// One side's hand at rest, in the body's own axes, with the axes each joint turns about
function makeSide(side, grip) {
	const W = WRISTS[side], spot = p => [W[0] + (side === 'r' ? -p[0] : p[0]), W[1] + p[1], W[2] - p[2]], way = d => [side === 'r' ? -d[0] : d[0], d[1], -d[2]];
	const F = NAMES.map(n => {
		const J = HAND.joints[n].map(spot), D = [0, 1, 2].map(i => unit(sub(J[i + 1], J[i]))), V = HAND.dorsal[n].map(way).map((v, i) => unit(sub(v, mul(D[i], dot(v, D[i]))))), X = [0, 1, 2].map(i => unit(cross(V[i], D[i])));
		return { name: n, J, D, V, X, S: mul(V[0], Math.sign(cross(V[0], D[0])[1]) || 1), L: [0, 1, 2].map(i => len(sub(J[i + 1], J[i]))), rest: [1, 2, 3].map(i => grip.rest[`${n}_0${i}_${side}`].q) };
	});
	const verts = HAND.V.map(v => ({ p: spot(v.p), n: way(v.n), w: v.w, kind: v.uv[0], f: v.p }));
	return { side, F, verts, hand: grip.rest['hand_' + side], arm: grip.rest['lowerarm_' + side], spot, way };
}
// Angles of a finger: [knuckle, middle, end, spread, twist]; the turns of its three bones and where its joints come to, still in the body's axes at rest
function bend(F, c) {
	const own = [qmul(qaxis(F.X[0], c[0]), qmul(qaxis(F.S, c[3] || 0), qaxis(F.D[0], c[4] || 0))), qaxis(F.X[1], c[1]), qaxis(F.X[2], c[2])], Q = [own[0]], P = [F.J[0]];
	for (let i = 1; i < 3; i++) { P.push(add(P[i - 1], qrot(Q[i - 1], sub(F.J[i], F.J[i - 1])))); Q.push(qmul(Q[i - 1], own[i])); }
	P.push(add(P[2], qrot(Q[2], sub(F.J[3], F.J[2]))));
	return { Q, P };
}
// Where the hand is: q the turn from rest to the gun, p the wrist
const place = (H, at, x) => add(qrot(at.q, sub(x, H.hand.p)), at.p);
const handAt = (H, bone) => ({ q: qmul(bone.q, qinv(H.hand.q)), p: bone.p });

// The angles that come closest to directions seen in the game: used to start from what is there
function anglesFrom(H, at, grip, i) {
	const F = H.F[i], names = [1, 2, 3].map(k => `${F.name}_0${k}_${H.side}`), back = qinv(at.q), out = [0, 0, 0, 0, 0], q = names.map((n, k) => qmul(qmul(back, grip.bones[n].q), qinv(F.rest[k])));
	const own = [q[0], qmul(qinv(q[0]), q[1]), qmul(qinv(q[1]), q[2])];
	const about = (r, x) => 2 * Math.atan2(dot(r, x), r[3]) * 180 / Math.PI, wrap = a => a > 180 ? a - 360 : a < -180 ? a + 360 : a;
	const d = qrot(own[0], F.D[0]); out[0] = -Math.atan2(dot(d, F.V[0]), dot(d, F.D[0])) * 180 / Math.PI; out[3] = Math.asin(Math.max(-1, Math.min(1, dot(d, unit(cross(F.S, F.D[0])))))) * 180 / Math.PI;
	out[1] = wrap(about(own[1], F.X[1])); out[2] = wrap(about(own[2], F.X[2])); return out;
}

// Distance to the gun round one hand, below zero inside: a grid
function field(parts, lo, hi, cell = .2, band = 2.6) {
	const n = lo.map((x, i) => Math.ceil((hi[i] - x) / cell) + 1), G = new Float32Array(n[0] * n[1] * n[2]).fill(band), at = (i, j, k) => (k * n[1] + j) * n[0] + i;
	const near = (p, a, b, c) => {                                          // closest point on a triangle
		const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
		const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b; const vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return add(a, mul(ab, d1 / (d1 - d3)));
		const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c; const vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return add(a, mul(ac, d2 / (d2 - d6)));
		const va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return add(b, mul(sub(c, b), (d4 - d3) / (d4 - d3 + d5 - d6))); const v = 1 / (va + vb + vc); return add(a, add(mul(ab, vb * v), mul(ac, vc * v)));
	};
	for (const part of parts) for (const t of part.T) {
		const a = t.slice(0, 3), b = t.slice(3, 6), c = t.slice(6, 9), l = [0, 1, 2].map(i => Math.max(0, Math.floor((Math.min(a[i], b[i], c[i]) - band - lo[i]) / cell))), h = [0, 1, 2].map(i => Math.min(n[i] - 1, Math.ceil((Math.max(a[i], b[i], c[i]) + band - lo[i]) / cell)));
		if (l.some((x, i) => x > h[i])) continue; const N = unit(cross(sub(b, a), sub(c, a)));
		for (let k = l[2]; k <= h[2]; k++) for (let j = l[1]; j <= h[1]; j++) for (let i = l[0]; i <= h[0]; i++) {
			const p = [lo[0] + i * cell, lo[1] + j * cell, lo[2] + k * cell], e = at(i, j, k); if (Math.abs(dot(sub(p, a), N)) >= G[e]) continue;
			const d = len(sub(p, near(p, a, b, c))); if (d < G[e]) G[e] = d;
		}
	}
	// Outside is what can be reached from the edge without crossing the skin
	const boxes = parts.map(q => { const a = [1e9, 1e9, 1e9], b = [-1e9, -1e9, -1e9]; for (const v of q.T) for (let i = 0; i < 9; i++) { if (v[i] < a[i % 3]) a[i % 3] = v[i]; if (v[i] > b[i % 3]) b[i % 3] = v[i]; } return [a, b]; }), clear = (i, j, k) => { const p = [lo[0] + i * cell, lo[1] + j * cell, lo[2] + k * cell]; return boxes.every(([a, b]) => p.some((x, m) => x < a[m] - .05 || x > b[m] + .05)); };   // outside every part for sure: where the box cuts through the gun, its inside is not
	const out = new Uint8Array(G.length), stack = [], wall = cell * .62, hole = Math.max(wall, .4); for (let k = 0; k < n[2]; k++) for (let j = 0; j < n[1]; j++) for (let i = 0; i < n[0]; i++) if ((!i || !j || !k || i === n[0] - 1 || j === n[1] - 1 || k === n[2] - 1) && G[at(i, j, k)] > 1.2 && clear(i, j, k)) { out[at(i, j, k)] = 1; stack.push([i, j, k]); }
	while (stack.length) { const [i, j, k] = stack.pop(); for (const [x, y, z] of [[i + 1, j, k], [i - 1, j, k], [i, j + 1, k], [i, j - 1, k], [i, j, k + 1], [i, j, k - 1]]) { if (x < 0 || y < 0 || z < 0 || x >= n[0] || y >= n[1] || z >= n[2]) continue; const e = at(x, y, z); if (out[e] || G[e] < hole) continue; out[e] = 1; stack.push([x, y, z]); } }
	for (let turn = 0; turn < Math.ceil(hole / cell) + 1; turn++) { const more = []; for (let k = 0; k < n[2]; k++) for (let j = 0; j < n[1]; j++) for (let i = 0; i < n[0]; i++) { const e = at(i, j, k); if (out[e] || G[e] < wall || G[e] > hole + cell) continue; if ((i && out[e - 1]) || (i < n[0] - 1 && out[e + 1]) || (j && out[e - n[0]]) || (j < n[1] - 1 && out[e + n[0]]) || (k && out[e - n[0] * n[1]]) || (k < n[2] - 1 && out[e + n[0] * n[1]])) more.push(e); } for (const e of more) out[e] = 1; }
	for (let k = 0; k < n[2]; k++) for (let j = 0; j < n[1]; j++) for (let i = 0; i < n[0]; i++) { const e = at(i, j, k); if (out[e]) continue; let edge = false; for (const [x, y, z] of [[i + 1, j, k], [i - 1, j, k], [i, j + 1, k], [i, j - 1, k], [i, j, k + 1], [i, j, k - 1]]) if (x >= 0 && y >= 0 && z >= 0 && x < n[0] && y < n[1] && z < n[2] && out[at(x, y, z)]) edge = true; if (!(edge && G[e] < wall)) G[e] = -G[e]; }
	const f = p => {
		const x = (p[0] - lo[0]) / cell, y = (p[1] - lo[1]) / cell, z = (p[2] - lo[2]) / cell, i = Math.floor(x), j = Math.floor(y), k = Math.floor(z); if (i < 0 || j < 0 || k < 0 || i >= n[0] - 1 || j >= n[1] - 1 || k >= n[2] - 1) return band;
		const u = x - i, v = y - j, w = z - k, e = at(i, j, k), a = n[0], b = n[0] * n[1]; const A = G[e] * (1 - u) + G[e + 1] * u, B = G[e + a] * (1 - u) + G[e + a + 1] * u, C = G[e + b] * (1 - u) + G[e + b + 1] * u, D = G[e + a + b] * (1 - u) + G[e + a + b + 1] * u;
		return (A * (1 - v) + B * v) * (1 - w) + (C * (1 - v) + D * v) * w;
	};
	return f;
}
// The whole glove as posed: [place, direction] of every point. arm: where the elbow is, so the sleeve follows
function posed(H, at, angles, elbow) {
	const B = H.F.map((F, i) => bend(F, angles[i])), restArm = unit(sub(H.hand.p, H.arm.p)), armQ = elbow ? qmul(qbetween(qrot(at.q, restArm), sub(at.p, elbow)), at.q) : at.q;
	return H.verts.map(v => {
		let p = [0, 0, 0], n = [0, 0, 0];
		for (const [b, w] of v.w) {
			let x, d; if (b === 1) { x = place(H, at, v.p); d = qrot(at.q, v.n); } else if (b === 0) { x = add(qrot(armQ, sub(v.p, H.hand.p)), at.p); d = qrot(armQ, v.n); }
			else { const i = Math.floor((b - 2) / 3), k = (b - 2) % 3; x = place(H, at, add(B[i].P[k], qrot(B[i].Q[k], sub(v.p, H.F[i].J[k])))); d = qrot(at.q, qrot(B[i].Q[k], v.n)); }
			p = add(p, mul(x, w)); n = add(n, mul(d, w));
		}
		return [p, unit(n)];
	});
}
module.exports = { HAND, NAMES, readGrip, makeSide, bend, place, handAt, anglesFrom, field, posed, add, sub, mul, dot, cross, len, unit, qmul, qinv, qrot, qaxis, qbetween };
