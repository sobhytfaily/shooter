// worn.cpp : forge worn <glove.hnd> <soldier.hnd> <out.hnd> [joints.inl]: the glove as others see it on a soldier. It grows by HAND about the wrist, his hands are a little bigger than those of the first
// person, and keeps its proportions. His finger bones are far too long for it (a mitten's: every finger as long as the middle one, the thumb 13 cm), so the game bends the glove at the glove's own joints:
// joints.inl has where they are (UBodyGlove). The cuff goes over from the hand to the forearm, keeps its length and narrows towards the elbow, so it stays inside his sleeve
#include "mesh.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
using std::string; using std::vector;
static string load(const char* p) { string b; FILE* f = fopen(p, "rb"); if (!f) { printf("no %s\n", p); exit(1); } char t[65536]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0) b.append(t, n); fclose(f); return b; }
struct Bones { vector<string> name; vector<std::array<float, 3>> at; size_t end = 0, first = 8; };
static Bones bones(string& b) { Bones o; u32 n; memcpy(&n, b.data() + 4, 4); size_t at = 8; for (u32 i = 0; i < n; ++i) { u32 l; memcpy(&l, b.data() + at, 4); o.name.push_back(b.substr(at + 4, l)); at += 8 + l; std::array<float, 3> p; memcpy(p.data(), b.data() + at, 12); o.at.push_back(p); at += 12; } o.end = at; return o; }
int worn(int argc, char** argv) {
	if (argc < 5) { printf("worn <glove.hnd> <soldier.hnd> <out.hnd> [joints.inl]\n"); return 1; } string g = load(argv[2]), s = load(argv[3]); Bones G = bones(g), B = bones(s);
	const float HAND = 1.12f, CUFF = .74f, LONG = 1.6f; float W[2][3]; int arm[2], hand[2];
	auto find = [](const Bones& b, string n) { return (int)(std::find(b.name.begin(), b.name.end(), n) - b.name.begin()); };
	for (int side = 0; side < 2; ++side) { string e = side ? "_l" : "_r"; arm[side] = find(G, "lowerarm" + e); hand[side] = find(G, "hand" + e); memcpy(W[side], B.at[find(B, "hand" + e)].data(), 12); }
	auto grown = [&](const float* p, int side, int k) { return W[side][k] + (p[k] - W[side][k]) * HAND; };
	if (argc > 5) { FILE* f = fopen(argv[5], "wb"); if (!f) return 1; fprintf(f, "// Written by docs/characters/gloves/worn.cpp: the joints of the glove on a soldier at rest, cm\r\n");
		for (size_t i = 0; i < G.name.size(); ++i) { const string& n = G.name[i]; if (n.find("_0") == string::npos) continue; int side = n.back() == 'l'; fprintf(f, "{ TEXT(\"%s\"), FVector(%.3f, %.3f, %.3f) },\r\n", n.c_str(), grown(G.at[i].data(), side, 0), grown(G.at[i].data(), side, 1), grown(G.at[i].data(), side, 2)); } fclose(f); }
	{ size_t at = 8; for (size_t i = 0; i < G.name.size(); ++i) { at += 4 + G.name[i].size(); u32 no = 0; memcpy(&g[at], &no, 4); at += 16; } }   // its own knuckles stay the soldier's
	size_t at = G.end; u32 groups; memcpy(&groups, g.data() + at, 4); at += 4;
	for (u32 i = 0; i < groups; ++i) { u32 l, c, t; memcpy(&l, g.data() + at, 4); at += 4 + l; memcpy(&c, g.data() + at, 4); memcpy(&t, g.data() + at + 4, 4); at += 8;
		for (u32 k = 0; k < c; ++k, at += 68) { float p[3], q[3]; memcpy(p, g.data() + at, 12); int side = p[0] > 0; for (int d = 0; d < 3; ++d) q[d] = grown(p, side, d);
			float in = std::fabs(W[side][0]) - std::fabs(q[0]);
			// Hand and forearm share the cuff over 3 cm. What the game calls the glove's forearm bends with his but rolls with the hand (UBodyGlove): bound to his own the cuff was wrung to spikes
			float t = (in + .5f) / 3; t = t < 0 ? 0 : t > 1 ? 1 : t; t *= t * (3 - 2 * t);
			if (t > 0) { int a = (int)(t * 255 + .5f); u8 b[8] = { (u8)hand[side], (u8)arm[side], 0, 0, (u8)(255 - a), (u8)a, 0, 0 }; memcpy(&g[at + 60], b, 8); }
			else for (int w = 0; w < 4; ++w) if ((u8)g[at + 60 + w] == arm[side]) g[at + 60 + w] = (char)hand[side];
			if (in > 0) q[0] = (side ? 1 : -1) * (std::fabs(W[side][0]) - (in *= LONG));
			float up = (in - .3f) / 2.f; up = up < 0 ? 0 : up > 1 ? 1 : up; up *= up * (3 - 2 * up);
			for (int d = 1; d < 3; ++d) q[d] = W[side][d] + (q[d] - W[side][d]) * (1 - (1 - CUFF) * up);
			memcpy(&g[at], q, 12); }
		at += t * 12; }
	FILE* f = fopen(argv[4], "wb"); if (!f) return 1; fwrite(g.data(), 1, g.size(), f); fclose(f); printf("%s %zu\n", argv[4], g.size()); return 0; }
