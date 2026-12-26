// Shapes, distances and pictures for the knife moves
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]], sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], mul = (a, s) => [a[0] * s, a[1] * s, a[2] * s], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], len = a => Math.hypot(a[0], a[1], a[2]), unit = a => { const l = len(a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; }, lerp = (a, b, t) => [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t], clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x));
// quaternions x y z w, a*b: b first
const Q = {
	mul: (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]],
	inv: q => [-q[0], -q[1], -q[2], q[3]], axis: (a, r) => { const s = Math.sin(r / 2); return [a[0] * s, a[1] * s, a[2] * s, Math.cos(r / 2)]; },
	rot: (q, v) => { const t = mul(cross(q, v), 2); return add(add(v, mul(t, q[3])), cross(q, t)); },
	unit: q => { const l = Math.hypot(...q); return q.map(x => x / l); },
	cols: (x, y, z) => { // the turn that takes the axes to these
		const m00 = x[0], m10 = x[1], m20 = x[2], m01 = y[0], m11 = y[1], m21 = y[2], m02 = z[0], m12 = z[1], m22 = z[2], t = m00 + m11 + m22; let s;
		if (t > 0) { s = Math.sqrt(t + 1) * 2; return [(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, s / 4]; }
		if (m00 > m11 && m00 > m22) { s = Math.sqrt(1 + m00 - m11 - m22) * 2; return [s / 4, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s]; }
		if (m11 > m22) { s = Math.sqrt(1 + m11 - m00 - m22) * 2; return [(m01 + m10) / s, s / 4, (m12 + m21) / s, (m02 - m20) / s]; }
		s = Math.sqrt(1 + m22 - m00 - m11) * 2; return [(m02 + m20) / s, (m12 + m21) / s, s / 4, (m10 - m01) / s];
	},
	fromXY: (x, y) => { x = unit(x); const z = unit(cross(x, y)); return Q.cols(x, cross(z, x), z); }, fromYZ: (y, z) => { y = unit(y); const x = unit(cross(y, z)); return Q.cols(x, y, cross(x, y)); },
	between: (a, b) => { a = unit(a); b = unit(b); const c = cross(a, b), w = 1 + dot(a, b); return w < 1e-6 ? [0, 0, 1, 0] : Q.unit([...c, w]); },
	vec: q => { if (q[3] < 0) q = q.map(x => -x); const s = Math.hypot(q[0], q[1], q[2]), a = 2 * Math.atan2(s, q[3]); return s < 1e-9 ? [0, 0, 0] : [q[0] / s * a, q[1] / s * a, q[2] / s * a]; }, ofVec: v => { const a = len(v); return a < 1e-12 ? [0, 0, 0, 1] : Q.axis(mul(v, 1 / a), a); },
	slerp: (a, b, t) => Q.unit(Q.mul(Q.ofVec(mul(Q.vec(Q.mul(b, Q.inv(a))), t)), a)),
	rotator: (p, y, r) => { // FRotator(pitch, yaw, roll).Quaternion()
		const k = Math.PI / 360, sp = Math.sin(p * k), cp = Math.cos(p * k), sy = Math.sin(y * k), cy = Math.cos(y * k), sr = Math.sin(r * k), cr = Math.cos(r * k);
		return [cr * sp * sy - sr * cp * cy, -cr * sp * cy - sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy]; }
};
const X = { // place = { q, p, s }
	of: (q, p, s = 1) => ({ q, p, s }), pt: (t, v) => add(Q.rot(t.q, mul(v, t.s)), t.p), ipt: (t, v) => mul(Q.rot(Q.inv(t.q), sub(v, t.p)), 1 / t.s), mul: (a, b) => ({ q: Q.mul(b.q, a.q), p: X.pt(b, a.p), s: a.s * b.s }) }; // a first, then b
const D = Math.PI / 180;

