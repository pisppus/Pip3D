#pragma once

#include <vector>

#include <Pip3D.hpp>
#include "Common/Scene/Data.hpp"

namespace pip3D
{
    namespace Bake
    {
        struct CollectOptions
        {
            float lampRadius = 0.1f;
            float sunAngularRadius = 0.04f;
        };

        BakeScene collectScene(Renderer &r, const std::vector<MeshInstance *> &instances, const CollectOptions &options = {}, bool visibleEmitters = false);
    }
}
