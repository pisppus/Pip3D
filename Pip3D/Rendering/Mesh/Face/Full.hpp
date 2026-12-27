#pragma once

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Resources/Lightmap.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#include "Resources/Texture.hpp"

namespace pip3D::detail::mesh
{
    struct Surface
    {
        uint16_t *frame = nullptr;
        ZBuffer *zbuf = nullptr;
        const DisplayConfig *cfg = nullptr;
        float bandTop = 0.0f;
        Rasterizer::detail::TexState **tex = nullptr;
    };

    bool fillSmooth(const Surface &s, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                    const float *c0, const float *c1, const float *c2);

    struct LMCorner
    {
        float u, v;
        float mu, mv;
    };

    bool fillLightmapped(const Surface &s, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                         const LMCorner *c, const Texture *tex, const Lightmap &atlas, float r, float g, float b);
}