function readMesh(file) {
	const b = fs.readFileSync(file); let at = 8; const n = b.readUInt32LE(4), P = [], T = [], M = [];
	for (let i = 0; i < n; i++) { const k = b.readUInt32LE(at), name = b.toString('latin1', at + 4, at + 4 + k); at += 4 + k; const c = b.readUInt32LE(at), t = b.readUInt32LE(at + 4), from = P.length; at += 8;
		for (let j = 0; j < c; j++, at += 36) P.push([b.readFloatLE(at), b.readFloatLE(at + 4), b.readFloatLE(at + 8)]);
		for (let j = 0; j < t; j++, at += 12) { T.push([b.readUInt32LE(at) + from, b.readUInt32LE(at + 4) + from, b.readUInt32LE(at + 8) + from]); M.push(name); } }
	return { P, T, M };
}
function near(p, a, b, c) { // nearest point of a triangle
	const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
	const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b;
	const vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return add(a, mul(ab, d1 / (d1 - d3)));
	const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c;
	const vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return add(a, mul(ac, d2 / (d2 - d6)));
	const va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return add(b, mul(sub(c, b), (d4 - d3) / (d4 - d3 + d5 - d6)));
	const q = 1 / (va + vb + vc); return add(a, add(mul(ab, vb * q), mul(ac, vc * q)));
}
/** How far every point of a box is from the surface, below 0 inside */
function field(G, cell, room, cache) {
	if (cache && fs.existsSync(cache)) { const b = fs.readFileSync(cache), h = new Float64Array(b.buffer.slice(b.byteOffset, b.byteOffset + 56)); return { lo: [h[0], h[1], h[2]], n: [h[3], h[4], h[5]], cell: h[6], d: new Float32Array(b.buffer.slice(b.byteOffset + 56, b.byteOffset + b.length)) }; }
	const lo = [9e9, 9e9, 9e9], hi = [-9e9, -9e9, -9e9]; for (const p of G.P) for (let i = 0; i < 3; i++) { lo[i] = Math.min(lo[i], p[i]); hi[i] = Math.max(hi[i], p[i]); }
	for (let i = 0; i < 3; i++) { lo[i] -= room + .00317 * (i + 1); hi[i] += room; }
	const n = lo.map((l, i) => Math.ceil((hi[i] - l) / cell) + 1), N = n[0] * n[1] * n[2], d = new Float32Array(N).fill(1e9), who = new Int32Array(N).fill(-1), at = (i, j, k) => (k * n[1] + j) * n[0] + i, place = (i, j, k) => [lo[0] + i * cell, lo[1] + j * cell, lo[2] + k * cell];
	const cols = new Map();
	G.T.forEach((t, ti) => {
		const [a, b, c] = t.map(x => G.P[x]), r = cell * 1.5, L = [0, 1, 2].map(i => Math.max(0, Math.floor((Math.min(a[i], b[i], c[i]) - r - lo[i]) / cell))), H = [0, 1, 2].map(i => Math.min(n[i] - 1, Math.ceil((Math.max(a[i], b[i], c[i]) + r - lo[i]) / cell)));
		for (let k = L[2]; k <= H[2]; k++) for (let j = L[1]; j <= H[1]; j++) for (let i = L[0]; i <= H[0]; i++) { const p = place(i, j, k), e = len(sub(p, near(p, a, b, c))), q = at(i, j, k); if (e < d[q]) { d[q] = e; who[q] = ti; } }
		// where a line along x goes through it
		const area = (b[1] - a[1]) * (c[2] - a[2]) - (c[1] - a[1]) * (b[2] - a[2]); if (Math.abs(area) < 1e-12) return;
		for (let k = L[2]; k <= H[2]; k++) for (let j = L[1]; j <= H[1]; j++) { const y = lo[1] + j * cell, z = lo[2] + k * cell, u = ((y - a[1]) * (c[2] - a[2]) - (c[1] - a[1]) * (z - a[2])) / area, v = ((b[1] - a[1]) * (z - a[2]) - (y - a[1]) * (b[2] - a[2])) / area; if (u < 0 || v < 0 || u + v > 1) continue; const q = k * n[1] + j; if (!cols.has(q)) cols.set(q, []); cols.get(q).push([a[0] + (b[0] - a[0]) * u + (c[0] - a[0]) * v, area > 0 ? 1 : -1]); }
	});
	const go = (i, j, k, di, dj, dk) => { const a = i + di, b = j + dj, c = k + dk; if (a < 0 || b < 0 || c < 0 || a >= n[0] || b >= n[1] || c >= n[2]) return; const w = who[at(a, b, c)]; if (w < 0) return; const q = at(i, j, k); if (who[q] === w) return; const p = place(i, j, k), t = G.T[w], e = len(sub(p, near(p, G.P[t[0]], G.P[t[1]], G.P[t[2]]))); if (e < d[q]) { d[q] = e; who[q] = w; } };
	for (let pass = 0; pass < 2; pass++) {
		for (let k = 0; k < n[2]; k++) for (let j = 0; j < n[1]; j++) { for (let i = 0; i < n[0]; i++) { go(i, j, k, -1, 0, 0); go(i, j, k, 0, -1, 0); go(i, j, k, 0, 0, -1); } for (let i = n[0] - 1; i >= 0; i--) go(i, j, k, 1, 0, 0); }
		for (let k = n[2] - 1; k >= 0; k--) for (let j = n[1] - 1; j >= 0; j--) { for (let i = n[0] - 1; i >= 0; i--) { go(i, j, k, 1, 0, 0); go(i, j, k, 0, 1, 0); go(i, j, k, 0, 0, 1); } for (let i = 0; i < n[0]; i++) go(i, j, k, -1, 0, 0); }
	}
	for (const [q, hits] of cols) { hits.sort((a, b) => a[0] - b[0]); let h = 0, w = 0; const sum = hits.reduce((s, x) => s + x[1], 0); if (sum !== 0) continue; for (let i = 0; i < n[0]; i++) { const x = lo[0] + i * cell; while (h < hits.length && hits[h][0] < x) w += hits[h++][1]; if (w !== 0) { const c = q * n[0] + i; d[c] = -d[c]; } } }
	if (cache) fs.writeFileSync(cache, Buffer.concat([Buffer.from(new Float64Array([...lo, ...n, cell]).buffer), Buffer.from(d.buffer)]));
	return { lo, n, cell, d };
}
function at(F, x, y, z) { // smooth between the points; outside the box: how far the box is, and more
	const c = 1 / F.cell; let a = (x - F.lo[0]) * c, b = (y - F.lo[1]) * c, e = (z - F.lo[2]) * c, out = 0; const [n0, n1, n2] = F.n;
	if (a < 0) { out += a * a; a = 0; } else if (a > n0 - 1.001) { out += (a - n0 + 1.001) ** 2; a = n0 - 1.001; }
	if (b < 0) { out += b * b; b = 0; } else if (b > n1 - 1.001) { out += (b - n1 + 1.001) ** 2; b = n1 - 1.001; }
	if (e < 0) { out += e * e; e = 0; } else if (e > n2 - 1.001) { out += (e - n2 + 1.001) ** 2; e = n2 - 1.001; }
	const i = a | 0, j = b | 0, k = e | 0, u = a - i, v = b - j, w = e - k, d = F.d, q = (k * n1 + j) * n0 + i, r = q + n0, s = q + n0 * n1, t = s + n0;
	const g = (1 - w) * ((1 - v) * (d[q] * (1 - u) + d[q + 1] * u) + v * (d[r] * (1 - u) + d[r + 1] * u)) + w * ((1 - v) * (d[s] * (1 - u) + d[s + 1] * u) + v * (d[t] * (1 - u) + d[t + 1] * u));
	return out > 0 ? g + Math.sqrt(out) * F.cell * .8 : g;
}

