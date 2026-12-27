#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <iterator>

#include "Rendering/Effects/Post/Bloom/Bloom.hpp"

#include "Camera/Camera.hpp"
#include "Rendering/Effects/FX/Glow/Glow.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Color.hpp"

namespace pip3D::detail
{
    struct BloomState
    {
        BloomJob job;
        uint32_t (*cells)[kBloomCellStride];
        uint32_t (*haze)[kBloomHazeStride];
        int16_t (*lines)[kBloomLines][kBloomStride];
        alignas(16) uint32_t stale[kBloomStaleSlots][kBloomCellStride];
        alignas(16) uint32_t tmpA[2][kBloomPartNodes + 8];
        alignas(16) uint32_t tmpB[2][kBloomPartNodes + 8];
        alignas(16) uint32_t tmpC[2][kBloomPartNodes + 8];
        alignas(16) uint16_t kv[9][8];
        uint8_t knee[256];
        uint64_t fresh[kBloomFreshWords];
        uint32_t base[3];
        uint32_t scale[3];
        uint8_t shift[3];
        uint32_t lit[2];
        BloomIdx spanLo[2][kBloomBandCells];
        BloomIdx spanHi[2][kBloomBandCells];
        BloomIdx rowLo[kBloomRows];
        BloomIdx rowHi[kBloomRows];
        BloomIdx hazeLo[kBloomHazeRows];
        BloomIdx hazeHi[kBloomHazeRows];
        int8_t shiftX;
        int8_t shiftY;
        uint8_t tiers;
        bool kneeOn;
        uint8_t tierWait[8];
        bool hazeAny;
    };
}

namespace pip3D
{
    using namespace detail;
    namespace
    {
        constexpr size_t kCellBytes = sizeof(uint32_t) * kBloomRows * kBloomCellStride;
        constexpr size_t kHazeBytes = sizeof(uint32_t) * kBloomHazeRows * kBloomHazeStride;
        constexpr int kHalfNodes = kBloomPartNodes / 2 + 4;
        static_assert(kHalfNodes % 4 == 0);
        constexpr int kSplit = kBloomCols / 2;
        constexpr int kMaxPart = kBloomCols - kSplit;
        constexpr int kWideCols = kBloomHazeCols / 2;
        constexpr int kWideRows = kBloomHazeRows / 2;
        constexpr int kWideStride = (kWideCols + 3) & ~3;
        constexpr size_t kLineBytes = std::max(sizeof(int16_t) * 3 * kBloomLines * kBloomStride, sizeof(uint32_t) * (kWideRows + kBloomHazeRows) * kWideStride);

        constexpr int kFloor = 10;
        constexpr int kMaxQ[3] = {31 * 16, 63 * 16, 31 * 16};

        constexpr float kHazeBoost = 3.0f;

        static_assert(kPostChunkRows == 4, "a chunk of rows lies between the same two lines of nodes");

        PIP3D_FORCE_INLINE uint32_t avg2(uint32_t a, uint32_t b) noexcept { return ((a + b + kBloomRound1) >> 1) & kBloomWordMask; }
        PIP3D_FORCE_INLINE uint32_t avg4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) noexcept { return ((a + b + c + d + kBloomRound2) >> 2) & kBloomWordMask; }
        PIP3D_FORCE_INLINE uint32_t near3(uint32_t farV, uint32_t nearV) noexcept { return ((farV + 3u * nearV + kBloomRound2) >> 2) & kBloomWordMask; }

        PIP3D_FORCE_INLINE int imin(int a, int b) noexcept { return a < b ? a : b; }
        PIP3D_FORCE_INLINE int imax(int a, int b) noexcept { return a > b ? a : b; }
        PIP3D_FORCE_INLINE int clampRow(int r) noexcept { return r < 0 ? 0 : (r >= kBloomRows ? kBloomRows - 1 : r); }
        PIP3D_FORCE_INLINE int clampCol(int c) noexcept { return c < 0 ? 0 : (c >= kBloomCols ? kBloomCols - 1 : c); }

        struct CollectJob
        {
            const uint16_t *band;
            BloomState *s;
            int row0;
        };

