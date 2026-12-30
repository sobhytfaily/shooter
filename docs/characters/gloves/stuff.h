// stuff.h : what gloves are made of: small pictures that repeat, heights in cm
#pragma once
#include "mesh.h"
struct Stuff { const char* name; float size, rough, metal, sheen; vector<float> h, tone, gloss; static constexpr int N = 1024;   // size: cm for one picture; tone: times the colour; gloss: added to the roughness; sheen: how much it lights up at the edge, as cloth does
	float at(const vector<float>& a, V2 p) const { float x = p.x / size, y = p.y / size; x = (x - std::floor(x)) * N; y = (y - std::floor(y)) * N; int i = (int)x, j = (int)y; float u = x - i, v = y - j; i &= N - 1; j &= N - 1; int k = (i + 1) & (N - 1), l = (j + 1) & (N - 1); return lerp(lerp(a[j * N + i], a[j * N + k], u), lerp(a[l * N + i], a[l * N + k], u), v); } };
const Stuff& stuff(const string& name); const vector<const char*>& stuffs();