/** Pictures: triangles into a picture with depth, then PNG */
class Picture {
	constructor(w, h, bg = [38, 42, 50]) { this.w = w; this.h = h; this.c = new Uint8Array(w * h * 3); this.z = new Float32Array(w * h).fill(1e9); for (let i = 0; i < w * h; i++) this.c.set(bg, i * 3); }
	tri(a, b, c, col, x0 = 0, y0 = 0, x1 = this.w, y1 = this.h) { // a, b, c: x, y in pixels, depth
		const ar = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]); if (Math.abs(ar) < 1e-9) return;
		const X0 = Math.max(x0, Math.floor(Math.min(a[0], b[0], c[0]))), X1 = Math.min(x1 - 1, Math.ceil(Math.max(a[0], b[0], c[0]))), Y0 = Math.max(y0, Math.floor(Math.min(a[1], b[1], c[1]))), Y1 = Math.min(y1 - 1, Math.ceil(Math.max(a[1], b[1], c[1])));
		for (let y = Y0; y <= Y1; y++) for (let x = X0; x <= X1; x++) { const px = x + .5, py = y + .5, u = ((px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])) / ar, v = ((b[0] - a[0]) * (py - a[1]) - (px - a[0]) * (b[1] - a[1])) / ar; if (u < 0 || v < 0 || u + v > 1) continue; const z = a[2] + (b[2] - a[2]) * u + (c[2] - a[2]) * v, q = y * this.w + x; if (z < this.z[q]) { this.z[q] = z; this.c[q * 3] = col[0]; this.c[q * 3 + 1] = col[1]; this.c[q * 3 + 2] = col[2]; } }
	}
	save(file) {
		const raw = Buffer.alloc((this.w * 3 + 1) * this.h); for (let y = 0; y < this.h; y++) Buffer.from(this.c.buffer, y * this.w * 3, this.w * 3).copy(raw, y * (this.w * 3 + 1) + 1);
		const tab = Picture.tab || (Picture.tab = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; })), crc = b => { let c = ~0; for (const x of b) c = tab[(c ^ x) & 255] ^ (c >>> 8); return ~c >>> 0; };
		const part = (t, b) => { const o = Buffer.alloc(b.length + 12); o.writeUInt32BE(b.length, 0); o.write(t, 4, 'latin1'); b.copy(o, 8); o.writeUInt32BE(crc(o.subarray(4, b.length + 8)), b.length + 8); return o; }, h = Buffer.alloc(13); h.writeUInt32BE(this.w, 0); h.writeUInt32BE(this.h, 4); h[8] = 8; h[9] = 2;
		fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), part('IHDR', h), part('IDAT', zlib.deflateSync(raw, { level: 4 })), part('IEND', Buffer.alloc(0))]));
	}
}
module.exports = { fs, path, add, sub, mul, dot, cross, len, unit, lerp, clamp, Q, X, D, readMesh, near, field, at, Picture };
