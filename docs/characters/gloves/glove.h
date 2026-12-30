// glove.h : what a spot on a glove is made of. A model (models.cpp) lays pieces over the hand one after another; a skin (skins.cpp) says what each kind of piece looks like
#pragma once
#include "hand.h"
enum Part { BACK, BACK2, PALMS, FORK, FBACK, TIP, GUARD, GUARD2, CUFF, STRAP, PIPE, THREAD, METAL, LINING, ACC, ACC2, PARTS };
// BACK the back's main stuff, BACK2 the second one; FORK the sides of the fingers; FBACK the backs of the fingers; GUARD hard or moulded pieces, GUARD2 their rim or inlay; ACC, ACC2 panels laid on; LINING what is seen through holes
struct Spot {
	V3 p; Hand::Bare b; int f = 0; float t = 0, psi = 0, arc = 0, x = 0, r = 1;       // nearest finger: how far along (0..3), the angle round it (0: nail), the same in cm, cm from its last joint, its thickness
	float side = 0;                                                                 // cm from the line between back and palm, more than nothing: back
	float off = 0;                                                                  // cm from the thumb: panels on the back stop before it
	float on = 0;                                                                   // 0 the hand, 1 a finger
	explicit Spot(V3 q) : p(q), b(HAND.bare(q)) {
		f = b.near_; const Along& w = b.w[f]; const Finger& F = HAND.F[f]; t = w.t; r = Hand::width(F, t) + .13f; psi = std::atan2(w.u, w.v); arc = psi * r; x = dot(p - F.P[w.i], F.D[w.i]);
		on = f == 4 ? step(.25f, .80f, t) * step(1.2f, .5f, w.d - r) : step(.12f, .48f, t); float body = (.10f - p.z) * 1.15f; if (p.x < 0) body = (.02f - p.z) * 1.1f; float fin = (1.52f - std::fabs(psi)) * r; side = lerp(body, fin, on); const Along& th = b.w[4]; off = th.d - Hand::width(HAND.F[4], th.t) - .13f + 1.6f * step(.55f, -.1f, th.t); }
	// a finger's own flat drawing: cm along it from the root knuckle, cm to the side
	V2 strip() const { const Finger& F = HAND.F[f]; int i = b.w[f].i; float s = 0; for (int k = 0; k < i; ++k) s += F.L[k]; return { s + x,arc }; }
};
struct Layers {
	const Spot& s; bool coarse; float w[PARTS] = {}; float h = 0, rigid = 0, soft = 1, gloss = 0, lift = 0, dark = 0; static constexpr float px = .010f;   // soft: how much this spot folds; dark: deep inside a hole
	Layers(const Spot& a, bool c) : s(a), coarse(c) { w[BACK] = 1; }
	void cover(int part, float c) { if (c <= 0) return; for (float& x : w) x *= 1 - c; w[part] += c; }
	// a piece whose edge is sd away (less than nothing: inside): on top of what is there, with a rounded edge and a crease round it
	float piece(float sd, int part, float up, float round = .06f, float crease = .03f) { float c = step(px, -px, sd); cover(part, c); h += up * std::sqrt(std::max(0.f, 1 - sq(1 - clampf(-sd / round)))); if (!coarse) h -= crease * bell(sd, .028f) * (sd > 0 ? 1.f : .35f); return c; }
	// stitches along an edge, in cm inside it; run: cm along the edge
	void stitch(float sd, float run, float in = .13f, float where = 1, float pitch = .27f, float thick = .040f) {
		if (coarse || where < .01f) return; float q = sd + in; if (std::fabs(q) > .2f) return; float k = run / pitch; k = (k - std::floor(k) - .5f) * pitch; float half = pitch * .5f - thick - .034f, e = std::hypot(std::max(std::fabs(k) - half, 0.f), q); h -= .024f * bell(q, .06f) * where + .020f * bell(std::hypot(std::fabs(k) - pitch * .5f, q), .035f) * where; float c = step(thick + px * .6f, thick - px * .6f, e) * where; h += c * .030f * std::sqrt(std::max(0.f, 1 - sq(e / thick))); cover(THREAD, c); }
	// a round cord along a line
	void cord(float sd, int part, float r = .055f, float where = 1) { float c = step(r + px, r - px, std::fabs(sd)) * where; cover(part, c); h += where * r * .95f * std::sqrt(std::max(0.f, 1 - sq(sd / r))); if (!coarse) h -= where * .022f * (bell(sd - r * 1.15f, .022f) + bell(sd + r * 1.15f, .022f)); }
	void even(float c) { h *= 1 - c; }                                               // what lies underneath does not show through
	void groove(float sd, float deep = .04f, float wide = .035f, float where = 1) { if (!coarse) h -= deep * bell(sd, wide) * where; }
	void hole(float e, float where = 1, float deep = .10f) { if (coarse) return; float c = step(px, -px, e) * where; h -= deep * step(.012f, -.03f, e) * where; cover(LINING, c); dark = std::max(dark, c); h += .012f * bell(e - .03f, .025f) * where; }
};
// closed outline of a panel; its corners are rounded off when it is made. dist: less than nothing inside; run: cm along the outline
struct Shape { vector<V2> q; vector<float> run; V2 lo{ 1e9f,1e9f }, hi{ -1e9f,-1e9f };
	Shape(std::initializer_list<V2> a, int smooth = 2) : Shape(vector<V2>(a), smooth) {}
	Shape(vector<V2> a, int smooth = 2) { for (int k = 0; k < smooth; ++k) { vector<V2> b; int n = (int)a.size(); for (int i = 0; i < n; ++i) { V2 x = a[i], y = a[(i + 1) % n]; b.push_back(x * .75f + y * .25f); b.push_back(x * .25f + y * .75f); } a = b; } q = a; float s = 0; for (size_t i = 0; i < q.size(); ++i) { run.push_back(s); s += len(q[(i + 1) % q.size()] - q[i]); lo = { std::min(lo.x,q[i].x),std::min(lo.y,q[i].y) }; hi = { std::max(hi.x,q[i].x),std::max(hi.y,q[i].y) }; } }
	float dist(V2 p, float* at = nullptr) const { float ox = std::max({ lo.x - p.x,p.x - hi.x,0.f }), oy = std::max({ lo.y - p.y,p.y - hi.y,0.f }); if (ox + oy > .8f) return std::hypot(ox, oy); float best = 1e9f; bool in = false; int n = (int)q.size(); for (int i = 0; i < n; ++i) { V2 a = q[i], b = q[(i + 1) % n], e = b - a, d = p - a; float l = dot(e, e), k = clampf(dot(d, e) / l), m = dot(d - e * k, d - e * k); if (m < best) { best = m; if (at) *at = run[i] + k * std::sqrt(l); } if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in; } best = std::sqrt(best); return in ? -best : best; } };
