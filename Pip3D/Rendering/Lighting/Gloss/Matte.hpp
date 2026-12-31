#pragma once

#include "Resources/CubeMap.hpp"

namespace pip3D::detail::gloss
{
    struct MatteColor
    {
        int16_t b, g, r, keep;
    };

    struct MatteNode
    {
        MatteColor color;
        bool valid;
    };

    template <int Bits = 3>
    PIP3D_FORCE_INLINE MatteColor mixMatte(const MatteColor &a, const MatteColor &b, int phase)
    {
        const auto at = [phase](int x, int y) {
            return static_cast<int16_t>(x + (((y - x) * phase) >> Bits));
        };
        return {at(a.b, b.b), at(a.g, b.g), at(a.r, b.r), at(a.keep, b.keep)};
    }

    struct MatteQuad
    {
        int a, b, c, d;
        int wa, wb, wc, wd;
    };

    PIP3D_FORCE_INLINE MatteQuad matteQuad(int shift, float s, float t)
    {
        const int size = 1 << shift;
        const float scale = static_cast<float>(size * 16);
        const int u = clamp(static_cast<int>(s * scale - 8.0f), 0, (size - 1) * 16);
        const int v = clamp(static_cast<int>(t * scale - 8.0f), 0, (size - 1) * 16);
        const int sx = u >> 4, sy = v >> 4, dx = u & 15, dy = v & 15;
        const int a = (sy << shift) + sx, b = a + (dx != 0), c = a + (dy ? size : 0);
        return {a, b, c, c + (dx != 0), (16 - dx) * (16 - dy), dx * (16 - dy), (16 - dx) * dy, dx * dy};
    }

    PIP3D_NOINLINE inline MatteQuad acrossFaces(int face, int shift, int u, int v)
    {
        enum : uint8_t
        {
            Row = 8,
            Far = 16,
            Flip = 32
        };
        static constexpr uint8_t edge[6][4] = {
            {4 | Far, 5, 2 | Far | Flip, 3 | Far},
            {5 | Far, 4, 2, 3 | Flip},
            {1 | Row, 0 | Row | Flip, 5 | Row | Flip, 4 | Row},
            {1 | Row | Far | Flip, 0 | Row | Far, 4 | Row | Far, 5 | Row | Far | Flip},
            {1 | Far, 0, 2 | Row | Far, 3 | Row},
            {0 | Far, 1, 2 | Row | Flip, 3 | Row | Far | Flip}};
        const int size = 1 << shift;
        const int faceShift = 2 * shift;
        const auto index = [&](int x, int y) {
            const bool outsideX = static_cast<unsigned>(x) >= static_cast<unsigned>(size);
            const bool outsideY = static_cast<unsigned>(y) >= static_cast<unsigned>(size);
            if (!outsideX && !outsideY)
                return (face << faceShift) + (y << shift) + x;
            if (outsideX != outsideY)
            {
                const uint8_t side = edge[face][outsideX ? (x < 0 ? 0 : 1) : (y < 0 ? 2 : 3)];
                const int border = side & Far ? size - 1 : 0;
                int along = outsideX ? y : x;
                if (side & Flip)
                    along = size - 1 - along;
                return ((side & 7) << faceShift) + (side & Row ? (border << shift) + along : (along << shift) + border);
            }
            const float inv = 1.0f / static_cast<float>(size);
            const Vector3 ray = cubeDirection(face, (x + 0.5f) * inv, (y + 0.5f) * inv);
            const CubeHit hit = cubeLookup(ray.x, ray.y, ray.z);
            const int sx = clamp(static_cast<int>(hit.s * size), 0, size - 1);
            const int sy = clamp(static_cast<int>(hit.t * size), 0, size - 1);
            return (hit.face << faceShift) + (sy << shift) + sx;
        };
        const int x = u >> 4, y = v >> 4, dx = u & 15, dy = v & 15;
        const int right = x + (dx != 0), bottom = y + (dy != 0);
        return {index(x, y), index(right, y), index(x, bottom), index(right, bottom),
                (16 - dx) * (16 - dy), dx * (16 - dy), (16 - dx) * dy, dx * dy};
    }

    PIP3D_FORCE_INLINE MatteColor matteColor(unsigned a, unsigned b, unsigned c, unsigned d,
                                             const MatteQuad &q, int alpha)
    {
        const auto rb = [](unsigned c) { return ((c & 0xf800u) << 5) | (c & 31u); };
        const unsigned p = rb(a) * q.wa + rb(b) * q.wb + rb(c) * q.wc + rb(d) * q.wd;
        const auto g = [](unsigned c) { return ((c >> 5) & 63u); };
        const unsigned green = g(a) * q.wa + g(b) * q.wb + g(c) * q.wc + g(d) * q.wd;
        return {static_cast<int16_t>(((p & 0xffff) * alpha) >> 14), static_cast<int16_t>((green * alpha) >> 14),
                static_cast<int16_t>(((p >> 16) * alpha) >> 14), static_cast<int16_t>(16384 - alpha)};
    }

    PIP3D_NOINLINE inline MatteColor matteColor(const uint16_t *face, int shift, float s, float t, int alpha)
    {
        const MatteQuad q = matteQuad(shift, s, t);
        return matteColor(face[q.a], face[q.b], face[q.c], face[q.d], q, alpha);
    }

    struct MatteRamp
    {
        int16_t channel[4][2];
    };

    inline MatteRamp matteRamp(const MatteColor &a, const MatteColor &b, int width, int offset)
    {
        const auto ramp = [&](int16_t *out, int first, int last) {
            const int step = ((last - first) * 4) / width;
            out[0] = static_cast<int16_t>(first + ((step * offset) >> 2));
            out[1] = static_cast<int16_t>(step);
        };
        MatteRamp out;
        ramp(out.channel[0], a.b, b.b);
        ramp(out.channel[1], a.g, b.g);
        ramp(out.channel[2], a.r, b.r);
        ramp(out.channel[3], a.keep + 32, b.keep + 32);
        return out;
    }

    PIP3D_FORCE_INLINE uint16_t mattePixel(int dst, int b, int g, int r, int keep, int dither)
    {
        const int dr = ((dst >> 11) * keep + r + dither) >> 8;
        const int dg = (((dst >> 5) & 63) * keep + g + dither) >> 8;
        const int db = ((dst & 31) * keep + b + dither) >> 8;
        return static_cast<uint16_t>(((dr < 31 ? dr : 31) << 11) |
                                     ((dg < 63 ? dg : 63) << 5) | (db < 31 ? db : 31));
    }
}
