// The glove of docs/characters/hands/hand.js, all by formula: how far each spot is from the edge of each part comes with the mesh, so every edge is sharp at any distance.
struct FGlove
{
	float hash(float3 p) { p = frac(p * .3183099 + .1); p *= 17; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
	float noise(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f); return lerp(lerp(lerp(hash(i), hash(i + float3(1, 0, 0)), f.x), lerp(hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)), f.x), f.y), lerp(lerp(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), f.x), lerp(hash(i + float3(0, 1, 1)), hash(i + float3(1, 1, 1)), f.x), f.y), f.z); }
	float2 cells(float2 p) { float2 i = floor(p), f = frac(p); float a = 9, b = 9; for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { float2 g = float2(x, y), o = float2(hash(float3(i + g, 1.7)), hash(float3(i + g, 7.3))); float d = length(g + o * .8 - f); if (d < a) { b = a; a = d; } else b = min(b, d); } return float2(a, b - a); }
	// Colour in rgb and height in cm; rm: roughness, how much it shines, how soft its edge is
	float4 look(float3 p, float3 n, float4 a, float4 b, float ao, float cav, float px, float4 Cloth, float4 Rib, float4 Leather, float4 Shell, float4 Thread, out float3 rm)
	{
		float3 m = abs(n); float2 q = m.z > max(m.x, m.y) ? p.xy : m.y > m.x ? p.xz : p.yz; float soft = max(px, .004), near = saturate(1.5 - px * 22);
		float s = smoothstep(-soft, soft, a.x), l = smoothstep(-soft, soft, a.y) * (1 - s), r = smoothstep(-soft, soft, a.z) * (1 - s), k = smoothstep(-soft, soft, a.w), v = smoothstep(-soft, soft, b.z - .11) * (1 - s), t = smoothstep(-soft, soft, b.w);
		// Woven cloth: threads over and under, a little uneven, lighter where it is rubbed
		float2 w = q / .062; float2 f = abs(frac(w) - .5), e = floor(w); float over = fmod(abs(e.x + e.y), 2), thread = over > .5 ? 1 - f.x * 1.5 : 1 - f.y * 1.5, big = noise(p * 1.3) * .6 + noise(p * 3.7) * .4, fine = noise(p * 26);
		float3 c = Cloth.rgb * lerp(.80, 1.20, big) * lerp(1, lerp(.72, 1.16, thread), near) * lerp(.92, 1.08, fine); float h = thread * .010 * near; rm = float3(.86, .22, .0);
		c = lerp(c, Rib.rgb * lerp(.82, 1.12, big) * lerp(.85, 1.1, fine), max(r, k)); h = lerp(h, fine * .008, max(r, k));
		// Leather: small creased fields
		float2 g = cells(q / .085 + noise(p * 6) * .7); float grain = smoothstep(.02, .20, g.y); float3 hide = Leather.rgb * lerp(.62, 1.08, grain * near + (1 - near) * .75) * lerp(.85, 1.25, big);
		c = lerp(c, hide, l); h = lerp(h, grain * .012 * near, l); rm = lerp(rm, float3(.50 + .16 * big, .42, 0), l);
		// The strap: hook and loop, with a stitched border
		float felt = noise(p * 38); c = lerp(c, Rib.rgb * lerp(.60, 1.0, felt), t); h = lerp(h, felt * .012 * near, t);
		// The hard shell: moulded, finely pitted, scuffed on its tops
		float pit = noise(p * 46), scuff = smoothstep(.60, .85, noise(p * float3(3, 14, 3) + 4) * .6 + big * .5) * smoothstep(.50, .75, cav);
		c = lerp(c, Shell.rgb * lerp(.85, 1.15, pit) + scuff * .035, s); h = lerp(h, pit * .0035 * near, s); rm = lerp(rm, float3(.36 + .10 * pit + .22 * scuff, .50, 0), s);
		c = lerp(c, .012, v); rm = lerp(rm, float3(.8, .2, 0), v);
		// The seams: two rows of stitches beside the groove
		float row = abs(abs(b.x) - .115), way = frac(b.y * 2.9), stitch = smoothstep(.034 + soft, .034 - soft * .5, row) * smoothstep(0, .10, way) * smoothstep(.74, .64, way) * (1 - s) * (1 - v); float round_ = sqrt(saturate(1 - row * row / .0012));
		c = lerp(c, Thread.rgb * lerp(.75, 1.1, round_), stitch); h += stitch * round_ * .022; rm = lerp(rm, float3(.62, .35, 0), stitch); c *= lerp(1, .55, smoothstep(.05, 0, abs(b.x)) * (1 - s));
		// Dirt in the hollows, wear on the edges
		c *= lerp(.50, 1.0, saturate(ao * 1.15)) * lerp(.62, 1.10, smoothstep(.2, .7, cav)); return float4(c, h);
	}
} G;
float3 dx = ddx(At), dy = ddy(At); float px = max(length(dx), length(dy)); float3 rm, r1, r2; float ao = Tint.r, cav = Tint.g;
float4 c0 = G.look(At, Way, A, B, ao, cav, px, Cloth, Rib, Leather, Shell, Thread, rm), c1 = G.look(At + dx * .7, Way, A + ddx(A) * .7, B + ddx(B) * .7, ao, cav, px, Cloth, Rib, Leather, Shell, Thread, r1), c2 = G.look(At + dy * .7, Way, A + ddy(A) * .7, B + ddy(B) * .7, ao, cav, px, Cloth, Rib, Leather, Shell, Thread, r2);
float3 N = normalize(Face), sx = ddx(Spot), sy = ddy(Spot), k1 = cross(sy, N), k2 = cross(N, sx); float det = dot(sx, k1), size = length(sx) / max(length(dx), 1e-6);
Bump = normalize(abs(det) * N - sign(det) * ((c1.w - c0.w) * size / .7 * k1 + (c2.w - c0.w) * size / .7 * k2) + N * 1e-9);
Rough = saturate((rm.x + r1.x + r2.x) / 3); Shine = rm.y; Hollow = saturate(ao * 1.1);
return (c0.rgb + c1.rgb + c2.rgb) / 3;
