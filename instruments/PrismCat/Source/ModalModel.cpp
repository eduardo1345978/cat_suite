#include "ModalModel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace modal
{
namespace
{
    P3 operator+ (P3 a, P3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    P3 operator- (P3 a, P3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    P3 operator* (P3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
    float dot (P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    P3 cross (P3 a, P3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    float len (P3 a) { return std::sqrt (dot (a, a)); }
    P3 unit (P3 a) { const float l = len (a); return l > 0 ? a * (1.0f / l) : a; }

    /** The corners of the 5 Platonic solids and how many corners a face has. */
    std::vector<P3> corners (int solid, int& perFace)
    {
        const float phi = (1.0f + std::sqrt (5.0f)) * 0.5f;
        std::vector<P3> v;
        switch (solid)
        {
            case 0: perFace = 3; v = { {1,1,1}, {1,-1,-1}, {-1,1,-1}, {-1,-1,1} }; break;
            case 1: perFace = 4; for (int i = 0; i < 8; ++i) v.push_back ({ (i & 1) ? 1.f : -1.f, (i & 2) ? 1.f : -1.f, (i & 4) ? 1.f : -1.f }); break;
            case 2: perFace = 3; v = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} }; break;
            case 3: perFace = 5;
                for (int i = 0; i < 8; ++i) v.push_back ({ (i & 1) ? 1.f : -1.f, (i & 2) ? 1.f : -1.f, (i & 4) ? 1.f : -1.f });
                for (float a : { -1.f, 1.f }) for (float b : { -1.f, 1.f })
                { v.push_back ({ 0, a / phi, b * phi }); v.push_back ({ a / phi, b * phi, 0 }); v.push_back ({ b * phi, 0, a / phi }); }
                break;
            default: perFace = 3;
                for (float a : { -1.f, 1.f }) for (float b : { -phi, phi })
                { v.push_back ({ 0, a, b }); v.push_back ({ a, b, 0 }); v.push_back ({ b, 0, a }); }
                break;
        }
        for (auto& p : v) p = unit (p);
        return v;
    }

    /** Faces of the convex hull: every plane through 3 corners with all corners on one side. */
    std::vector<std::vector<P3>> hullFaces (const std::vector<P3>& v, int perFace)
    {
        std::vector<std::vector<int>> seen;
        std::vector<std::vector<P3>> faces;
        const int n = (int) v.size();
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j)
                for (int k = j + 1; k < n; ++k)
                {
                    P3 nrm = cross (v[(size_t) j] - v[(size_t) i], v[(size_t) k] - v[(size_t) i]);
                    if (len (nrm) < 1.0e-4f) continue;
                    nrm = unit (nrm);
                    const float d = dot (nrm, v[(size_t) i]);
                    bool pos = false, neg = false;
                    std::vector<int> on;
                    for (int m = 0; m < n; ++m)
                    {
                        const float e = dot (nrm, v[(size_t) m]) - d;
                        if (std::abs (e) < 1.0e-3f) on.push_back (m);
                        else if (e > 0) pos = true; else neg = true;
                    }
                    if ((pos && neg) || (int) on.size() != perFace || std::find (seen.begin(), seen.end(), on) != seen.end()) continue;
                    seen.push_back (on);
                    // order the corners around the face's centre
                    P3 c; for (int m : on) c = c + v[(size_t) m];
                    c = c * (1.0f / (float) on.size());
                    const P3 a = unit (v[(size_t) on[0]] - c), b = cross (unit (c), a);
                    std::sort (on.begin(), on.end(), [&] (int p, int q)
                    {
                        return std::atan2 (dot (v[(size_t) p] - c, b), dot (v[(size_t) p] - c, a))
                             < std::atan2 (dot (v[(size_t) q] - c, b), dot (v[(size_t) q] - c, a));
                    });
                    std::vector<P3> pts;
                    for (int m : on) pts.push_back (v[(size_t) m]);
                    faces.push_back (pts);
                }
        return faces;
    }

    /** A smooth, repeatable bumpiness over the surface (DENTS). */
    float bump (P3 p)
    {
        static const P3 dirs[] { { 0.8f, 0.5f, 0.3f }, { -0.3f, 0.9f, 0.2f }, { 0.4f, -0.2f, 0.9f }, { -0.7f, -0.6f, 0.4f }, { 0.1f, 0.3f, -0.95f } };
        static const float freq[] { 3.1f, 4.3f, 5.7f, 2.3f, 6.9f }, phase[] { 0.3f, 1.7f, 4.1f, 2.6f, 5.2f };
        float s = 0.0f;
        for (int i = 0; i < 5; ++i) s += std::sin (dot (dirs[i], p) * freq[i] + phase[i]);
        return s / 5.0f;
    }

    /** Eigenvalues / eigenvectors of a symmetric matrix (Householder tridiagonalisation + implicit QL, after JAMA).
        V (n x n, row-major) goes in as the matrix and comes out as the eigenvectors (column j = vector j); d = eigenvalues, ascending. */
    void symmetricEigen (std::vector<double>& V, std::vector<double>& d, int n)
    {
        std::vector<double> e ((size_t) n, 0.0);
        d.assign ((size_t) n, 0.0);
        auto A = [&] (int i, int j) -> double& { return V[(size_t) i * (size_t) n + (size_t) j]; };
        for (int j = 0; j < n; ++j) d[(size_t) j] = A (n - 1, j);

        // Householder reduction to tridiagonal form
        for (int i = n - 1; i > 0; --i)
        {
            double scale = 0.0, h = 0.0;
            for (int k = 0; k < i; ++k) scale += std::abs (d[(size_t) k]);
            if (scale == 0.0)
            {
                e[(size_t) i] = d[(size_t) i - 1];
                for (int j = 0; j < i; ++j) { d[(size_t) j] = A (i - 1, j); A (i, j) = 0.0; A (j, i) = 0.0; }
            }
            else
            {
                for (int k = 0; k < i; ++k) { d[(size_t) k] /= scale; h += d[(size_t) k] * d[(size_t) k]; }
                double f = d[(size_t) i - 1];
                double g = std::sqrt (h);
                if (f > 0) g = -g;
                e[(size_t) i] = scale * g;
                h = h - f * g;
                d[(size_t) i - 1] = f - g;
                for (int j = 0; j < i; ++j) e[(size_t) j] = 0.0;
                for (int j = 0; j < i; ++j)
                {
                    f = d[(size_t) j];
                    A (j, i) = f;
                    g = e[(size_t) j] + A (j, j) * f;
                    for (int k = j + 1; k <= i - 1; ++k) { g += A (k, j) * d[(size_t) k]; e[(size_t) k] += A (k, j) * f; }
                    e[(size_t) j] = g;
                }
                f = 0.0;
                for (int j = 0; j < i; ++j) { e[(size_t) j] /= h; f += e[(size_t) j] * d[(size_t) j]; }
                const double hh = f / (h + h);
                for (int j = 0; j < i; ++j) e[(size_t) j] -= hh * d[(size_t) j];
                for (int j = 0; j < i; ++j)
                {
                    f = d[(size_t) j]; g = e[(size_t) j];
                    for (int k = j; k <= i - 1; ++k) A (k, j) -= (f * e[(size_t) k] + g * d[(size_t) k]);
                    d[(size_t) j] = A (i - 1, j);
                    A (i, j) = 0.0;
                }
            }
            d[(size_t) i] = h;
        }
        for (int i = 0; i < n - 1; ++i)
        {
            A (n - 1, i) = A (i, i);
            A (i, i) = 1.0;
            const double h = d[(size_t) i + 1];
            if (h != 0.0)
            {
                for (int k = 0; k <= i; ++k) d[(size_t) k] = A (k, i + 1) / h;
                for (int j = 0; j <= i; ++j)
                {
                    double g = 0.0;
                    for (int k = 0; k <= i; ++k) g += A (k, i + 1) * A (k, j);
                    for (int k = 0; k <= i; ++k) A (k, j) -= g * d[(size_t) k];
                }
            }
            for (int k = 0; k <= i; ++k) A (k, i + 1) = 0.0;
        }
        for (int j = 0; j < n; ++j) { d[(size_t) j] = A (n - 1, j); A (n - 1, j) = 0.0; }
        A (n - 1, n - 1) = 1.0;
        e[0] = 0.0;

        // implicit QL
        for (int i = 1; i < n; ++i) e[(size_t) i - 1] = e[(size_t) i];
        e[(size_t) n - 1] = 0.0;
        double f = 0.0, tst1 = 0.0;
        const double eps = std::pow (2.0, -52.0);
        for (int l = 0; l < n; ++l)
        {
            tst1 = std::max (tst1, std::abs (d[(size_t) l]) + std::abs (e[(size_t) l]));
            int m = l;
            while (m < n) { if (std::abs (e[(size_t) m]) <= eps * tst1) break; ++m; }
            if (m > l)
            {
                int iter = 0;
                do
                {
                    if (++iter > 60) break;
                    double g = d[(size_t) l];
                    double p = (d[(size_t) l + 1] - g) / (2.0 * e[(size_t) l]);
                    double r = std::hypot (p, 1.0);
                    if (p < 0) r = -r;
                    d[(size_t) l] = e[(size_t) l] / (p + r);
                    d[(size_t) l + 1] = e[(size_t) l] * (p + r);
                    const double dl1 = d[(size_t) l + 1];
                    double h = g - d[(size_t) l];
                    for (int i = l + 2; i < n; ++i) d[(size_t) i] -= h;
                    f += h;
                    p = d[(size_t) m];
                    double c = 1.0, c2 = c, c3 = c, el1 = e[(size_t) l + 1], s = 0.0, s2 = 0.0;
                    for (int i = m - 1; i >= l; --i)
                    {
                        c3 = c2; c2 = c; s2 = s;
                        g = c * e[(size_t) i];
                        h = c * p;
                        r = std::hypot (p, e[(size_t) i]);
                        e[(size_t) i + 1] = s * r;
                        s = e[(size_t) i] / r;
                        c = p / r;
                        p = c * d[(size_t) i] - s * g;
                        d[(size_t) i + 1] = h + s * (c * g + s * d[(size_t) i]);
                        for (int k = 0; k < n; ++k)
                        {
                            h = A (k, i + 1);
                            A (k, i + 1) = s * A (k, i) + c * h;
                            A (k, i) = c * A (k, i) - s * h;
                        }
                    }
                    p = -s * s2 * c3 * el1 * e[(size_t) l] / dl1;
                    e[(size_t) l] = s * p;
                    d[(size_t) l] = c * p;
                } while (std::abs (e[(size_t) l]) > eps * tst1);
            }
            d[(size_t) l] = d[(size_t) l] + f;
            e[(size_t) l] = 0.0;
        }
        // sort ascending (with the vectors)
        for (int i = 0; i < n - 1; ++i)
        {
            int k = i; double p = d[(size_t) i];
            for (int j = i + 1; j < n; ++j) if (d[(size_t) j] < p) { k = j; p = d[(size_t) j]; }
            if (k != i)
            {
                d[(size_t) k] = d[(size_t) i]; d[(size_t) i] = p;
                for (int j = 0; j < n; ++j) std::swap (A (j, i), A (j, k));
            }
        }
    }
}

P3 deform (P3 p, const Shape& s)
{
    // DENTS: push the surface in and out a little (a hand-made, imperfect object)
    p = p * (1.0f + s.dents * 0.28f * bump (p));
    // TWIST: turn the slices around the vertical axis, more the higher they are
    const float a = s.twist * 1.4f * p.y;
    const float c = std::cos (a), sn = std::sin (a);
    p = { p.x * c - p.z * sn, p.y, p.x * sn + p.z * c };
    return { p.x * s.width, p.y * s.height, p.z };
}

/** RING: a torus (a gong ring, a steel hoop) - its own grid of points, not a Platonic solid. */
static void buildRing (Model& m, const Shape& shape)
{
    const int U = 36, V = 9;
    const float R = 0.72f, r = 0.26f;
    auto id = [&] (int u, int v) { return ((u + U) % U) * V + ((v + V) % V); };
    for (int u = 0; u < U; ++u)
        for (int v = 0; v < V; ++v)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) u / (float) U, b = juce::MathConstants<float>::twoPi * (float) v / (float) V;
            m.nodes.push_back ({ (R + r * std::cos (b)) * std::cos (a), r * std::sin (b), (R + r * std::cos (b)) * std::sin (a) });
        }
    for (int u = 0; u < U; ++u)
        for (int v = 0; v < V; ++v)
        {
            m.edges.push_back ({ id (u, v), id (u + 1, v) });
            m.edges.push_back ({ id (u, v), id (u, v + 1) });
            m.edges.push_back ({ id (u, v), id (u + 1, v + 1) });
            if (u % 2 == 0)
            {
                std::vector<P3> quad { m.nodes[(size_t) id (u, v)], m.nodes[(size_t) id (u + 2, v)], m.nodes[(size_t) id (u + 2, v + 1)], m.nodes[(size_t) id (u, v + 1)] };
                for (auto& p : quad) p = deform (p, shape);
                m.faces.push_back (quad);
            }
        }
    for (auto& e : m.edges) if (e.first > e.second) std::swap (e.first, e.second);
    std::sort (m.edges.begin(), m.edges.end());
    m.edges.erase (std::unique (m.edges.begin(), m.edges.end()), m.edges.end());
    for (auto& p : m.nodes) p = deform (p, shape);
}

std::shared_ptr<const Model> build (const Shape& shape)
{
    auto m = std::make_shared<Model>();
    m->shape = shape;
    int perFace = 3;
    const bool sphere = shape.solid == 5, ring = shape.solid == 6;
    const auto v = corners (sphere ? 4 : juce::jlimit (0, 4, shape.solid), perFace);
    const auto faces = hullFaces (v, perFace);

    // the net: every face is cut into a fan of triangles, every triangle into a grid of small ones
    const int sub = 4;      // the same density as the prototype
    std::map<std::tuple<int, int, int>, int> index;
    auto pointIndex = [&] (P3 p)
    {
        const auto key = std::make_tuple ((int) std::lround (p.x * 1.0e4f), (int) std::lround (p.y * 1.0e4f), (int) std::lround (p.z * 1.0e4f));
        if (auto it = index.find (key); it != index.end()) return it->second;
        const int i = (int) m->nodes.size();
        index[key] = i;
        m->nodes.push_back (p);
        return i;
    };
    std::vector<std::pair<int, int>> edges;
    if (ring) buildRing (*m, shape);
    else for (auto& f : faces)
    {
        P3 c; for (auto& p : f) c = c + p;
        c = c * (1.0f / (float) f.size());
        for (size_t t = 0; t < f.size(); ++t)
        {
            const P3 A = c, B = f[t], C = f[(t + 1) % f.size()];
            int grid[sub + 1][sub + 1];
            for (int i = 0; i <= sub; ++i)
                for (int j = 0; j <= sub - i; ++j)
                    grid[i][j] = pointIndex (A + (B - A) * ((float) i / sub) + (C - A) * ((float) j / sub));
            for (int i = 0; i <= sub; ++i)
                for (int j = 0; j <= sub - i; ++j)
                {
                    if (i + 1 + j <= sub) edges.push_back ({ grid[i][j], grid[i + 1][j] });
                    if (i + j + 1 <= sub) edges.push_back ({ grid[i][j], grid[i][j + 1] });
                    if (i >= 1 && j + 1 <= sub - (i - 1)) edges.push_back ({ grid[i][j], grid[i - 1][j + 1] });
                }
        }
        if (sphere)
        {
            // SPHERE: the icosahedron's net pushed out onto a ball; drawn as its small (curved) triangles
            for (size_t t = 0; t < f.size(); ++t)
            {
                const P3 A = unit (c), B = unit (f[t]), C = unit (f[(t + 1) % f.size()]);
                const P3 AB = unit ((A + B) * 0.5f), BC = unit ((B + C) * 0.5f), CA = unit ((C + A) * 0.5f);
                for (auto tri : { std::vector<P3> { A, AB, CA }, { AB, B, BC }, { CA, BC, C }, { AB, BC, CA } })
                {
                    for (auto& p : tri) p = deform (p, shape);
                    m->faces.push_back (tri);
                }
            }
        }
        else
        {
            std::vector<P3> df;
            for (auto& p : f) df.push_back (deform (p, shape));
            m->faces.push_back (df);
        }
    }
    if (! ring)
    {
        for (auto& e : edges) if (e.first > e.second) std::swap (e.first, e.second);
        std::sort (edges.begin(), edges.end());
        edges.erase (std::unique (edges.begin(), edges.end()), edges.end());
        m->edges = edges;
        if (sphere) for (auto& p : m->nodes) p = unit (p);
        for (auto& p : m->nodes) p = deform (p, shape);
    }
    const auto& edgesUsed = m->edges;

    // the stiffness matrix: a spring between neighbours, stiffer when they are close
    const int n = (int) m->nodes.size();
    std::vector<double> K ((size_t) n * (size_t) n, 0.0);
    for (auto [i, j] : edgesUsed)
    {
        const P3 dlt = m->nodes[(size_t) i] - m->nodes[(size_t) j];
        const double w = 1.0 / juce::jmax (1.0e-6, (double) dot (dlt, dlt));
        K[(size_t) i * n + i] += w; K[(size_t) j * n + j] += w;
        K[(size_t) i * n + j] -= w; K[(size_t) j * n + i] -= w;
    }
    std::vector<double> ev;
    symmetricEigen (K, ev, n);

    // skip mode 0 (the whole object moving at once = no sound).
    // eigen[k] = the spring net's own eigenvalue (absolute); the engine turns it into a frequency with the material's stiffness.
    const int count = juce::jmin (usedModes, n - 1);
    m->maxDiag = 0.0f;
    // (K was overwritten by the eigenvectors: the largest spring sum is worked out again from the edges)
    {
        std::vector<double> diag ((size_t) n, 0.0);
        for (auto [i, j] : edgesUsed)
        {
            const P3 dlt = m->nodes[(size_t) i] - m->nodes[(size_t) j];
            const double w = 1.0 / juce::jmax (1.0e-6, (double) dot (dlt, dlt));
            diag[(size_t) i] += w; diag[(size_t) j] += w;
        }
        for (auto d : diag) m->maxDiag = juce::jmax (m->maxDiag, (float) d);
    }
    m->eigen.assign (maxModes, 0.0f);
    m->modeShape.assign ((size_t) n * maxModes, 0.0f);
    float peak = 1.0e-9f;                  // one scale for all modes (like the prototype): low modes stay as strong as they are
    for (int k = 0; k < count; ++k)
        for (int i = 0; i < n; ++i) peak = juce::jmax (peak, (float) std::abs (K[(size_t) i * n + (size_t) k + 1]));
    for (int k = 0; k < count; ++k)
    {
        m->eigen[(size_t) k] = (float) juce::jmax (1.0e-9, ev[(size_t) k + 1]);
        for (int i = 0; i < n; ++i) m->modeShape[(size_t) i * maxModes + (size_t) k] = (float) (K[(size_t) i * n + (size_t) k + 1] / peak);
    }

    // POSITION walks over the object in a spiral from the top to the bottom
    m->order.resize ((size_t) n);
    for (int i = 0; i < n; ++i) m->order[(size_t) i] = i;
    auto key = [&] (int i)
    {
        const P3 p = unit (m->nodes[(size_t) i]);
        const float theta = std::acos (juce::jlimit (-1.0f, 1.0f, p.y)) / juce::MathConstants<float>::pi;     // 0 top .. 1 bottom
        const float phi = (std::atan2 (p.z, p.x) + juce::MathConstants<float>::pi) / juce::MathConstants<float>::twoPi;
        const float band = std::floor (theta * 10.0f);
        return band + phi;
    };
    std::sort (m->order.begin(), m->order.end(), [&] (int a, int b) { return key (a) < key (b); });

    // two "microphones": one on the left, one on the right of the object
    float bestL = 1.0e9f, bestR = -1.0e9f;
    for (int i = 0; i < n; ++i)
    {
        const float x = m->nodes[(size_t) i].x + 0.3f * m->nodes[(size_t) i].y;
        if (x < bestL) { bestL = x; m->micL = i; }
        if (x > bestR) { bestR = x; m->micR = i; }
    }
    return m;
}

//==============================================================================
Builder::Builder() : juce::Thread ("Modal model")
{
    model = build ({});
    startThread (juce::Thread::Priority::low);
}

Builder::~Builder()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (4000);
}

