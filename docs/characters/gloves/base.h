// base.h : small maths, noise, pictures, threads for the forge
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>
#include <map>
#include <array>
#include <functional>
#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <chrono>
#include <thread>
#include <atomic>
using std::vector; using std::string;
typedef uint32_t u32; typedef uint8_t u8;
constexpr float PI = 3.14159265358979f;
inline float clampf(float x, float a = 0.f, float b = 1.f) { return x < a ? a : x > b ? b : x; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float step(float a, float b, float x) { float t = clampf((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float sq(float x) { return x * x; }
struct V2 { float x = 0, y = 0; V2() {} V2(float a, float b) : x(a), y(b) {} };
inline V2 operator+(V2 a, V2 b) { return { a.x + b.x, a.y + b.y }; } inline V2 operator-(V2 a, V2 b) { return { a.x - b.x, a.y - b.y }; } inline V2 operator*(V2 a, float s) { return { a.x * s, a.y * s }; }
inline float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; } inline float len(V2 a) { return std::sqrt(dot(a, a)); }
struct V3 { float x = 0, y = 0, z = 0; V3() {} V3(float a, float b, float c) : x(a), y(b), z(c) {} float& operator[](int i) { return (&x)[i]; } float operator[](int i) const { return (&x)[i]; } };
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } inline V3 operator-(V3 a) { return { -a.x, -a.y, -a.z }; }
inline V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; } inline V3 operator*(float s, V3 a) { return a * s; } inline V3 operator*(V3 a, V3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; } inline V3 operator/(V3 a, float s) { return a * (1.f / s); }
inline V3& operator+=(V3& a, V3 b) { a = a + b; return a; } inline V3& operator-=(V3& a, V3 b) { a = a - b; return a; } inline V3& operator*=(V3& a, float s) { a = a * s; return a; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } inline V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); } inline V3 unit(V3 a) { float l = len(a); return l > 1e-12f ? a / l : V3(0, 0, 1); } inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline V3 vmin(V3 a, V3 b) { return { std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z) }; } inline V3 vmax(V3 a, V3 b) { return { std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z) }; } inline V3 vabs(V3 a) { return { std::fabs(a.x), std::fabs(a.y), std::fabs(a.z) }; }
// columns X Y Z and place: p -> X*p.x + Y*p.y + Z*p.z + T
struct M34 { V3 X{ 1,0,0 }, Y{ 0,1,0 }, Z{ 0,0,1 }, T; V3 at(V3 p) const { return X * p.x + Y * p.y + Z * p.z + T; } V3 dir(V3 p) const { return X * p.x + Y * p.y + Z * p.z; } };
inline M34 operator*(const M34& a, const M34& b) { M34 r; r.X = a.dir(b.X); r.Y = a.dir(b.Y); r.Z = a.dir(b.Z); r.T = a.at(b.T); return r; }
inline float det(const M34& m) { return dot(m.X, cross(m.Y, m.Z)); }
inline M34 inverse(const M34& m) { float d = 1.f / det(m); V3 a = cross(m.Y, m.Z) * d, b = cross(m.Z, m.X) * d, c = cross(m.X, m.Y) * d; M34 r; r.X = { a.x, b.x, c.x }; r.Y = { a.y, b.y, c.y }; r.Z = { a.z, b.z, c.z }; r.T = -r.dir(m.T); return r; }
inline V3 dirInvT(const M34& inv, V3 n) { return { dot(inv.X, n), dot(inv.Y, n), dot(inv.Z, n) }; }   // normals: needs the inverse of the matrix that moves the points
inline M34 fromQuat(float x, float y, float z, float w, V3 t) { M34 m; m.X = { 1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y) }; m.Y = { 2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x) }; m.Z = { 2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y) }; m.T = t; return m; }
inline M34 blend(const M34* m, const float* w, int n) { M34 r; r.X = r.Y = r.Z = V3(); for (int i = 0; i < n; ++i) { r.X += m[i].X * w[i]; r.Y += m[i].Y * w[i]; r.Z += m[i].Z * w[i]; r.T += m[i].T * w[i]; } return r; }
inline V3 rotate(V3 v, V3 axis, float a) { float c = std::cos(a), s = std::sin(a); return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c)); }
inline V3 anyPerp(V3 n) { return unit(std::fabs(n.z) < .9f ? cross(n, V3(0, 0, 1)) : cross(n, V3(1, 0, 0))); }
template<class F> void par(int n, F f, int grain = 1) {
#pragma omp parallel for schedule(dynamic, 64)
	for (int i = 0; i < n; ++i) f(i); (void)grain; }