        void collectPart(void *user, int part)
        {
            const CollectJob &j = *static_cast<const CollectJob *>(user);
            BloomState &s = *j.s;
            const int c0 = part ? kSplit : 0;
            const int n = part ? kBloomCols - kSplit : kSplit;
            uint32_t o[3 * kMaxPart];
            const uint32_t base0 = s.base[0], base1 = s.base[1], base2 = s.base[2];
            const uint32_t sh0 = s.shift[0], sh1 = s.shift[1], sh2 = s.shift[2];
            uint32_t lit = 0;
            const bool kneeOn = s.kneeOn;
            const uint8_t *kn = s.knee;
            for (int cr = 0; cr < kBloomBandCells; ++cr)
            {
                const uint16_t *px = j.band + static_cast<size_t>(cr) * kBloomCell * SURFACE_WIDTH + c0 * kBloomCell;
                lit += bloomBright(px, static_cast<uint32_t>(n), s.kv[0], o);
                uint32_t *cells = s.cells[j.row0 + cr] + c0;
                int lo = kBloomNone, hi = 0;
                for (int i = 0; i < n; ++i)
                {
                    const uint32_t r = o[3 * i], gr = o[3 * i + 1], b = o[3 * i + 2];
                    uint32_t word = 0;
                    if ((r ^ base0) | (gr ^ base1) | (b ^ base2))
                    {
                        const uint32_t vr = (r - base0) >> sh0, vg = (gr - base1) >> sh1, vb = (b - base2) >> sh2;
                        word = kneeOn ? (kn[vr & 255u] | (static_cast<uint32_t>(kn[vg & 255u]) << 10) | (static_cast<uint32_t>(kn[vb & 255u]) << 20))
                                      : (vr | (vg << 10) | (vb << 20));
                    }
                    cells[i] = word;
                    if (word)
                    {
                        lo = c0 + i < lo ? c0 + i : lo;
                        hi = c0 + i;
                    }
                }
                s.spanLo[part][cr] = static_cast<BloomIdx>(lo);
                s.spanHi[part][cr] = static_cast<BloomIdx>(hi);
            }
            s.lit[part] = lit;
        }

        void moveRow(uint32_t *dst, const uint32_t *from, int shift) noexcept
        {
            for (int col = 0; col < kBloomCols; ++col)
                dst[col] = from[clampCol(col - shift)];
        }

        void blurRow(uint32_t *row, int cols, int stride) noexcept
        {
            alignas(16) uint32_t left[kBloomStride];
            alignas(16) uint32_t right[kBloomStride];
            std::memset(left, 0, sizeof(uint32_t) * static_cast<size_t>(stride));
            std::memset(right, 0, sizeof(uint32_t) * static_cast<size_t>(stride));
            left[0] = row[0];
            std::memcpy(left + 1, row, sizeof(uint32_t) * static_cast<size_t>(cols - 1));
            std::memcpy(right, row + 1, sizeof(uint32_t) * static_cast<size_t>(cols - 1));
            right[cols - 1] = row[cols - 1];
            bloomTri(row, left, row, right, static_cast<uint32_t>(stride / 4));
        }

        void blurRows(uint32_t *base, int rows, int stride) noexcept
        {
            alignas(16) uint32_t prev[kBloomStride];
            alignas(16) uint32_t cur[kBloomStride];
            std::memcpy(prev, base, sizeof(uint32_t) * static_cast<size_t>(stride));
            for (int i = 0; i < rows; ++i)
            {
                uint32_t *row = base + static_cast<size_t>(i) * stride;
                std::memcpy(cur, row, sizeof(uint32_t) * static_cast<size_t>(stride));
                bloomTri(row, prev, cur, base + static_cast<size_t>(imin(i + 1, rows - 1)) * stride, static_cast<uint32_t>(stride / 4));
                std::memcpy(prev, cur, sizeof(uint32_t) * static_cast<size_t>(stride));
            }
        }

