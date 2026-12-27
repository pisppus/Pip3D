#pragma once

#include "Light/Core/BakeConfig.hpp"
#include "Light/Core/Data.hpp"
namespace pip3D
{
    namespace Bake
    {
        void paintObjects(LightScene &scene, Tracer &tracer, const BakeConfig &cfg);
        ProbeBake bakeProbes(const LightScene &scene, Tracer &tracer, const BakeConfig &cfg);
    }
}
