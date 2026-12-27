#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Core/Platform.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Simd/Lighting/Lamps.hpp"
#include "Rendering/Lighting/Blend.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"

namespace pip3D::detail::lamps
{
    constexpr int kBatch = 3;

    PIP3D_FORCE_INLINE int clampPx(float v, int lo, int hi)
    {
        if (v < static_cast<float>(lo))
            return lo;
        if (v > static_cast<float>(hi))
            return hi;
        return static_cast<int>(v);
    }

    struct ZDecode
    {
        uint32_t kneeCode = g_zCurve.kneeCodeI, farQ16 = g_zCurve.farQ16, kneeI = g_zCurve.kneeI, nearMul = g_zCurve.nearMul;

        PIP3D_FORCE_INLINE uint32_t operator()(uint32_t cell) const
        {
            const uint32_t code = cell & kZDepthMask;
            const uint32_t z = likely(code <= kneeCode) ? (code * farQ16 + 32768u) >> 16 : kneeI + (code - kneeCode) * nearMul;
            return z ? z : 1u;
        }
    };

    struct Prism
    {
        float a[3], b[3], c[3], k[3];
        float edge[2], invLead;
    };

    struct Prep
    {
        const Prism *prism;
        float bw, ba1, bgnb, bk0, bc2;
        bool inside, bounded, box, grid;
        int rowBeg, rowEnd, boxArea;
        uint8_t hl[SCREEN_BAND_HEIGHT], hr[SCREEN_BAND_HEIGHT];

        float w, a1, gnb;
        float e0, aScale, bScale;
        uint32_t lr, lg, lb;

        bool spot;
        float sDx, sDy, sDz, ac0;
        float cos2, invRamp, ki, invPower, range2;
        int peak;
    };

    PIP3D_FORCE_INLINE int shapeInt(int u, int peak)
    {
        const int f = (((u * u) >> 10) * (3072 - 2 * u)) >> 10;
        int v = (f * peak) >> 10;
        const int over = std::max(v - 512, 0);
        const int t = std::min(over, 1022);
        v -= (over - t) + ((t * t) >> 11);
        return std::min(v, 1023);
    }

    PIP3D_FORCE_INLINE int distanceTerm(float e, float invPower)
    {
        return std::clamp(static_cast<int>(e * invPower), 0, 1024);
    }

    PIP3D_FORCE_INLINE int shapeLevel(float e, float invPower, int peak)
    {
        return shapeInt(distanceTerm(e, invPower), peak);
    }

