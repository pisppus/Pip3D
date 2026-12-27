#include "Rendering/Effects/Post/Bloom/Bloom.hpp"

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Core/Display.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Effects/Bloom.hpp"

namespace pip3D::detail
{
    namespace
    {
        PIP3D_FORCE_INLINE uint32_t tri(uint32_t a, uint32_t b, uint32_t c) noexcept { return ((a + 2u * b + c + kBloomRound2) >> 2) & kBloomWordMask; }

        constexpr int spline(int l, int tap) noexcept
        {
            const int u = 2 * l - 7;
            const int left = ((8 - u) * (8 - u) + 4) / 8;
            const int right = ((8 + u) * (8 + u) + 4) / 8;
            return tap == 0 ? left : (tap == 2 ? right : 64 - left - right);
        }

        struct BloomVectors
        {
            alignas(16) uint16_t k[40];
            alignas(16) uint16_t dR[4][8];
            alignas(16) uint16_t dG[4][8];
            alignas(16) uint16_t dB[4][8];
            alignas(16) uint16_t vertical[8][8];

            constexpr BloomVectors() : k(), dR(), dG(), dB(), vertical()
            {
                for (int l = 0; l < 8; ++l)
                {
                    k[l] = static_cast<uint16_t>(spline(l, 0));
                    k[8 + l] = static_cast<uint16_t>(spline(l, 1));
                    k[16 + l] = static_cast<uint16_t>(spline(l, 2));
                    k[24 + l] = 0x7C00;
                    k[32 + l] = 0x7E00;
                    for (int tap = 0; tap < 3; ++tap)
                        vertical[l][tap] = static_cast<uint16_t>(spline(l, tap));
                    for (int y = 0; y < 4; ++y)
                    {
                        dR[y][l] = kDitherMatrix10[y][l];
                        dG[y][l] = static_cast<uint16_t>(kDitherMatrix10[(y + 1) & 3][l] >> 1);
                        dB[y][l] = kDitherMatrix10[(y + 1) & 3][(l + 1) & 3];
                    }
                }
            }
        };

        alignas(16) constexpr BloomVectors kVectors;

        struct NodeConsts
        {
            alignas(16) uint32_t tri[8];
            alignas(16) uint16_t mask[8];

            constexpr NodeConsts() : tri(), mask()
            {
                for (int i = 0; i < 4; ++i)
                {
                    tri[i] = kBloomRound2;
                    tri[4 + i] = kBloomWordMask;
                }
                for (int i = 0; i < 8; ++i)
                    mask[i] = (i & 1) ? 0 : 0x00FF;
            }
        };

        alignas(16) constexpr NodeConsts kNodeConsts;

        PIP3D_FORCE_INLINE int satS16(int v) noexcept { return v < -32768 ? -32768 : (v > 32767 ? 32767 : v); }
    }

    void bloomBrightRef(const uint16_t *px, uint32_t blocks, const uint16_t *kv, uint32_t *out) noexcept
    {
        const uint32_t t5 = kv[8], tg = kv[32];
        for (uint32_t b = 0; b < blocks; ++b)
        {
            uint32_t r = 0, g = 0, bl = 0;
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                {
                    const uint32_t p = px[static_cast<size_t>(y) * SURFACE_WIDTH + b * 8 + x];
                    const uint32_t pr = p >> 11, pg = p & 0x07E0u, pb = p & 0x1Fu;
                    r += pr > t5 ? pr : t5;
                    g += pg > tg ? pg : tg;
                    bl += pb > t5 ? pb : t5;
                }
            out[3 * b] = r;
            out[3 * b + 1] = g;
            out[3 * b + 2] = bl;
        }
    }

    uint32_t bloomBright(const uint16_t *px, uint32_t blocks, const uint16_t *kv, uint32_t *out) noexcept
    {
#if PIP3D_SIMD
        return Simd::bloomBright(px, blocks, SURFACE_WIDTH * 2, kv, out);
#else
        bloomBrightRef(px, blocks, kv, out);
        return blocks;
#endif
    }

