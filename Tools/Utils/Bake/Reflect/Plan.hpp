#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <Pip3D.hpp>
#include "Reflect/Reflect.hpp"
#include "Common/Bvh.hpp"
namespace pip3D
{
    namespace Reflect
    {
        struct Receiver
        {
            MeshInstance *inst = nullptr;
            uint32_t index = 0;
            float amount = 0.0f;
            Vector3 mn, mx, center;
            float radius = 0.0f;
            bool planar = false;
            Vector3 normal = Vector3(0.0f, 1.0f, 0.0f);
            Vector3 wanted;
            uint32_t size = 64;
        };

        struct ProbePlan
        {
            std::string name;
            Vector3 pos;
            uint32_t size = 0;
            bool wantBox = true;
            bool hasBox = false;
            float box[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
            bool fixedPos = false;
            std::vector<uint32_t> receivers;
        };

        void collectWorldTris(const std::vector<MeshInstance *> &instances, std::vector<Bake::BakeTri> &out);

        std::vector<Receiver> findReceivers(const std::vector<MeshInstance *> &instances, const Bake::BakeBVH &bvh);

        std::vector<ProbePlan> planProbes(std::vector<Receiver> &receivers, const Config &cfg, const Bake::BakeBVH &bvh);
    }
}
