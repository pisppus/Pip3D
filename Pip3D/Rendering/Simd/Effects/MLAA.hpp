#pragma once

#define AAP_TS 0
#define AAP_TW 16
#define AAP_K 32
#define AAP_KQ 96
#define AAP_WL 128
#define AAP_WH 144

#define AAF_PX 0
#define AAF_PL 4
#define AAF_MASK 8
#define AAF_PRM 12
#define AAF_CHUNKS 16
#define AAW_SURF ((PIP3D_SCREEN_WIDTH + 31) & ~31)
#if (AAW_SURF / 32 + 1) > 16
#define AAMW (AAW_SURF / 32 + 1)
#else
#define AAMW 16
#endif
#define AAM_WT (AAMW * 4)
#define AAM_SL (AAMW * 8)
#define AAM_WL (AAMW * 12)
#define AAF_PLANE (((16 + AAW_SURF / 2 + 255) / 256) * 256)

#define AAZ_DST 0
#define AAZ_SRC 4
#define AAZ_SV 8
#define AAZ_W 12
#define AAZ_D8 16
#define AAZ_GROUPS 20
#define AAZ_K 24
#define AAZ_STEP 28

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"

namespace pip3D::detail
{
    constexpr int aaSliceRows(int bandRows) noexcept
    {
        int best = 8;
        for (int r = 8; r <= 56 && r <= bandRows; r += 8)
            if (bandRows % r == 0)
                best = r;
        return best;
    }

    inline constexpr int kAaWidth = SURFACE_WIDTH;
    inline constexpr int kAaBandRows = SCREEN_BAND_HEIGHT;
    inline constexpr int kAaRows = aaSliceRows(SCREEN_BAND_HEIGHT);
    inline constexpr int kAaPad = 16;
    inline constexpr int kAaPlane = ((kAaPad + kAaWidth / 2 + 255) / 256) * 256;
    inline constexpr int kAaChunks = kAaWidth / 16;

    struct alignas(16) AaParams
    {
        int8_t ts[16];
        int8_t tw[16];
        int8_t k32[16];
        int8_t k1f[16];
        int8_t k07[16];
        int8_t k04[16];
        int8_t kc0[16];
        int8_t kc2[16];
        int8_t wl[16];
        int8_t wh[16];

        constexpr explicit AaParams(int lv) : ts(), tw(), k32(), k1f(), k07(), k04(), kc0(), kc2(), wl(), wh()
        {
            for (int i = 0; i < 16; ++i)
            {
                ts[i] = static_cast<int8_t>(lv);
                tw[i] = static_cast<int8_t>(lv / 2 > 3 ? lv / 2 : (lv < 3 ? lv : 3));
                k32[i] = 32;
                k1f[i] = 0x1F;
                k07[i] = 7;
                k04[i] = 4;
                kc0[i] = static_cast<int8_t>(192);
                kc2[i] = 127;
                const int w = -(1 << (i & 7));
                if (i < 8)
                    wl[i] = static_cast<int8_t>(w);
                else
                    wh[i] = static_cast<int8_t>(w);
            }
        }
    };

    inline constexpr int kAaMaskWords = AAMW;

    struct AaMaskRow
    {
        uint32_t sT[kAaMaskWords];
        uint32_t wT[kAaMaskWords];
        uint32_t sL[kAaMaskWords];
        uint32_t wL[kAaMaskWords];
    };

    struct AaFlagArgs
    {
        const uint16_t *px;
        int8_t *pl;
        uint8_t *mask;
        const AaParams *prm;
        uint32_t chunks;
    };

    static_assert(offsetof(AaParams, ts) == AAP_TS && offsetof(AaParams, tw) == AAP_TW && offsetof(AaParams, k32) == AAP_K &&
                      offsetof(AaParams, k1f) == AAP_K + 16 && offsetof(AaParams, k07) == AAP_K + 32 && offsetof(AaParams, k04) == AAP_K + 48 &&
                      offsetof(AaParams, kc0) == AAP_KQ && offsetof(AaParams, kc2) == AAP_KQ + 16 && offsetof(AaParams, wl) == AAP_WL &&
                      offsetof(AaParams, wh) == AAP_WH,
                  "the kernel reads these offsets");
#if PIP3D_SIMD
    static_assert(offsetof(AaFlagArgs, px) == AAF_PX && offsetof(AaFlagArgs, pl) == AAF_PL && offsetof(AaFlagArgs, mask) == AAF_MASK &&
                      offsetof(AaFlagArgs, prm) == AAF_PRM && offsetof(AaFlagArgs, chunks) == AAF_CHUNKS &&
                      kAaPlane == AAF_PLANE && offsetof(AaMaskRow, wT) == AAM_WT && offsetof(AaMaskRow, sL) == AAM_SL &&
                      offsetof(AaMaskRow, wL) == AAM_WL,
                  "the kernel reads these offsets");
#endif

    struct AaZArgs
    {
        uint16_t *dst;
        const uint16_t *src;
        uint16_t *sv;
        const int32_t *w;
        int32_t d8;
        uint32_t groups;
        const uint16_t *k;
        int32_t step;
    };

    void aaFlagsRef(const AaFlagArgs &args) noexcept;

    struct AaScratch;
    AaScratch *aaCreate() noexcept;
    void aaDestroy(AaScratch *mem) noexcept;
    size_t aaScratchSize() noexcept;
    void aaBand(AaScratch &mem, uint16_t *band, int level, int bandY, const uint16_t *z = nullptr) noexcept;
    using AaBandFn = void (*)(AaScratch &, uint16_t *, int, int, const uint16_t *) noexcept;
    extern AaBandFn g_aaBand;
}

#if PIP3D_SIMD

extern "C" void pip3d_aa_flags(const pip3D::detail::AaFlagArgs *args);
extern "C" void pip3d_aa_zrow(const pip3D::detail::AaZArgs *args);
extern "C" uint32_t pip3d_aa_zany(const uint16_t *z, uint32_t blocks);

namespace pip3D::Simd
{
    PIP3D_FORCE_INLINE void aaFlags(const detail::AaFlagArgs &args) noexcept { pip3d_aa_flags(&args); }
    PIP3D_FORCE_INLINE void aaZRow(const detail::AaZArgs &args) noexcept { pip3d_aa_zrow(&args); }
    PIP3D_FORCE_INLINE bool aaZAny(const uint16_t *z, uint32_t blocks) noexcept { return pip3d_aa_zany(z, blocks) != 0; }
}

#endif
#endif