void Builder::request (const Shape& s)
{
    {
        const juce::ScopedLock sl (wantLock);
        if (auto cur = latest(); cur != nullptr && cur->shape == s && ! hasWanted) return;
        if (hasWanted && wanted == s) return;
        wanted = s;
        hasWanted = true;
    }
    wake.signal();
}

void Builder::buildNow (const Shape& s)
{
    if (auto cur = latest(); cur != nullptr && cur->shape == s) return;
    auto m = build (s);
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        model = m;
    }
    const juce::ScopedLock sl (wantLock);
    keep.push_back (std::move (m));
    if (keep.size() > 16) keep.erase (keep.begin());
}

std::shared_ptr<const Model> Builder::latest() const
{
    const juce::SpinLock::ScopedLockType sl (modelLock);
    return model;
}

void Builder::run()
{
    while (! threadShouldExit())
    {
        wake.wait (200);
        Shape s;
        {
            const juce::ScopedLock sl (wantLock);
            if (! hasWanted) continue;
            s = wanted;
            hasWanted = false;
        }
        auto m = build (s);
        {
            const juce::SpinLock::ScopedLockType sl (modelLock);
            model = m;
        }
        // keep the last models alive here, so the audio thread (whose ringing notes hold older shapes) never frees one
        const juce::ScopedLock kl (wantLock);
        keep.push_back (std::move (m));
        if (keep.size() > 16) keep.erase (keep.begin());
    }
}
} // namespace modal
