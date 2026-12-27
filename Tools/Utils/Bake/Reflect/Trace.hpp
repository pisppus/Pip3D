#pragma once

#include <cstdint>
#include <vector>

#include <Pip3D.hpp>
#include "Reflect/Reflect.hpp"
namespace pip3D
{
    namespace Reflect
    {
        bool traceCube(Renderer &r, const std::vector<MeshInstance *> &instances, const Config &cfg, const Vector3 &pos, uint32_t size, std::vector<uint16_t> &out);
    }
}
