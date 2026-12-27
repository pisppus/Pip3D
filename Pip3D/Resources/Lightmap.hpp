#pragma once

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct alignas(4) LightmapUV
    {
        uint16_t u, v;
    };
    static_assert(sizeof(LightmapUV) == 4);

    struct Lightmap
    {
        const uint32_t *data = nullptr;
        const uint32_t *nodes = nullptr;
        uint16_t width = 0;
        uint16_t height = 0;
        uint32_t words = 0;

        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t tilesX() const noexcept { return ((width - 1u) >> 3) + 1u; }
        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t tilesY() const noexcept { return ((height - 1u) >> 3) + 1u; }

        [[nodiscard]] PIP3D_FORCE_INLINE bool valid() const noexcept
        {
            return data != nullptr && nodes != nullptr && width > 0 && height > 0 && width < 2048 && height < 2048;
        }
    };

    struct ProbeGrid
    {
        Vector3 origin = Vector3(0.0f, 0.0f, 0.0f);
        float cellSize = 4.0f;
        float cellSizeY = 0.0f;
        uint16_t dimX = 0, dimY = 0, dimZ = 0;
        const uint16_t *bricks = nullptr;
        const uint8_t *cells = nullptr;
        const uint16_t *palette = nullptr;
        Vector3 tint[4] = {Vector3(1.0f, 1.0f, 1.0f), Vector3(1.0f, 1.0f, 1.0f), Vector3(1.0f, 1.0f, 1.0f), Vector3(1.0f, 1.0f, 1.0f)};

        [[nodiscard]] PIP3D_FORCE_INLINE bool valid() const noexcept
        {
            return bricks != nullptr && palette != nullptr && dimX > 0 && dimY > 0 && dimZ > 0;
        }

        [[nodiscard]] PIP3D_FORCE_INLINE uint32_t brickCount() const noexcept
        {
            return ((dimX + 3u) >> 2) * ((dimY + 3u) >> 2) * ((dimZ + 3u) >> 2);
        }

        void prepare() noexcept
        {
            bricksX_ = static_cast<uint16_t>((dimX + 3u) >> 2);
            bricksY_ = static_cast<uint16_t>((dimY + 3u) >> 2);
            invCell_ = cellSize > 1e-6f ? fastReciprocal(cellSize) : 0.25f;
            const float cellY = cellSizeY > 0.1f ? cellSizeY : cellSize;
            invCellY_ = cellY > 1e-6f ? fastReciprocal(cellY) : invCell_;
            maxX_ = static_cast<float>(static_cast<int32_t>(dimX) - 1);
            maxY_ = static_cast<float>(static_cast<int32_t>(dimY) - 1);
            maxZ_ = static_cast<float>(static_cast<int32_t>(dimZ) - 1);
        }

        [[nodiscard]] PIP3D_FORCE_INLINE uint16_t probeAt(uint32_t x, uint32_t y, uint32_t z) const noexcept
        {
            const uint32_t b = bricks[((z >> 2) * bricksY_ + (y >> 2)) * bricksX_ + (x >> 2)];
            return palette[(b & 0x8000u) ? (b & 0xFFu) : cells[(b << 6) | ((z & 3u) << 4) | ((y & 3u) << 2) | (x & 3u)]];
        }

        PIP3D_HOT void sample(const Vector3 &pos, float &sunVis, float &skyAO, float &staticLuma, uint8_t &tintIdx) const noexcept
        {
            const float fx = (pos.x - origin.x) * invCell_;
            const float fy = (pos.y - origin.y) * invCellY_;
            const float fz = (pos.z - origin.z) * invCell_;
            const float cx = clamp(fx, 0.0f, maxX_);
            const float cy = clamp(fy, 0.0f, maxY_);
            const float cz = clamp(fz, 0.0f, maxZ_);

            float fade = fx < 0.0f ? -fx : fx - cx;
            const float ofy = fy < 0.0f ? -fy : fy - cy;
            const float ofz = fz < 0.0f ? -fz : fz - cz;
            fade = ofy > fade ? ofy : fade;
            fade = ofz > fade ? ofz : fade;
            fade = fade > 1.0f ? 1.0f : fade;

            const uint32_t x0 = static_cast<uint32_t>(cx), y0 = static_cast<uint32_t>(cy), z0 = static_cast<uint32_t>(cz);
            const uint32_t x1 = x0 + 1u < dimX ? x0 + 1u : x0;
            const uint32_t y1 = y0 + 1u < dimY ? y0 + 1u : y0;
            const uint32_t z1 = z0 + 1u < dimZ ? z0 + 1u : z0;
            const float tx = cx - static_cast<float>(x0);
            const float ty = cy - static_cast<float>(y0);
            const float tz = cz - static_cast<float>(z0);

            uint32_t c1, c2;
            float w0, w1, w2, w3;
            if (tx >= ty)
            {
                if (ty >= tz)
                    c1 = 1, c2 = 3, w0 = 1.0f - tx, w1 = tx - ty, w2 = ty - tz, w3 = tz;
                else if (tx >= tz)
                    c1 = 1, c2 = 5, w0 = 1.0f - tx, w1 = tx - tz, w2 = tz - ty, w3 = ty;
                else
                    c1 = 4, c2 = 5, w0 = 1.0f - tz, w1 = tz - tx, w2 = tx - ty, w3 = ty;
            }
            else if (tx >= tz)
                c1 = 2, c2 = 3, w0 = 1.0f - ty, w1 = ty - tx, w2 = tx - tz, w3 = tz;
            else if (ty >= tz)
                c1 = 2, c2 = 6, w0 = 1.0f - ty, w1 = ty - tz, w2 = tz - tx, w3 = tx;
            else
                c1 = 4, c2 = 6, w0 = 1.0f - tz, w1 = tz - ty, w2 = ty - tx, w3 = tx;

            uint16_t p0, p1, p2, p3;
            const uint32_t bx = x0 >> 2, by = y0 >> 2, bz = z0 >> 2;
            if ((x1 >> 2) == bx && (y1 >> 2) == by && (z1 >> 2) == bz)
            {
                const uint32_t b = bricks[(bz * bricksY_ + by) * bricksX_ + bx];
                if (b & 0x8000u)
                    p0 = p1 = p2 = p3 = palette[b & 0xFFu];
                else
                {
                    const uint8_t *cell = cells + (b << 6);
                    const uint32_t o0 = ((z0 & 3u) << 4) | ((y0 & 3u) << 2) | (x0 & 3u);
                    const uint32_t dx = x1 - x0, dy = (y1 - y0) << 2, dz = (z1 - z0) << 4;
                    const auto step = [&](uint32_t axes) { return ((axes & 1u) ? dx : 0u) + ((axes & 2u) ? dy : 0u) + ((axes & 4u) ? dz : 0u); };
                    p0 = palette[cell[o0]];
                    p1 = palette[cell[o0 + step(c1)]];
                    p2 = palette[cell[o0 + step(c2)]];
                    p3 = palette[cell[o0 + dx + dy + dz]];
                }
            }
            else
            {
                const auto at = [&](uint32_t axes) {
                    return probeAt((axes & 1u) ? x1 : x0, (axes & 2u) ? y1 : y0, (axes & 4u) ? z1 : z0);
                };
                p0 = probeAt(x0, y0, z0);
                p1 = at(c1);
                p2 = at(c2);
                p3 = probeAt(x1, y1, z1);
            }

            if (p0 == p1 && p0 == p2 && p0 == p3)
            {
                sunVis = static_cast<float>((p0 >> 11) & 0x1F) * (1.0f / 31.0f);
                skyAO = static_cast<float>((p0 >> 6) & 0x1F) * (1.0f / 31.0f);
                staticLuma = static_cast<float>((p0 >> 2) & 0x0F) * (1.0f / 15.0f);
            }
            else
            {
                const auto mix = [&](int shift, uint32_t mask) {
                    return static_cast<float>((p0 >> shift) & mask) * w0 + static_cast<float>((p1 >> shift) & mask) * w1 +
                           static_cast<float>((p2 >> shift) & mask) * w2 + static_cast<float>((p3 >> shift) & mask) * w3;
                };
                sunVis = mix(11, 0x1Fu) * (1.0f / 31.0f);
                skyAO = mix(6, 0x1Fu) * (1.0f / 31.0f);
                staticLuma = mix(2, 0x0Fu) * (1.0f / 15.0f);
            }
            tintIdx = static_cast<uint8_t>(p0 & 3u);

            if (fade > 0.0f)
            {
                sunVis += (1.0f - sunVis) * fade;
                skyAO += (1.0f - skyAO) * fade;
                staticLuma *= 1.0f - fade;
            }
        }

        PIP3D_FORCE_INLINE void sampleWithTint(const Vector3 &pos, float &sunVis, float &skyAO, float &staticR, float &staticG,
                                               float &staticB) const noexcept
        {
            float luma;
            uint8_t ti;
            sample(pos, sunVis, skyAO, luma, ti);
            staticR = tint[ti].x * luma;
            staticG = tint[ti].y * luma;
            staticB = tint[ti].z * luma;
        }

    private:
        float invCell_ = 0.25f, invCellY_ = 0.25f;
        float maxX_ = 0.0f, maxY_ = 0.0f, maxZ_ = 0.0f;
        uint16_t bricksX_ = 0, bricksY_ = 0;
    };
}