        void buildHaze(BloomState &s) noexcept
        {
            const int sx = s.shiftX, sy = s.shiftY;
            uint32_t any = 0;
            for (int i = 0; i < kBloomHazeRows; ++i)
            {
                const uint32_t *r0 = s.cells[clampRow(2 * i - sy)];
                const uint32_t *r1 = s.cells[clampRow(2 * i + 1 - sy)];
                uint32_t *out = s.haze[i];
                if ((sx | sy) == 0)
                    for (int j = 0; j < kBloomHazeCols; ++j)
                    {
                        out[j] = avg4(r0[2 * j], r0[2 * j + 1], r1[2 * j], r1[2 * j + 1]);
                        any |= out[j];
                    }
                else
                    for (int j = 0; j < kBloomHazeCols; ++j)
                    {
                        const int c0 = clampCol(2 * j - sx), c1 = clampCol(2 * j + 1 - sx);
                        out[j] = avg4(r0[c0], r0[c1], r1[c0], r1[c1]);
                        any |= out[j];
                    }
            }
            s.hazeAny = any != 0;
            if (!s.hazeAny)
                return;

            uint32_t *w0 = reinterpret_cast<uint32_t *>(&s.lines[0][0][0]);
            uint32_t *wv = w0 + kWideRows * kWideStride;
            for (int a = 0; a < kWideRows; ++a)
                for (int b = 0; b < kWideCols; ++b)
                    w0[a * kWideStride + b] = avg4(s.haze[2 * a][2 * b], s.haze[2 * a][2 * b + 1], s.haze[2 * a + 1][2 * b], s.haze[2 * a + 1][2 * b + 1]);
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int a = 0; a < kWideRows; ++a)
                    blurRow(w0 + a * kWideStride, kWideCols, kWideStride);
                blurRows(w0, kWideRows, kWideStride);
            }

            for (int i = 0; i < kBloomHazeRows; ++i)
                blurRow(s.haze[i], kBloomHazeCols, kBloomHazeStride);
            blurRows(&s.haze[0][0], kBloomHazeRows, kBloomHazeStride);

            for (int i = 0; i < kBloomHazeRows; ++i)
            {
                const int a = imin(i >> 1, kWideRows - 1);
                const int far = (i & 1) ? imin(a + 1, kWideRows - 1) : imax(a - 1, 0);
                bloomTri(wv + i * kWideStride, w0 + far * kWideStride, w0 + a * kWideStride, w0 + a * kWideStride, static_cast<uint32_t>(kWideStride / 4));
            }
            for (int i = 0; i < kBloomHazeRows; ++i)
            {
                const uint32_t *v = wv + i * kWideStride;
                uint32_t *out = s.haze[i];
                int lo = kBloomNone, hi = 0;
                for (int j = 0; j < kBloomHazeCols; ++j)
                {
                    const int a = j >> 1;
                    const int far = (j & 1) ? imin(a + 1, kWideCols - 1) : imax(a - 1, 0);
                    const uint32_t word = avg2(out[j], near3(v[far], v[a]));
                    out[j] = word;
                    if (word)
                    {
                        lo = j < lo ? j : lo;
                        hi = j;
                    }
                }
                s.hazeLo[i] = static_cast<BloomIdx>(lo);
                s.hazeHi[i] = static_cast<BloomIdx>(hi);
                for (int j = kBloomHazeCols; j < kBloomHazeStride; ++j)
                    out[j] = out[kBloomHazeCols - 1];
            }
        }

        struct BuildJob
        {
            BloomState *s;
            int r0;
            const uint32_t *rows[kBloomEffRows];
            int rowLo[kBloomEffRows];
            int rowHi[kBloomEffRows];
            int16_t fineP[8];
            int16_t hazeP[8];
            int16_t whiteK[8];
            int lo[2][kBloomLines];
            int hi[2][kBloomLines];
        };

        void buildPart(void *user, int part)
        {
            BuildJob &j = *static_cast<BuildJob *>(user);
            BloomState &s = *j.s;
            const int p0 = part ? kBloomSplit : 0;
            const int p1 = part ? kBloomStride : kBloomSplit;
            uint32_t *tmpA = s.tmpA[part];
            uint32_t *tmpB = s.tmpB[part];
            uint32_t *tmpC = s.tmpC[part];

            for (int line = 0; line < kBloomLines; ++line)
            {
                const int fr = j.r0 - 1 + line;
                const BloomPlanes planes = {&s.lines[0][line][0], &s.lines[1][line][0], &s.lines[2][line][0]};
                std::memset(planes.r + p0, 0, sizeof(int16_t) * static_cast<size_t>(p1 - p0));
                std::memset(planes.g + p0, 0, sizeof(int16_t) * static_cast<size_t>(p1 - p0));
                std::memset(planes.b + p0, 0, sizeof(int16_t) * static_cast<size_t>(p1 - p0));

                int ua = 1000, ub = -1;

                int fl = 1000, fh = -1;
                for (int e = line; e <= line + 2; ++e)
                    if (j.rowLo[e] <= j.rowHi[e])
                    {
                        fl = imin(fl, j.rowLo[e]);
                        fh = imax(fh, j.rowHi[e] + 2);
                    }
                if (fh >= fl)
                {
                    const int a8 = imax(p0, fl & ~7);
                    const int b8 = imin(p1, (fh + 8) & ~7);
                    if (a8 < b8)
                    {
                        const int ca = imax(a8 - 2, 0) & ~3;
                        const int cb = imin(b8, kBloomCellStride);
                        const int len = b8 - ca;
                        const uint32_t steps = static_cast<uint32_t>((cb - ca) / 4);

                        bloomTri(tmpA, j.rows[line] + ca, j.rows[line + 1] + ca, j.rows[line + 2] + ca, steps);
                        for (int k = cb - ca; k < len; ++k)
                            tmpA[k] = tmpA[cb - ca - 1];
                        tmpB[0] = tmpA[0];
                        std::memcpy(tmpB + 1, tmpA, sizeof(uint32_t) * static_cast<size_t>(len - 1));
                        tmpC[0] = tmpC[1] = tmpA[0];
                        std::memcpy(tmpC + 2, tmpA, sizeof(uint32_t) * static_cast<size_t>(len - 2));
                        bloomTri(tmpB, tmpC, tmpB, tmpA, static_cast<uint32_t>(len / 4));
                        bloomNodes({planes.r + a8, planes.g + a8, planes.b + a8}, tmpB + (a8 - ca), static_cast<uint32_t>((b8 - a8) / 8), j.fineP);
                        ua = imin(ua, a8);
                        ub = imax(ub, b8);
                    }
                }

                if (s.hazeAny)
                {
                    const int row = clampRow(fr);
                    const int m = row >> 1;
                    const int mf = (row & 1) ? imin(m + 1, kBloomHazeRows - 1) : imax(m - 1, 0);
                    int wl = 1000, wh = -1;
                    for (const int i : {m, mf})
                        if (s.hazeLo[i] <= s.hazeHi[i])
                        {
                            wl = imin(wl, static_cast<int>(s.hazeLo[i]));
                            wh = imax(wh, static_cast<int>(s.hazeHi[i]));
                        }
                    if (wh >= wl)
                    {
                        const int a8 = imax(p0, (2 * wl) & ~7);
                        const int b8 = imin(p1, (2 * wh + 3 + 8) & ~7);
                        if (a8 < b8)
                        {
                            const int ca = imax((a8 >> 1) - 1, 0) & ~3;
                            const int cb = imin((((b8 - 1) >> 1) | 3) + 1, kBloomHazeStride);
                            const uint32_t *nearRow = s.haze[m];
                            const uint32_t *farRow = s.haze[mf];
                            const uint32_t steps = static_cast<uint32_t>((cb - ca) / 4);

                            bloomTri(tmpA, farRow + ca, nearRow + ca, nearRow + ca, steps);
                            uint32_t *shifted = tmpA + kHalfNodes;
                            shifted[0] = tmpA[0];
                            std::memcpy(shifted + 1, tmpA, sizeof(uint32_t) * static_cast<size_t>(cb - ca - 1));

                            bloomTri(tmpC, tmpA, shifted, shifted, steps);
                            bloomTri(tmpC + kHalfNodes, shifted, tmpA, tmpA, steps);
                            bloomZip(tmpB, tmpC, tmpC + kHalfNodes, steps);
                            for (int k = 2 * (cb - ca); k < b8 - 2 * ca; ++k)
                                tmpB[k] = tmpB[2 * (cb - ca) - 1];
                            bloomNodes({planes.r + a8, planes.g + a8, planes.b + a8}, tmpB + (a8 - 2 * ca), static_cast<uint32_t>((b8 - a8) / 8), j.hazeP);
                            ua = imin(ua, a8);
                            ub = imax(ub, b8);
                        }
                    }
                }

                if (ub > ua && j.whiteK[0] > 0)
                    bloomWhite({planes.r + ua, planes.g + ua, planes.b + ua}, static_cast<uint32_t>((ub - ua) / 8), j.whiteK);

                int first = 1000, last = -1;
                if (ub > ua)
                {
                    uint8_t flags[kBloomStride / 8];
                    const uint32_t groups = static_cast<uint32_t>((ub - ua) / 8);
                    bloomSpan({planes.r + ua, planes.g + ua, planes.b + ua}, groups, flags);
                    for (uint32_t g = 0; g < groups; ++g)
                        if (flags[g])
                        {
                            first = imin(first, ua + 8 * static_cast<int>(g));
                            last = ua + 8 * static_cast<int>(g) + 7;
                        }
                }
                j.lo[part][line] = first;
                j.hi[part][line] = last;
            }
        }
    }

    Bloom::~Bloom()
    {
        release();
    }

    void Bloom::setEnabled(bool on) noexcept
    {
        enabled_ = on;
    }

    bool Bloom::reserve() noexcept
    {
        if (state_)
            return true;
        void *cells = memAllocHot(kCellBytes, 16);
        void *lines = cells ? memAllocHot(kLineBytes, 16) : nullptr;
        void *haze = lines ? memAllocHot(kHazeBytes, 16) : nullptr;
        state_ = haze ? static_cast<BloomState *>(memAllocHot(sizeof(BloomState), 16)) : nullptr;
        if (!state_)
        {
            memFree(haze);
            memFree(lines);
            memFree(cells);
            return false;
        }
        std::memset(state_, 0, sizeof(BloomState));
        kneeBuilt_ = -1.0f;
        std::memset(cells, 0, kCellBytes);
        std::memset(lines, 0, kLineBytes);
        std::memset(haze, 0, kHazeBytes);
        state_->cells = static_cast<uint32_t (*)[kBloomCellStride]>(cells);
        state_->lines = static_cast<int16_t (*)[kBloomLines][kBloomStride]>(lines);
        state_->haze = static_cast<uint32_t (*)[kBloomHazeStride]>(haze);
        std::fill(std::begin(state_->rowLo), std::end(state_->rowLo), kBloomNone);
        std::fill(std::begin(state_->hazeLo), std::end(state_->hazeLo), kBloomNone);
        state_->job.lines = &state_->lines[0][0][0];
        state_->tiers = 0xFF;
        frame_ = 0xFFFFFFFFu;
        haveLast_ = false;
        return true;
    }

    void Bloom::release() noexcept
    {
        if (state_)
        {
            memFree(state_->cells);
            memFree(state_->lines);
            memFree(state_->haze);
        }
        memFree(state_);
        state_ = nullptr;
        haveLast_ = false;
    }

    void Bloom::reset() noexcept
    {
        threshold_ = 0.6f;
        intensity_ = 0.8f;
        radius_ = 0.5f;
        white_ = 0.35f;
        knee_ = 0.4f;
        tint_ = WHITE;
    }

    void Bloom::startFrame(const ScreenProjector &proj, const Vector3 &eye, const Vector3 &forward, const Glow *glow) noexcept
    {
        BloomState &s = *state_;
        bright_ = active();
        const float threshold = bright_ ? threshold_ : 0.0f;
        const float intensity = bright_ ? intensity_ : glow->intensity_ * Glow::kGain;
        const float radius = bright_ ? radius_ : glow->size_;
        const float white = bright_ ? white_ : Glow::kWhite;
        const Color tintColor = bright_ ? tint_ : WHITE;
        frame_ = g_frameStamp;
        std::memset(s.fresh, 0, sizeof(s.fresh));
        s.kneeOn = bright_ && knee_ > 0.0f;
        if (s.kneeOn && kneeBuilt_ != knee_)
        {
            const float k = 0.5f * knee_;
            for (int i = 0; i < 256; ++i)
            {
                const float x = static_cast<float>(i) * (1.0f / 255.0f);
                s.knee[i] = static_cast<uint8_t>(minf(255.0f, 255.0f * x * x * (1.0f + k) * fastReciprocal(x + k) + 0.5f));
            }
            kneeBuilt_ = knee_;
        }

        s.shiftX = 0;
        s.shiftY = 0;
        if (haveLast_ && lastForward_.dot(forward) > 0.6f)
        {
            const Vector3 q = proj.project(eye + lastForward_ * 1000.0f);
            const float dx = q.x - proj.centerX, dy = q.y - proj.centerY;
            if (fabsf(dx) < 0.5f * SCREEN_WIDTH && fabsf(dy) < 0.5f * SCREEN_HEIGHT)
            {
                s.shiftX = static_cast<int8_t>(lroundf(dx * (1.0f / kBloomCell)));
                s.shiftY = static_cast<int8_t>(lroundf(dy * (1.0f / kBloomCell)));
            }
        }
        lastForward_ = forward;
        haveLast_ = true;

        const int t5 = imin(static_cast<int>(lroundf(threshold * 31.0f)), 30);
        const int t6 = imin(static_cast<int>(lroundf(threshold * 63.0f)), 62);
        const int tg = t6 * 32;
        for (int i = 0; i < 8; ++i)
        {
            s.kv[0][i] = 0x001F;
            s.kv[1][i] = static_cast<uint16_t>(t5);
            s.kv[2][i] = 1;
            s.kv[3][i] = 0x07E0;
            s.kv[4][i] = static_cast<uint16_t>(tg);
            s.kv[5][i] = 1;
            s.kv[8][i] = 64;
        }

        const uint32_t bit5 = t5 > 0 ? 31u - static_cast<uint32_t>(countLeadingZeros(static_cast<uint32_t>(t5))) : 0u;
        const uint32_t bit6 = t6 > 0 ? 31u - static_cast<uint32_t>(countLeadingZeros(static_cast<uint32_t>(t6))) : 0u;
        const uint16_t preMask = static_cast<uint16_t>((0xF800u & ~((1u << (11u + bit5)) - 1u)) | (0x07E0u & ~((1u << (5u + bit6)) - 1u)) |
                                                       (0x001Fu & ~((1u << bit5) - 1u)));
        for (int i = 0; i < 8; ++i)
            s.kv[6][i] = preMask;
        if (t5 == 0 || t6 == 0)
            s.tiers = 0;
        const uint32_t base[3] = {static_cast<uint32_t>(64 * t5), static_cast<uint32_t>(64 * tg), static_cast<uint32_t>(64 * t5)};
        const uint32_t range[3] = {static_cast<uint32_t>(31 - t5), static_cast<uint32_t>(2016 - tg), static_cast<uint32_t>(31 - t5)};

        float cut[3];
        for (int c = 0; c < 3; ++c)
        {
            s.base[c] = base[c];
            uint32_t most = 64u * range[c], sh = 0;
            while ((most >> sh) > 255u)
                ++sh;
            s.shift[c] = static_cast<uint8_t>(sh);
            cut[c] = 255.0f * static_cast<float>(1u << sh) / static_cast<float>(most);
        }

        const uint32_t rgb = tintColor.rgb565;
        const float tint[3] = {static_cast<float>((rgb >> 11) & 0x1Fu) * (1.0f / 31.0f), static_cast<float>((rgb >> 5) & 0x3Fu) * (1.0f / 63.0f),
                               static_cast<float>(rgb & 0x1Fu) * (1.0f / 31.0f)};
        for (int c = 0; c < 3; ++c)
        {
            const float gain = static_cast<float>(kMaxQ[c]) * 256.0f / 255.0f * intensity * tint[c] * cut[c];
            fine_[c] = static_cast<int32_t>((1.0f - radius) * gain + 0.5f);
            haze_[c] = static_cast<int32_t>(radius * kHazeBoost * gain + 0.5f);
        }
        whiteK_ = static_cast<int16_t>(lroundf(white * 128.0f));

        if (glow)
        {
            const float ratio = intensity > 0.0f ? glow->intensity_ * Glow::kGain / intensity : 0.0f;
            const float unit[3] = {1.0f / 31.0f, 32.0f / 2016.0f, 1.0f / 31.0f};
            for (int c = 0; c < 3; ++c)
            {
                const float k = ratio / maxf(tint[c], 0.125f) * static_cast<float>(range[c]) * unit[c] /
                                static_cast<float>(1u << s.shift[c]) * 65536.0f;
                glowMul_[c] = static_cast<uint32_t>(minf(k, 4.0f * 65536.0f) + 0.5f);
            }
        }

        if (haze_[0] | haze_[1] | haze_[2])
            buildHaze(s);
        else
            s.hazeAny = false;
    }

    bool Bloom::build(int bandTop) noexcept
    {
        BloomState &s = *state_;
        BloomJob &job = s.job;
        for (int p = 0; p < kBloomBandCells; ++p)
        {
            job.first[p] = 1;
            job.last[p] = 0;
        }

        BuildJob bj;
        bj.s = &s;
        const int r0 = bandTop / kBloomCell;
        bj.r0 = r0;
        bool any = s.hazeAny;
        int slot = 0;
        for (int e = 0; e < kBloomEffRows; ++e)
        {
            const int r = clampRow(r0 - 2 + e);
            const uint32_t *src = s.cells[r];
            int lo = s.rowLo[r], hi = s.rowHi[r];
            if (!((s.fresh[r >> 6] >> (r & 63)) & 1) && (s.shiftX | s.shiftY))
            {
                const int p = r - s.shiftY;
                if (p >= 0 && p < kBloomRows && !((s.fresh[p >> 6] >> (p & 63)) & 1) && slot < kBloomStaleSlots)
                {
                    uint32_t *dst = s.stale[slot++];
                    moveRow(dst, s.cells[p], s.shiftX);
                    src = dst;
                    if (s.rowLo[p] <= s.rowHi[p])
                    {
                        lo = clampCol(s.rowLo[p] + s.shiftX);
                        hi = clampCol(s.rowHi[p] + s.shiftX);
                    }
                    else
                    {
                        lo = kBloomNone;
                        hi = 0;
                    }
                }
                else
                {
                    const int f = r > r0 ? r0 + kBloomBandCells - 1 : r0;
                    src = s.cells[f];
                    lo = s.rowLo[f];
                    hi = s.rowHi[f];
                }
            }
            bj.rows[e] = src;
            bj.rowLo[e] = lo;
            bj.rowHi[e] = hi;
            any = any || lo <= hi;
        }
        if (!any)
            return false;

        for (int c = 0; c < 3; ++c)
        {
            bj.fineP[2 * c] = static_cast<int16_t>(fine_[c]);
            bj.fineP[2 * c + 1] = static_cast<int16_t>(kMaxQ[c]);
            bj.hazeP[2 * c] = static_cast<int16_t>(haze_[c]);
            bj.hazeP[2 * c + 1] = static_cast<int16_t>(kMaxQ[c]);
        }
        bj.fineP[6] = 0;
        bj.hazeP[6] = kFloor;
        bj.fineP[7] = bj.hazeP[7] = 0;
        for (int i = 0; i < 8; ++i)
            bj.whiteK[i] = whiteK_;
        detail::JobSystem::runTwo(&buildPart, &bj);

        bool shown = false;
        for (int p = 0; p < kBloomBandCells; ++p)
        {
            int first = 1000, last = -1;
            for (int q = p; q <= p + 2; ++q)
                for (int part = 0; part < 2; ++part)
                    if (bj.hi[part][q] >= 0)
                    {
                        first = imin(first, bj.lo[part][q]);
                        last = imax(last, bj.hi[part][q]);
                    }
            if (last < 0)
                continue;
            job.first[p] = static_cast<BloomIdx>(imax(first - 2, 0));
            job.last[p] = static_cast<BloomIdx>(imin(last, kBloomCols - 1));
            shown = shown || job.first[p] <= job.last[p];
        }
        return shown;
    }

    void Bloom::inject(const uint16_t *sums, int row0) noexcept
    {
        BloomState &s = *state_;
        const uint16_t *range = sums + 3 * kBloomBandCells * kBloomCols;
        for (int cr = 0; cr < kBloomBandCells; ++cr)
        {
            const int from = imin(range[2 * cr], range[2 * (kBloomBandCells + cr)]);
            const int to = imax(range[2 * cr + 1], range[2 * (kBloomBandCells + cr) + 1]);
            if (from >= to)
                continue;
            const uint16_t *sr = sums + cr * kBloomCols;
            const uint16_t *sg = sr + kBloomBandCells * kBloomCols;
            const uint16_t *sb = sg + kBloomBandCells * kBloomCols;
            uint32_t *cells = s.cells[row0 + cr];
            int lo = s.spanLo[0][cr], hi = s.spanHi[0][cr];
            for (int i = from; i < to; ++i)
            {
                if ((sr[i] | sg[i] | sb[i]) == 0)
                    continue;
                const uint32_t w = cells[i];
                uint32_t r = (w & 1023u) + ((sr[i] * glowMul_[0] + 32768u) >> 16);
                uint32_t g = ((w >> 10) & 1023u) + ((sg[i] * glowMul_[1] + 32768u) >> 16);
                uint32_t b = (w >> 20) + ((sb[i] * glowMul_[2] + 32768u) >> 16);
                r = r > 255u ? 255u : r;
                g = g > 255u ? 255u : g;
                b = b > 255u ? 255u : b;
                const uint32_t word = r | (g << 10) | (b << 20);
                cells[i] = word;
                if (word)
                {
                    lo = i < lo ? i : lo;
                    hi = i > hi ? i : hi;
                }
            }
            s.spanLo[0][cr] = static_cast<BloomIdx>(lo);
            s.spanHi[0][cr] = static_cast<BloomIdx>(hi);
        }
    }

    const BloomJob *Bloom::begin(Renderer &r, uint16_t *band, int bandTop, Glow *glow) noexcept
    {
        const Camera &cam = r.getCamera();
        const ScreenProjector &proj = r.projector_;
        if (!state_ && (failedAt_ == g_frameStamp || !reserve()))
        {
            failedAt_ = g_frameStamp;
            return nullptr;
        }
        if (frame_ != g_frameStamp)
            startFrame(proj, cam.eye, cam.forward(), glow);

        const int row0 = bandTop / kBloomCell;
        const unsigned slot = static_cast<unsigned>(row0 / kBloomBandCells) & 7u;
        const uint32_t tiersOn = (state_->tiers >> slot) & 1u;
        {
            uint32_t *w = reinterpret_cast<uint32_t *>(state_->kv[7]);
            w[0] = state_->base[0];
            w[1] = state_->base[1];
            w[2] = tiersOn;
            w[3] = tiersOn;
        }

        if (bright_)
        {
            CollectJob cj = {band, state_, row0};
            detail::JobSystem::runTwo(&collectPart, &cj);
            if (tiersOn)
            {
                const bool worth = (state_->lit[0] + state_->lit[1]) * 5u < static_cast<uint32_t>(kBloomBandCells * kBloomCols) * 2u && threshold_ > 0.05f;
                state_->tiers = static_cast<uint8_t>((state_->tiers & ~(1u << slot)) | (worth ? 1u << slot : 0u));
                state_->tierWait[slot] = 8;
            }
            else if (--state_->tierWait[slot] == 0 && threshold_ > 0.05f)
                state_->tiers |= static_cast<uint8_t>(1u << slot);
        }
        else
            for (int cr = 0; cr < kBloomBandCells; ++cr)
            {
                std::memset(state_->cells[row0 + cr], 0, sizeof(state_->cells[0]));
                for (int part = 0; part < 2; ++part)
                {
                    state_->spanLo[part][cr] = kBloomNone;
                    state_->spanHi[part][cr] = 0;
                }
            }
        if (glow)
        {
            static_assert(kLineBytes >= (3 * kBloomBandCells * kBloomCols + 4 * kBloomBandCells) * sizeof(uint16_t),
                          "glow sums and their column ranges fit the node lines");
            uint16_t *sums = reinterpret_cast<uint16_t *>(&state_->lines[0][0][0]);
            if (detail::g_glowCollect(*glow, r, band, bandTop, sums))
                inject(sums, row0);
        }
        for (int cr = 0; cr < kBloomBandCells; ++cr)
        {
            state_->rowLo[row0 + cr] = static_cast<BloomIdx>(imin(state_->spanLo[0][cr], state_->spanLo[1][cr]));
            state_->rowHi[row0 + cr] = static_cast<BloomIdx>(imax(state_->spanHi[0][cr], state_->spanHi[1][cr]));
            state_->fresh[(row0 + cr) >> 6] |= uint64_t{1} << ((row0 + cr) & 63);
        }
        return build(bandTop) ? &state_->job : nullptr;
    }
}