    inline void shapeTable(int16_t (*t)[8], int peak)
    {
        const int16_t v[5] = {3072, 512, 1022, 1023, static_cast<int16_t>(std::min(peak, 32767))};
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 8; ++j)
                t[i][j] = v[i];
    }

    PIP3D_FORCE_INLINE int shapeCone(float f)
    {
        const float c = minf(maxf(f, 0.0f), 1.0f);
        return static_cast<int>(c * c * (3.0f - 2.0f * c) * 1024.0f);
    }

    constexpr int kCell = 4;
    constexpr int kNodes = SURFACE_WIDTH / kCell + 1;
    constexpr int kNodePad = (kNodes + 15) & ~7;
    constexpr int kCellRows = SCREEN_BAND_HEIGHT / kCell;
    constexpr int kTile = 8 * kCell;
    constexpr int kRun = PIP3D_LAMP_RUN;
    constexpr int kQChunk = 32;
    constexpr int kTable = 3 * kBatch + 4;

    struct GridLamp
    {
        const Prep *s;
        uint8_t xl[SCREEN_BAND_HEIGHT], xr[SCREEN_BAND_HEIGHT];
        int16_t cellA[kCellRows + 1], cellB[kCellRows + 1];
        alignas(16) int16_t node[2][kNodePad];
    };

    struct Scratch
    {
        GridLamp gl[kBatch];
        uint16_t nodeD[2][kNodePad];
        float nodeQ[kQChunk + 4];
        alignas(4) uint8_t cell[kNodePad];
    };

    struct Pass
    {
        uint16_t *band;
        const uint16_t *depth;
        const uint16_t (*albedo)[8];
        float g, centerX, centerY;
        int bandTop;
        int count;
        int gridCount;
        int phase;
        Scratch *scratch[2];
        uint8_t gridIdx[kBatch];
        Prep lamps[kBatch];
        alignas(16) int16_t shape[kBatch][5][8];
        alignas(16) uint16_t kOne[kBatch][7][8];
        alignas(16) uint16_t kMerge[kTable][8];
    };

    static_assert(sizeof(Scratch) <= 256 + kNodePad * 24 && sizeof(Pass) <= 1296 + SCREEN_BAND_HEIGHT * 6,
                  "the lamp pass keeps its state in one small block, growing with the screen");

    struct Run
    {
        float a, b, db;
        float da, ddb, e0;
        float aq, daq;
    };

    inline void fillTable(uint16_t (*out)[8], const Prep *const *lamp, int n)
    {
        int at = 0;
        const auto put = [&](uint32_t v) {
            for (int j = 0; j < 8; ++j)
                out[at][j] = static_cast<uint16_t>(v);
            ++at;
        };
        for (int i = 0; i < n; ++i)
            put(lamp[i]->lb);
        put(0x1F);
        for (int i = 0; i < n; ++i)
            put(lamp[i]->lg);
        put(0x07FF);
        put(0x07E0);
        for (int i = 0; i < n; ++i)
            put(lamp[i]->lr);
        put(0x7C00);
    }

    constexpr int kAlbedoRows = 12;

    inline void albedoTable(uint16_t (*t)[8], float response, float gain)
    {
        const float a = std::clamp(response, 0.0f, 1.0f);
        const float ag = std::min(a * gain, 12.0f);
        const uint16_t k[3] = {static_cast<uint16_t>(ag * 1057.3f), static_cast<uint16_t>(ag * 2080.8f),
                               static_cast<uint16_t>(ag * 1057.3f)};
        const uint16_t mask[3] = {0x001F, 0x07E0, 0xF800};
        const uint16_t floor = static_cast<uint16_t>((1.0f - a) * 2048.0f + 0.5f);
        for (int c = 0; c < 3; ++c)
        {
            const uint16_t v[4] = {mask[c], k[c], floor, 2048};
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 8; ++j)
                    t[c * 4 + i][j] = v[i];
        }
    }

    PIP3D_FORCE_INLINE void addLamps(const Pass &ps, int count, uint16_t *__restrict__ fb, const uint16_t *__restrict__ lv,
                                     int n, int rowY, const uint16_t (*k)[8], const Prep *const *lamp)
    {
#if PIP3D_SIMD
        Simd::lampAdd(count, fb, lv, static_cast<uint32_t>(n) >> 3, ditherRow10(rowY), &k[0][0], &ps.albedo[0][0]);
#else
        constexpr int kShift[3] = {4, 11, 15};
        for (int i = 0; i < n; ++i)
        {
            const uint32_t t = ditherAt10(i, rowY);
            const uint32_t px = fb[i];
            const uint32_t field[3] = {px & 0x1Fu, px & 0x07E0u, px & 0xF800u};
            uint32_t add[3] = {t, t, t};
            for (int c = 0; c < 3; ++c)
            {
                const uint32_t scale = std::min<uint32_t>(2048u, ps.albedo[c * 4 + 2][0] + ((field[c] * ps.albedo[c * 4 + 1][0]) >> kShift[c]));
                for (int l = 0; l < count; ++l)
                {
                    const uint32_t kc = c == 0 ? lamp[l]->lb : c == 1 ? lamp[l]->lg
                                                                      : lamp[l]->lr;
                    add[c] += kc * ((lv[l * kRun + i] * scale) >> 11);
                }
            }
            fb[i] = static_cast<uint16_t>(screenBlend(px, add[0], add[1], add[2]));
        }
#endif
    }

    bool rowSpan(const Pass &ps, const Prep &s, int ly, int &xL, int &xR);
    void lampRows(const Pass &ps, const Prep &s, int part);
    void lampGrid(const Pass &ps, int part);
}