    void bloomTriRef(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps) noexcept
    {
        for (uint32_t i = 0; i < steps * 4; ++i)
            dst[i] = tri(a[i], b[i], c[i]);
    }

    void bloomTri(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps) noexcept
    {
#if PIP3D_SIMD
        Simd::bloomTri(dst, a, b, c, steps, kNodeConsts.tri);
#else
        bloomTriRef(dst, a, b, c, steps);
#endif
    }

    void bloomZipRef(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps) noexcept
    {
        for (uint32_t i = 0; i < steps * 4; ++i)
        {
            dst[2 * i] = a[i];
            dst[2 * i + 1] = b[i];
        }
    }

    void bloomZip(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps) noexcept
    {
#if PIP3D_SIMD
        Simd::bloomZip(dst, a, b, steps);
#else
        bloomZipRef(dst, a, b, steps);
#endif
    }

    void bloomNodesRef(const BloomPlanes &dst, const uint32_t *src, uint32_t groups, const int16_t *p) noexcept
    {
        int16_t *planes[3] = {dst.r, dst.g, dst.b};
        for (uint32_t i = 0; i < groups * 8; ++i)
            for (int ch = 0; ch < 3; ++ch)
            {
                const int v = static_cast<int>((src[i] >> (10 * ch)) & 255u);
                int q = satS16(planes[ch][i] + ((v * p[2 * ch]) >> 8));
                q = q < p[2 * ch + 1] ? q : p[2 * ch + 1];
                q = satS16(q - p[6]);
                planes[ch][i] = static_cast<int16_t>(q > 0 ? q : 0);
            }
    }

    void bloomNodes(const BloomPlanes &dst, const uint32_t *src, uint32_t groups, const int16_t *p) noexcept
    {
#if PIP3D_SIMD
        Simd::bloomNodes(dst.r, dst.g, dst.b, src, groups, p, kNodeConsts.mask);
#else
        bloomNodesRef(dst, src, groups, p);
#endif
    }

    void bloomSpanRef(const BloomPlanes &src, uint32_t groups, uint8_t *flags) noexcept
    {
        for (uint32_t g = 0; g < groups; ++g)
        {
            int any = 0;
            for (int i = 0; i < 8; ++i)
                any |= src.r[8 * g + i] | src.g[8 * g + i] | src.b[8 * g + i];
            flags[g] = any ? 1 : 0;
        }
    }

    void bloomSpan(const BloomPlanes &src, uint32_t groups, uint8_t *flags) noexcept
    {
#if PIP3D_SIMD
        Simd::bloomSpan(src.r, src.g, src.b, groups, flags);
#else
        bloomSpanRef(src, groups, flags);
#endif
    }

    void bloomWhiteRef(const BloomPlanes &dst, uint32_t groups, const int16_t *k) noexcept
    {
        for (uint32_t i = 0; i < groups * 8; ++i)
        {
            const int r = dst.r[i], g = dst.g[i], b = dst.b[i];
            const int r2 = satS16(r + r), b2 = satS16(b + b);
            int m2 = r2 > g ? r2 : g;
            m2 = m2 > b2 ? m2 : b2;
            const int u = static_cast<int16_t>((m2 * k[0]) >> 9);
            dst.r[i] = static_cast<int16_t>(satS16(r + static_cast<int16_t>(((satS16(m2 - r2)) * u) >> 9)));
            dst.b[i] = static_cast<int16_t>(satS16(b + static_cast<int16_t>(((satS16(m2 - b2)) * u) >> 9)));
            const int u2 = satS16(u + u);
            dst.g[i] = static_cast<int16_t>(satS16(g + static_cast<int16_t>(((satS16(m2 - g)) * u2) >> 9)));
        }
    }

    void bloomWhite(const BloomPlanes &dst, uint32_t groups, const int16_t *k) noexcept
    {
#if PIP3D_SIMD
        Simd::bloomWhite(dst.r, dst.g, dst.b, groups, k);
#else
        bloomWhiteRef(dst, groups, k);
#endif
    }

