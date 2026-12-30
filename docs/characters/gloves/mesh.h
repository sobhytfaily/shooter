// mesh.h : triangle meshes, tree for rays and nearest places, making them simpler
#pragma once
#include "base.h"
struct Skin { int b[4] = { 0,0,0,0 }; float w[4] = { 1,0,0,0 }; };
struct Mesh {
	vector<V3> p, n; vector<V2> uv; vector<int> t;   // t: 3 a triangle
	vector<int> tag;                                  // what each corner belongs to (kind of cloth, part)
	vector<Skin> skin;
	int tris() const { return (int)t.size() / 3; }
	void normals() { n.assign(p.size(), V3()); for (size_t i = 0; i < t.size(); i += 3) { V3 a = p[t[i]], b = p[t[i + 1]], c = p[t[i + 2]], m = cross(b - a, c - a); for (int k = 0; k < 3; ++k) { V3 u = unit(p[t[i + (k + 1) % 3]] - p[t[i + k]]), v = unit(p[t[i + (k + 2) % 3]] - p[t[i + k]]); n[t[i + k]] += unit(m) * std::acos(clampf(dot(u, v), -1, 1)); } } for (auto& x : n) x = unit(x); }
	void add(const Mesh& o) { int at = (int)p.size(); p.insert(p.end(), o.p.begin(), o.p.end()); n.insert(n.end(), o.n.begin(), o.n.end()); uv.insert(uv.end(), o.uv.begin(), o.uv.end()); tag.insert(tag.end(), o.tag.begin(), o.tag.end()); skin.insert(skin.end(), o.skin.begin(), o.skin.end()); for (int i : o.t) t.push_back(i + at); }
	void flip() { for (size_t i = 0; i < t.size(); i += 3) std::swap(t[i + 1], t[i + 2]); }
	void bounds(V3& a, V3& b) const { a = V3(1e9, 1e9, 1e9); b = -a; for (auto& q : p) { a = vmin(a, q); b = vmax(b, q); } }
};
// Points at the same place become one. Returns for each old point the new one
inline vector<int> weld(Mesh& m, float eps = 1e-3f, bool keepUv = false) {
	std::unordered_map<uint64_t, vector<int>> grid; vector<int> to(m.p.size()); Mesh o; auto key = [&](int x, int y, int z) { return ((uint64_t)(x & 0x1fffff) << 42) | ((uint64_t)(y & 0x1fffff) << 21) | (uint64_t)(z & 0x1fffff); };
	for (size_t i = 0; i < m.p.size(); ++i) { V3 q = m.p[i] / (eps * 2); int x = (int)std::floor(q.x), y = (int)std::floor(q.y), z = (int)std::floor(q.z), f = -1; for (int a = -1; a <= 1 && f < 0; ++a) for (int b = -1; b <= 1 && f < 0; ++b) for (int c = -1; c <= 1 && f < 0; ++c) { auto it = grid.find(key(x + a, y + b, z + c)); if (it == grid.end()) continue; for (int j : it->second) if (len(o.p[j] - m.p[i]) < eps && (!keepUv || len(o.uv[j] - m.uv[i]) < 1e-5f)) { f = j; break; } }
		if (f < 0) { f = (int)o.p.size(); o.p.push_back(m.p[i]); if (!m.n.empty()) o.n.push_back(m.n[i]); if (!m.uv.empty()) o.uv.push_back(m.uv[i]); if (!m.tag.empty()) o.tag.push_back(m.tag[i]); if (!m.skin.empty()) o.skin.push_back(m.skin[i]); grid[key(x, y, z)].push_back(f); } to[i] = f; }
	for (size_t i = 0; i < m.t.size(); i += 3) { int a = to[m.t[i]], b = to[m.t[i + 1]], c = to[m.t[i + 2]]; if (a != b && b != c && c != a) { o.t.push_back(a); o.t.push_back(b); o.t.push_back(c); } } m = std::move(o); return to; }
inline vector<vector<int>> neighbours(const Mesh& m) { vector<vector<int>> r(m.p.size()); auto put = [&](int a, int b) { if (std::find(r[a].begin(), r[a].end(), b) == r[a].end()) r[a].push_back(b); }; for (size_t i = 0; i < m.t.size(); i += 3) for (int k = 0; k < 3; ++k) { put(m.t[i + k], m.t[i + (k + 1) % 3]); put(m.t[i + (k + 1) % 3], m.t[i + k]); } return r; }

