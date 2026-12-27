#include "Reflect/Trace.hpp"

#include "Common/Image.hpp"
#include "Common/Scene/Collect.hpp"

namespace pip3D
{
    namespace Reflect
    {
        bool traceCube(Renderer &r, const std::vector<MeshInstance *> &instances, const Config &cfg, const Vector3 &pos, uint32_t size, std::vector<uint16_t> &out)
        {
            const Bake::BakeScene scene = Bake::collectScene(r, instances, Bake::CollectOptions(), true);
            if (scene.trace.tris.empty())
                return false;
            std::vector<Vector3> directions;
            const float step = 1.0f / static_cast<float>(size);
            for (int face = 0; face < 6; ++face)
                for (uint32_t y = 0; y < size; ++y)
                    for (uint32_t x = 0; x < size; ++x)
                        directions.push_back(cubeDirection(face, (static_cast<float>(x) + 0.5f) * step, (static_cast<float>(y) + 0.5f) * step));
            const ShadingParams &look = getShading();
            const std::vector<Vector3> colors = Bake::Tracer(scene.trace).shade(pos, directions, 1.6f * step, cfg.samples, scene.tone.exposure, scene.tone.knee, Vector3(look.hemiScale, 2.0f * look.ambientBase, r.getAmbientScale()));
            for (size_t k = 0; k < colors.size(); ++k)
                out[k] = Bake::dither565(colors[k], static_cast<uint32_t>(k % size), static_cast<uint32_t>(k / size % size));
            return true;
        }
    }
}
