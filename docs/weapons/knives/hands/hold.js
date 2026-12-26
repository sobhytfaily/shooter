// How every knife lies in the closed hand
const C = require('./core.js'), Kn = require('./knives.js'), Hd = require('./hand.js'), Fit = require('./fit.js'), { add, sub, mul, lerp, unit, Q, X, D } = C;
const RING = [70, 62, 38];
function rough(name, h) { // as FKnifeHands::Solve places it
	const S = Kn.SHAPES[name], l = h.lean * D, way = S.reverse ? -1 : 1, tip = [Math.sin(l), Math.cos(l) * way, 0], back = [-Math.cos(l), Math.sin(l) * way, 0]; const q = Q.mul(Q.fromYZ(tip, back), Q.axis([0, 1, 0], (h.twist || 0) * D)); let p = add([8.7, .2, 2.75], h.in || [0, 0, 0]);
	if (S.reverse) { const B = Hd.pose([[...RING, 0], [0, 0, 0, 0], [0, 0, 0, 0], [0, 0, 0, 0]], [9, 5, 4]); p = add(sub(lerp(B[2].p, B[3].p, h.ring), Q.rot(q, mul([0, -5.36, -.53], h.size))), h.in || [0, 0, 0]); }
	return X.of(q, p, h.size || 1);
}
function solve(name, h, o = {}) {
	const N = o.N || Kn.load(name); let bad = 0, place = o.place || rough(name, h), K = Fit.stand(N, place, o.joints), curls = [], opt = { aside: h.aside || [3, 0, -2, -5], soft: .05, thumbPull: h.thumb_pull || 1.2 };
	if (!o.place) for (let k = 0; k < 60; k++) { const e = Fit.palm(K); if (e.worst < .06) break; const go = N.reverse ? [0, 0, Math.sign(e.out[2]) || 1] : unit([e.out[0], 0, e.out[2]]); place = X.of(place.q, add(place.p, mul(go, Math.max(.03, e.worst * .5))), place.s); K = Fit.stand(N, place, o.joints); }
	const more = [0, 0, 0, 0, 0].map(() => [0, 0, 0]), Pl = require('./plan.js'); let out;
	for (let round = 0; round < 7; round++) { bad = 0; curls = [];
		const top = add(place.p, [h.tx === undefined ? .9 : h.tx, h.ty === undefined ? N.reverse ? 3.4 : 3.9 : h.ty, 0]); let z = top[2]; while (K.d([top[0], top[1], z]) < 1.02 && z < 9) z += .05; opt.thumb = h.thumb_at || [top[0], top[1], z]; opt.over = !!h.thumb_at;
		for (let f = 0; f < 4; f++) if (f === 0 && N.reverse) curls.push([...RING, 0]); else { const b = Fit.bestFinger(f, K, { wrap: 1 }, { ...opt, more: more[f] }); curls.push(b.x); bad += b.c; }
		const others = []; for (const f of [0, 1]) Fit.ballsOf(f, curls[f]).forEach((p, i) => others.push({ p, r: Hd.BALLS[f][i].r })); const thumb = Fit.bestThumb(K, { wrap: 1 }, others, { ...opt, more: more[4] });
		const B = Hd.pose(curls, thumb.x, h.slim || 1), deep = Pl.depths(K, B); out = { bad: bad + thumb.c, N, place, K, curls, thumb: thumb.x, B, more, deep: Math.max(...deep) };
		if (out.deep < .1 || o.place) break;
		for (let f = 0; f < 5; f++) for (let j = 0; j < 3; j++) { const e = deep[2 + f * 3 + j]; if (e > .08) more[f][j] = Math.min(.5, more[f][j] + (e - .05) * .8); }
		if (deep[1] > .08) { place = X.of(place.q, add(place.p, N.reverse ? [0, 0, (deep[1] - .04)] : mul(unit([.35, 0, 1]), deep[1] - .04)), place.s); K = Fit.stand(N, place, o.joints); } }
	return out;
}
module.exports = { rough, solve, RING };
if (require.main === module) {
	const V = require('./view.js'), H = { field: { lean: 12, size: 1 }, bayonet: { lean: 12, size: 1 }, karambit: { lean: 4, size: 1.25, slim: .8, ring: .85 }, butterfly: { lean: 12, size: 1 }, kukri: { lean: 12, size: 1 }, stiletto: { lean: 12, size: 1 }, tanto: { lean: 12, size: 1 }, dagger: { lean: 12, size: 1 } }, P = new C.Picture(1920, 1500); let n = 0;
	for (const k in H) { const t = Date.now(), R = solve(k, H[k]), cx = (n % 4) * 480, cy = Math.floor(n / 4) * 750; n++; V.draw(P, cx, cy, 480, 375, R.K, R.B, null, { yaw: 0, pitch: -90, scale: 15, about: [6, 2, 2] }); V.draw(P, cx, cy + 375, 480, 375, R.K, R.B, null, { yaw: 180, pitch: 0, scale: 22, about: [8, 0, 2.5] });
		console.log(k, R.curls.map(c => c.map(x => x.toFixed(0)).join(',')).join(' | '), 'thumb', R.thumb.map(x => x.toFixed(1)).join(','), 'at', R.place.p.map(x => x.toFixed(2)).join(','), 'palm', Fit.palm(R.K).worst.toFixed(2), Date.now() - t, 'ms'); }
	P.save(process.argv[2]);
}
