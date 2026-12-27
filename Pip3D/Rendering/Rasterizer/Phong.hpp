#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Simd/Rasterizer/Phong.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        struct PhongTarget
        {
            uint16_t *frame;
            ZBuffer *zbuf;
            const DisplayConfig *cfg;
            float bandTop;
            Simd::PhongBatch *batch = nullptr;
            Simd::PhongFullBatch *fbatch = nullptr;
        };

        struct PhongFace
        {
            Vector3 world[3];
            Vector3 normal[3];
            float r, g, b;
            Vector3 camPos;
            const Light *lights;
            int lightCount;
        };

        void initFullBatch(Simd::PhongFullBatch &batch, const ::pip3D::detail::shading::PixelEnv &env) noexcept;

        bool fillPhongTable(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                            const float (*normal)[3], const ::pip3D::detail::shading::PixelEnv &env) noexcept;

        bool fillPhongFull(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                           const PhongFace &face, const ::pip3D::detail::shading::PixelEnv *env) noexcept;

        bool fillPhongTableExact(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                 const float (*normal)[3], const ::pip3D::detail::shading::PixelEnv &env) noexcept;
        bool fillPhongFullExact(const PhongTarget &dst, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                const PhongFace &face) noexcept;
    }
}
