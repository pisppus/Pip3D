#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include <Pip3D.hpp>
#include "Light/Geometry/Unwrap.hpp"
#include "Common/Scene/Data.hpp"

namespace pip3D
{
    namespace Bake
    {
        struct LightMesh
        {
            bool tooFine = false;
            Unwrap map;
        };

        struct LightObject
        {
            std::vector<Vector3> color;
            std::vector<uint8_t> hole;
        };

        struct LightScene
        {
            explicit LightScene(BakeScene &scene) : base(scene) {}

            const LightMesh &meshOf(const BakeObject &object) const { return meshes.at(object.mesh); }
            const Unwrap &mapOf(const BakeObject &object) const { return meshOf(object).map; }
            const Unwrap &mapOfMesh(const BakeMesh *mesh) const { return meshes.at(mesh).map; }
            size_t objectCount() const { return base.objects.size(); }
            const Unwrap &mapAt(size_t i) const { return mapOf(base.objects[i]); }

            BakeScene &base;
            std::map<const BakeMesh *, LightMesh> meshes;
            std::vector<LightObject> objects;
        };

        struct ProbeBake
        {
            Vector3 origin;
            float cell = 0.0f;
            uint32_t dx = 0, dy = 0, dz = 0;
            std::vector<uint16_t> probes;
            Vector3 tint[4];

            bool valid() const { return !probes.empty(); }
        };
    }
}
