#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        bool fillGouraud(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2,
                         const float *c0, const float *c1, const float *c2,
                         uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg) noexcept;

        bool fillGouraudPacked(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, float bandTop,
                               uint32_t l0, uint32_t l1, uint32_t l2,
                               uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg, bool behindKnee = false) noexcept;
    }
}