    void bloomRowRef(uint16_t *px, uint32_t first, uint32_t blocks, const BloomRowIn &in) noexcept
    {
        const uint16_t *wv = kVectors.vertical[in.f];
        const uint16_t *dR = kVectors.dR[in.y & 3];
        const uint16_t *dG = kVectors.dG[in.y & 3];
        const uint16_t *dB = kVectors.dB[in.y & 3];
        for (uint32_t blk = 0; blk < blocks; ++blk)
        {
            const uint32_t n = first + blk;
            int v[3][3];
            for (int c = 0; c < 3; ++c)
            {
                const int16_t *a = in.a + c * kBloomChannel;
                const int16_t *b = in.b + c * kBloomChannel;
                const int16_t *d = in.c + c * kBloomChannel;
                for (int i = 0; i < 3; ++i)
                    v[c][i] = satS16((a[n + i] * wv[0] + b[n + i] * wv[1] + d[n + i] * wv[2]) >> 3);
            }
            for (int l = 0; l < 8; ++l)
            {
                const int p = px[blk * 8 + l];
                const int w0 = kVectors.k[l], w1 = kVectors.k[8 + l], w2 = kVectors.k[16 + l];
                const int accR = w0 * v[0][0] + w1 * v[0][1] + w2 * v[0][2];
                const int accG = w0 * v[1][0] + w1 * v[1][1] + w2 * v[1][2];
                const int accB = w0 * v[2][0] + w1 * v[2][1] + w2 * v[2][2];

                const int gr = satS16(satS16(accR >> 3) + static_cast<int>(dR[l]));
                const int sr = satS16(((p >> 1) & 0x7C00) + gr);
                const int gg = satS16(satS16(accG >> 4) + static_cast<int>(dG[l]));
                const int sg = satS16((((p << 4) & 0xFFFF) & 0x7E00) + gg);
                const int gb = satS16(satS16(accB >> 3) + static_cast<int>(dB[l]));
                const int sb = satS16((((p << 10) & 0xFFFF) & 0x7C00) + gb);

                px[blk * 8 + l] = static_cast<uint16_t>(((sr & 0x7C00) << 1) | ((sg & 0x7E00) >> 4) | ((sb & 0x7C00) >> 10));
            }
        }
    }

    void bloomRow(uint16_t *px, uint32_t first, uint32_t blocks, const BloomRowIn &in) noexcept
    {
#if PIP3D_SIMD
        alignas(16) int16_t v[3][kBloomStride];
        const uint32_t vec0 = first >> 3;
        const uint32_t vecs = ((first + blocks + 1) >> 3) - vec0 + 1;
        Simd::bloomLerp(&v[0][0] + vec0 * 8, in.a + vec0 * 8, in.b + vec0 * 8, in.c + vec0 * 8, vecs, kBloomChannel * 2, kBloomStride * 2,
                        kVectors.vertical[in.f]);
        Simd::bloomAdd(px, blocks, &v[0][first], &v[1][first], &v[2][first], kVectors.k, kVectors.dR[in.y & 3], kVectors.dG[in.y & 3],
                       kVectors.dB[in.y & 3]);
#else
        bloomRowRef(px, first, blocks, in);
#endif
    }

    PIP3D_NOINLINE void bloomChunk(const BloomJob &job, uint16_t *band, int chunk, int bandTop) noexcept
    {
        const int cr = chunk >> 1;
        const uint32_t first = job.first[cr];
        const uint32_t last = job.last[cr];
        if (first > last)
            return;

        BloomRowIn in;
        in.a = job.lines + cr * kBloomStride;
        in.b = in.a + kBloomStride;
        in.c = in.b + kBloomStride;
        const uint32_t blocks = last - first + 1;
        for (int k = 0; k < kPostChunkRows; ++k)
        {
            const int y = chunk * kPostChunkRows + k;
            in.f = ((chunk & 1) ? 4 : 0) + k;
            in.y = bandTop + y;
            bloomRow(band + static_cast<size_t>(y) * SURFACE_WIDTH + first * kBloomCell, first, blocks, in);
        }
    }
}
