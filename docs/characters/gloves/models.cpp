// models.cpp : the gloves. Everything is laid over the hand in cm: see glove.h
#include "glove.h"
const char* MODEL[] = { "Driver","Sport","Moto" }; const int MODELS = 3;
// 0: the back's stuff, 1: the second stuff, 2: palm and lining, 3: hard things
int groupOf(int model, int p) {
	switch (p) { case BACK: case FBACK: return 0; case BACK2: case ACC: case ACC2: return 1; case PALMS: case LINING: case FORK: return model == 1 && p == FORK ? 0 : 2; case GUARD: case GUARD2: case METAL: return 3; case CUFF: return model == 1 ? 0 : model == 0 ? 2 : 1; case STRAP: return 1; case TIP: return model == 0 ? 0 : 1; case PIPE: return model == 0 ? 0 : 1; default: return 0; } }
// Folds where a hand bends: over the wrist, the joints, the root of the thumb. Only what is soft folds
static float folds(const Spot& s, float much) {
	V3 p = s.p; float w = fbm(V3(p.x * .55f, p.y * .38f, p.z * .5f + 3), 3) * .10f; float wrist = bell(p.x - .3f, 1.5f); w += wrist * .075f * std::sin(p.x * 4.6f + 1.4f * gnoise(p * .55f) * 2 + p.y * .25f) * (.6f + .8f * gnoise(p * .8f + V3(5, 1, 2)));
	if (s.on > 0) for (int j = 1; j <= 2; ++j) { const Finger& F = HAND.F[s.f]; float q = dot(s.p - F.P[j], F.J[j]), back = step(.1f, -.4f, s.side); w += s.on * (.030f * back * (-bell(q, .10f) - .7f * bell(q - .27f, .09f) - .7f * bell(q + .27f, .09f)) + (1 - back) * .017f * std::sin(q * 13 + s.psi * .8f + 2 * gnoise(p * 1.1f)) * bell(q, .62f)); }
	float crotch = bell(len(p - V3(5.2f, 3.4f, .9f)), 1.7f); w += crotch * .050f * std::sin((p.x * .75f - p.y * .65f) * 5 + 2 * gnoise(p * .7f)); return w * much; }
// seam between back and palm sides, all round the hand
static void sides(Layers& l, float fork, bool stitched) {
	const Spot& s = l.s; l.cover(PALMS, step(l.px, -l.px, s.side)); if (s.p.x < -.2f) return; float run = s.on > .5f ? s.strip().x : s.p.x;
	if (fork > 0) { float sd = std::fabs(s.side + fork * .35f) - fork; float c = step(l.px, -l.px, sd) * step(.3f, .7f, s.on) * step(2.45f, 2.38f, s.t); l.cover(FORK, c); l.groove(sd, .045f, .035f, step(.3f, .7f, s.on)); if (stitched) l.stitch(sd, run, -.12f, step(.4f, .8f, s.on)); }
	else { l.groove(s.side, .05f, .03f); if (stitched) l.stitch(s.side, run, -.11f); }
	float body = step(.55f, .35f, s.on) * step(-.2f, .1f, s.p.x); if (body > 0) { float along = s.p.x * 1.15f + s.p.y * .55f; l.groove(s.side, .06f, .035f, body); l.h += .035f * step(0, -.09f, s.side) * step(-.5f, -.2f, s.side) * body; l.stitch(s.side, along, .15f, body); l.stitch(s.side, along, .27f, body); } }
static void tips(Layers& l, float from, float up, bool stitched) { const Spot& s = l.s; float sd = (from - s.t) * HAND.F[s.f].L[2] - .16f * std::cos(s.psi); if (s.t < 1.5f) return; l.piece(sd, TIP, up, .05f); if (stitched) l.stitch(sd, s.arc, .12f); }
// the palm: patches where a gun is held
static const Shape& palm() { static const Shape A({ {1.3f,-3.3f},{2.6f,-3.7f},{4.6f,-3.85f},{6.1f,-3.6f},{7.0f,-2.6f},{7.2f,-1.0f},{7.4f,.8f},{7.1f,2.2f},{6.0f,2.3f},{5.0f,1.1f},{3.6f,.1f},{1.8f,-.6f},{1.0f,-1.8f} }); return A; }
static void patches(Layers& l, int part, float up) {
	const Spot& s = l.s; if (s.side > -.25f) return; float run, sd = std::max(palm().dist({ s.p.x,s.p.y }, &run), s.side + .3f); if (s.on < .4f) { l.piece(sd, part, up); l.stitch(sd, run); }
	if (s.on > .4f) { V2 q = s.strip(); const Finger& F = HAND.F[s.f]; float a = std::fabs(s.psi) - PI; float d = box({ s.t * 1.f - (s.f == 4 ? 2.35f : 1.5f),a * s.r }, { s.f == 4 ? .62f : .95f,.55f * F.r[2] }, .25f); (void)q; l.piece(d * 1.2f, part, up, .05f); } }

