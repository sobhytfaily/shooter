struct Tools
{
	float fw(float v) { return abs(DDX(v)) + abs(DDY(v)); }
	float h1(float3 p) { p = frac(p * float3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return frac((p.x + p.y) * p.z); }
	float2 h2(float2 p) { return float2(h1(float3(p, 1.7)), h1(float3(p, 9.2))); }
	// 0..1, soft; the same on every machine
	// Two neighbouring cells share a corner and have to get the very same number for it. Written as h1(i + 1) the compiler makes (i + 1) * k into i * k + k, which is
	// rounded otherwise: once t has carried the noise a few thousand cells away the two no longer meet, and the look falls apart into squares. A floor in between
	// stops that (precise does too, but costs ten per cent of the whole paint). The same in cells and seat
	float noise(float3 p)
	{
		float3 i = floor(p), j = floor(i + 1.5), f = frac(p); f = f * f * f * (f * (f * 6 - 15) + 10);
		return lerp(lerp(lerp(h1(i), h1(float3(j.x,i.y,i.z)), f.x), lerp(h1(float3(i.x,j.y,i.z)), h1(float3(j.x,j.y,i.z)), f.x), f.y),
			lerp(lerp(h1(float3(i.x,i.y,j.z)), h1(float3(j.x,i.y,j.z)), f.x), lerp(h1(float3(i.x,j.y,j.z)), h1(j), f.x), f.y), f.z);
	}
	float fbm(float3 p) { return noise(p) * .533 + noise(p * 2.03 + 7.1) * .267 + noise(p * 4.1 + 3.7) * .133 + noise(p * 8.3 + 1.3) * .067; }
	// cells: x distance to the nearest edge, y a number for the cell, z distance to its middle
	float3 cells(float2 p, float Loose)
	{
		float2 n = floor(p), f = frac(p), near = 0, way = 0; float best = 9, edge = 9;
		for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { float2 c = float2(i, j), r = c + lerp(.5, h2(floor(n + c + .5)), Loose) - f; float d = dot(r, r); if (d < best) { best = d; way = r; near = c; } }
		for (int b = -2; b <= 2; b++) for (int a = -2; a <= 2; a++) { float2 c = near + float2(a, b), r = c + lerp(.5, h2(floor(n + c + .5)), Loose) - f; if (dot(way - r, way - r) > 1e-5) edge = min(edge, dot(.5 * (way + r), normalize(r - way))); }
		return float3(edge, h1(float3(floor(n + near + .5), 4.4)), sqrt(best));
	}
	// xy the way to the middle of its cell, z a number for the cell
	float3 seat(float2 p, float Loose)
	{
		float2 n = floor(p), f = frac(p), way = 0, near = 0; float best = 9;
		for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { float2 c = float2(i, j), r = c + lerp(.5, h2(floor(n + c + .5)), Loose) - f; if (dot(r, r) < best) { best = dot(r, r); way = r; near = c; } }
		return float3(way, h1(float3(floor(n + near + .5), 6.1)));
	}
	// what a mirror would show in a photographer's studio, 0..1: metal looks like metal, also where there is nothing around to be mirrored
	float room(float3 r)
	{
		float up = r.z, side = atan2(r.x, r.y);
		float v = lerp(.04, .30, smoothstep(-1, -.05, up)) + .62 * exp(-pow((up - .10) * 7, 2)) - .26 * exp(-pow((up + .10) * 9, 2));
		v += .85 * smoothstep(.42, .50, up) * smoothstep(.86, .78, up) * smoothstep(.15, .28, abs(frac(side * .4775) - .5));
		return saturate(v);
	}
	// lightning: thin, broken, with branches. x the bolt itself, y the light around it
	float2 bolt(float2 p, float Seed)
	{
		float3 s = float3(p * float2(.085, .11), Seed * 3.7); float v = (noise(s) - .5) + (noise(s * 2.3 + 4) - .5) * .42 + (noise(s * 5.6 + 8) - .5) * .20 + (noise(s * 13 + 2) - .5) * .085;
		float d = abs(v); return float2(exp(-d * 95) + .5 * exp(-d * 260), exp(-d * 13));
	}
	// fire that climbs along x: 0 nothing, 1 the heart of it
	float flame(float2 p, float t)
	{
		float2 a = p * float2(.13, .21); float w = fbm(float3(a * 1.1 + float2(t * .9, 0), t * .35)); a += (w - .5) * float2(1.2, 1.7);
		return saturate((fbm(float3(a + float2(t * 1.5, 0), t * .5)) - .30) * 2.6);
	}
	// 0 black, over red and orange to near white
	float3 burn(float v) { v = saturate(v); return float3(smoothstep(0, .42, v), smoothstep(.22, .85, v) * .82, smoothstep(.68, 1.05, v) * .55) * (.25 + v * 1.3); }
	float2 turn(float2 p, float a) { float s, c; sincos(a, s, c); return float2(c * p.x - s * p.y, s * p.x + c * p.y); }
	// 1 where v is above t (cut) or below t (under), with a clean edge at any distance. v has to be what changes from pixel to pixel:
	// the slope of a plain number is noise on the card, the edge falls apart into dots
	float cut(float v, float t) { return saturate((v - t) / max(fw(v), 1e-4) + .5); }
	float under(float v, float t) { return cut(-v, -t); }
	// a line of this half width around 0
	float thread(float d, float w) { float f = max(fw(d), 1e-4); return saturate((w - abs(d)) / f + .5) * saturate(w * 2 / f + .15); }
	// one wheel of a watch, seen from its middle: Rad to the middle of the teeth, Num teeth, turned by At (one tooth is 6.28), Arms spokes (0: solid).
	// x how far inside it is in cm (below zero: outside), y distance to its middle, z the angle that turns with it
	float3 wheel(float2 p, float Rad, float Num, float At, float Arms)
	{
		float r = length(p) + .001, a = atan2(p.y, p.x), b = a - At / Num, tooth = clamp(cos(a * Num - At) * 1.8, -1, 1);
		float d = Rad + tooth * Rad * 1.9 / Num - r; float s = (frac(b * Arms / 6.28318 + .5) - .5) * 6.28318 / max(Arms, 1); float way = r * abs(sin(s)) - Rad * lerp(.10, .055, saturate(r / Rad));
		float hole = min(min(r - Rad * .30, Rad * .78 - r), way); return float3(Arms > .5 ? min(d, -hole) : d, r, b);
	}
	// the middle of the nearest of every second field of a chessboard with fields of this size
	float2 even(float2 p, float Size_) { float2 a = floor(float2(p.x + p.y, p.x - p.y) / (2 * Size_) + .5); return Size_ * float2(a.x + a.y, a.x - a.y); }
	float md(float a, float b) { return a - b * floor(a / b); }
	float3 hue(float t) { return saturate(.5 + .5 * cos(6.2832 * (t + float3(0, .33, .67)))); }
};
Tools g;