template<class F> void parRows(int n, F f) {
#pragma omp parallel for schedule(dynamic, 1)
	for (int i = 0; i < n; ++i) f(i); }
struct Clock { std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now(); float s() { auto n = std::chrono::steady_clock::now(); float d = std::chrono::duration<float>(n - t).count(); t = n; return d; } };
// noise
inline u32 hashi(int x, int y, int z, int s = 0) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u + (u32)z * 2147483647u + (u32)s * 1274126177u; h = (h ^ (h >> 13)) * 1274126177u; h = (h ^ (h >> 16)) * 2246822519u; return h ^ (h >> 15); }
inline float hashf(int x, int y, int z, int s = 0) { return (hashi(x, y, z, s) & 0xffffff) / 16777215.f; }
inline float vnoise(V3 p, int s = 0) { int i = (int)std::floor(p.x), j = (int)std::floor(p.y), k = (int)std::floor(p.z); float x = p.x - i, y = p.y - j, z = p.z - k; x = x * x * x * (x * (x * 6 - 15) + 10); y = y * y * y * (y * (y * 6 - 15) + 10); z = z * z * z * (z * (z * 6 - 15) + 10);
	auto h = [&](int a, int b, int c) { return hashf(i + a, j + b, k + c, s); }; return lerp(lerp(lerp(h(0, 0, 0), h(1, 0, 0), x), lerp(h(0, 1, 0), h(1, 1, 0), x), y), lerp(lerp(h(0, 0, 1), h(1, 0, 1), x), lerp(h(0, 1, 1), h(1, 1, 1), x), y), z); }
inline float gnoise(V3 p, int s = 0) { int i = (int)std::floor(p.x), j = (int)std::floor(p.y), k = (int)std::floor(p.z); float x = p.x - i, y = p.y - j, z = p.z - k; float u = x * x * x * (x * (x * 6 - 15) + 10), v = y * y * y * (y * (y * 6 - 15) + 10), w = z * z * z * (z * (z * 6 - 15) + 10);
	auto g = [&](int a, int b, int c) { u32 h = hashi(i + a, j + b, k + c, s) & 15; float X = x - a, Y = y - b, Z = z - c; float U = h < 8 ? X : Y, W = h < 4 ? Y : h == 12 || h == 14 ? X : Z; return ((h & 1) ? -U : U) + ((h & 2) ? -W : W); };
	return lerp(lerp(lerp(g(0, 0, 0), g(1, 0, 0), u), lerp(g(0, 1, 0), g(1, 1, 0), u), v), lerp(lerp(g(0, 0, 1), g(1, 0, 1), u), lerp(g(0, 1, 1), g(1, 1, 1), u), v), w); }
inline float fbm(V3 p, int oct = 4, int s = 0, float gain = .5f) { float a = 1, t = 0, n = 0; for (int i = 0; i < oct; ++i) { t += a * gnoise(p, s + i * 17); n += a; a *= gain; p = p * 2.03f + V3(3.1f, 1.7f, 9.2f); } return t / n; }   // about -.6 .. .6
// pictures, float rgb
struct Image { int w = 0, h = 0; vector<V3> p; Image() {} Image(int a, int b, V3 c = {}) : w(a), h(b), p((size_t)a * b, c) {} V3& at(int x, int y) { return p[(size_t)y * w + x]; } const V3& at(int x, int y) const { return p[(size_t)y * w + x]; } };
struct Image4 { int w = 0, h = 0; vector<u8> p; Image4() {} Image4(int a, int b) : w(a), h(b), p((size_t)a * b * 4) {} u8* at(int x, int y) { return &p[((size_t)y * w + x) * 4]; } const u8* at(int x, int y) const { return &p[((size_t)y * w + x) * 4]; } };
void saveJpg(const string& file, const Image& im, bool srgb = true, int quality = 90);   // image.cpp
void savePng(const string& file, const Image4& im);
bool loadPng(const string& file, Image4& im);
inline string out(const string& n) { return "out/" + n; }