static void driver(Layers& l) {
	const Spot& s = l.s; const V3 p = s.p; const V2 q{ p.x,p.y }; const bool back = s.side > 0;
	l.cover(FBACK, step(.45f, .5f, s.on) * (back ? 1.f : 0.f)); sides(l, .30f, true); patches(l, PALMS, .02f);
	if (back) {
		// the second leather: a wide yoke from the wrist up between thumb and first finger, edged with cord
		static const Shape Y({ {-1.2f,4.6f},{1.8f,4.9f},{4.6f,4.4f},{6.2f,3.9f},{6.9f,3.1f},{6.2f,2.45f},{4.6f,2.35f},{3.0f,2.05f},{1.6f,1.75f},{-1.2f,1.7f} }, 3); float run, sd = std::max(Y.dist(q, &run), .42f - s.off); { l.piece(sd, BACK2, .02f); l.cord(sd, PIPE, .050f, step(-.02f, .08f, s.side)); l.stitch(sd, run, .17f, step(.1f, .3f, s.side)); }
		// three ribs from between the knuckles
		static const Path R[3] = { Path({ {7.15f,1.50f},{5.5f,1.20f},{3.55f,.70f} }),Path({ {7.45f,-.56f},{5.6f,-.50f},{3.4f,-.42f} }),Path({ {7.05f,-2.50f},{5.4f,-2.05f},{3.65f,-1.50f} }) };
		for (auto& r : R) { float at, d = r.dist(q, &at), total = r.run.back(), end = step(0, .7f, at) * step(total, total - .9f, at); if (std::fabs(d) < .6f) { l.h += .085f * bell(d, .105f) * end; l.stitch(-std::fabs(d), at, .155f, step(.0f, .12f, at) * step(total, total - .15f, at), .22f, .032f); l.groove(std::fabs(d) - .155f, .02f, .05f, end); } }
		// open knuckles
		for (int i = 0; i < 4; ++i) { const Finger& F = HAND.F[i]; V3 d = p - F.P[0]; float x = d.x * F.D[0].x + d.y * F.D[0].y + .15f, y = -d.x * F.D[0].y + d.y * F.D[0].x, rx = i == 3 ? .50f : .60f, ry = i == 3 ? .40f : .50f, k = std::hypot(x / rx, y / ry), e = (k - 1) * std::min(rx, ry); if (e > .5f) continue; float c = step(l.px, -l.px, e); l.cover(LINING, c); l.h -= .17f * step(.03f, -.16f, e); l.dark = std::max(l.dark, .75f * c * step(-.20f, -.02f, e)); l.cord(e - .02f, PIPE, .066f); l.stitch(-e, std::atan2(y, x) * .72f, .19f, 1, .2f, .03f); }
		// pinholes on the fingers, in rows
		if (s.on > .6f && s.f < 4) { V2 a = s.strip(); float L0 = HAND.F[s.f].L[0], x = a.x - L0 * .60f, y = a.y; if (std::fabs(x) < L0 * .19f && std::fabs(y) < .52f) { float row = std::floor(x / .19f + .5f), yy = y + (std::fmod(std::fabs(row), 2.f) > .5f ? .10f : 0.f), hx = x - row * .19f, hy = yy - std::floor(yy / .20f + .5f) * .20f; if (std::fabs(row) < 3.5f && std::fabs(yy - hy) < .46f) l.hole(std::hypot(hx, hy) - .043f); } }
		// the opening over the wrist with its strap and button
		static const Shape K({ {-6,.62f},{-1.2f,.66f},{.2f,.78f},{1.5f,.98f},{2.35f,.62f},{2.65f,0},{2.35f,-.62f},{1.5f,-.98f},{.2f,-.78f},{-1.2f,-.66f},{-6,-.62f} }, 3); float kr, kd = K.dist({ p.x,p.y + .15f }, &kr); if (p.x < 3.2f) { float c = step(l.px, -l.px, kd); l.cover(LINING, c); l.h -= .12f * step(.02f, -.12f, kd); l.dark = std::max(l.dark, .7f * c * step(-.22f, -.02f, kd) * step(-.2f, .1f, p.x)); l.cord(kd - .02f, PIPE, .060f); l.stitch(-kd, kr, .20f); }
		static const Shape T({ {-1.42f,-2.6f},{-.30f,-2.6f},{-.22f,0},{-.24f,1.25f},{-.55f,1.62f},{-1.10f,1.62f},{-1.42f,1.25f},{-1.46f,0} }, 2); float tr, td = std::max(T.dist(q, &tr), -s.side + .1f); l.even(step(.03f, -.03f, td)); l.piece(td, STRAP, .13f, .05f); l.stitch(td, tr, .11f);
		{ float e = std::hypot(p.x + .84f, p.y - .92f) - .30f; if (e < .2f) { float c = step(l.px, -l.px, e); l.cover(METAL, c); l.h += .085f * std::sqrt(std::max(0.f, 1 - sq(clampf((e + .30f) / .30f)))) * c + .03f * c; if (!l.coarse) l.h -= .02f * bell(e + .10f, .02f) + .03f * bell(e, .03f); l.rigid = std::max(l.rigid, c); } }
	}
	else { // gathered under the wrist
		float g = bell(p.x + .55f, .75f); l.h += .045f * g * std::sin(p.y * 17 + gnoise(p * 1.4f) * 1.6f); if (!l.coarse) for (float x : { -.95f,-.55f,-.15f }) l.stitch(-std::fabs(p.x - x), p.y, 0, step(-.5f, -.8f, s.side), .2f, .03f); }
	tips(l, 2.52f, .0f, false);
	{ float e = p.x + 1.55f; if (e < .4f) { l.cover(CUFF, step(l.px, -l.px, e + .12f)); l.cord(e, PIPE, .075f); l.h -= .05f * step(0, -.1f, e); l.h += .025f * std::cos(std::atan2(p.z, p.y) * 60) * step(-.1f, -.2f, e); } }
	l.h += folds(s, 1.f) * (1 - l.w[METAL]) * (1 - .6f * l.w[LINING]);
}

