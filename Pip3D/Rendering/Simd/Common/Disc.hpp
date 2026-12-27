#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C"
{
    void pip3d_disc_soft_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_disc_glow_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_disc_solid_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_disc_noisy_soft_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_disc_noisy_glow_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_disc_noisy_solid_plain(uint16_t *, uint32_t, const uint16_t *, uint32_t, const uint16_t *);
    void pip3d_addend_plain(uint16_t *line, uint32_t blocks, const uint16_t *c16, const uint16_t *dm8);
    void pip3d_addend_heat(uint16_t *line, uint32_t blocks, const uint16_t *c16, const uint16_t *dm8);
}

namespace pip3D::Simd
{
    template <int Shape>
    PIP3D_FORCE_INLINE void discLevels(uint16_t *__restrict__ line, uint32_t blocks, int kFirst, int rj,
                                       uint32_t gu, uint32_t sw, uint32_t ga) noexcept
    {
        alignas(16) uint16_t sc[8] = {
            static_cast<uint16_t>(rj), static_cast<uint16_t>(gu), static_cast<uint16_t>(ga),
            static_cast<uint16_t>(kFirst), 1024u, 0u, 0u, 0u};
        if constexpr (Shape == 0)
            pip3d_disc_soft_plain(line, blocks, sc, sw, nullptr);
        else if constexpr (Shape == 1)
            pip3d_disc_glow_plain(line, blocks, sc, sw, nullptr);
        else
            pip3d_disc_solid_plain(line, blocks, sc, sw, nullptr);
    }

    template <int Shape>
    PIP3D_FORCE_INLINE void discLevelsNoisy(uint16_t *__restrict__ line, uint32_t blocks, int kFirst,
                                            int rj, uint32_t gu, uint32_t sw, uint32_t ga, int off1,
                                            uint32_t freq1, int off2, uint32_t freq2, uint32_t warp,
                                            uint32_t erode) noexcept
    {
        alignas(16) uint16_t sc[16] = {
            static_cast<uint16_t>(rj), static_cast<uint16_t>(gu), static_cast<uint16_t>(off2),
            static_cast<uint16_t>(freq2), static_cast<uint16_t>(warp), static_cast<uint16_t>(off1),
            static_cast<uint16_t>(freq1), static_cast<uint16_t>(erode), static_cast<uint16_t>(erode >> 1),
            static_cast<uint16_t>(ga), static_cast<uint16_t>(kFirst), 1024u, 0u, 0u, 0u, 0u};
        if constexpr (Shape == 0)
            pip3d_disc_noisy_soft_plain(line, blocks, sc, sw, nullptr);
        else if constexpr (Shape == 1)
            pip3d_disc_noisy_glow_plain(line, blocks, sc, sw, nullptr);
        else
            pip3d_disc_noisy_solid_plain(line, blocks, sc, sw, nullptr);
    }

    template <bool Heat = false>
    PIP3D_FORCE_INLINE void addendPack(uint16_t *__restrict__ line, uint32_t blocks, const uint16_t *c16,
                                       const uint16_t *dm8) noexcept
    {
        if constexpr (Heat)
            pip3d_addend_heat(line, blocks, c16, dm8);
        else
            pip3d_addend_plain(line, blocks, c16, dm8);
    }
}

#endif
