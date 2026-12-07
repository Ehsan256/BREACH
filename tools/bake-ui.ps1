param([string]$Out = "", [string]$FontFace = "Bahnschrift")
# Bakes the UI signed distance field atlases (see src/ui/ui_atlas.h):
#   <Out>\font.png/.txt    Latin-1 glyphs of the system Bahnschrift (not redistributed in the repo, baked on this PC)
#   <Out>\icons.png/.txt   every SVG in assets\ui\icons
# build.ps1 runs this into its output folder when the inputs change. The game falls back to GDI text and plain
# markers when an atlas is missing. Only offscreen GDI / GDI+ is used: no window is ever created.
# SVG subset: viewBox 0 0 64 64; path (M L H V C Q Z, absolute or relative), rect, circle, polygon;
# fill="#000" cuts out of what was painted before it.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (!$Out) { $Out = Join-Path $root 'assets\ui' }
$Out = [IO.Path]::GetFullPath($Out)
New-Item -ItemType Directory -Force -Path $Out | Out-Null

if (-not ('UiBake' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing, System.Xml -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;

public static class UiBake {
    const int SS = 8;          // supersampling of the source shapes
    const int SPREAD = 6;      // distance range in atlas pixels (UI_SDF_SPREAD)
    const int FONT_EM = 48;    // UI_SDF_FONT_EM
    const int ICON_EM = 64;

    [StructLayout(LayoutKind.Sequential)] struct POINT { public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct GLYPHMETRICS { public int w, h; public POINT origin; public short incX, incY; }
    [StructLayout(LayoutKind.Sequential)] struct FIXED { public ushort fract; public short value; }
    [StructLayout(LayoutKind.Sequential)] struct MAT2 { public FIXED m11, m12, m21, m22; }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct TEXTMETRIC {
        public int height, ascent, descent, internalLeading, externalLeading, aveWidth, maxWidth, weight, overhang, aspectX, aspectY;
        public char first, last, def, brk; public byte italic, underlined, struckOut, pitch, charset;
    }
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr obj);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr obj);
    [DllImport("gdi32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateFontW(int h, int w, int esc, int orient, int weight,
        uint italic, uint underline, uint strike, uint charset, uint outPrecision, uint clip, uint quality, uint pitch, string face);
    [DllImport("gdi32.dll", CharSet = CharSet.Unicode)] static extern bool GetTextMetricsW(IntPtr dc, out TEXTMETRIC tm);
    [DllImport("gdi32.dll")] static extern uint GetGlyphOutlineW(IntPtr dc, uint ch, uint format, out GLYPHMETRICS gm, uint size, byte[] buffer, ref MAT2 mat);

    class Cell { public string name; public int w, h; public byte[] data; public float ox, oy; public int x, y; }

    // 1D squared distance transform (Felzenszwalb & Huttenlocher)
    static void Edt1(float[] f, int n, float[] d, int[] v, float[] z) {
        int k = 0; v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
        for (int q = 1; q < n; q++) {
            float s = ((f[q] + (float)q * q) - (f[v[k]] + (float)v[k] * v[k])) / (2 * q - 2 * v[k]);
            while (s <= z[k]) { k--; s = ((f[q] + (float)q * q) - (f[v[k]] + (float)v[k] * v[k])) / (2 * q - 2 * v[k]); }
            k++; v[k] = q; z[k] = s; z[k + 1] = 1e20f;
        }
        k = 0;
        for (int q = 0; q < n; q++) { while (z[k + 1] < q) k++; d[q] = (q - v[k]) * (float)(q - v[k]) + f[v[k]]; }
    }
    static float[] Edt(bool[] mask, int w, int h, bool to) {
        var g = new float[w * h];
        for (int i = 0; i < g.Length; i++) g[i] = mask[i] == to ? 0f : 1e10f;
        int n = Math.Max(w, h);
        var f = new float[n]; var d = new float[n]; var v = new int[n]; var z = new float[n + 1];
        for (int x = 0; x < w; x++) {
            for (int y = 0; y < h; y++) f[y] = g[y * w + x];
            Edt1(f, h, d, v, z);
            for (int y = 0; y < h; y++) g[y * w + x] = d[y];
        }
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) f[x] = g[y * w + x];
            Edt1(f, w, d, v, z);
            for (int x = 0; x < w; x++) g[y * w + x] = d[x];
        }
        return g;
    }
    // hi-res mask (dimensions multiple of SS, padding included) -> distance field bytes
    static byte[] Field(bool[] mask, int w, int h) {
        float[] toIn = Edt(mask, w, h, true), toOut = Edt(mask, w, h, false);
        int ow = w / SS, oh = h / SS;
        var r = new byte[ow * oh];
        for (int y = 0; y < oh; y++) for (int x = 0; x < ow; x++) {
            float sum = 0;
            for (int sy = SS / 2 - 1; sy <= SS / 2; sy++) for (int sx = SS / 2 - 1; sx <= SS / 2; sx++) {
                int i = (y * SS + sy) * w + x * SS + sx;
                sum += mask[i] ? (float)Math.Sqrt(toOut[i]) - 0.5f : 0.5f - (float)Math.Sqrt(toIn[i]);
            }
            float value = 0.5f + sum / 4f / SS / (2f * SPREAD);
            r[y * ow + x] = (byte)Math.Round(255f * Math.Max(0f, Math.Min(1f, value)));
        }
        return r;
    }

    static void Write(List<Cell> cells, int width, int em, string basePath) {
        int penX = 1, penY = 1, row = 0;
        foreach (var c in cells) {
            if (penX + c.w + 1 > width) { penX = 1; penY += row + 2; row = 0; }
            c.x = penX; c.y = penY; penX += c.w + 2; row = Math.Max(row, c.h);
        }
        int height = 64; while (height < penY + row + 1) height *= 2;
        var text = new StringBuilder();
        text.AppendFormat("sdf {0} {1} {2}\n", width, height, em);
        using (var bmp = new Bitmap(width, height, PixelFormat.Format32bppArgb)) {
            var data = bmp.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            var pixels = new byte[width * height * 4];
            for (int i = 3; i < pixels.Length; i += 4) pixels[i] = 255;
            foreach (var c in cells) {
                for (int y = 0; y < c.h; y++) for (int x = 0; x < c.w; x++) {
                    int i = ((c.y + y) * width + c.x + x) * 4;
                    pixels[i] = pixels[i + 1] = pixels[i + 2] = c.data[y * c.w + x];
                }
                text.AppendFormat(CultureInfo.InvariantCulture, "{0} {1} {2} {3} {4} {5} {6}\n", c.name, c.x, c.y, c.w, c.h, c.ox, c.oy);
            }
            Marshal.Copy(pixels, 0, data.Scan0, pixels.Length);
            bmp.UnlockBits(data);
            bmp.Save(basePath + ".png", ImageFormat.Png);
        }
        File.WriteAllText(basePath + ".txt", text.ToString());
    }

    public static void Font(string face, string basePath) {
        IntPtr dc = CreateCompatibleDC(IntPtr.Zero);
        IntPtr font = CreateFontW(-FONT_EM * SS, 0, 0, 0, 600, 0, 0, 0, 1, 4, 0, 4, 0, face);
        IntPtr old = SelectObject(dc, font);
        TEXTMETRIC tm; GetTextMetricsW(dc, out tm);
        var mat = new MAT2(); mat.m11.value = 1; mat.m22.value = 1;
        var cells = new List<Cell>();
        const int pad = SPREAD * SS;
        for (int code = 33; code < 256; code++) {
            if (code >= 127 && code <= 160) continue;     // controls and the no-break space have no ink
            GLYPHMETRICS gm;
            uint size = GetGlyphOutlineW(dc, (uint)code, 1 /*GGO_BITMAP*/, out gm, 0, null, ref mat);
            if (size == 0 || size == 0xFFFFFFFF) continue;
            var buffer = new byte[size];
            GetGlyphOutlineW(dc, (uint)code, 1, out gm, size, buffer, ref mat);
            int stride = ((gm.w + 31) / 32) * 4;
            int w = (gm.w + 2 * pad + SS - 1) / SS * SS, h = (gm.h + 2 * pad + SS - 1) / SS * SS;
            var mask = new bool[w * h];
            for (int y = 0; y < gm.h; y++) for (int x = 0; x < gm.w; x++)
                mask[(y + pad) * w + x + pad] = (buffer[y * stride + x / 8] & (0x80 >> (x % 8))) != 0;
            var c = new Cell();
            c.name = code.ToString(); c.w = w / SS; c.h = h / SS; c.data = Field(mask, w, h);
            c.ox = (gm.origin.x - pad) / (float)SS;
            c.oy = (tm.ascent - gm.origin.y - pad) / (float)SS;
            cells.Add(c);
        }
        SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
        if (cells.Count < 90) throw new InvalidOperationException("Font " + face + " produced too few glyphs");
        Write(cells, 1024, FONT_EM, basePath);
    }

    static float F(string s) { return float.Parse(s, CultureInfo.InvariantCulture); }
    static float Attr(XmlElement e, string name) { return e.HasAttribute(name) ? F(e.GetAttribute(name)) : 0f; }

    static GraphicsPath ParsePath(string d) {
        var path = new GraphicsPath(FillMode.Alternate);
        var t = new List<string>();
        foreach (Match m in Regex.Matches(d, @"[A-Za-z]|-?(\d+\.?\d*|\.\d+)")) t.Add(m.Value);
        int i = 0; char cmd = 'M'; PointF at = new PointF(), start = new PointF();
        while (i < t.Count) {
            if (char.IsLetter(t[i][0])) cmd = t[i++][0];
            bool rel = char.IsLower(cmd);
            Func<PointF> point = () => { var p = new PointF(F(t[i]), F(t[i + 1])); i += 2; if (rel) p = new PointF(p.X + at.X, p.Y + at.Y); return p; };
            switch (char.ToUpperInvariant(cmd)) {
                case 'M': at = point(); start = at; path.StartFigure(); cmd = rel ? 'l' : 'L'; break;
                case 'L': { var p = point(); path.AddLine(at, p); at = p; break; }
                case 'H': { var p = new PointF(F(t[i++]) + (rel ? at.X : 0), at.Y); path.AddLine(at, p); at = p; break; }
                case 'V': { var p = new PointF(at.X, F(t[i++]) + (rel ? at.Y : 0)); path.AddLine(at, p); at = p; break; }
                case 'C': { var a = point(); var b = point(); var p = point(); path.AddBezier(at, a, b, p); at = p; break; }
                case 'Q': {
                    var q = point(); var p = point();
                    path.AddBezier(at, new PointF(at.X + (q.X - at.X) * 2f / 3f, at.Y + (q.Y - at.Y) * 2f / 3f),
                                   new PointF(p.X + (q.X - p.X) * 2f / 3f, p.Y + (q.Y - p.Y) * 2f / 3f), p);
                    at = p; break;
                }
                case 'Z': path.CloseFigure(); at = start; break;
                default: throw new InvalidDataException("Unsupported path command " + cmd);
            }
        }
        return path;
    }

    static bool[] Rasterize(string file, int w, int h) {
        var doc = new XmlDocument(); doc.Load(file);
        if (doc.DocumentElement.GetAttribute("viewBox") != "0 0 64 64") throw new InvalidDataException(file + ": viewBox must be 0 0 64 64");
        var mask = new bool[w * h];
        using (var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb)) {
            using (var g = Graphics.FromImage(bmp)) {
                g.Clear(Color.Black);
                g.PixelOffsetMode = PixelOffsetMode.Half;
                g.TranslateTransform(SPREAD * SS, SPREAD * SS);
                g.ScaleTransform(SS * ICON_EM / 64f, SS * ICON_EM / 64f);
                foreach (XmlNode node in doc.DocumentElement.ChildNodes) {
                    var e = node as XmlElement; if (e == null) continue;
                    var brush = e.GetAttribute("fill") == "#000" ? Brushes.Black : Brushes.White;
                    if (e.Name == "path") using (var p = ParsePath(e.GetAttribute("d"))) g.FillPath(brush, p);
                    else if (e.Name == "rect") g.FillRectangle(brush, Attr(e, "x"), Attr(e, "y"), Attr(e, "width"), Attr(e, "height"));
                    else if (e.Name == "circle") { float r = Attr(e, "r"); g.FillEllipse(brush, Attr(e, "cx") - r, Attr(e, "cy") - r, 2 * r, 2 * r); }
                    else if (e.Name == "polygon") {
                        var n = e.GetAttribute("points").Split(new[] { ' ', ',' }, StringSplitOptions.RemoveEmptyEntries);
                        var pts = new PointF[n.Length / 2];
                        for (int k = 0; k < pts.Length; k++) pts[k] = new PointF(F(n[2 * k]), F(n[2 * k + 1]));
                        g.FillPolygon(brush, pts, FillMode.Alternate);
                    } else throw new InvalidDataException(file + ": unsupported element " + e.Name);
                }
            }
            var data = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var pixels = new byte[w * h * 4];
            Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
            bmp.UnlockBits(data);
            for (int i = 0; i < mask.Length; i++) mask[i] = pixels[i * 4] > 127;
        }
        return mask;
    }

    public static void Icons(string[] files, string basePath) {
        var cells = new List<Cell>();
        const int side = (ICON_EM + 2 * SPREAD) * SS;
        foreach (var file in files) {
            var c = new Cell();
            c.name = Path.GetFileNameWithoutExtension(file);
            c.w = c.h = side / SS; c.ox = c.oy = -SPREAD;
            c.data = Field(Rasterize(file, side, side), side, side);
            cells.Add(c);
        }
        Write(cells, 1024, ICON_EM, basePath);
    }
}
'@
}

$icons = @(Get-ChildItem (Join-Path $root 'assets\ui\icons') -Filter *.svg | Sort-Object Name | ForEach-Object { $_.FullName })
[UiBake]::Icons([string[]]$icons, (Join-Path $Out 'icons'))
[UiBake]::Font($FontFace, (Join-Path $Out 'font'))
Write-Host "UI atlases baked: $($icons.Count) icons + $FontFace -> $Out"
