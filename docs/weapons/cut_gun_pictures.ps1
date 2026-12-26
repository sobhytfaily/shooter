# Cuts out the guns the game has photographed (playtest line "gunpictures" on the weapons page, twice or more: the first time not every paint is ready)
# and makes them small, each point the mean of all it covers, so the edges are clean. Then make_gun_pictures.py brings them into the game.
param([string]$From = "$PSScriptRoot\..\..\Saved\GunPictures\side", [string]$To, [double]$Lift = 0.5, [int]$Wide = 660, [int]$High = 260)
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Cut {
    static byte[] Read(string f, out int w, out int h) {
        using (var b = new Bitmap(f)) { w = b.Width; h = b.Height; var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb); var o = new byte[w * h * 4]; Marshal.Copy(d.Scan0, o, 0, o.Length); b.UnlockBits(d); return o; } }
    public static string One(string colour, string mask, string to, double lift, int wide, int high) {
        int w, h; var c = Read(colour, out w, out h); var m = Read(mask, out w, out h); int x0 = w, y0 = h, x1 = 0, y1 = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (m[(y * w + x) * 4 + 1] > 24) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        if (x1 <= x0) return "empty";
        double s = Math.Max((x1 - x0 + 1.0) / wide, (y1 - y0 + 1.0) / high); int W = (int)Math.Ceiling((x1 - x0 + 1) / s), H = (int)Math.Ceiling((y1 - y0 + 1) / s);
        var o = new byte[W * H * 4];
        for (int Y = 0; Y < H; Y++) for (int X = 0; X < W; X++) {
            double a = 0, n = 0, r = 0, g = 0, b = 0;
            for (int y = (int)(y0 + Y * s); y < Math.Min(h, (int)(y0 + (Y + 1) * s) + 1); y++) for (int x = (int)(x0 + X * s); x < Math.Min(w, (int)(x0 + (X + 1) * s) + 1); x++) {
                int i = (y * w + x) * 4; double k = Math.Min(1.0, m[i + 1] / 200.0); n++; a += k; b += k * Math.Pow(c[i] / 255.0, 2.2); g += k * Math.Pow(c[i + 1] / 255.0, 2.2); r += k * Math.Pow(c[i + 2] / 255.0, 2.2); }
            int j = (Y * W + X) * 4; if (a <= 0) continue; double q = 1 / (2.2 * lift);
            b = Math.Pow(b / a, q); g = Math.Pow(g / a, q); r = Math.Pow(r / a, q); double y_ = .2 * r + .72 * g + .08 * b;   // calmer colours, and no part so dark that it is lost
            o[j] = Out(.05 + .95 * (y_ + .62 * (b - y_))); o[j + 1] = Out(.05 + .95 * (y_ + .62 * (g - y_))); o[j + 2] = Out(.05 + .95 * (y_ + .62 * (r - y_))); o[j + 3] = Out(a / n); }
        using (var t = new Bitmap(W, H, PixelFormat.Format32bppArgb)) { var d = t.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb); Marshal.Copy(o, 0, d.Scan0, o.Length); t.UnlockBits(d); t.Save(to, ImageFormat.Png); }
        return W + "x" + H; }
    static byte Out(double v) { return (byte)Math.Max(0, Math.Min(255, Math.Round(v * 255))); }
}
'@
New-Item -ItemType Directory -Force $To | Out-Null
Get-ChildItem "$From\*_mask.png" | ForEach-Object { $k = $_.Name -replace '_mask.png', ''; "$k " + [Cut]::One("$From\$k.png", $_.FullName, "$To\T_Gun_$k.png", $Lift, $Wide, $High) }
