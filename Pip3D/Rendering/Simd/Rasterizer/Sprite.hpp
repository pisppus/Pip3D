#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Math/Color.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_sprite_key_mask(uint16_t *out, const uint16_t *zl, const uint16_t *line, uint32_t blocks, uint32_t key);
    void pip3d_sprite_tint(uint16_t *line, uint32_t blocks, const uint16_t *lanes, const uint16_t *dv);
    void pip3d_sprite_store(uint16_t *fb, uint16_t *zb, const uint16_t *line, const uint16_t *zl, uint32_t blocks);
    void pip3d_sprite_store_key(uint16_t *fb, uint16_t *zb, const uint16_t *line, const uint16_t *zl, uint32_t blocks,
                                uint16_t key);
    void pip3d_sprite_alpha(uint16_t *fb, const uint16_t *zb, const uint16_t *line, const uint16_t *zl, uint32_t blocks,
                            uint32_t a, const uint16_t *dv);
    void pip3d_sprite_add(uint16_t *fb, const uint16_t *zb, const uint16_t *line, const uint16_t *zl, uint32_t blocks,
                          uint32_t a, const uint16_t *dv);
}

namespace pip3D::Simd
{
    struct Dither8
    {
        alignas(16) uint16_t row[4][8];
        constexpr Dither8() : row()
        {
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 8; ++x)
                    row[y][x] = kDitherMatrix8[y][x];
        }
    };
    alignas(16) inline const Dither8 kSpriteDither PIP3D_FAST_DATA{};

    PIP3D_FORCE_INLINE const uint16_t *spriteDither(int screenRow) noexcept
    {
        return kSpriteDither.row[screenRow & 3];
    }

    PIP3D_FORCE_INLINE void spriteTint(uint16_t *__restrict__ line, uint32_t blocks,
                                       const uint16_t *__restrict__ lanes, const uint16_t *dv) noexcept
    {
        pip3d_sprite_tint(line, blocks, lanes, dv);
    }

    PIP3D_FORCE_INLINE void spriteKeyMask(uint16_t *out, const uint16_t *zl, const uint16_t *__restrict__ line,
                                          uint32_t blocks, uint16_t key) noexcept
    {
        pip3d_sprite_key_mask(out, zl, line, blocks, key);
    }

    PIP3D_FORCE_INLINE void spriteStore(uint16_t *__restrict__ fb, uint16_t *__restrict__ zb,
                                        const uint16_t *__restrict__ line, const uint16_t *__restrict__ zl,
                                        uint32_t blocks) noexcept
    {
        pip3d_sprite_store(fb, zb, line, zl, blocks);
    }

    PIP3D_FORCE_INLINE void spriteStoreKey(uint16_t *__restrict__ fb, uint16_t *__restrict__ zb,
                                           const uint16_t *__restrict__ line, const uint16_t *__restrict__ zl,
                                           uint32_t blocks, uint16_t key) noexcept
    {
        pip3d_sprite_store_key(fb, zb, line, zl, blocks, key);
    }

    PIP3D_FORCE_INLINE void spriteAlpha(uint16_t *__restrict__ fb, const uint16_t *__restrict__ zb,
                                        const uint16_t *__restrict__ line, const uint16_t *__restrict__ zl,
                                        uint32_t blocks, uint32_t a, const uint16_t *dv) noexcept
    {
        pip3d_sprite_alpha(fb, zb, line, zl, blocks, a, dv);
    }

    PIP3D_FORCE_INLINE void spriteAdd(uint16_t *__restrict__ fb, const uint16_t *__restrict__ zb,
                                      const uint16_t *__restrict__ line, const uint16_t *__restrict__ zl,
                                      uint32_t blocks, uint32_t a, const uint16_t *dv) noexcept
    {
        pip3d_sprite_add(fb, zb, line, zl, blocks, a, dv);
    }
}

#endif
