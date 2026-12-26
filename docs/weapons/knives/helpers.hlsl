// The helpers of the camos (../camos/helpers.hlsl) for the knives. Two differences:
// - Chance comes out of a small picture (T_Knife_Dust, made by make_knives.py) and not out of a sum. The sum gave the two sides of a field different numbers once its places
//   had grown large, as they do in everything that moves with time: THUNDERSTORM fell apart into squares. A picture gives the same number always, and costs a third.
// - Px: how many centimetres one pixel is. Whatever is finer fades out by itself (fine), so nothing shimmers.
struct Tools
{
	Texture2D Dust; SamplerState DustS; float Px;
	//{ a preview outside Unreal swaps these three for its own
	float h1(float3 p) { int3 k = int3(floor(p + .001)); int2 a = (k.xy * int2(1, 3) + int2(91, 53) * k.z + int2(k.y, k.x) * 5) & 255; return Dust.Load(int3(a, 0)).g; }
	float2 h2(float2 p) { int2 k = int2(floor(p + .001)); return Dust.Load(int3(k & 255, 0)).ba; }
	// 0..1, soft; the same on every machine
	float noise(float3 p)
	{
		float3 i = floor(p), f = p - i; f = f * f * f * (f * (f * 6 - 15) + 10); int3 k = int3(i);
		float2 uv = (float2((k.xy + int2(37, 17) * k.z) & 255) + 1) / 256;
		float4 m = lerp(Dust.GatherRed(DustS, uv), Dust.GatherGreen(DustS, uv), f.z); float2 r = lerp(m.wz, m.xy, f.y); return lerp(r.x, r.y, f.x);
	}
	//}
	float2 turn(float2 p, float a) { float s, c; sincos(a, s, c); return float2(c * p.x - s * p.y, s * p.x + c * p.y); }
	float fw(float v) { return abs(DDX(v)) + abs(DDY(v)); }
	// turned a little: every layer of a soft noise lies on squares, turned against each other nobody sees them
	float3 tilt(float3 p) { return float3(p.x + .31 * p.y, .80 * p.y - .60 * p.z, .60 * p.y + .80 * p.z); }
	float fbm(float3 p) { float3 a = tilt(p), b = tilt(a), c = tilt(b); return noise(p) * .533 + noise(a * 2.03 + 7.1) * .267 + noise(b * 4.1 + 3.7) * .133 + noise(c * 8.3 + 1.3) * .067; }
	float fbm2(float3 p) { return noise(p) * .64 + noise(tilt(p) * 2.03 + 7.1) * .36; }
	// grains, flakes, drops: one round spot in each field, never cut by its edge. x how much of it is here, y a number for the spot. Rad in fields, below .3
	float2 spots(float2 p, float Rad)
	{
		p = turn(p, .7); float2 n = floor(p), h = h2(n + 70), r = p - n - Rad - (1 - 2 * Rad) * h; float id = h1(float3(n, 9)), s = Rad * (.45 + .55 * id); r = turn(r, id * 40); r.x *= 1 + h.x * .8;
		return float2(saturate((s - length(r)) / max(fw(p.x) * .6, s * .15) + .5), id);
	}
	// 1 while so many waves a centimetre can still be seen, 0 when they are finer than a pixel
	float fine(float Waves) { return saturate(1.7 - Px * Waves * 2.6); }
	// grain so fine: .5 where it can not be seen any more
	float grain(float3 p, float Waves) { return lerp(.5, noise(p * Waves), fine(Waves)); }
	// ridges, 0..1: veins, cracks, folds
	float ridge(float3 p) { return 1 - abs(noise(p) * 2 - 1); }
	// the old way to chance, only for GLACIER, whose pattern is to stay as it is
	float o1(float3 p) { p = frac(p * float3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return frac((p.x + p.y) * p.z); }
	float onoise(float3 p)
	{
		float3 i = floor(p), f = frac(p); f = f * f * f * (f * (f * 6 - 15) + 10);
		return lerp(lerp(lerp(o1(i), o1(i + float3(1,0,0)), f.x), lerp(o1(i + float3(0,1,0)), o1(i + float3(1,1,0)), f.x), f.y),
			lerp(lerp(o1(i + float3(0,0,1)), o1(i + float3(1,0,1)), f.x), lerp(o1(i + float3(0,1,1)), o1(i + 1), f.x), f.y), f.z);
	}
	float ofbm(float3 p) { return onoise(p) * .533 + onoise(p * 2.03 + 7.1) * .267 + onoise(p * 4.1 + 3.7) * .133 + onoise(p * 8.3 + 1.3) * .067; }
	// cells: x distance to the nearest edge, y a number for the cell, z distance to its middle
	float3 cells(float2 p, float Loose)
	{
		float2 n = floor(p), f = p - n, near = 0, way = 0; float best = 9, edge = 9;
		for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { float2 c = float2(i, j), r = c + lerp(.5, h2(n + c), Loose) - f; float d = dot(r, r); if (d < best) { best = d; way = r; near = c; } }
		for (int b = -2; b <= 2; b++) for (int a = -2; a <= 2; a++) { float2 c = near + float2(a, b), r = c + lerp(.5, h2(n + c), Loose) - f; if (dot(way - r, way - r) > 1e-5) edge = min(edge, dot(.5 * (way + r), normalize(r - way))); }
		return float3(edge, h1(float3(n + near, 4)), sqrt(best));
	}
	// xy the way to the middle of its cell, z a number for the cell
	float3 seat(float2 p, float Loose)
	{
		float2 n = floor(p), f = p - n, way = 0, near = 0; float best = 9;
		for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { float2 c = float2(i, j), r = c + lerp(.5, h2(n + c), Loose) - f; if (dot(r, r) < best) { best = dot(r, r); way = r; near = c; } }
		return float3(way, h1(float3(n + near, 6)));
	}
	// what a mirror would show in a photographer's studio, 0..1: metal looks like metal, also where there is nothing around to be mirrored
	float room(float3 r)
	{
		float up = r.z, side = atan2(r.x, r.y);
		float v = lerp(.04, .30, smoothstep(-1, -.05, up)) + .62 * exp(-pow((up - .10) * 7, 2)) - .26 * exp(-pow((up + .10) * 9, 2));
		v += .85 * smoothstep(.42, .50, up) * smoothstep(.86, .78, up) * smoothstep(.15, .28, abs(frac(side * .4775) - .5));
		return saturate(v);
	}
	// 0 black, over red and orange to near white
	float3 burn(float v) { v = saturate(v); return float3(smoothstep(0, .42, v), smoothstep(.22, .85, v) * .82, smoothstep(.68, 1.05, v) * .55) * (.25 + v * 1.3); }
	// 1 where v is above t (cut) or below t (under), with a clean edge at any distance. v has to be what changes from pixel to pixel
	float cut(float v, float t) { return saturate((v - t) / max(fw(v), 1e-4) + .5); }
	float under(float v, float t) { return cut(-v, -t); }
	// a line of this half width around 0
	float thread(float d, float w) { float f = max(fw(d), 1e-4); return saturate((w - abs(d)) / f + .5) * saturate(w * 2 / f + .15); }
	// the same without slopes: d counts in centimetres. For things that have edges of their own (cells, scales), where the slope of a number jumps
	float line_(float d, float w) { float f = max(Px * .8, 1e-4); return saturate((w - abs(d)) / f + .5) * saturate(w * 2 / f + .15); }
	float md(float a, float b) { return a - b * floor(a / b); }
	float3 hue(float t) { return saturate(.5 + .5 * cos(6.2832 * (t + float3(0, .33, .67)))); }
};
