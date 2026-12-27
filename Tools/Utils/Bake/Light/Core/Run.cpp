#include <chrono>
#include <cmath>
#include <filesystem>
#include <set>
#include <stdexcept>

#include <PipCore/Platforms/Desktop/Runtime.hpp>
#include <Pip3D.hpp>

#include "Light/Core/BakeConfig.hpp"
#include "Common/Image.hpp"
#include "Light/Encode/Header.hpp"
#include "Common/Scene/Collect.hpp"
#include "Light/Bake/Paint.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr uint32_t kMostSide = 2040;
            constexpr float kMostWaste = 4.0f;

            void clearFolder(const std::filesystem::path &dir)
            {
                std::filesystem::create_directories(dir);
                for (const auto &entry : std::filesystem::directory_iterator(dir))
                    if (entry.path().extension() == ".png")
                        std::filesystem::remove(entry.path());
            }

            void unwrapMeshes(LightScene &scene, const BakeConfig &cfg)
            {
                BakeScene &base = scene.base;
                std::set<const BakeMesh *> lit;
                for (const BakeObject &o : base.objects)
                    lit.insert(o.mesh);
                for (auto &[mesh, m] : base.meshes)
                {
                    if (!lit.contains(&m))
                        continue;
                    LightMesh &light = scene.meshes[&m];
                    const auto detail = cfg.detail.find(mesh);
                    const float texels = (cfg.textures ? cfg.textureTexels : cfg.texelsPerMeter) * (detail == cfg.detail.end() ? 1.0f : detail->second);
                    light.map = unwrap(m.positions, m.corners, {texels * m.scale, cfg.textures ? cfg.textureMax : kMostSide, cfg.textures, cfg.textures ? 0.0f : kMostWaste});
                    light.tooFine = light.map.cells.empty();
                    if (light.tooFine)
                        warn("a mesh of %zu faces is too fine for %.0f texels per metre, it takes the light of the probes", m.corners.size() / 3, static_cast<double>(texels));
                    else if (light.map.texels < 0.9f * texels * m.scale)
                        warn("a mesh of %zu faces gets %.1f texels per metre instead of %.0f, one map holds 65536 texels: split it into parts", m.corners.size() / 3,
                             static_cast<double>(light.map.texels / m.scale), static_cast<double>(texels));
                }
                std::erase_if(base.objects, [&](const BakeObject &o) { return scene.meshes.at(o.mesh).tooFine; });
                scene.objects.assign(base.objects.size(), LightObject());
            }

            void photograph(Renderer &r, const std::vector<MeshInstance *> &instances, const std::string &path)
            {
                r.drawFrame([&](Renderer &to) {
                    for (MeshInstance *m : instances)
                        if (m)
                            to.draw(m);
                });
                const auto &screen = pipcore::desktop::Runtime::instance();
                std::vector<uint16_t> pixels = screen.frame565();
                for (uint16_t &p : pixels)
                    p = static_cast<uint16_t>(p << 8 | p >> 8);
                writePng(path.c_str(), screen.width(), screen.height(), pixels);
            }

            void bake(Renderer &r, const std::vector<MeshInstance *> &instances, const BakeConfig &cfg)
            {
                const auto start = std::chrono::steady_clock::now();
                say("baking the light of \033[1m%s\033[0m", cfg.sceneName.c_str());
                clearFolder(cfg.outDir);
                photograph(r, instances, cfg.outDir + "/Before.png");

                BakeScene scene = collectScene(r, instances, CollectOptions{cfg.lampRadius, cfg.sunAngularRadius});
                if (scene.trace.lamps.empty() && scene.trace.sky.level <= 0.0f)
                    warn("the scene has no light: set the sun, the lamps and the sky before the bake");
                LightScene light(scene);
                unwrapMeshes(light, cfg);
                if (light.objects.empty())
                    throw std::runtime_error("the scene has nothing to bake");

                Tracer tracer(scene.trace);
                paintObjects(light, tracer, cfg);
                const ProbeBake probes = cfg.probes ? bakeProbes(light, tracer, cfg) : ProbeBake();
                const BakedData data = encode(light, probes, cfg);
                writeHeader(light, probes, data, cfg);
                writePreviews(light, probes, data, cfg);
                apply(r, light, probes, data);
                photograph(r, instances, cfg.outDir + "/After.png");
                say("done in %.0f s, previews in %s", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), cfg.outDir.c_str());
            }
        }

        int runBake(Renderer &r, std::vector<MeshInstance *> &instances, const BakeConfig &cfg)
        {
            restoreConsole();
            try
            {
                bake(r, instances, cfg);
                return 0;
            }
            catch (const std::exception &e)
            {
                complain("%s", e.what());
                return g_bakeResult = 1;
            }
        }
    }
}
