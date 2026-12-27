#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Console.hpp"
namespace pip3D
{
    namespace Reflect
    {
        struct Probe
        {
            const char *name = "probe";
            Vector3 pos;
            uint32_t size = 0;
            bool box = true;
        };

        struct Config
        {
            std::string sceneName = "Scene";
            std::string outDir = "Tools/Output/Bake/Reflect";

            uint32_t size = 0;
            uint32_t maxSize = 256;

            float mergeDist = 6.0f;

            bool box = true;

            bool traced = false;
            uint32_t samples = 192;

            uint32_t bounces = 2;
            float bounceMin = 0.85f;

            float zNear = 0.05f;

            std::vector<Probe> probes;

            std::function<void(Renderer &)> renderFrame;
        };

        void configureFromEnv(Config &cfg);

        int run(Renderer &r, std::vector<MeshInstance *> &instances, const Config &cfg);

        inline int &g_result = Bake::g_bakeResult;
    }
}