inline V3 closestOnTri(V3 p, V3 a, V3 b, V3 c, V3& bary) {
	if ((b.x == c.x && b.y == c.y && b.z == c.z) || (a.x == c.x && a.y == c.y && a.z == c.z)) { V3 e = b - a; float l = dot(e, e), v = l > 0 ? std::clamp(dot(p - a, e) / l, 0.f, 1.f) : 0; bary = { 1 - v,v,0 }; return a + e * v; }   // a line
	V3 ab = b - a, ac = c - a, ap = p - a; float d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) { bary = { 1,0,0 }; return a; } V3 bp = p - b; float d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) { bary = { 0,1,0 }; return b; }
	float vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) { float v = d1 / (d1 - d3); bary = { 1 - v,v,0 }; return a + ab * v; } V3 cp = p - c; float d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) { bary = { 0,0,1 }; return c; }
	float vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) { float w = d2 / (d2 - d6); bary = { 1 - w,0,w }; return a + ac * w; } float va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { float w = (d4 - d3) / (d4 - d3 + d5 - d6); bary = { 0,1 - w,w }; return b + (c - b) * w; }
	float den = 1 / (va + vb + vc), v = vb * den, w = vc * den; bary = { 1 - v - w,v,w }; return a + ab * v + ac * w; }
