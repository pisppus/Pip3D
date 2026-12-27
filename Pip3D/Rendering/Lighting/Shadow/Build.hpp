#pragma once

#include <algorithm>
#include <cstdint>

#include "Rendering/Lighting/Shadow/Shared.hpp"

namespace pip3D::detail::shadows
{
    struct P2
    {
        float x, y;
    };

    struct P3
    {
        float x, y, s;
    };

    template <class P>
    inline int hull(P *pts, int n, P *out)
    {
        if (n < 3)
        {
            for (int i = 0; i < n; ++i)
                out[i] = pts[i];
            return n;
        }
        std::sort(pts, pts + n, [](const P &a, const P &b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        const auto cross = [](const P &o, const P &a, const P &b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
        int k = 0;
        for (int i = 0; i < n; ++i)
        {
            while (k >= 2 && cross(out[k - 2], out[k - 1], pts[i]) <= 0.0f)
                --k;
            out[k++] = pts[i];
        }
        for (int i = n - 2, lower = k + 1; i >= 0; --i)
        {
            while (k >= lower && cross(out[k - 2], out[k - 1], pts[i]) <= 0.0f)
                --k;
            out[k++] = pts[i];
        }
        return k - 1;
    }

    template <class P>
    inline int simplify(P *v, int n, int maxN)
    {
        while (n > maxN && n > 3)
        {
            int best = -1;
            float least = 1e30f;
            P bestP{};
            for (int i = 0; i < n; ++i)
            {
                const P &a = v[(i + n - 1) % n], &b = v[i], &c = v[(i + 1) % n], &d = v[(i + 2) % n];
                const float e1x = b.x - a.x, e1y = b.y - a.y;
                const float e3x = d.x - c.x, e3y = d.y - c.y;
                const float fx = c.x - b.x, fy = c.y - b.y;
                const float det = e1x * e3y - e1y * e3x;
                if (det <= 1e-9f)
                    continue;
                const float t = -(e3x * fy - e3y * fx) / det;
                const float cr = e1x * fy - e1y * fx;
                if (t < 0.0f || cr < 0.0f)
                    continue;
                const float area = 0.5f * t * cr;
                if (area < least)
                {
                    least = area;
                    best = i;
                    bestP = b;
                    bestP.x = b.x + t * e1x;
                    bestP.y = b.y + t * e1y;
                    if constexpr (sizeof(P) > sizeof(P2))
                        bestP.s = 0.5f * (b.s + c.s);
                }
            }
            if (best < 0)
                break;
            v[best] = bestP;
            for (int k = (best + 1) % n; k + 1 < n; ++k)
                v[k] = v[k + 1];
            --n;
        }
        return n;
    }

    struct PlaneMap
    {
        float a1[3], a2[3], a3[3];
        float o1, o2, o3;
    };

    uint32_t meshSig(const Mesh &mesh);
    Proxy *proxyFor(Context &ctx, const Mesh &mesh);
    Shape *buildShape(Shape *into, int &cap, const Proxy &px, const PlaneMap &pm);
}