// open line through points
struct Path { vector<V2> q; vector<float> run; Path(vector<V2> a, int smooth = 2) { for (int k = 0; k < smooth; ++k) { vector<V2> b{ a[0] }; for (size_t i = 0; i + 1 < a.size(); ++i) { b.push_back(a[i] * .75f + a[i + 1] * .25f); b.push_back(a[i] * .25f + a[i + 1] * .75f); } b.push_back(a.back()); a = b; } q = a; float s = 0; for (size_t i = 0; i < q.size(); ++i) { run.push_back(s); if (i + 1 < q.size()) s += len(q[i + 1] - q[i]); } }
	float dist(V2 p, float* at = nullptr) const { float best = 1e9f, sg = 1; for (size_t i = 0; i + 1 < q.size(); ++i) { V2 e = q[i + 1] - q[i], d = p - q[i]; float l = dot(e, e), k = clampf(dot(d, e) / l), m = len(d - e * k); if (m < best) { best = m; sg = e.x * d.y - e.y * d.x < 0 ? -1.f : 1.f; if (at) *at = run[i] + k * std::sqrt(l); } } return best * sg; } };
inline float box(V2 p, V2 half, float r) { V2 d{ std::fabs(p.x) - half.x + r,std::fabs(p.y) - half.y + r }; return std::min(std::max(d.x, d.y), 0.f) + std::hypot(std::max(d.x, 0.f), std::max(d.y, 0.f)) - r; }
inline float wrap(float x, float p) { return x - p * std::floor(x / p); }
// The row of knuckles from above
inline float arc(float a) { static const float A[4] = { -3.42f,-1.60f,.48f,2.62f }, X[4] = { 7.87f,8.557f,8.90f,8.686f }; if (a <= A[0]) return X[0] - .30f * (A[0] - a); for (int i = 0; i < 3; ++i) if (a <= A[i + 1]) { float t = (a - A[i]) / (A[i + 1] - A[i]); return lerp(X[i], X[i + 1], t); } return X[3] - .35f * (a - A[3]); }
void dress(int model, const Spot& s, Layers& l);                                 // models.cpp
extern const char* MODEL[]; extern const int MODELS;
struct Paint { V3 col; float rough = 0; };                                          // rough: added to what the stuff itself has
struct Skin2 { const char* key, * name, * rarity; int model; const char* stuff[4]; Paint part[PARTS]; std::function<void(int part, const Spot&, const Layers&, Paint&)> draw; };   // stuff: the four materials (tiles.cpp) of the model's four groups
const vector<Skin2>& skins();                                                     // skins.cpp
int groupOf(int model, int part);                                                 // which of the four
