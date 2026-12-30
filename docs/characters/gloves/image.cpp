#include "base.h"
#include <windows.h>
#include <objidl.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")
using namespace Gdiplus;
static void start() { static ULONG_PTR token = 0; if (!token) { GdiplusStartupInput in; GdiplusStartup(&token, &in, nullptr); } }
static bool encoder(const wchar_t* mime, CLSID& id) { UINT n = 0, s = 0; GetImageEncodersSize(&n, &s); vector<u8> b(s); auto* c = (ImageCodecInfo*)b.data(); GetImageEncoders(n, s, c); for (UINT i = 0; i < n; ++i) if (!wcscmp(c[i].MimeType, mime)) { id = c[i].Clsid; return true; } return false; }
static std::wstring wide(const string& s) { std::wstring w(s.begin(), s.end()); return w; }
void saveJpg(const string& file, const ::Image& im, bool srgb, int quality) {
	start(); Bitmap b(im.w, im.h, PixelFormat24bppRGB); BitmapData d; Rect r(0, 0, im.w, im.h); b.LockBits(&r, ImageLockModeWrite, PixelFormat24bppRGB, &d);
	for (int y = 0; y < im.h; ++y) { u8* o = (u8*)d.Scan0 + y * d.Stride; for (int x = 0; x < im.w; ++x) { V3 c = im.at(x, y); for (int k = 0; k < 3; ++k) { float v = clampf(c[2 - k]); if (srgb) v = v < .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f; o[x * 3 + k] = (u8)(v * 255 + .5f); } } }
	b.UnlockBits(&d); CLSID id; encoder(L"image/jpeg", id); EncoderParameters p; p.Count = 1; p.Parameter[0].Guid = EncoderQuality; p.Parameter[0].Type = EncoderParameterValueTypeLong; p.Parameter[0].NumberOfValues = 1; ULONG q = quality; p.Parameter[0].Value = &q; b.Save(wide(file).c_str(), &id, &p); }
void savePng(const string& file, const Image4& im) {
	start(); Bitmap b(im.w, im.h, PixelFormat32bppARGB); BitmapData d; Rect r(0, 0, im.w, im.h); b.LockBits(&r, ImageLockModeWrite, PixelFormat32bppARGB, &d);
	for (int y = 0; y < im.h; ++y) { u8* o = (u8*)d.Scan0 + y * d.Stride; const u8* i = im.at(0, y); for (int x = 0; x < im.w; ++x) { o[x * 4] = i[x * 4 + 2]; o[x * 4 + 1] = i[x * 4 + 1]; o[x * 4 + 2] = i[x * 4]; o[x * 4 + 3] = i[x * 4 + 3]; } }
	b.UnlockBits(&d); CLSID id; encoder(L"image/png", id); b.Save(wide(file).c_str(), &id); }
bool loadPng(const string& file, Image4& im) {
	start(); Bitmap b(wide(file).c_str()); if (b.GetLastStatus() != Ok) return false; im = Image4(b.GetWidth(), b.GetHeight()); BitmapData d; Rect r(0, 0, im.w, im.h); b.LockBits(&r, ImageLockModeRead, PixelFormat32bppARGB, &d);
	for (int y = 0; y < im.h; ++y) { const u8* o = (u8*)d.Scan0 + y * d.Stride; u8* i = im.at(0, y); for (int x = 0; x < im.w; ++x) { i[x * 4] = o[x * 4 + 2]; i[x * 4 + 1] = o[x * 4 + 1]; i[x * 4 + 2] = o[x * 4]; i[x * 4 + 3] = o[x * 4 + 3]; } } b.UnlockBits(&d); return true; }
