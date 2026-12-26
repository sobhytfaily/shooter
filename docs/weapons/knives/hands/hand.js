// The right hand of the game, posed the way FKnifeHands::PoseArm does it. Axes: x along the fingers, y to the thumb side, z out of the palm, the wrist at 0
const C = require('./core.js'), { fs, add, sub, mul, dot, cross, len, unit, lerp, clamp, Q, X, D } = C;
const H = JSON.parse(fs.readFileSync(process.env.HANDFILE || __dirname + '/../../../../Saved/Hands/plain.json')), NAMES = ['index', 'middle', 'ring', 'pinky', 'thumb'];
// the hand's own frame, as FKnifeHands::Learn makes it
const FX = unit(H.joints.middle[0]), FZ = unit(cross(FX, sub(H.joints.index[0], H.joints.pinky[0]))), FY = cross(FZ, FX), to = p => [dot(p, FX), dot(p, FY), dot(p, FZ)];
const V = H.V.map(v => ({ p: to(v.p), n: to(v.n), w: v.w })), T = H.T, J = NAMES.map(n => H.joints[n].slice(0, 3).map(to));
const AXIS = J.map(j => unit(cross(unit(sub(j[1], j[0])), [0, 0, 1])));
const TIP = 2.3, THUMB = 2.6;
/** curls: [4][base, middle, end, aside] in degrees, thumb: where its tip wants to be. Out: for every bone its turn and where its joint is */
function pose(curls, thumb, slim = 1) {
	const B = new Array(17); B[0] = B[1] = { q: [0, 0, 0, 1], o: [0, 0, 0], p: [0, 0, 0] };
	for (let f = 0; f < 4; f++) {
		const a = AXIS[f], c = curls[f], s = Q.axis([0, 0, 1], (c[3] || 0) * D); let q = s, p = J[f][0], sum = 0;
		for (let j = 0; j < 3; j++) { sum += c[j]; const n = Q.mul(s, Q.axis(a, sum * D)); if (j) p = add(p, Q.rot(q, sub(J[f][j], J[f][j - 1]))); q = n; B[2 + f * 3 + j] = { q, o: J[f][j], p, slim: f === 0 && slim < 1 ? slim : 0, way: unit(sub(J[f][Math.min(j + 1, 2)], J[f][Math.min(j, 1)])) }; }
	}
	const O = J[4], old3 = add(O[2], mul(unit(sub(O[2], O[1])), THUMB)), old = [...O, old3], L = [0, 1, 2].map(j => len(sub(old[j + 1], old[j]))), P = old.map(x => x);
	for (let k = 0; k < 12; k++) { P[3] = thumb; for (let j = 2; j > 0; j--) P[j] = add(P[j + 1], mul(unit(sub(P[j], P[j + 1])), L[j])); for (let j = 0; j < 3; j++) P[j + 1] = add(P[j], mul(unit(sub(P[j + 1], P[j])), L[j])); }
	let q = [0, 0, 0, 1], p = O[0]; for (let j = 0; j < 3; j++) { if (j) p = add(p, Q.rot(q, sub(O[j], O[j - 1]))); q = Q.mul(Q.between(Q.rot(q, sub(old[j + 1], old[j])), sub(P[j + 1], P[j])), q); B[14 + j] = { q, o: O[j], p }; }
	return B;
}
const put = (b, v) => { let d = sub(v, b.o); if (b.slim) { const a = mul(b.way, dot(d, b.way)); d = add(a, mul(sub(d, a), b.slim)); } return add(Q.rot(b.q, d), b.p); };
/** All points of the glove. arm: the forearm's turn against the hand, about the wrist */
function skin(B, arm) { const L = arm ? { q: arm, o: [0, 0, 0], p: [0, 0, 0] } : B[0]; return V.map(v => { let o = [0, 0, 0]; for (const [b, w] of v.w) o = add(o, mul(put(b ? B[b] : L, v.p), w)); return o; }); }
// how thick every finger is: balls along its bones, their size from the glove
const BALLS = []; for (let f = 0; f < 5; f++) { const joints = [...J[f], add(J[f][2], mul(unit(sub(J[f][2], J[f][1])), f === 4 ? THUMB : TIP))], list = [];
	for (let j = 0; j < 3; j++) { const b = 2 + f * 3 + j, a = joints[j], way = unit(sub(joints[j + 1], a)), long = len(sub(joints[j + 1], a)), mine = V.filter(v => v.w.some(([k, w]) => k === b && w > .5)).map(v => { const d = sub(v.p, a), x = dot(d, way); return [x, len(sub(d, mul(way, x)))]; });
		for (let k = j ? 0 : 1; k < 5; k++) { const x = long * (k + .5) / 5, near = mine.filter(m => Math.abs(m[0] - x) < long * .22).map(m => m[1]).sort((m, n) => m - n); const r = near.length ? near[Math.floor(near.length * .7)] : list.length ? list[list.length - 1].r : .9; list.push({ b, j, p: add(a, mul(way, x)), r: Math.min(r, 1.32) }); } }
	const end = list[list.length - 1]; end.r = Math.min(end.r, .85); end.p = add(joints[3], mul(unit(sub(joints[3], joints[2])), -end.r * .9)); BALLS.push(list); }
module.exports = { H, V, T, J, AXIS, NAMES, pose, put, skin, BALLS, TIP, THUMB };
if (require.main === module) { console.log('joints', J.map(j => j.map(p => p.map(x => x.toFixed(1)).join(',')).join(' | ')).join('\n')); BALLS.forEach((b, f) => console.log(NAMES[f], b.map(x => x.r.toFixed(2)).join(' '))); }
// the palm and the cuff as points, dense enough for a blade
const PALM = [], CUFF = []; { const pick = (list, ok) => { const seen = new Set(), put = p => { const k = p.map(x => Math.round(x * 2.2)).join(); if (!seen.has(k)) { seen.add(k); list.push(p); } }; for (const t of T) { const v = t.map(i => V[i]); if (!v.every(ok)) continue; v.forEach(x => put(x.p)); const m = v.map(x => x.p); for (const [a, b, c] of [[1 / 3, 1 / 3, 1 / 3], [.5, .5, 0], [.5, 0, .5], [0, .5, .5], [.7, .15, .15], [.15, .7, .15], [.15, .15, .7]]) put([0, 1, 2].map(i => m[0][i] * a + m[1][i] * b + m[2][i] * c)); } }; const w = (v, b) => { const x = v.w.find(k => k[0] === b); return x ? x[1] : 0; };
	pick(PALM, v => w(v, 1) > .02); pick(CUFF, v => w(v, 0) > .55); }
module.exports.PALM = PALM; module.exports.CUFF = CUFF;
