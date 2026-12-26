// A gun gets another size in the hands (carried_size): its holds go along. Every finger keeps the distance to the gun it had.
//   node docs/weapons/resize_hold.js BP_AK 0.9        needs the gun's grip dumps in Saved/Grips, made at size 1 (Shooter.Test.Grip)
'use strict'; const fs = require('fs'), ROOT = __dirname + '/../../', INL = ROOT + 'Source/Shooter/ShooterComponent/FirstPersonHolds.inl';
const [GUN, S] = [process.argv[2], +process.argv[3]], add = (a, b) => a.map((x, i) => x + b[i]), sub = (a, b) => a.map((x, i) => x - b[i]), mul = (a, k) => a.map(x => x * k), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], len = a => Math.hypot(...a), unit = a => mul(a, 1 / (len(a) || 1)), cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const qmul = (a, b) => [...add(add(mul(b, a[3]).slice(0, 3), mul(a, b[3]).slice(0, 3)), cross(a, b)), a[3] * b[3] - dot(a, b)], rot = (q, v) => { const t = mul(cross(q, v), 2); return add(add(v, mul(t, q[3])), cross(q, t)); }, axis = (n, d) => { const h = d * Math.PI / 360; return [...mul(n, Math.sin(h)), Math.cos(h)]; };
function off(p, [a, b, c]) {                      // from a point to a triangle
	const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return len(ap);
	const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return len(bp); const vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return len(sub(ap, mul(ab, d1 / (d1 - d3))));
	const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return len(cp); const vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return len(sub(ap, mul(ac, d2 / (d2 - d6))));
	const va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return len(sub(bp, mul(sub(c, b), (d4 - d3) / (d4 - d3 + d5 - d6)))); return Math.abs(dot(unit(cross(ab, ac)), ap));
}
const lines = fs.readFileSync(INL, 'utf8').split('\n'), holds = []; let H = null;
lines.forEach((l, i) => { let m = l.match(/TEXT\("(\w+)_C"\), TEXT\("(\w*)"\), \{/); if (m) { H = m[1] === GUN ? { kind: m[2], at: {}, row: {} } : null; if (H) holds.push(H); } m = l.match(/TEXT\("(\w+)"\), \{ (.*?) \}, \{ (.*?) \}/); if (m && H) { const n = v => v.split(',').map(parseFloat); H.at[m[1]] = { q: n(m[2]), p: n(m[3]) }; H.row[m[1]] = i; } });
for (const h of holds) {
	const T = []; let part = ''; for (const l of fs.readFileSync(ROOT + 'Saved/Grips/' + GUN + (h.kind ? '@' + h.kind : '') + '.txt', 'utf8').split('\n')) if (l[0] === 'T') { const w = l.split(' ').slice(1).map(Number); T.push([w.slice(0, 3), w.slice(3, 6), w.slice(6, 9)]); }
	for (const s of ['l', 'r']) {
		const F = ['thumb', 'index', 'middle', 'ring', 'pinky'].map(f => [1, 2, 3].map(j => `${f}_0${j}_${s}`)), hand = h.at['hand_' + s], mid = add(hand.p, mul(sub(h.at['middle_01_' + s].p, hand.p), 1));
		const hinge = F.map(f => { const p = f.map(b => h.at[b].p), n = cross(sub(p[1], p[0]), sub(p[2], p[1])); return unit(n); }), tip = F.map(f => mul(unit(sub(h.at[f[2]].p, h.at[f[1]].p)), 2.2));
		const pose = x => F.map((f, i) => { let p = f.map(b => h.at[b].p); p.push(add(p[2], tip[i])); const q = f.map(b => h.at[b].q), a = x[3 + i * 2], b = x[4 + i * 2]; [a, b, b * .6].forEach((d, j) => { const r = axis(hinge[i], d); p = p.map((v, k) => k > j ? add(p[j], rot(r, sub(v, p[j]))) : v); for (let k = j; k < 3; k++) q[k] = qmul(r, q[k]); }); return { p: p.map(v => add(v, x)), q }; });
		const palm = [[.35, 1], [.7, 1], [.6, 2], [.6, 4]].map(([t, f]) => add(hand.p, mul(sub(h.at[F[f][0]].p, hand.p), t))), points = (x, P) => [...P.flatMap(f => [f.p[0], ...[0, 1, 2].map(j => mul(add(f.p[j], f.p[j + 1]), .5)), f.p[1], f.p[2]]), ...palm.map(v => add(v, x))];
		const near = (tris, c) => tris.filter(t => Math.min(...t.map(v => len(sub(v, c)))) < 16), big = near(T, mid), small = near(T.map(t => t.map(v => mul(v, S))), mul(mid, S)), far = (p, L) => { let d = 9; for (const t of L) d = Math.min(d, off(p, t)); return d; };
		const zero = Array(13).fill(0), was = points(zero, pose(zero)).map(p => far(p, big)), W = was.map(d => d < 3 ? 1 / (.4 + d) : 0);
		const start = mul(mid, S - 1), cost = x => { const P = pose(x); let c = 0; points(x, P).forEach((p, i) => { if (W[i]) { const e = far(p, small) - was[i]; c += W[i] * e * e * (e < 0 ? 2 : 1); } }); for (let i = 3; i < 13; i++) c += x[i] * x[i] * .0006 + (x[i] < 0 ? x[i] * x[i] * .002 : 0); return c + .02 * dot(sub(x, start), sub(x, start)); };
		let x = [...start, ...zero.slice(3)], best = cost(x), step = [...Array(3).fill(.4), ...Array(10).fill(4)], n = 0; const first = best;
		while (Math.max(...step.slice(0, 3)) > .01 && n++ < 60) for (let i = 0; i < 13; i++) { let ok = false; for (const d of [step[i], -step[i]]) { const y = [...x]; y[i] += d; const c = cost(y); if (c < best) { best = c; x = y; ok = true; break; } } step[i] *= ok ? 1.3 : .55; }
		const P = pose(x), now = points(x, P).map(p => far(p, small)), worst = Math.max(...was.map((d, i) => W[i] && d < 1.6 ? now[i] - d : 0)), least = Math.min(...was.map((d, i) => W[i] ? now[i] - d : 0));
		console.log((h.kind || 'bare').padEnd(18), s, 'hand by', x.slice(0, 3).map(v => v.toFixed(2)).join(' '), 'fingers', x.slice(3).map(v => v.toFixed(0)).join(' '), 'off', first.toFixed(3), '->', best.toFixed(3), 'loosest', worst.toFixed(2), 'deepest', least.toFixed(2));
		for (const b in h.at) if (b.endsWith('_' + s)) h.at[b].p = add(h.at[b].p, x);        // the arm goes along, the game bends the elbow itself
		F.forEach((f, i) => f.forEach((b, j) => { h.at[b] = { q: P[i].q[j], p: P[i].p[j] }; }));
	}
	for (const b in h.at) lines[h.row[b]] = `\t\t\t{ TEXT("${b}"), { ${h.at[b].q.map(v => v.toFixed(5) + 'f').join(', ')} }, { ${h.at[b].p.map(v => v.toFixed(3) + 'f').join(', ')} } },`;
}
if (process.argv[4] !== 'dry') fs.writeFileSync(INL, lines.join('\n')); console.log(holds.length, 'holds of', GUN, 'at', S);