struct Hit { float d = 1e9f; int tri = -1; V3 bary; V3 at; };
struct Tree {
	struct Node { V3 a, b; int from, num, right; }; vector<Node> nodes; vector<int> ids; vector<V3> P; vector<int> T;   // own copies
	void build(const vector<V3>& p, const vector<int>& t) { P = p; T = t; int n = (int)T.size() / 3; ids.resize(n); std::iota(ids.begin(), ids.end(), 0); nodes.clear(); nodes.reserve(n); vector<V3> c(n); for (int i = 0; i < n; ++i) c[i] = (P[T[i * 3]] + P[T[i * 3 + 1]] + P[T[i * 3 + 2]]) / 3.f; if (n) split(0, n, c); }
	void build(const Mesh& m) { build(m.p, m.t); }
	int split(int from, int num, const vector<V3>& c) { int id = (int)nodes.size(); nodes.push_back({}); V3 a(1e9, 1e9, 1e9), b = -a, ca = a, cb = b; for (int i = from; i < from + num; ++i) { for (int k = 0; k < 3; ++k) { V3 q = P[T[ids[i] * 3 + k]]; a = vmin(a, q); b = vmax(b, q); } ca = vmin(ca, c[ids[i]]); cb = vmax(cb, c[ids[i]]); } nodes[id].a = a; nodes[id].b = b; nodes[id].from = from; nodes[id].num = num; nodes[id].right = -1;
		if (num <= 4) return id; V3 e = cb - ca; int ax = e.x > e.y && e.x > e.z ? 0 : e.y > e.z ? 1 : 2; if (e[ax] < 1e-7f) return id;
		constexpr int B = 12; int cnt[B] = {}; V3 mn[B], mx[B]; for (int i = 0; i < B; ++i) { mn[i] = V3(1e9, 1e9, 1e9); mx[i] = -mn[i]; } auto bin = [&](int i) { return std::min(B - 1, (int)((c[i][ax] - ca[ax]) / e[ax] * B)); }; for (int i = from; i < from + num; ++i) { int q = bin(ids[i]); cnt[q]++; for (int k = 0; k < 3; ++k) { V3 v = P[T[ids[i] * 3 + k]]; mn[q] = vmin(mn[q], v); mx[q] = vmax(mx[q], v); } }
		auto area = [](V3 d) { return d.x * d.y + d.y * d.z + d.z * d.x; }; float best = 1e30f; int at = -1; for (int s = 1; s < B; ++s) { V3 la(1e9, 1e9, 1e9), lb = -la, ra = la, rb = lb; int l = 0, r = 0; for (int i = 0; i < s; ++i) if (cnt[i]) { l += cnt[i]; la = vmin(la, mn[i]); lb = vmax(lb, mx[i]); } for (int i = s; i < B; ++i) if (cnt[i]) { r += cnt[i]; ra = vmin(ra, mn[i]); rb = vmax(rb, mx[i]); } if (!l || !r) continue; float k = l * area(lb - la) + r * area(rb - ra); if (k < best) { best = k; at = s; } }
		int mid; if (at < 0) mid = from + num / 2; else mid = int(std::partition(ids.begin() + from, ids.begin() + from + num, [&](int i) { return bin(i) < at; }) - ids.begin()); if (mid == from || mid == from + num) mid = from + num / 2;
		split(from, mid - from, c); int r = split(mid, from + num - mid, c); nodes[id].right = r; nodes[id].num = 0; return id; }
	static float boxDist(const Node& n, V3 p) { V3 d = vmax(vmax(n.a - p, p - n.b), V3()); return dot(d, d); }
	Hit nearest(V3 p, float maxd = 1e9f) const { Hit h; if (nodes.empty()) return h; float best = maxd * maxd; if (maxd > 1e8f) best = 1e18f; int st[96], n = 0; st[n++] = 0; while (n) { int id = st[--n]; const Node& q = nodes[id]; if (boxDist(q, p) >= best) continue; if (q.right < 0) { for (int i = q.from; i < q.from + q.num; ++i) { int t = ids[i]; V3 b, c = closestOnTri(p, P[T[t * 3]], P[T[t * 3 + 1]], P[T[t * 3 + 2]], b); float d = dot(c - p, c - p); if (d < best) { best = d; h.tri = t; h.bary = b; h.at = c; } } } else { int l = id + 1, r = q.right; if (boxDist(nodes[l], p) < boxDist(nodes[r], p)) std::swap(l, r); st[n++] = l; st[n++] = r; } } h.d = std::sqrt(best); return h; }
	Hit ray(V3 o, V3 d, float maxd = 1e9f, bool any = false) const { Hit h; h.d = maxd; if (nodes.empty()) return h; V3 inv(1 / (std::fabs(d.x) > 1e-12f ? d.x : 1e-12f), 1 / (std::fabs(d.y) > 1e-12f ? d.y : 1e-12f), 1 / (std::fabs(d.z) > 1e-12f ? d.z : 1e-12f)); int st[96], n = 0; st[n++] = 0;
		auto box = [&](const Node& q) { V3 a = (q.a - o) * inv, b = (q.b - o) * inv; V3 lo = vmin(a, b), hi = vmax(a, b); float t0 = std::max(std::max(lo.x, lo.y), std::max(lo.z, 0.f)), t1 = std::min(std::min(hi.x, hi.y), std::min(hi.z, h.d)); return t0 <= t1 ? t0 : 1e30f; };
		while (n) { int id = st[--n]; const Node& q = nodes[id]; if (box(q) > h.d) continue; if (q.right < 0) { for (int i = q.from; i < q.from + q.num; ++i) { int t = ids[i]; V3 a = P[T[t * 3]], e1 = P[T[t * 3 + 1]] - a, e2 = P[T[t * 3 + 2]] - a, s = cross(d, e2); float k = dot(e1, s); if (std::fabs(k) < 1e-14f) continue; k = 1 / k; V3 g = o - a; float u = dot(g, s) * k; if (u < 0 || u > 1) continue; V3 r = cross(g, e1); float v = dot(d, r) * k; if (v < 0 || u + v > 1) continue; float x = dot(e2, r) * k; if (x > 1e-4f && x < h.d) { h.d = x; h.tri = t; h.bary = { 1 - u - v,u,v }; if (any) return h; } } } else { int l = id + 1, r = q.right; float a = box(nodes[l]), b = box(nodes[r]); if (a < b) { std::swap(l, r); std::swap(a, b); } if (a < 1e29f) st[n++] = l; if (b < 1e29f) st[n++] = r; } } if (h.tri >= 0) h.at = o + d * h.d; return h; }
	V3 triNormal(int t) const { return unit(cross(P[T[t * 3 + 1]] - P[T[t * 3]], P[T[t * 3 + 2]] - P[T[t * 3]])); }
	template<class A> A mix(const vector<A>& v, const Hit& h) const { return v[T[h.tri * 3]] * h.bary.x + v[T[h.tri * 3 + 1]] * h.bary.y + v[T[h.tri * 3 + 2]] * h.bary.z; }
};
// Fewer triangles: edges go one by one, the cheapest first (quadrics with the picture's place in them). Corners at the same place but with another uv stay together. target: triangles, err: cm
Mesh simplify(const Mesh& in, int target, float err, float uvWeight = .5f, bool lockOpen = false);
