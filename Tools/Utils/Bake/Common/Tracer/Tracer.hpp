#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Bvh.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace Gpu
        {
            class Device;
        }

        enum : uint32_t
        {
            kMatAlpha = 1u,
            kMatGlass = 2u,
            kMatBump = 4u,
            kMatTopDown = 8u,
            kMatSource = 16u
        };

        enum : uint32_t
        {
            kLampPoint = 0u,
            kLampSun = 1u,
            kLampRect = 2u,
            kLampSpot = 3u,
            kLampFace = 4u
        };

        struct TraceMap
        {
            uint32_t at = 0, width = 0, height = 0;
        };

        struct TraceMaterial
        {
            uint32_t color[3], flags;
            uint32_t bump[3];
            float depth;
            uint32_t emit[3], tint;
            float metal, rough;
            uint32_t reserved[2];
        };
        static_assert(sizeof(TraceMaterial) == 64);

        struct TraceLamp
        {
            float pos[3] = {};
            float kind = 0.0f;
            float power[3] = {};
            float size = 0.001f;
            float dir[3] = {};
            float angle = 0.0f;
            float u[3] = {};
            float range = 0.0f;
            float v[3] = {};
            float soft = 0.0f;
        };
        static_assert(sizeof(TraceLamp) == 80);

        struct TraceSky
        {
            Vector3 top, horizon, ground;
            float level = 0.0f;
        };

        struct TraceScene
        {
            std::vector<BakeTri> tris;
            std::vector<uint32_t> images;
            std::vector<TraceMaterial> materials;
            std::vector<TraceLamp> lamps;
            TraceSky sky;

            TraceMap image(const uint32_t *rgba, uint32_t width, uint32_t height);
            TraceMap solid(float r, float g, float b);
            uint32_t material(const TraceMap &color, uint32_t flags, uint32_t tint = 0xFFFFFFFFu, const TraceMap &emit = {},
                              const TraceMap &bump = {}, float depth = 0.0f, float metal = 0.0f, float rough = 0.5f);
        };

        struct TracePoint
        {
            uint32_t tri;
            float b1, b2;
            float step[4];
            uint16_t x, y;
            uint32_t layout;
        };

        struct TraceLayout
        {
            uint32_t width = 0, height = 0;
            float texelMeters = 0.05f;
        };

        struct TraceSettings
        {
            uint32_t surfaceSamples = 16;
            uint32_t directSamples = 64;
            uint32_t bounceSamples = 512;
            uint32_t bounces = 16;
            uint32_t denoisePasses = 4;
            float clampIndirect = 6.0f;
        };

        struct TraceResult
        {
            std::vector<Vector3> light, direct, indirect, albedo, emit, normal;
            std::vector<float> alpha;
            std::vector<uint8_t> buried;
        };

        struct TraceProbe
        {
            Vector3 color;
            float sun = 0.0f, sky = 0.0f;
            bool buried = false;
        };

        class Tracer
        {
        public:
            explicit Tracer(const TraceScene &scene);

            const std::string &device() const;
            TraceResult bake(const std::vector<TracePoint> &points, const std::vector<TraceLayout> &layouts, const TraceSettings &settings);
            std::vector<Vector3> view(const std::vector<Vector3> &origins, const std::vector<Vector3> &directions, const TraceSettings &settings);
            std::vector<Vector3> shade(const Vector3 &origin, const std::vector<Vector3> &directions, float pixel, uint32_t samples, float exposure,
                                       float knee, const Vector3 &ambient);
            std::vector<Vector3> glossy(const std::vector<TracePoint> &points, const Vector3 &eye, const TraceSettings &settings);
            std::vector<TraceProbe> probes(const std::vector<Vector3> &at, float cell, uint32_t samples, const TraceSettings &settings);
            std::vector<uint8_t> blocked(const std::vector<Vector3> &from, const std::vector<Vector3> &to);

        private:
            struct Pass
            {
                uint32_t mode, samples, perDispatch, stride;
                uint32_t bounces = 0;
                float limit = 0.0f;
                const char *label = nullptr;
                float exposure = 1.0f, knee = 0.3f;
                Vector3 eye, ambient;
            };
            std::vector<float> run(const std::vector<float> &items, uint32_t count, const Pass &pass);
            std::vector<float> place(const std::vector<TracePoint> &points, const std::vector<TraceLayout> &layouts) const;
            static std::vector<float> rays(const std::vector<Vector3> &from, const std::vector<Vector3> &to, float width = 0.0f);
            static std::vector<Vector3> mean(const std::vector<float> &sums);

            const TraceScene &scene_;
            std::vector<uint32_t> order_, place_;
            std::vector<float> nodes_, tris_;
            std::shared_ptr<Gpu::Device> gpu_;
        };
    }
}
