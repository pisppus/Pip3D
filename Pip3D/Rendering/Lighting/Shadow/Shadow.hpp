#pragma once

#include <cstdint>

#include "Camera/Camera.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Math/Color.hpp"
#include "Math/Vector.hpp"
#include "Core/Config.hpp"
#include "Rendering/Lighting/Light.hpp"

namespace pip3D
{
    class MeshInstance;
}

namespace pip3D::detail::shadows
{
    inline constexpr int kMax = PIP3D_MAX_SHADOWS;

    struct Style
    {
        float opacity = 0.7f;
        float softness = 0.4f;
        Color color = BLACK;
        bool autoColor = true;
        float groundY = 0.0f;
        float (*groundFn)(float x, float z) = nullptr;
    };

    struct View
    {
        const ScreenProjector *projector;
        Vector3 eye;
        float zNear;
        float zFar;
        Light light;
        Style style;
        int limit = kMax;
    };

    void beginFrame(const View &view);
    const MeshInstance *addCaster(const MeshInstance &instance);
    void endFrame();
    void idle();
    void drawBand(uint16_t *band, const uint16_t *depth, int bandTop);
    bool isCaster(const MeshInstance &instance);
    void release();
}