static void sport(Layers& l) {
	const Spot& s = l.s; const V3 p = s.p; const V2 q{ p.x,p.y }; const bool back = s.side > 0;
	l.cover(FBACK, step(.45f, .5f, s.on) * (back ? 1.f : 0.f)); sides(l, .34f, false); patches(l, PALMS, .03f);
	if (s.side < -.35f && !l.coarse && (s.on > .5f ? s.t > (s.f == 4 ? 1.6f : 1.0f) : palm().dist(q) < -.32f)) { // grip print: slanted dashes, only where the glove is flat
		V2 g = s.on > .5f ? V2(s.strip().x, s.r * (PI - std::fabs(s.psi)) * (s.psi < 0 ? -1.f : 1.f)) : V2(p.x, p.y); float a = (g.x + g.y * .6f) * 2.6f, b = (g.y - g.x * .5f) * 1.2f; a -= std::floor(a) + .5f; b -= std::floor(b) + .5f; float e = box({ a / 2.6f,b / 1.2f }, { .10f,.30f }, .09f); if (s.t < 2.3f && p.x > .8f) { float c = step(l.px, -l.px, e); l.h += .022f * c; l.cover(ACC2, c); } }
	if (back) {
		// two panels sweep over the back like a wing, a gap of the knit between them
		static const Shape A({ {-.6f,-4.6f},{1.4f,-4.9f},{4.2f,-5.0f},{6.6f,-4.6f},{7.05f,-3.4f},{6.6f,-2.5f},{5.6f,-1.5f},{4.6f,-.2f},{3.9f,1.3f},{3.2f,2.2f},{2.4f,2.1f},{2.2f,.9f},{1.7f,-.4f},{.6f,-1.7f},{-.6f,-2.4f} }, 3), B({ {3.9f,3.1f},{4.5f,1.6f},{5.35f,.2f},{6.3f,-1.0f},{7.15f,-1.95f},{7.55f,-1.5f},{7.6f,-.2f},{7.6f,1.4f},{7.35f,2.7f},{6.6f,3.6f},{5.4f,4.2f},{4.2f,4.1f} }, 3);
		float ra, rb, a = std::max({ A.dist(q, &ra),-s.side + .12f,.35f - s.off }), b = std::max({ B.dist(q, &rb),-s.side + .12f,.40f - s.off }); { l.piece(a, ACC, .070f, .07f); l.groove(std::fabs(a + .30f), .028f, .03f, a < 0); l.stitch(a, ra, .15f); l.piece(b, BACK2, .070f, .07f); l.stitch(b, rb, .15f); 
			// air: slots in the first panel
			if (a < -.5f) for (int i = 0; i < 4; ++i) { V2 c{ 2.05f + i * .95f,-3.35f + i * .26f }; V2 d = q - c; float e = box({ d.x * .87f + d.y * .5f,-d.x * .5f + d.y * .87f }, { .13f,.62f }, .12f); if (e < .2f) { l.piece(e, ACC2, -.06f, .05f, .0f); } } }
		// a line of bright cord through the gap
		static const Path C({ {2.75f,3.05f},{3.6f,2.35f},{4.25f,1.15f},{5.0f,-.25f},{6.0f,-1.5f},{7.0f,-2.55f},{7.45f,-3.2f} }, 3); { float at, d = C.dist(q, &at); l.cord(d, PIPE, .060f, step(0, .3f, at) * step(C.run.back(), C.run.back() - .3f, at) * step(.25f, .4f, s.off)); }
		// the knuckles: moulded pads with ribs across, one on each
		for (int i = 0; i < 4; ++i) { const Finger& F = HAND.F[i]; V3 d = p - F.P[0]; float x = d.x * F.D[0].x + d.y * F.D[0].y - .10f, y = -d.x * F.D[0].y + d.y * F.D[0].x, e = box({ x,y }, { .98f,F.r[0] * .76f }, .42f); if (e > .5f) continue; l.piece(e, GUARD, .20f, .22f, .04f); float in = step(-.16f, -.26f, e); l.h -= in * .075f * step(.55f, .95f, std::fabs(std::sin((x + .10f) * PI / .37f + PI / 2))) ; l.cover(GUARD2, in * step(.80f, .86f, std::fabs(std::sin((x + .10f) * PI / .37f + PI / 2)))); l.rigid = std::max(l.rigid, .0f); }
		// the fingers: two moulded plates each
		if (s.on > .5f) { V2 a = s.strip(); const Finger& F = HAND.F[s.f]; float w = F.r[2]; auto plate = [&](float mid, float half, float wide, int part) { float x = a.x - mid, y = a.y, e = box({ x + .22f * std::fabs(y),y }, { half,wide }, .20f); l.piece(e, part, .095f, .10f, .03f); l.groove(e + .16f, .025f, .022f, e < 0); };
			if (s.f < 4) { plate(F.L[0] * .64f, F.L[0] * .20f, w * .66f, ACC); plate(F.L[0] + F.L[1] * .56f, F.L[1] * .26f, w * .60f, BACK2); }
			else { plate(F.L[0] * .72f, F.L[0] * .20f, w * .62f, ACC); plate(F.L[0] + F.L[1] * .52f, F.L[1] * .25f, w * .58f, BACK2); } }
	}
	tips(l, 2.36f, .045f, true);
	// ribbed cuff, the strap round it with its pull tab
	{ float e = p.x + .55f; if (e < .8f) { float an = std::atan2(p.z, p.y); l.piece(e, CUFF, .06f, .10f); l.h += .034f * std::cos(an * 66) * step(-.05f, -.18f, e); float sd = box({ p.x + 1.12f,0 }, { .62f,9 }, .1f); l.even(step(.03f, -.03f, sd)); l.piece(sd, STRAP, .15f, .06f); l.stitch(sd, an * 2.9f, .10f);
		if (back) { static const Shape T({ {-1.86f,-1.9f},{-.38f,-1.9f},{-.32f,1.1f},{-.62f,1.75f},{-1.62f,1.75f},{-1.92f,1.1f} }, 2); float tr, td = T.dist(q, &tr); l.even(step(.03f, -.03f, td)); l.h += .15f * step(.03f, -.03f, td); l.piece(td, GUARD, .10f, .07f, .05f); l.groove(td + .16f, .025f, .02f, td < 0); for (int k = 0; k < 3; ++k) { V2 d = q - V2(-1.12f, .95f - k * .42f); float e2 = std::fabs(d.y + std::fabs(d.x) * .75f) * .8f - .075f; l.cover(GUARD2, step(l.px, -l.px, std::max(e2, std::fabs(d.x) - .36f))); l.h += .02f * step(l.px, -l.px * 2, std::max(e2, std::fabs(d.x) - .36f)); } } } }
	l.h += folds(s, .75f) * (1 - .85f * l.w[GUARD]) * (1 - .85f * l.w[GUARD2]);
}

