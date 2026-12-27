#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Console.hpp"
namespace pip3D
{
    namespace Bake
    {
        struct BakeConfig
        {
            float texelsPerMeter = 6.0f;
            std::map<const Mesh *, float> detail;
            float lightmapTolerance = 1.0f;

            bool textures = false;
            float textureTexels = 16.0f;
            uint32_t textureMax = 512;

            uint32_t directSamples = 64;
            uint32_t bounceSamples = 512;
            uint32_t bounces = 16;
            uint32_t denoisePasses = 4;
            float clampIndirect = 6.0f;

            float lampRadius = 0.1f;
            float sunAngularRadius = 0.04f;

            bool probes = true;
            float probeCell = 2.0f;
            AABB probeArea;
            uint32_t probeSamples = 512;

            std::string sceneName = "Scene";
            std::string outDir = "Tools/Output/Bake/Light";
        };

        void configureFromEnv(BakeConfig &cfg);

        int runBake(Renderer &r, std::vector<MeshInstance *> &instances, const BakeConfig &cfg);
    }
}
