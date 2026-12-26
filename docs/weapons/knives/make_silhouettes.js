// The knives of the weapon block (bottom right): Saved/KnifeCards/icon/T_WeaponIcon_Knife_<knife>.png, white, the flat side, the tip to the right. Then make_icon.py
const zlib = require('zlib'), C = require('./hands/core.js'), Kn = require('./hands/knives.js'), { fs, X, Q, add, sub } = C;
const OUT = __dirname + '/../../../Saved/KnifeCards/icon/', WIDE = 512, SS = 4, EDGE = 6;
function png(w, h, rgba, file) {
	const raw = Buffer.alloc((w * 4 + 1) * h); for (let y = 0; y < h; y++) Buffer.from(rgba.buffer, y * w * 4, w * 4).copy(raw, y * (w * 4 + 1) + 1);
	const tab = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; }), crc = b => { let c = ~0; for (const x of b) c = tab[(c ^ x) & 255] ^ (c >>> 8); return ~c >>> 0; };
	const part = (t, b) => { const o = Buffer.alloc(b.length + 12); o.writeUInt32BE(b.length, 0); o.write(t, 4, 'latin1'); b.copy(o, 8); o.writeUInt32BE(crc(o.subarray(4, b.length + 8)), b.length + 8); return o; }, H = Buffer.alloc(13); H.writeUInt32BE(w, 0); H.writeUInt32BE(h, 4); H[8] = 8; H[9] = 6;
	fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), part('IHDR', H), part('IDAT', zlib.deflateSync(raw)), part('IEND', Buffer.alloc(0))]));
}
fs.mkdirSync(OUT, { recursive: true });
for (const k in Kn.SHAPES) {
	const N = Kn.load(k), tris = []; let lo = [1e9, 1e9], hi = [-1e9, -1e9];
	for (const { G } of N.pieces) for (let i = 0; i < G.T.length; i++) { const t = G.T[i].map(j => [G.P[j][1], -G.P[j][2], G.P[j][0]]), grip = /poly|olive|leather|wood|silk|rubber/.test(G.M[i]); tris.push([t, grip]); for (const p of t) for (const a of [0, 1]) { lo[a] = Math.min(lo[a], p[a]); hi[a] = Math.max(hi[a], p[a]); } }
	const s = (WIDE - 2 * EDGE) * SS / (hi[0] - lo[0]), w = WIDE * SS, H = Math.ceil((hi[1] - lo[1]) * s / SS / 4 + EDGE / 2) * 4, h = H * SS, z = new Float32Array(w * h).fill(-1e9), what = new Uint8Array(w * h), oy = (h - (hi[1] - lo[1]) * s) / 2;
	for (const [t, grip] of tris) { const [a, b, c] = t.map(p => [(p[0] - lo[0]) * s + EDGE * SS, (p[1] - lo[1]) * s + oy, p[2]]), ar = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]); if (Math.abs(ar) < 1e-9) continue;
		for (let y = Math.max(0, Math.floor(Math.min(a[1], b[1], c[1]))); y <= Math.min(h - 1, Math.max(a[1], b[1], c[1])); y++) for (let x = Math.max(0, Math.floor(Math.min(a[0], b[0], c[0]))); x <= Math.min(w - 1, Math.max(a[0], b[0], c[0])); x++) { const u = ((x + .5 - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y + .5 - a[1])) / ar, v = ((b[0] - a[0]) * (y + .5 - a[1]) - (x + .5 - a[0]) * (b[1] - a[1])) / ar; if (u < 0 || v < 0 || u + v > 1) continue; const d = a[2] + (b[2] - a[2]) * u + (c[2] - a[2]) * v, i = y * w + x; if (d > z[i]) { z[i] = d; what[i] = grip ? 2 : 1; } } }
	const out = new Uint8Array(WIDE * H * 4); for (let y = 0; y < H; y++) for (let x = 0; x < WIDE; x++) { let n = 0, l = 0; for (let j = 0; j < SS; j++) for (let i = 0; i < SS; i++) { const m = what[(y * SS + j) * w + x * SS + i]; if (m) { n++; l += 1; } } const o = (y * WIDE + x) * 4, v = n ? Math.round(255 * l / n) : 255; out[o] = out[o + 1] = out[o + 2] = v; out[o + 3] = Math.round(255 * n / SS / SS); }
	png(WIDE, H, out, `${OUT}T_WeaponIcon_Knife_${k}.png`); console.log(k, WIDE, H);
}
