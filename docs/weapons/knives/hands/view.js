// The hand and the knife as the player sees them, or from any side
const C = require('./core.js'), Hd = require('./hand.js'), { add, sub, mul, dot, cross, len, unit, clamp, Q, X, D } = C;
const ARM = { upper: 27.7, lower: 25.6, rest: [1, 0, 0] };
/** hand = {q, p} in view axes (ahead, right, up): the forearm's turn against the hand */
function forearm(hand) {
	const W = hand.p; let S = [-3, 20, -31]; const pole = [-12, 62, -105]; let to = sub(W, S), r = len(to); to = unit(to); const most = (ARM.upper + ARM.lower) * .97; if (r > most) { S = sub(W, mul(to, most)); r = most; }
	const v = sub(pole, S), side = unit(sub(v, mul(to, dot(v, to)))), al = (ARM.upper ** 2 - ARM.lower ** 2 + r * r) / (2 * r); let E = add(add(S, mul(to, al)), mul(side, Math.sqrt(Math.max(0, ARM.upper ** 2 - al * al))));
	const hw = Q.rot(hand.q, [1, 0, 0]); let f = unit(sub(W, E)); const ang = Math.acos(clamp(dot(f, hw), -1, 1)), lim = 24 * D; if (ang > lim) f = unit(Q.rot(Q.slerp([0, 0, 0, 1], Q.between(f, hw), (ang - lim) / ang), f));
	const s0 = Q.between(ARM.rest, f), d = Q.mul(hand.q, Q.inv(s0)), k = dot([d[0], d[1], d[2]], f), tw = Q.unit([f[0] * k, f[1] * k, f[2] * k, d[3]]), low = Q.mul(tw, s0); return { arm: Q.mul(Q.inv(hand.q), low), bend: ang / D };
}
const GLOVE = [150, 105, 80], CUFF = [120, 135, 80], STEEL = [205, 212, 225], GRIP = [84, 90, 112], BAD = [255, 30, 60];
/** Draws one moment into a cell. cam: { eye: true } or { yaw, pitch, scale, about } in hand axes; K: fit.stand(...), B: Hd.pose(...) */
/** The left hand, given as a right one in the mirror: { q, p, B: Hd.pose(...) } */
function drawLeft(P, x0, y0, w, h, L, cam) { const hand = L, S = Hd.skin(L.B, forearm(L).arm).map(p => { const v = add(Q.rot(hand.q, p), hand.p); return [v[0], -v[1], v[2]]; }), see = eye(x0, y0, w, h, cam); scene(P, x0, y0, w, h, S, see); }
function eye(x0, y0, w, h, cam) { const f = w / 2 / Math.tan((cam.fov || 66) / 2 * D), cx = x0 + w / 2, cy = y0 + h / 2, z = cam.zoom || 1, ax = cam.ax || 0, ay = cam.ay || 0; return v => v[0] > 1 ? [cx + (v[1] / v[0] - ax) * f * z, cy - (v[2] / v[0] - ay) * f * z, v[0]] : null; }
function scene(P, x0, y0, w, h, S, see) { const light = unit([-.5, .35, .8]), seen = S.map(see); for (const t of Hd.T) { const a = seen[t[0]], b = seen[t[1]], c = seen[t[2]]; if (!a || !b || !c) continue; const m = unit(cross(sub(S[t[1]], S[t[0]]), sub(S[t[2]], S[t[0]]))), l = .42 + .58 * Math.abs(dot(m, light)); P.tri(a, b, c, (Hd.V[t[0]].p[0] < -2.2 ? CUFF : GLOVE).map(x => clamp(x * l, 0, 255)), x0, y0, x0 + w, y0 + h); } }
function draw(P, x0, y0, w, h, K, B, hand, cam, every = 3) {
	const arm = hand ? forearm(hand).arm : [0, 0, 0, 1], S = Hd.skin(B, arm); let see;
	if (cam.eye) { const f = w / 2 / Math.tan((cam.fov || 66) / 2 * D), cx = x0 + w / 2, cy = y0 + h / 2, z = cam.zoom || 1, ax = cam.ax || 0, ay = cam.ay || 0; see = p => { const v = add(Q.rot(hand.q, p), hand.p); return [cx + (v[1] / v[0] - ax) * f * z, cy - (v[2] / v[0] - ay) * f * z, v[0]]; }; }
	else { const q = Q.rotator(cam.pitch || 0, cam.yaw || 0, cam.roll || 0), s = cam.scale || 14, a = cam.about || [8, 0, 2]; see = p => { const v = Q.rot(Q.inv(q), sub(p, a)); return [x0 + w / 2 + v[1] * s, y0 + h / 2 - v[2] * s, v[0]]; }; }
	const light = unit([-.5, .35, .8]), shade = (a, b, c, col) => { const m = unit(cross(sub(b, a), sub(c, a))); const v = cam.eye ? Q.rot(hand.q, m) : m, l = .42 + .58 * Math.abs(dot(v, light)); return col.map(x => clamp(x * l, 0, 255)); };
	const seen = S.map(see), bad = S.map((p, i) => Hd.V[i].w[0][0] === 0 && Hd.V[i].w.length === 1 ? 0 : K.d(p) < -.12);
	for (const t of Hd.T) { const cuff = Hd.V[t[0]].p[0] < -2.2, hit = bad[t[0]] || bad[t[1]] || bad[t[2]]; P.tri(seen[t[0]], seen[t[1]], seen[t[2]], hit ? BAD : shade(S[t[0]], S[t[1]], S[t[2]], cuff ? CUFF : GLOVE), x0, y0, x0 + w, y0 + h); }
	for (const { G, w: at } of K.parts) { const M = G.P.length ? G : null; if (!M) continue; const pts = new Map(), g = i => { let v = pts.get(i); if (!v) { v = X.pt(at, G.P[i]); pts.set(i, v); } return v; }; for (let i = 0; i < G.T.length; i++) { const t = G.T[i], a = g(t[0]), b = g(t[1]), c = g(t[2]); P.tri(see(a), see(b), see(c), shade(a, b, c, /poly|olive|leather|wood|silk|rubber/.test(G.M[i]) ? GRIP : STEEL), x0, y0, x0 + w, y0 + h); } }
}
module.exports = { draw, drawLeft, eye, forearm, ARM };
