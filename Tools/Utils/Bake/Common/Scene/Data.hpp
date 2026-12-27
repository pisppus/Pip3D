#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Tracer/Tracer.hpp"

namespace pip3D
{
    namespace Bake
    {
        struct ToneParams
        {
            float exposure = 1.0f, knee = 0.3f;

            Vector3 operator()(const Vector3 &light) const;
        };

        inline constexpr uint32_t kNoFace = 0xFFFFFFFFu;

        struct BakeMesh
        {
            std::vector<Vector3> positions, normals;
            std::vector<uint32_t> corners, attributes;
            std::vector<float> uv;
            float scale = 0.0f;
            uint32_t key = 0;
        };

        struct BakeObject
        {
            MeshInstance *inst = nullptr;
            size_t index = 0;
            const BakeMesh *mesh = nullptr;
            std::vector<uint32_t> faceTri;
        };

        struct BakeScene
        {
            TraceScene trace;
            std::map<const Mesh *, BakeMesh> meshes;
            std::vector<BakeObject> objects;
            ToneParams tone;
            std::vector<Light> lights;
        };
    }
}