static void moto(Layers& l) {
	const Spot& s = l.s; const V3 p = s.p; const V2 q{ p.x,p.y }; const bool back = s.side > 0;
	l.cover(FBACK, step(.45f, .5f, s.on) * (back ? 1.f : 0.f)); sides(l, .30f, true); patches(l, STRAP, .045f);
	// the gauntlet over the sleeve
	{ float x = p.y / 4.02f, z = (p.z - .02f) / 3.42f, k = std::hypot(x, z), g = std::hypot(x / 4.02f, z / 3.42f), d = k * (k - 1) / std::max(g, .01f), open = step(-.75f, -1.75f, p.x); l.h += open * std::max(0.f, l.s.b.d - .13f - d); }
	if (back) {
		// arrows pointing to the fingers: two panels and the stripe between them
		static const Shape A({ {.9f,-5.3f},{4.6f,-5.1f},{5.75f,-4.2f},{5.35f,-2.7f},{5.0f,-1.3f},{4.9f,-.3f},{5.05f,.8f},{5.35f,1.9f},{5.65f,2.7f},{4.6f,3.55f},{1.3f,4.0f},{1.6f,3.1f},{2.75f,2.0f},{3.6f,.7f},{3.85f,-.3f},{3.6f,-1.4f},{2.75f,-2.6f},{1.6f,-3.9f} }, 2);
		static const Path P1({ {-.7f,2.15f},{.6f,1.80f},{1.95f,.95f},{2.65f,-.3f},{2.05f,-1.55f},{.7f,-2.4f},{-.7f,-2.65f} }, 3); float ra, at; { float a = std::max({ A.dist(q, &ra),-s.side + .1f,.12f - s.off }); l.piece(a, ACC, .05f, .06f); l.stitch(a, ra, .13f); { float in = step(-.24f, -.30f, a), D = .78f, u = (p.x + (p.y + .3f) * .86f) / D, v = (p.x - (p.y + .3f) * .86f) / D, du = (u - std::floor(u + .5f)) * D * .76f, dv = (v - std::floor(v + .5f)) * D * .76f; l.h += in * .065f * std::sqrt(clampf(std::fabs(std::sin(u * PI)) * std::fabs(std::sin(v * PI)))); if (in > .5f) { l.stitch(du, v * D * .76f, 0, 1, .20f, .026f); l.stitch(dv, u * D * .76f, 0, 1, .20f, .026f); } }   /* quilted */ float d = P1.dist(q, &at); l.piece(std::max(std::fabs(d) - .17f, -.6f - p.x), ACC2, .05f, .05f); 
			// pinholes in the field inside the arrow
			float in = -d - .42f; if (d > 0) in = d - .42f; bool inside = q.x < 2.4f && std::fabs(q.y + .25f) < 1.6f - .45f * std::max(0.f, q.x); if (inside && in > 0 && p.x > -.3f) { float row = std::floor(q.x / .20f + .5f), yy = q.y + (std::fmod(std::fabs(row), 2.f) > .5f ? .115f : 0.f), hx = q.x - row * .20f, hy = yy - std::floor(yy / .23f + .5f) * .23f; l.hole(std::hypot(hx, hy) - .050f); } }
		// ribs that give, before the guard and over the middle joints
		auto give = [&](float x, float from, float to, float where) { float in = std::min(x - from, to - x); if (in < -.1f) return; float c = step(0, .03f, in) * where; l.cover(BACK2, c); l.h += where * step(0, .08f, in) * (.03f + .055f * std::fabs(std::sin(x * PI / .30f))) ; l.groove(in, .04f, .03f, where); };
		if (s.on < .5f) give(p.x - arc(p.y), -2.35f, -1.35f, step(.15f, .3f, s.side) * step(4.2f, 3.9f, std::fabs(p.y + .4f)) * step(.2f, .3f, s.off));
		if (s.on > .5f) { V2 a = s.strip(); const Finger& F = HAND.F[s.f]; give(a.x - F.L[0], -.62f, .58f, step(-.05f, .12f, s.side - .55f)); }
		// the guard over the knuckles, one hard shell
		{ float dome = 0; for (int i = 0; i < 4; ++i) { const Finger& F = HAND.F[i]; dome = std::max(dome, bell(p.y - F.P[0].y - .06f * (p.x - F.P[0].x), .74f)); } float x = p.x - arc(p.y) + .28f, e = box({ x - .10f * dome,p.y + .42f }, { 1.02f + .16f * dome,3.86f }, .62f); if (e < .5f && s.off > .15f) { float c = step(l.px, -l.px, e); l.cover(GUARD2, c); l.h += .13f * std::sqrt(std::max(0.f, 1 - sq(1 - clampf(-e / .07f)))); l.groove(e, .05f, .035f, e > 0); l.h *= 1; float i = e + .17f; float c2 = step(l.px, -l.px, i); l.cover(GUARD, c2); l.h += c2 * (.05f + .30f * dome * step(1.2f, .15f, std::fabs(x)) * step(0, -.5f, i)) * std::sqrt(std::max(0.f, 1 - sq(1 - clampf(-i / .30f))));
			// a slit for air on each knuckle, bright screws at the ends
			for (int k = 0; k < 4; ++k) { const Finger& F = HAND.F[k]; float y = p.y - F.P[0].y, v = box({ x + .42f + .16f * y * y,y }, { .085f,.42f }, .08f); if (v < .15f) { l.piece(v, GUARD2, -.10f, .06f, 0); } } for (float y : { -3.92f,3.05f }) { float v = std::hypot(p.x - arc(y) + .28f, p.y - y) - .19f; if (v < .1f) { l.cover(METAL, step(l.px, -l.px, v)); l.h += .035f * step(0, -.05f, v); if (!l.coarse) l.h -= .045f * step(.028f, .012f, std::fabs((p.x - arc(y) + .28f) * .7f + (p.y - y) * .7f)) * step(-.03f, -.06f, v) + .03f * bell(v, .025f); } } l.rigid = std::max(l.rigid, step(.05f, -.05f, e)); } }
		// small plates on the fingers
		if (s.on > .5f) { V2 a = s.strip(); const Finger& F = HAND.F[s.f]; float w = F.r[2]; auto plate = [&](float mid, float half, float wide) { float x = a.x - mid, e = box({ x,a.y }, { half,wide * (1 - .16f * x / half) }, .26f); if (e > .3f) return; l.piece(e, GUARD2, .10f, .06f, .045f); l.piece(e + .12f, GUARD, .09f, .24f, .0f); l.groove(std::fabs(a.y) - .0f, .0f); };
			if (s.f < 4) { plate(F.L[0] * .63f, F.L[0] * .165f, w * .70f); plate(F.L[0] + F.L[1] * .66f, F.L[1] * .20f, w * .60f); } else { plate(F.L[0] * .70f, F.L[0] * .20f, w * .68f); plate(F.L[0] + F.L[1] * .60f, F.L[1] * .22f, w * .60f); } }
	}
	tips(l, 2.40f, .03f, true);
	{ float an = std::atan2(p.z * 1.17f, p.y), e = p.x + 1.95f; if (e < .5f) { l.cover(CUFF, step(l.px, -l.px, e)); l.groove(e, .05f, .035f); l.stitch(e, an * 3.9f, .12f); l.stitch(e, an * 3.9f, .23f); float b = p.x + 4.95f; l.cord(b, PIPE, .09f);
		float sd = box({ p.x + 3.35f,0 }, { .56f,9 }, .1f); l.piece(sd, STRAP, .14f, .06f, .05f); l.stitch(sd, an * 3.9f, .10f); if (back) { float t = box({ p.x + 3.35f,p.y - .55f }, { .74f,1.55f }, .30f); l.piece(t, GUARD2, .14f, .09f, .05f); l.piece(t + .20f, GUARD, .03f, .06f, .02f); l.rigid = std::max(l.rigid, 0.f); } } }
	l.h += folds(s, .9f) * (1 - l.w[GUARD]) * (1 - l.w[GUARD2]) * (1 - l.w[METAL]);
}
void dress(int m, const Spot& s, Layers& l) { if (m == 0) driver(l); else if (m == 1) sport(l); else moto(l); }
