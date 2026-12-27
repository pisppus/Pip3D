#include "Light/Encode/Header.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "Common/Image.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            std::string text(const char *format, auto... args)
            {
                char buffer[320];
                std::snprintf(buffer, sizeof(buffer), format, args...);
                return buffer;
            }

            std::string real(float v)
            {
                std::string s = text("%.6g", static_cast<double>(v));
                if (s.find_first_of(".e") == std::string::npos)
                    s += ".0";
                return s + "f";
            }

            std::string real(const Vector3 &v) { return "Vector3(" + real(v.x) + ", " + real(v.y) + ", " + real(v.z) + ")"; }

            class Writer
            {
            public:
                std::string body;
                size_t bytes = 0;

                template <typename T>
                void array(const char *type, const std::string &name, const std::vector<T> &values, int align, size_t perRow, const char *format)
                {
                    body += "        alignas(" + std::to_string(align) + ") inline constexpr " + type + " " + name + "[] = {";
                    for (size_t i = 0; i < values.size(); ++i)
                        body += (i % perRow ? " " : "\n            ") + text(format, static_cast<unsigned>(values[i])) + ",";
                    body += "\n        };\n";
                    bytes += values.size() * sizeof(T);
                }
            };

            void writeMaps(Writer &w, const LightScene &scene, const std::vector<TiledLightmap> &maps, std::string &summary)
            {
                size_t texels = 0;
                uint32_t tiles[5] = {};
                for (size_t i = 0; i < scene.objectCount(); ++i)
                {
                    const Unwrap &map = scene.mapAt(i);
                    const TiledLightmap &t = maps[i];
                    for (int k = 0; k < 5; ++k)
                        tiles[k] += t.count[k];
                    texels += map.cells.size();
                    const std::string n = std::to_string(i);
                    w.array("uint32_t", "lm" + n, t.words, 16, 8, "0x%08X");
                    w.body += text("        inline constexpr Lightmap map%zu = {lm%zu, lm%zu + %u, %u, %u, sizeof(lm%zu) / 4};\n\n", i, i, i,
                                   t.tableWords + t.descs, map.width, map.height, i);
                }
                summary = text(" *   Lightmaps   %zu objects, %zu texels, %.2f KB\n *   Tiles       8x8 texels: %u coarse, %u medium, %u fine, %u full, %u split\n",
                               scene.objectCount(), texels, w.bytes / 1024.0, tiles[0], tiles[1], tiles[2], tiles[3], tiles[4]);
            }

            void writeTextures(Writer &w, const std::vector<BakedImage> &images, std::string &summary)
            {
                for (size_t i = 0; i < images.size(); ++i)
                {
                    const BakedImage &im = images[i];
                    w.array("uint16_t", "texels" + std::to_string(i), im.data, 64, 12, "0x%04X");
                    w.body += text("        inline constexpr Texture texture%zu = {texels%zu, texels%zu + %u, %u, %u, %u, %s, %s};\n\n", i, i, i,
                                   im.width * im.height, im.shiftU, im.shiftV, im.mips, im.cutout ? "true" : "false", im.tiled ? "true" : "false");
                }
                summary = text(" *   Textures    %zu objects with the light painted in, %.2f KB\n", images.size(), w.bytes / 1024.0);
            }

            void writeUvs(Writer &w, const LightScene &scene)
            {
                std::vector<const BakeMesh *> meshes(scene.base.meshes.size());
                for (const auto &[mesh, data] : scene.base.meshes)
                    meshes[data.key] = &data;
                for (const BakeMesh *m : meshes)
                {
                    const auto used = [m](const BakeObject &o) { return o.mesh == m; };
                    if (std::none_of(scene.base.objects.begin(), scene.base.objects.end(), used))
                        continue;
                    const Unwrap &map = scene.mapOfMesh(m);
                    w.body += text("        alignas(4) inline constexpr LightmapUV uv%u[] = {", m->key);
                    for (size_t i = 0; i < map.uv.size(); ++i)
                        w.body += (i % 6 ? " " : "\n            ") + text("{%u, %u},", map.uv[i].u, map.uv[i].v);
                    w.body += "\n        };\n\n";
                    w.bytes += map.uv.size() * sizeof(LightmapUV);
                }
            }

            std::string probeSetup(const ProbeBake &p)
            {
                std::string s = "            static ProbeGrid probes;\n            probes.origin = " + real(p.origin) + ";\n            probes.cellSize = " + real(p.cell) + ";\n";
                s += text("            probes.dimX = %u;\n            probes.dimY = %u;\n            probes.dimZ = %u;\n", p.dx, p.dy, p.dz);
                s += "            probes.bricks = detail::probeBricks;\n            probes.cells = detail::probeCells;\n            probes.palette = detail::probePalette;\n";
                for (int k = 0; k < 4; ++k)
                    s += "            probes.tint[" + std::to_string(k) + "] = " + real(p.tint[k]) + ";\n";
                return s + "            r.setProbes(probes);\n";
            }
        }

        BakedData encode(const LightScene &scene, const ProbeBake &probes, const BakeConfig &cfg)
        {
            BakedData out;
            for (size_t i = 0; i < scene.objectCount(); ++i)
            {
                const BakeObject &o = scene.base.objects[i];
                const LightObject &l = scene.objects[i];
                if (cfg.textures)
                    out.images.push_back(buildImage(scene.mapOf(o), l.color, l.hole));
                else
                    out.maps.push_back(encodeTiles(scene.mapOf(o), l.color, cfg.lightmapTolerance));
            }
            out.probes = packProbes(probes);
            return out;
        }

        void writeHeader(const LightScene &scene, const ProbeBake &probes, const BakedData &data, const BakeConfig &cfg)
        {
            Writer w;
            std::string summary, apply;
            if (cfg.textures)
                writeTextures(w, data.images, summary);
            else
                writeMaps(w, scene, data.maps, summary);
            writeUvs(w, scene);
            for (size_t i = 0; i < scene.objectCount(); ++i)
            {
                const BakeObject &o = scene.base.objects[i];
                apply += text("            if (instances.size() > %zu && instances[%zu])\n                instances[%zu]->%s%zu, detail::uv%u);\n", o.index, o.index, o.index,
                              cfg.textures ? "setBakedTexture(&detail::texture" : "setLightmap(&detail::map", i, o.mesh->key);
            }
            if (probes.valid())
            {
                const size_t before = w.bytes;
                w.array("uint16_t", "probeBricks", data.probes.bricks, 4, 12, "0x%04X");
                w.array("uint8_t", "probeCells", data.probes.cells, 4, 24, "%u");
                w.array("uint16_t", "probePalette", data.probes.palette, 4, 12, "0x%04X");
                summary += text(" *   Probes      %ux%ux%u, %.2f KB\n", probes.dx, probes.dy, probes.dz, (w.bytes - before) / 1024.0);
                apply += probeSetup(probes);
            }
            const std::string path = "main/Lighting/Baked" + cfg.sceneName + ".hpp";
            std::filesystem::create_directories("main/Lighting");
            std::FILE *file = std::fopen(path.c_str(), "wb");
            if (!file)
                throw std::runtime_error("cannot write " + path);
            const std::string head = "/*\n * Pip3D baked light: " + cfg.sceneName + "\n * Generated by Tools/Utils/Bake/Bake.py from " PIP3D_BAKE_APP_NAME ".cpp. Do not edit.\n *\n" + summary +
                                     " *   Use         Baked" + cfg.sceneName + "::apply(r, instances), the list the app gave the baker\n" +
                                     text(" *   Flash       %zu bytes (%.2f KB)\n */\n", w.bytes, w.bytes / 1024.0) +
                                     "#pragma once\n\n#include <Pip3D.hpp>\n\nnamespace pip3D\n{\n    namespace Baked" + cfg.sceneName + "\n    {\n        namespace detail\n        {\n";
            const std::string tail = "        }\n\n        inline void apply(Renderer &r, std::vector<MeshInstance *> &instances)\n        {\n            r.setLightmaps(true);\n" + apply + "        }\n    }\n}\n";
            for (const std::string &part : {head, w.body, tail})
                std::fwrite(part.data(), 1, part.size(), file);
            std::fclose(file);
            say("%s: %zu objects, %.1f KB of flash", path.c_str(), scene.objectCount(), w.bytes / 1024.0);
        }

        void writePreviews(const LightScene &scene, const ProbeBake &probes, const BakedData &data, const BakeConfig &cfg)
        {
            for (size_t i = 0; i < scene.objectCount(); ++i)
            {
                const BakeObject &o = scene.base.objects[i];
                const LightObject &l = scene.objects[i];
                const Unwrap &map = scene.mapOf(o);
                std::vector<uint16_t> pixels;
                if (cfg.textures)
                    for (uint32_t cell = 0; cell < map.cells.size(); ++cell)
                        pixels.push_back(l.hole[cell] ? kHole : dither565(l.color[cell], cell % map.width, cell / map.width));
                else
                    pixels = decodeTiles(data.maps[i], map.width, map.height);
                writePng((cfg.outDir + "/" + std::to_string(o.index) + ".png").c_str(), map.width, map.height, pixels);
            }
            if (!probes.valid())
                return;
            constexpr uint32_t kCell = 6;
            const uint32_t width = probes.dx * kCell, row = probes.dz * kCell + 2;
            std::vector<uint16_t> slices(static_cast<size_t>(width) * row * probes.dy);
            for (uint32_t y = 0; y < probes.dy; ++y)
                for (uint32_t py = 0; py < probes.dz * kCell; ++py)
                    for (uint32_t px = 0; px < width; ++px)
                    {
                        const uint16_t p = probes.probes[(static_cast<size_t>(py / kCell) * probes.dy + y) * probes.dx + px / kCell];
                        const float l = static_cast<float>(p >> 2 & 15) / 15.0f;
                        slices[static_cast<size_t>(y * row + py) * width + px] = dither565(probes.tint[p & 3] * l, px, py);
                    }
            writePng((cfg.outDir + "/Probes.png").c_str(), width, row * probes.dy, slices);
        }

        void apply(Renderer &r, const LightScene &scene, const ProbeBake &probes, const BakedData &data)
        {
            static std::vector<Lightmap> maps;
            static std::vector<Texture> textures;
            static ProbeGrid grid;
            maps.resize(data.maps.size());
            textures.resize(data.images.size());
            for (size_t i = 0; i < scene.objectCount(); ++i)
            {
                const BakeObject &o = scene.base.objects[i];
                const Unwrap &map = scene.mapOf(o);
                if (i < maps.size())
                {
                    const TiledLightmap &t = data.maps[i];
                    maps[i] = {t.words.data(), t.words.data() + t.tableWords + t.descs, static_cast<uint16_t>(map.width), static_cast<uint16_t>(map.height),
                               static_cast<uint32_t>(t.words.size())};
                    o.inst->setLightmap(&maps[i], map.uv.data());
                    continue;
                }
                const BakedImage &im = data.images[i];
                textures[i] = {im.data.data(), im.data.data() + static_cast<size_t>(im.width) * im.height, im.shiftU, im.shiftV, im.mips, im.cutout, im.tiled};
                o.inst->setBakedTexture(&textures[i], map.uv.data());
            }
            r.setLightmaps(true);
            if (!probes.valid())
                return;
            grid.origin = probes.origin;
            grid.cellSize = probes.cell;
            grid.dimX = static_cast<uint16_t>(probes.dx);
            grid.dimY = static_cast<uint16_t>(probes.dy);
            grid.dimZ = static_cast<uint16_t>(probes.dz);
            grid.bricks = data.probes.bricks.data();
            grid.cells = data.probes.cells.data();
            grid.palette = data.probes.palette.data();
            std::copy(std::begin(probes.tint), std::end(probes.tint), std::begin(grid.tint));
            r.setProbes(grid);
        }
    }
}
