#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Common/Env.hpp"
#include "Reflect/Capture.hpp"
#include "Reflect/Export.hpp"
#include "Reflect/Plan.hpp"
#include "Reflect/Trace.hpp"
#include "Reflect/Reflect.hpp"

namespace pip3D
{
    namespace Reflect
    {
        namespace fs = std::filesystem;
        void configureFromEnv(Config &cfg)
        {
            const Bake::EnvReader env("PIP3D_REFLECT_");
            env.read("SIZE", cfg.size, 1u, 0xFFFFFFFFu);
            env.read("MAXSIZE", cfg.maxSize, 1u, 0xFFFFFFFFu);
            env.read("BOUNCES", cfg.bounces, 1u, 0xFFFFFFFFu);
            env.read("SAMPLES", cfg.samples, 1u, 0xFFFFFFFFu);
            env.read("TRACED", cfg.traced);
            env.read("BOX", cfg.box);
            env.read("MERGE", cfg.mergeDist, 0.0f, 1e30f);
            env.read("OUT", cfg.outDir);
            env.read("SCENE", cfg.sceneName);
        }

        namespace
        {
            bool inside(const Receiver &r, const Vector3 &p)
            {
                const float m = 0.05f + 0.03f * r.radius;
                return p.x > r.mn.x - m && p.x < r.mx.x + m && p.y > r.mn.y - m && p.y < r.mx.y + m &&
                       p.z > r.mn.z - m && p.z < r.mx.z + m;
            }

            std::string identifier(std::string s)
            {
                for (char &c : s)
                    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
                        c = '_';
                if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0])))
                    s.insert(s.begin(), 'S');
                return s;
            }
        }

        int run(Renderer &r, std::vector<MeshInstance *> &instances, const Config &cfg)
        {
            const auto t0 = std::chrono::steady_clock::now();
            Bake::restoreConsole();
            const std::string scene = identifier(cfg.sceneName);
            if (!cfg.traced && !cfg.renderFrame)
            {
                Bake::complain("Config::renderFrame is not set");
                return 1;
            }

            std::vector<Bake::BakeTri> tris;
            collectWorldTris(instances, tris);
            const Bake::BakeBVH bvh(tris);
            Bake::say("Reflect '\033[1m%s\033[0m': %zu triangles in the scene", scene.c_str(),
                      tris.size());

            std::vector<Receiver> receivers = findReceivers(instances, bvh);
            if (receivers.empty())
            {
                Bake::complain("No reflective instances: call inst->setReflect(amount) in the demo before the bake.");
                return 1;
            }
            std::vector<ProbePlan> plans = planProbes(receivers, cfg, bvh);

            for (const Receiver &rc : receivers)
                std::printf("  #%-3u %s  reflect %.2f  size %3u  extent (%.1f x %.1f x %.1f)  probe at (%.2f, %.2f, %.2f)\n",
                            rc.index, rc.planar ? "plane " : "volume", rc.amount, rc.size, rc.mx.x - rc.mn.x,
                            rc.mx.y - rc.mn.y, rc.mx.z - rc.mn.z, rc.wanted.x, rc.wanted.y, rc.wanted.z);
            Bake::say("%zu reflective instance(s) -> %zu probe(s)", receivers.size(), plans.size());
            size_t flashBytes = 0;
            for (size_t i = 0; i < plans.size(); ++i)
            {
                const ProbePlan &p = plans[i];
                flashBytes += static_cast<size_t>(6) * p.size * p.size * 2;
                std::printf("  [%zu] %-10s %3ux%-3u at (%6.2f, %6.2f, %6.2f)  %s  <-", i, p.name.c_str(), p.size, p.size, p.pos.x,
                            p.pos.y, p.pos.z, p.hasBox ? "box" : "   ");
                for (uint32_t ri : p.receivers)
                    std::printf(" #%u", receivers[ri].index);
                std::printf("\n");
            }

            std::vector<int> probeOf(receivers.size(), -1);
            for (size_t i = 0; i < plans.size(); ++i)
                for (uint32_t ri : plans[i].receivers)
                    probeOf[ri] = static_cast<int>(i);

            std::vector<ProbeResult> results(plans.size());
            std::vector<CubeMap> maps(plans.size());
            for (size_t i = 0; i < plans.size(); ++i)
            {
                results[i].plan = plans[i];
                results[i].data.assign(static_cast<size_t>(6) * plans[i].size * plans[i].size, 0);
                uint32_t shift = 0;
                while ((1u << shift) < plans[i].size)
                    ++shift;
                maps[i].data = results[i].data.data();
                maps[i].shift = static_cast<uint8_t>(shift);
                for (int k = 0; k < 9; ++k)
                    maps[i].box[k] = plans[i].box[k];
            }

            struct Saved
            {
                float amount;
                const CubeMap *map;
            };
            std::vector<Saved> saved(receivers.size());
            for (size_t k = 0; k < receivers.size(); ++k)
                saved[k] = {receivers[k].inst->reflect(), receivers[k].inst->reflectMap()};

            const uint32_t passes = cfg.traced ? 1u : std::max(1u, cfg.bounces);
            for (uint32_t pass = 0; pass < passes; ++pass)
            {
                for (size_t i = 0; i < plans.size(); ++i)
                {
                    for (size_t k = 0; k < receivers.size(); ++k)
                    {
                        if (pass == 0 || saved[k].amount < cfg.bounceMin)
                            receivers[k].inst->setReflect(0.0f);
                        else
                            receivers[k].inst->setReflect(saved[k].amount, &maps[static_cast<size_t>(probeOf[k])]);
                    }
                    std::vector<MeshInstance *> hidden;
                    for (const Receiver &rc : receivers)
                        if (inside(rc, plans[i].pos))
                        {
                            rc.inst->setVisible(false);
                            hidden.push_back(rc.inst);
                        }

                    std::printf("\033[36m[Pip3D]\033[0m pass %u/%u: %s ... ", pass + 1, passes, plans[i].name.c_str());
                    std::fflush(stdout);
                    const bool ok = cfg.traced ? traceCube(r, instances, cfg, plans[i].pos, plans[i].size, results[i].data)
                                               : captureCube(r, cfg, plans[i].pos, plans[i].size, results[i].data);
                    for (MeshInstance *h : hidden)
                        h->setVisible(true);
                    if (!ok)
                    {
                        std::printf("\033[91mfailed\033[0m\n");
                        return 1;
                    }
                    ++maps[i].stamp;
                    std::printf("done\n");
                }
            }
            for (size_t k = 0; k < receivers.size(); ++k)
                receivers[k].inst->setReflect(saved[k].amount, saved[k].map);

            std::error_code ec;
            fs::create_directories(cfg.outDir, ec);
            for (size_t i = 0; i < results.size(); ++i)
            {
                char path[512];
                std::snprintf(path, sizeof(path), "%s/%s_%s.png", cfg.outDir.c_str(), scene.c_str(), results[i].plan.name.c_str());
                writeCrossPng(path, results[i].plan.size, results[i].data);
            }

            fs::create_directories("main/Reflections", ec);
            const std::string header = "main/Reflections/Reflect" + scene + ".hpp";
            if (!writeHeader(header.c_str(), scene.c_str(), results, receivers, instances.size()))
            {
                Bake::complain("Cannot write %s", header.c_str());
                return 1;
            }

            const float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
            Bake::say("Complete: \033[32m%.1f s\033[0m, %zu probe(s), %.0f KB of flash -> %s", secs,
                      results.size(), flashBytes / 1024.0, header.c_str());
            return 0;
        }
    }
}
