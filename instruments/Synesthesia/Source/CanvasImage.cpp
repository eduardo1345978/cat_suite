#include "CanvasImage.h"
#include <cmath>
#include <algorithm>

/*  The shaders of the background generator, line by line in C++.
    A shader is a tiny program the graphics card runs for EVERY pixel: it gets the position and returns a colour.
    Here the CPU does the same, just for fewer pixels (the screen of the plug-in and one line for the sound). */

namespace canvas
{
namespace
{
constexpr float PI = 3.14159265f;

struct V2 { float x, y; };
inline V2 operator+ (V2 a, V2 b) { return { a.x + b.x, a.y + b.y }; }
inline V2 operator- (V2 a, V2 b) { return { a.x - b.x, a.y - b.y }; }
inline V2 operator* (V2 a, float s) { return { a.x * s, a.y * s }; }
inline V2 operator* (V2 a, V2 b) { return { a.x * b.x, a.y * b.y }; }
inline V2 operator+ (V2 a, float s) { return { a.x + s, a.y + s }; }
inline V2 operator- (V2 a, float s) { return { a.x - s, a.y - s }; }
inline float dot (V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float length (V2 a) { return std::sqrt (dot (a, a)); }
// GLSL rot(a)*p with rot = mat2(c,-s,s,c) (columns), so: (c*x + s*y, -s*x + c*y)
inline V2 rot (float a, V2 p) { const float c = std::cos (a), s = std::sin (a); return { c * p.x + s * p.y, -s * p.x + c * p.y }; }

inline float sat (float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float mixf (float a, float b, float t) { return a + (b - a) * t; }
inline float smooth (float e0, float e1, float x) { const float t = sat ((x - e0) / (e1 - e0)); return t * t * (3 - 2 * t); }
inline Rgb mix (Rgb a, Rgb b, float t) { return { mixf (a.r, b.r, t), mixf (a.g, b.g, t), mixf (a.b, b.b, t) }; }
inline Rgb operator* (Rgb a, float s) { return { a.r * s, a.g * s, a.b * s }; }
inline Rgb operator+ (Rgb a, Rgb b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
inline Rgb operator* (Rgb a, Rgb b) { return { a.r * b.r, a.g * b.g, a.b * b.b }; }

struct Ctx
{
    const Look& L;
    uint32_t seed;
    float T, warp, detail, light;
    const std::array<Rgb, 5>& C;

    // Randomness: the same whole numbers always give the same "random" number 0..1
    float hash (int x, int y, int z) const
    {
        uint32_t qx = (uint32_t) x * 1597334673u, qy = (uint32_t) y * 3812015801u, qz = (uint32_t) z * 2798796415u;
        uint32_t n = qx ^ qy ^ qz ^ (seed * 2654435769u);
        n ^= n >> 15; n *= 2246822519u; n ^= n >> 13; n *= 3266489917u; n ^= n >> 16;
        return (float) n / 4294967295.0f;
    }
    float h2 (V2 i) const { return hash ((int) std::floor (i.x), (int) std::floor (i.y), 7); }
    float R (int i) const { return hash (i, 91, 17); }   // the i-th random number of this shape

    // Noise: random slopes on a grid, smooth in between (-1..1)
    float noise (V2 p) const
    {
        const float ix = std::floor (p.x), iy = std::floor (p.y), fx = p.x - ix, fy = p.y - iy;
        const float ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10), uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
        float s[4];
        for (int k = 0; k < 4; ++k)
        {
            const float ox = (float) (k & 1), oy = (float) (k >> 1);
            const float a = h2 ({ ix + ox, iy + oy }) * 2 * PI;
            s[k] = std::cos (a) * (fx - ox) + std::sin (a) * (fy - oy);
        }
        return mixf (mixf (s[0], s[1], ux), mixf (s[2], s[3], ux), uy) * 1.5f;
    }
    float fbm (V2 p) const
    {
        float a = 0.5f, s = 0;
        for (int i = 0; i < 5; ++i) { s += a * noise (p); p = rot (0.6f, p) * 2.03f + 17.0f; a *= 0.5f; }
        return s;
    }
    // smooth ride through all 5 colours
    Rgb pal (float t) const
    {
        t = sat (t) * 4; Rgb c = C[0];
        for (int i = 0; i < 4; ++i) c = mix (c, C[(size_t) i + 1], smooth (0, 1, t - (float) i));
        return c;
    }
    // the "studio" a shiny surface reflects
    Rgb studio (float nx, float ny, float ph) const
    {
        const float a = nx * 2.6f + ny * 1.7f + ph;
        Rgb c = mix (C[0], C[1], smooth (-0.9f, 0.35f, std::sin (a)));
        c = mix (c, C[2], smooth (0.15f, 0.95f, std::sin (a * 1.7f + 1.1f)));
        c = mix (c, C[3], smooth (0.55f, 0.95f, std::sin (a * 2.3f - 0.6f + ny)) * 0.95f);
        c = mix (c, C[4], smooth (0.78f, 0.97f, std::sin (a * 1.35f + 2.4f)) * std::min (light, 1.3f));
        return mix (c, C[0], smooth (0.6f, 1, std::sin (a * 2.9f + 4)) * 0.75f);
    }

    //==========================================================================
    // 1. Liquid chrome: long folds, bent by noise, coloured by the slope
    float chromeH (V2 p) const
    {
        p = rot (-0.95f, p); p.y *= 0.36f; p = p + (float) (seed % 97) * 3.1f;
        const V2 w { noise (p * 1.4f + T * 0.06f), noise (p * 1.4f + 40.0f - T * 0.05f) };
        p = p + w * (warp * 1.1f);
        p.x += noise (p * 2.3f + 9.0f) * warp * 0.35f;
        return 0.5f * std::sin (p.x * 5.2f + noise (p * 1.2f + 3.0f) * 2) + 0.13f * std::sin (p.x * 11 + p.y * 3);
    }
    Rgb chrome (V2 p) const
    {
        const float e = 0.003f, h = chromeH (p);
        const float gx = (chromeH (p + V2 { e, 0 }) - h) / e, gy = (chromeH (p + V2 { 0, e }) - h) / e;
        float nx = -gx * 0.42f, ny = -gy * 0.42f, nz = 1; const float nl = std::sqrt (nx * nx + ny * ny + nz * nz); nx /= nl; ny /= nl; nz /= nl;
        Rgb c = studio (nx, ny, h * 1.6f + R (1) * 6);
        c = mix (c, C[0], smooth (0.72f, 1, 1 - nz) * 0.45f);
        const float l = std::sin (dot (p, { 0.55f, 0.83f }) * 60.0f);   // fine grooves (fewer than the 420 of the shader, so no moire)
        return c * (1 + l * 0.16f * detail * smooth (-0.4f, 0.5f, h));
    }

    // 2. Chrome ring: tubes laid in a circle, each reflecting a piece of the studio
    Rgb ring (V2 p) const
    {
        p = p - V2 { R (1) * 0.5f - 0.35f, -0.42f + R (2) * 0.3f }; p = rot (R (3) * 1.2f - 0.9f, p); p.y *= 1.32f;
        const float a = std::atan2 (p.y, p.x);
        float r = length (p) + warp * (0.10f * std::sin (a * 2 + R (4) * 6 + T * 0.2f) + 0.05f * std::sin (a * 3 + R (5) * 6 - T * 0.15f));
        const float N = 2 + std::floor (detail * 5), r0 = 0.44f, w = 0.62f / N * 1.4f;
        Rgb c = mix (C[1], mix (C[0], C[1], 0.45f), sat (r * 0.9f));
        for (float i = N - 1; i >= 0; --i)
        {
            const int k = (int) i * 7 + 10;
            const float rw = w * (0.55f + 0.45f * std::sin (a + R (k) * 6 + i)) + 0.03f, rc = r0 + i * w * 0.95f + 0.05f * std::sin (a + R (k + 1) * 6);
            const float k0 = (r - rc) / rw, aa = 0.012f / rw;
            const float m = smooth (1 + aa, 1 - aa, std::abs (k0));
            c = c * (1 - 0.35f * std::exp (-std::max (std::abs (k0) - 1, 0.0f) * rw * 22) * (1 - m));
            const float z = std::sqrt (std::max (1 - k0 * k0, 0.0f));
            const float lens = 0.5f + 0.5f * std::sin (a + R (k + 2) * 6 + 0.6f);
            Rgb q = studio (k0 * 1.1f, k0 * 0.9f + lens * 0.9f, R (k + 3) * 6 + 1.5f * std::sin (a + R (k + 4) * 6));
            (void) z;
            q = mix (mix (C[1], C[0], 0.25f), q, smooth (0.05f, 0.6f, lens + 0.3f * (1 - std::abs (k0))));
            q = mix (q, C[4], smooth (0.10f, 0.0f, std::abs (k0 + 0.72f - 0.1f * lens)) * lens * sat (light));
            q = mix (q, C[0], smooth (0.86f, 1, std::abs (k0)) * 0.8f);
            c = mix (c, q, m);
        }
        return c;
    }

    // 3. Glowing curve: one smooth line with blurred light under it
    float curveF (float x) const
    {
        return 0.16f + 0.27f * warp * 2 * std::sin (x * (1.7f + R (1)) + R (2) * 1.6f - 0.6f) - 0.18f * x * x * (0.4f + R (3))
             + 0.05f * std::sin (x * 4 + R (4) * 6 + T * 0.3f) * warp * 2;
    }
    Rgb glow (V2 p) const
    {
        const float e = 0.01f, f = curveF (p.x), s = (curveF (p.x + e) - curveF (p.x - e)) / (2 * e), d = (f - p.y) / std::sqrt (1 + s * s);
        const float x0 = R (5) * 0.8f - 0.55f + 0.1f * std::sin (T * 0.3f);
        const V2 c0 { x0, curveF (x0) - 0.12f };
        const float ns = noise (p * 2.2f + T * 0.08f) * 0.22f;
        const V2 q = rot (-0.25f, p - c0), qs = q * V2 { 1.9f, 5.4f };
        const float core = std::exp (-dot (qs, qs) * (1 + ns * 2));
        const V2 q2 = p - c0 - V2 { 0.25f, -0.07f }, m2 = q2 * V2 { 1.15f, 3 }, w2 = q2 * V2 { 0.6f, 1.7f };
        float mid = std::exp (-dot (m2, m2) + ns);
        const float wide = std::exp (-dot (w2, w2) + ns);
        const float x1 = x0 - 0.85f; const V2 q3 = p - V2 { x1, curveF (x1) - 0.1f };
        mid += 0.6f * std::exp (-dot (q3, q3) * 14) * detail * 2;
        Rgb c = mix (C[0], C[1], sat (wide * light)); c = mix (c, C[2], sat (mid * 0.95f * light));
        c = mix (c, C[3], smooth (0.12f, 0.95f, core * light)); c = mix (c, C[4], smooth (0.75f, 1.5f, core * light) * 0.5f);
        const float in = smooth (-0.004f, 0.004f, d);
        const float halo = std::exp (-std::max (-d, 0.0f) * 9) * std::exp (-std::pow ((p.x - x0 - 0.05f) * 1.5f, 2.0f));
        Rgb o = mix (C[0], C[2], halo * 0.62f * light); o = mix (o, C[3], std::pow (halo, 5.0f) * 0.35f);
        c = mix (o, c, in);
        const float line = smooth (0.007f, 0.001f, std::abs (d));
        return mix (c, mix (C[2], C[4], std::exp (-std::pow ((p.x - x0 + 0.25f) * 1.3f, 2.0f))),
                    line * (0.25f + 0.7f * std::exp (-std::pow ((p.x - x0 + 0.2f), 2.0f))));
    }

    // 4. Marble arch: contour lines of a noise landscape, cut into an arch
    float marbleF (V2 p, float& k, float& m) const
    {
        const V2 q = p - V2 { R (1) * 0.2f - 0.1f, -0.55f }, o { R (2) * 50, R (3) * 50 };
        const float a = std::atan2 (q.y, q.x), r = length (q);
        const V2 w = V2 { noise (p * 2.1f + o + T * 0.05f), noise (p * 2.1f + o + 30.0f) } * warp;
        const float rr = r + warp * (0.16f * noise ({ a * 1.6f + o.x, 1 + o.y }) + 0.05f * noise ({ a * 5 + o.x, 3 + o.y }));
        k = (rr - 0.72f) / 0.23f; m = 1 - std::abs (k);
        const float h = noise (p * 2.6f + w * 1.1f + o) * 1.5f + 0.35f * noise (p * 6.0f + w * 2.0f + o) + k * k * 0.9f + 0.25f * k;
        return h * (2 + detail * 7);
    }
    Rgb marble (V2 p, float px) const
    {
        const V2 o { R (2) * 50, R (3) * 50 };
        float k, m, k2, m2;
        const float F = marbleF (p, k, m), F2 = marbleF (p + V2 { px, 0 }, k2, m2), F3 = marbleF (p + V2 { 0, px }, k2, m2);
        const float fw = std::max (std::abs (F2 - F) + std::abs (F3 - F), 0.001f);   // what fwidth() did in the shader
        const float th = 0.5f + 0.42f * noise (p * 2.2f + o + 70.0f);
        const float s = std::abs (F - std::floor (F) - 0.5f) * 2;
        const float ln = smooth (th - fw * 2, th + fw * 2, s);
        const float blue = smooth (0.1f, 0.4f, noise (p * 2.4f + o + 11.0f) + k * 0.45f);
        const Rgb dark = mix (C[0], C[3], blue), lt = mix (C[2], C[1], sat (0.35f + 0.6f * noise (p * 3.0f + o + 5.0f)));
        Rgb c = mix (dark, lt, ln); c = mix (c, C[4], ln * smooth (0.75f, 1, s) * 0.5f * light);
        c = c * (0.86f + 0.14f * smooth (0, 0.35f, m));
        Rgb bg = mix (C[1], C[2], 0.10f + 0.16f * p.y + 0.1f * noise (p));
        bg = mix (bg, mix (C[1], C[0], 0.3f), 0.35f * std::exp (-std::max (-m, 0.0f) * 9));
        return mix (bg, c, smooth (-0.02f, 0.02f, m));
    }

    // 5. Layered dunes: curves from back to front, each one covers the one behind
    Rgb dunes (V2 p) const
    {
        Rgb c = mix (C[1], C[2], sat (0.3f + p.y * 0.4f + p.x * 0.25f));
        const float N = 3 + std::floor (detail * 9);
        for (float i = 0; i < N; ++i)
        {
            const int k = (int) i * 9;
            const float y = 0.52f - (i + R (k)) * 1.02f / N;
            const float s = (R (k + 1) - 0.5f) * 0.75f * warp * 2, f = 0.7f + R (k + 2) * 1.5f, ph = R (k + 3) * 6 + T * 0.12f * (R (k + 4) - 0.5f) * 2;
            const float cv = y + s * p.x * 0.55f + 0.17f * warp * 2 * (std::sin (p.x * f + ph) - 0.3f) + 0.02f * std::sin (p.x * 3 + ph);
            const float sl = s * 0.55f + 0.17f * warp * 2 * f * std::cos (p.x * f + ph);
            const float d = (cv - p.y) / std::sqrt (1 + sl * sl);
            if (d < 0) c = mix (c, C[0], 0.62f * std::exp (d * 15) * light);
            const float u = sat (d * N * 0.55f);
            const Rgb a = mix (C[1], C[3], (R (k + 5) > 0.62f ? 1.0f : 0.0f) * 0.8f), b = mix (C[2], C[4], R (k + 6));
            Rgb l = mix (mix (a, b, 0.25f), b, smooth (0, 0.35f, u)); l = mix (l, a, smooth (0.3f, 1, u));
            l = mix (l, C[3], 0.35f * sat (noise ({ p.x * 1.4f + i * 5, i }) + 0.2f));
            l = mix (l, C[0], 0.42f * smooth (0.022f, 0.0f, d) * light);
            l = mix (l, C[4], 0.35f * std::exp (-std::pow ((d - 0.05f) / 0.03f, 2.0f)) * light);
            c = mix (c, l, smooth (-0.004f, 0.004f, d));
        }
        return c;
    }

    // 6. Grooves: a big disc with round grooves that shine on one side
    Rgb grooves (V2 p) const
    {
        V2 q = p - V2 { R (1) * 0.3f - 0.15f, 0.98f }; q = rot ((R (2) - 0.5f) * 0.3f, q); q.x *= 0.52f + 0.12f * R (3);
        const float a = std::atan2 (q.x, -q.y), r = length (q) + warp * 0.05f * std::sin (a * 3 + R (4) * 6 + T * 0.3f);
        const float R0 = 0.82f, R1 = 1.38f; Rgb c = C[0];
        const float la = a - (0.55f + 0.25f * R (5) - 0.15f), sweep = std::exp (-la * la * 7);
        if (r < R0)
        {
            const float N = 4 + detail * 14, w = R0 / N * 1.4f, k = (R0 - r) / w, f = k - std::floor (k);
            const float z = std::sin (f * PI), hi = std::pow (sat (1 - std::abs (f - 0.32f) * 2.4f), 2.0f);
            c = mix (C[0], C[1], z * 0.6f);
            const float an = 0.35f + 0.65f * (0.5f + 0.5f * std::sin (a * 2.4f + std::floor (k) * 0.35f + R (6) * 6));
            c = mix (c, C[2], hi * an); c = mix (c, C[3], std::pow (hi, 3.0f) * sweep * 0.8f * light);
            c = mix (c, C[4], smooth (0.09f, 0, std::abs (f - 0.08f)) * (0.2f + 0.8f * sweep) * light * 0.8f);
            c = c * (smooth (0, 0.06f, f) * 0.75f + 0.25f);
        }
        else if (r < R1)
        {
            const float u = (r - R0) / (R1 - R0);
            c = mix (C[0], C[1], 0.5f * smooth (0.2f, -0.9f, a) * (1 - u) + 0.12f);
            c = mix (c, C[2], std::exp (-la * la * (16 - 9 * u)) * 0.95f * smooth (0, 0.25f, u));
            const float cone = std::exp (-std::pow ((la - 0.10f) * (5.5f - 1.5f * u), 2.0f));
            c = mix (c, C[3], smooth (0.35f, 0.95f, cone) * 0.95f * light); c = mix (c, C[4], smooth (0.7f, 1.02f, cone) * light);
            c = c * mixf (0.25f, 1, smooth (0, 0.07f, u));
            c = mix (c, C[3], sat (std::exp (-(1 - u) * 30) * (0.15f + std::exp (-la * la * 2.5f))) * 0.9f * light);
        }
        else c = mix (c, C[2], 0.16f * std::exp (-(r - R1) * 16) * sweep);
        return c;
    }

    // 7. Liquid glass: big curves of equal height with a narrow shine on the edge
    float glassH (V2 p) const
    {
        const V2 o { R (1) * 60, R (2) * 60 };
        p = p + V2 { noise (p * 1.5f + o + T * 0.05f), noise (p * 1.5f + o + 9.0f) } * (warp * 0.45f);
        return noise (p * 1.15f + o) + 0.22f * noise (p * 2.3f + o + 5.0f);
    }
    Rgb glass (V2 p) const
    {
        const float e = 0.004f, h = glassH (p);
        const V2 g { (glassH (p + V2 { e, 0 }) - glassH (p - V2 { e, 0 })) / (2 * e), (glassH (p + V2 { 0, e }) - glassH (p - V2 { 0, e })) / (2 * e) };
        const float gl = std::max (length (g), 0.35f), glen = std::max (length (g), 0.001f);
        const V2 n { g.x / glen, g.y / glen };
        Rgb c = mix (C[0], C[1], sat (0.35f + noise (p * 1.3f + 3.0f)));
        const float N = 2 + std::floor (detail * 6);
        for (float i = 0; i < N; ++i)
        {
            const int k = (int) i * 5 + 20;
            const float lv = mixf (-0.55f, 0.6f, (i + 0.5f) / N), d = (h - lv) / gl;
            const float side = 0.5f + 0.5f * dot (n, { std::cos (R (k) * 6), std::sin (R (k) * 6) });
            const float col = smooth (0.35f, 0.65f, 0.5f + noise (p * 1.4f + i * 7) * 0.9f);
            const Rgb q = mix (C[2], C[3], col), b = mix (C[0], C[1], 0.4f * side + 0.1f);
            const float in = smooth (-0.004f, 0.004f, d);
            c = mix (c, b, in * 0.93f);
            const float x = std::max (d, 0.0f);
            const float glw = std::exp (-x * (5 + 7 * (1 - side))) * std::pow (side, 2.2f);
            c = mix (c, q, glw * 0.85f * in * light);
            const float t1 = std::exp (-std::pow ((x - 0.022f) / 0.012f, 2.0f)), t2 = std::exp (-std::pow ((x - 0.055f) / 0.014f, 2.0f));
            c = mix (c, C[0], std::exp (-std::pow ((x - 0.042f) / 0.014f, 2.0f)) * 0.75f * in);
            c = mix (c, q, sat ((t1 + 0.45f * t2) * (0.25f + side)) * in);
            c = mix (c, C[4], t1 * t1 * smooth (0.55f, 0.95f, side) * in * sat (light));
            c = c * (1 - 0.55f * std::exp (-std::max (-d, 0.0f) * 22) * (1 - in));
        }
        return c;
    }

    // 8. Ribbed waves: waves from back to front, lines inside follow their edge like fabric
    Rgb waves (V2 p) const
    {
        const float x = sat (p.x * 0.42f + 0.5f + (R (8) - 0.5f) * 0.3f);
        Rgb c = mix (mix (C[0], C[3], 0.35f * sat (0.6f + p.y)), C[4], smooth (0.3f, 0.85f, x + p.y * 0.25f));
        for (int i = 0; i < 4; ++i)
        {
            const float fi = (float) i; const int k = i * 9 + 20;
            const float y = 0.30f - fi * 0.27f, sl = (R (k) - 0.4f) * 0.7f;
            const float w = noise ({ p.x * 1.25f + R (k + 1) * 40, fi + T * 0.06f });
            const float cv = y + sl * p.x + warp * (0.42f * w + 0.10f * noise ({ p.x * 3.2f + R (k + 2) * 40, fi + T * 0.08f }));
            const float e = 0.01f, w2 = noise ({ (p.x + e) * 1.25f + R (k + 1) * 40, fi + T * 0.06f });
            const float ds = sl + warp * 0.42f * (w2 - w) / e, d = (cv - p.y) / std::sqrt (1 + ds * ds * 0.7f);
            if (d < 0) c = c * (1 - 0.45f * std::exp (d * 14));
            const float flow = d + warp * 0.30f * noise ({ p.x * 1.7f + fi * 5, d * 2.6f + R (k + 3) * 20 }) * smooth (0, 0.25f, d);
            const float N = 30 + detail * 80, a = flow * N;
            const float mask = smooth (-0.35f, 0.25f, noise ({ p.x * 1.2f + fi * 9, d * 2.2f + 3 }) + 0.25f);
            const float ridge = std::sin (a) * 0.6f + 0.4f * std::sin (a * 0.5f + 1) + 0.3f * std::sin (a * 0.23f + 2);
            const float warm = smooth (0.25f, 0.95f, x + fi * 0.16f - 0.12f + 0.15f * noise (p * 1.3f + fi));
            const Rgb lo = mix (mix (C[0], C[1], 0.75f), C[2], warm), hi = mix (C[3], C[4], smooth (0.2f, 0.75f, x + fi * 0.12f));
            const float u = std::exp (-std::max (d, 0.0f) * (4.5f - 2.5f * R (k + 5)));
            Rgb l = mix (lo * (0.75f + 0.35f * noise ({ p.x * 1.5f, d * 3 + fi * 4 })), hi, sat (u * (0.45f + 0.5f * sat (-ds * 0.6f + 0.6f))) * light);
            l = l * (1 + 0.30f * ridge * mask * smooth (0, 0.03f, d));
            l = mix (l, hi, 0.28f * std::pow (sat (ridge * 0.5f + 0.35f), 2.0f) * mask * (0.3f + u));
            l = mix (l, hi * 1.15f, smooth (0.02f, 0, d) * 0.55f);
            c = mix (c, l, smooth (-0.004f, 0.004f, d));
        }
        return c;
    }

    Rgb img (V2 p, float px) const
    {
        switch (L.style)
        {
            case 0:  return chrome (p);
            case 1:  return ring (p);
            case 2:  return glow (p);
            case 3:  return marble (p, px);
            case 4:  return dunes (p);
            case 5:  return grooves (p);
            case 6:  return glass (p);
            default: return waves (p);
        }
    }

    // like the shader's main(): pixel -> position, picture, dark edges
    Rgb pixel (float fx, float fy, float W, float H) const   // fy measured from the BOTTOM, like gl_FragCoord
    {
        const float s = std::min (H, W * 0.8f);
        const V2 p { (fx - 0.5f * W) / s, (fy - 0.5f * H) / s };
        Rgb c = img (p, 1.0f / s);
        c = { sat (c.r), sat (c.g), sat (c.b) };
        const V2 q { (fx / W - 0.5f) * 1.15f, fy / H - 0.5f };
        return c * (1 - 0.25f * smooth (0.15f, 0.95f, length (q)));
    }
};

Rgb hex (uint32_t v) { return { (float) ((v >> 16) & 255) / 255.0f, (float) ((v >> 8) & 255) / 255.0f, (float) (v & 255) / 255.0f }; }

const uint32_t styleCols[8][5] {
    { 0x081052, 0x1467c8, 0x12c4dc, 0xe23fe0, 0xffd2a4 },   // chrome
    { 0x041a4e, 0x1266c9, 0x35b9ea, 0xf77cf5, 0xf4ffff },   // ring
    { 0x05060f, 0x0a2c5c, 0x0b7396, 0xf3a9bd, 0xffe3e6 },   // glow
    { 0x2a1e63, 0xdba6d8, 0xf3ddf1, 0x2a33d8, 0xfff5ff },   // marble
    { 0x6e3a34, 0xc47c68, 0xdba58c, 0x8a7f8c, 0xecc7b0 },   // dunes
    { 0x02030c, 0x0a2a36, 0x8f8a0c, 0xffb21a, 0xfff1e0 },   // grooves
    { 0x04090c, 0x0b2a22, 0xe8c50a, 0x1fe02a, 0xd9ffe2 },   // glass
    { 0x0d0436, 0x3a0560, 0x8e0c62, 0x2f33c9, 0xc05aa8 },   // waves
};
const uint32_t sets[8][5] {
    { 0x081052, 0x1467c8, 0x12c4dc, 0xe23fe0, 0xffd2a4 }, { 0x04100e, 0x0c9c88, 0x62ab9d, 0x0b5a50, 0xe2f1ea },
    { 0x070808, 0x2c2e2e, 0x5d5f5e, 0x8a8c8b, 0xc4c6c4 }, { 0x8a2fa6, 0xffa25e, 0xf2c55c, 0xe2f07a, 0xfff6cf },
    { 0x1a0508, 0x7d1224, 0xe0483a, 0xff9a4a, 0xffe9cf }, { 0x6e3a34, 0xc47c68, 0xdba58c, 0x8a7f8c, 0xecc7b0 },
    { 0x04090c, 0x0b2a22, 0xe8c50a, 0x1fe02a, 0xd9ffe2 }, { 0x0d0a1f, 0x3a2b7a, 0x8a6be0, 0xff7ab8, 0xf6eaff },
};

Rgb hsl (float h, float s, float l)
{
    auto f = [&] (float n) { const float k = std::fmod (n + h / 30.0f, 12.0f); return l - s * std::min (l, 1 - l) * std::max (-1.0f, std::min ({ k - 3, 9 - k, 1.0f })); };
    return { f (0), f (8), f (4) };
}
}

const juce::StringArray& styleNames()
{
    static const juce::StringArray n { "Liquid Chrome", "Chrome Ring", "Glowing Curve", "Marble Arch", "Layered Dunes", "Grooves", "Liquid Glass", "Ribbed Waves" };
    return n;
}

const juce::StringArray& paletteNames()
{
    static const juce::StringArray n { "Style colours", "Ocean", "Teal", "Graphite", "Sunset", "Ember", "Sand", "Acid", "Violet", "Custom" };
    return n;
}

std::array<Rgb, 5> styleColours (int style)
{
    std::array<Rgb, 5> c;
    for (int i = 0; i < 5; ++i) c[(size_t) i] = hex (styleCols[juce::jlimit (0, 7, style)][i]);
    return c;
}

std::array<Rgb, 5> paletteColours (int palette, int style, const std::array<Rgb, 5>& custom)
{
    if (palette <= 0) return styleColours (style);
    if (palette >= 9) return custom;
    std::array<Rgb, 5> c;
    for (int i = 0; i < 5; ++i) c[(size_t) i] = hex (sets[palette - 1][i]);
    return c;
}

// one base hue, a neighbour hue and an opposite accent (the same rule as the generator's "Náhodné farby")
std::array<Rgb, 5> randomPalette (juce::Random& r)
{
    const float h = r.nextFloat() * 360, d = (r.nextBool() ? -1.0f : 1.0f) * (25 + r.nextFloat() * 35), q = 0.45f + r.nextFloat() * 0.5f;
    auto wrap = [] (float x) { return std::fmod (x + 720.0f, 360.0f); };
    return { hsl (wrap (h), 0.6f, 0.05f + r.nextFloat() * 0.06f), hsl (h, q, 0.3f + r.nextFloat() * 0.15f), hsl (wrap (h + d), q, 0.5f + r.nextFloat() * 0.12f),
             hsl (wrap (h + (r.nextBool() ? 180 + d : 360 - d * 2.2f)), 0.8f, 0.6f), hsl (wrap (h + 200), 0.7f, 0.92f) };
}

void renderRows (const Look& L, int w, int h, int y0, int y1, Rgb* out)
{
    const Ctx c { L, (uint32_t) L.shape, L.time, L.warp, L.detail, L.light, L.c };
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < w; ++x)
            out[(size_t) (y * w + x)] = c.pixel ((float) x + 0.5f, (float) (h - y) - 0.5f, (float) w, (float) h);
}

void render (const Look& L, int w, int h, std::vector<Rgb>& rgb)
{
    rgb.resize ((size_t) (w * h));
    renderRows (L, w, h, 0, h, rgb.data());
}

void renderRow (const Look& L, float y, int n, std::vector<Rgb>& out)
{
    out.resize ((size_t) n);
    const Ctx c { L, (uint32_t) L.shape, L.time, L.warp, L.detail, L.light, L.c };
    // the same picture as a 240 x 105 screen, sampled n times along one line
    const float W = 240, H = 105, fy = (1 - juce::jlimit (0.0f, 1.0f, y)) * H;
    for (int i = 0; i < n; ++i)
        out[(size_t) i] = c.pixel (((float) i + 0.5f) / (float) n * W, fy, W, H);
}

//==============================================================================
const juce::StringArray& moodNames()
{
    static const juce::StringArray n { "Major", "Minor", "Dreamy", "Open" };
    return n;
}

std::vector<int> moodChord (int mood)
{
    switch (mood)
    {
        case 1:  return { 3, 7 };        // minor
        case 2:  return { 4, 7, 11 };    // major 7: dreamy
        case 3:  return { 2, 7 };        // sus2: open, neither happy nor sad
        default: return { 4, 7 };        // major
    }
}

// The colours of the picture -> a mood. Warm (red, orange, yellow) = major, cold blue = minor,
// purple / pink = dreamy major 7, green = open sus2. Light colours open the filter, strong colours widen the sound.
Mood moodOf (const std::array<Rgb, 5>& c)
{
    float sx = 0, sy = 0, sat = 0, lum = 0, wsum = 0;
    for (size_t i = 0; i < 5; ++i)
    {
        const auto col = juce::Colour::fromFloatRGBA (c[i].r, c[i].g, c[i].b, 1.0f);
        const float s = col.getSaturation(), b = col.getBrightness(), w = s * b + 0.001f;
        const float a = col.getHue() * 2 * PI;
        sx += std::cos (a) * w; sy += std::sin (a) * w; wsum += w;
        sat += s; lum += 0.3f * c[i].r + 0.59f * c[i].g + 0.11f * c[i].b;
    }
    Mood m;
    m.hue = std::fmod (std::atan2 (sy, sx) / (2 * PI) * 360.0f + 360.0f, 360.0f);
    m.colourful = juce::jlimit (0.0f, 1.0f, sat / 5.0f);
    m.bright = juce::jlimit (0.0f, 1.0f, lum / 5.0f);
    const float h = m.hue;
    m.chord = (h < 70 || h >= 335) ? 0 : (h < 165 ? 3 : (h < 255 ? 1 : 2));
    if (m.colourful < 0.12f) m.chord = 1;   // grey pictures sound minor
    return m;
}
}
