// hand.h : the hand of ../hands/hand.js as an exact formula, for the gloves made over it. Axes: f to the fingers, a to the thumb's side, n out of the palm (x, y, z), cm from the wrist
#pragma once
#include "mesh.h"
inline float smin(float a, float b, float k) { float h = std::max(k - std::fabs(a - b), 0.f) / k; return std::min(a, b) - h * h * h * k / 6; }
inline float smax(float a, float b, float k) { return -smin(-a, -b, k); }
inline float bell(float x, float w) { x /= w; return x * x > 20 ? 0.f : std::exp(-x * x); }
constexpr float PALM = .86f, SHORT = .87f;
struct Finger { V3 P[4], K, D[3], V[3], U[3], J[3], S[4]; float L[3], l[3], r[7]; bool thumb = false; };
struct Along { int i = 0; float d = 1e9f, t = 0, u = 0, v = 0, x = 0; };
struct Hand {
	Finger F[5];                                                              // index middle ring pinky thumb
	Hand() {
		struct Leg { float l; V3 d; }; struct Raw { V3 at; Leg g[3]; float r[7]; };
		static const Raw R[5] = { { {10.1f,2.62f,-.15f},{{4.5f,{.985f,.13f,.02f}},{3.1f,{.968f,.11f,.225f}},{2.55f,{.95f,.10f,.30f}}},{1.06f,1.01f,1.04f,.955f,.92f,.90f,.76f} },
			{ {10.35f,.48f,-.28f},{{4.85f,{.988f,-.02f,.13f}},{3.45f,{.975f,-.02f,.20f}},{2.7f,{.95f,-.02f,.30f}}},{1.09f,1.04f,1.07f,.98f,.94f,.92f,.78f} },
			{ {9.95f,-1.60f,-.12f},{{4.45f,{.985f,-.09f,.13f}},{3.25f,{.97f,-.08f,.20f}},{2.6f,{.95f,-.07f,.30f}}},{1.03f,.985f,1.01f,.925f,.885f,.87f,.74f} },
			{ {9.15f,-3.42f,.22f},{{3.55f,{.98f,-.15f,.14f}},{2.35f,{.965f,-.13f,.22f}},{2.3f,{.94f,-.11f,.32f}}},{.92f,.87f,.895f,.82f,.785f,.77f,.66f} },
			{ {2.7f,2.45f,1.15f},{{4.75f,{.83f,.52f,.20f}},{3.55f,{.842f,.30f,.42f}},{3.0f,{.86f,.24f,.42f}}},{1.50f,1.36f,1.24f,1.13f,1.18f,1.15f,.94f} } };
		for (int k = 0; k < 5; ++k) {
			Finger& f = F[k]; const Raw& q = R[k]; f.thumb = k == 4; f.P[0] = V3(q.at.x * PALM, q.at.y, q.at.z); f.K = q.at; for (int i = 0; i < 7; ++i) f.r[i] = q.r[i];
			for (int i = 0; i < 3; ++i) f.P[i + 1] = f.P[i] + unit(q.g[i].d) * (q.g[i].l * SHORT);
			V3 back = f.thumb ? V3(-.1f, .80f, -.62f) : V3(0, 0, -1);
			for (int i = 0; i < 3; ++i) { f.L[i] = len(f.P[i + 1] - f.P[i]); f.D[i] = unit(f.P[i + 1] - f.P[i]); f.V[i] = unit(back - f.D[i] * dot(back, f.D[i])); f.U[i] = cross(f.D[i], f.V[i]); }
			for (int i = 0; i < 3; ++i) { f.J[i] = unit(f.D[std::max(i - 1, 0)] + f.D[i]); f.S[i] = f.P[i]; } f.S[3] = f.P[2] + f.D[2] * (f.L[2] - f.r[6]); for (int i = 0; i < 3; ++i) f.l[i] = len(f.S[i + 1] - f.S[i]);
		}
	}
	static Along along(const Finger& f, V3 p) { Along b; for (int i = 0; i < 3; ++i) { V3 q = p - f.S[i]; float h = clampf(dot(q, f.D[i]) / f.l[i], i == 0 ? -.25f : 0.f, 1.f); V3 c = q - f.D[i] * (h * f.l[i]); float d = len(c); if (d < b.d) { b.d = d; b.i = i; b.t = i + h; b.u = dot(c, f.U[i]); b.v = dot(c, f.V[i]); b.x = dot(q, f.D[i]); } } return b; }
	static float width(const Finger& f, float t) { float x = clampf(t * 2, 0, 6); int i = std::min(5, (int)x); float h = x - i; h = h * h * (3 - 2 * h); return lerp(f.r[i], f.r[i + 1], h); }
	static float cone(V3 p, V3 a, V3 b, float ra, float rb) { V3 q = p - a, e = b - a; float h = clampf(dot(q, e) / dot(e, e)); return len(q - e * h) - lerp(ra, rb, h); }
	static float egg(V3 p, V3 c, V3 r) { V3 q = p - c; V3 a(q.x / r.x, q.y / r.y, q.z / r.z), b(a.x / r.x, a.y / r.y, a.z / r.z); float k0 = len(a), k1 = len(b); return k0 < 1e-6f ? -std::min({ r.x,r.y,r.z }) : k0 * (k0 - 1) / k1; }
	static float oval(V3 p) { float h = step(-7, 1.5f, p.x), a = lerp(3.5f, 2.78f, h), n = lerp(2.95f, 1.86f, h), x = (p.y + .05f) / a, y = (p.z - .02f) / n, k = std::hypot(x, y), g = std::hypot(x / a, y / n); if (g == 0) g = 1; return k < 1e-6f ? -n : k * (k - 1) / g; }
	float palm(V3 p) const {
		static const V3 W[4] = { {.1f,1.25f,-.15f},{0,.45f,-.25f},{0,-.40f,-.2f},{.2f,-1.25f,0} }; if (p.x > 0) p.x /= PALM; float d = 1e9f;
		for (int i = 0; i < 4; ++i) d = smin(d, cone(p, W[i], F[i].K + V3(-.15f, 0, .22f), 1.42f, 1.02f), i ? 1.5f : .01f);
		d = smin(d, egg(p, { 8.5f,-.35f,.85f }, { 2.5f,3.85f,1.02f }), .9f); d = smin(d, egg(p, { 4.4f,-2.35f,.95f }, { 4.0f,1.45f,1.25f }), 1.0f); d = smin(d, egg(p, { 4.1f,2.35f,1.45f }, { 3.1f,1.60f,1.28f }), 1.1f);
		d = smin(d, cone(p, { 4.6f,3.0f,.7f }, { 8.7f,2.9f,.30f }, .95f, .72f), 1.4f); d = smax(d, -egg(p, { 6.0f,.10f,3.05f }, { 3.4f,1.55f,1.55f }), 1.2f); return smin(d, smax(oval(p), p.x - 2.6f, 3.2f), 2.2f); }
	static float finger(const Finger& f, V3 p, const Along& w) {
		float d = w.d - width(f, w.t), back = step(.05f, .55f, w.v / (w.d + .01f)), s = f.r[2];
		for (int i = 0; i < 3; ++i) { V3 q = p - f.P[i]; float x = dot(q, f.D[i]); if (x < -.6f || x > f.L[i] + .6f) continue; V3 e(x, dot(q, f.U[i]), dot(q, f.V[i])); d = smin(d, i == 2 ? egg(e, { f.L[2] * .52f,0,-.16f * s }, { f.L[2] * .40f,.80f * s,.86f * s }) : egg(e, { f.l[i] * (i ? .5f : .60f),0,-.22f * s }, { f.l[i] * .40f,.84f * s,.90f * s }), .3f); }
		return d + .055f * back * step(2.05f, 2.5f, w.t); }
	struct Bare { float d = 0; int near_ = 0; Along w[5]; };
	Bare bare(V3 p) const {
		Bare b; b.d = palm(p); float fingers = 1e9f, nd = 1e9f, e[5]; for (int i = 0; i < 5; ++i) { b.w[i] = along(F[i], p); e[i] = b.w[i].d > 4.5f ? b.w[i].d - 1.2f : finger(F[i], p, b.w[i]); if (e[i] < nd) { nd = e[i]; b.near_ = i; } if (i < 4) fingers = smin(fingers, e[i], .10f); }
		b.d = smin(b.d, fingers, .75f); b.d = smin(b.d, e[4], 1.0f); for (int i = 0; i < 4; ++i) b.d = smin(b.d, len(p - (F[i].P[0] + V3(-.1f, 0, -.18f))) - .90f * F[i].r[0], .95f); return b; }
	// lowerarm, hand, then three for each finger. The wrist bends as the sleeve does: only by how far up the arm it is
	void weights(V3 p, const Bare& b, float* out) const {
		for (int i = 0; i < 17; ++i) out[i] = 0; float hand = step(-4.8f, 1.3f, p.x); if (p.x < 1.3f) { out[1] = hand; out[0] = 1 - hand; return; }
		float near_[5], low = 1e9f, sum = 0, sh[5]; for (int i = 0; i < 5; ++i) { near_[i] = b.w[i].d - width(F[i], b.w[i].t); low = std::min(low, near_[i]); } for (int i = 0; i < 5; ++i) sum += sh[i] = std::exp(-(near_[i] - low) * 7);
		for (int i = 0; i < 5; ++i) { const Finger& f = F[i]; const Along& w = b.w[i]; float x = dot(p - f.P[0], f.D[0]), s = sh[i] / sum, front = step(.2f, -.8f, w.v), on = i == 4 ? step(-1.6f, 1.9f, x) * step(2.4f, .6f, w.d - width(f, w.t)) : step(-.95f, 1.05f + .9f * front, x) * step(1.5f, .7f, w.d - width(f, w.t)), j1 = step(-.17f, .17f, w.t - 1), j2 = step(-.20f, .20f, w.t - 2), a = s * on; out[2 + i * 3] += a * (1 - j1); out[3 + i * 3] += a * j1 * (1 - j2); out[4 + i * 3] += a * j2; out[1] += s - a; } }
};
inline const Hand HAND;
