#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Image.hpp"
namespace pip3D
{
    namespace Bake
    {
        template <typename Row>
        void eachRow(uint32_t rows, Row row)
        {
            std::atomic<uint32_t> next{0};
            std::vector<std::thread> workers(rows < 32 ? 0 : std::thread::hardware_concurrency());
            const auto work = [&] {
                for (uint32_t y; (y = next.fetch_add(1)) < rows;)
                    row(y);
            };
            for (std::thread &w : workers)
                w = std::thread(work);
            work();
            for (std::thread &w : workers)
                w.join();
        }

        struct DenoiseGuide
        {
            std::vector<Vector3> position, normal;
            std::vector<uint8_t> cover;
            std::vector<float> variance;
        };

        inline void denoise(std::vector<Vector3> &image, DenoiseGuide &guide, uint32_t width, uint32_t height, uint32_t passes,
                            float texel)
        {
            static constexpr float kKernel[3] = {3.0f / 8.0f, 1.0f / 4.0f, 1.0f / 16.0f};
            std::vector<Vector3> out(image.size());
            std::vector<float> spread(image.size());
            const auto around = [&](uint32_t x, uint32_t y) {
                float sum = 0.0f, weight = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const uint32_t ax = x + static_cast<uint32_t>(dx), ay = y + static_cast<uint32_t>(dy);
                        if (ax >= width || ay >= height || !guide.cover[static_cast<size_t>(ay) * width + ax])
                            continue;
                        const float w = (dx ? 1.0f : 2.0f) * (dy ? 1.0f : 2.0f);
                        sum += guide.variance[static_cast<size_t>(ay) * width + ax] * w;
                        weight += w;
                    }
                return sum / weight;
            };
            for (uint32_t pass = 0; pass < passes; ++pass)
            {
                const int step = 1 << pass;
                eachRow(height, [&](uint32_t y) {
                    for (uint32_t x = 0; x < width; ++x)
                    {
                        const size_t i = static_cast<size_t>(y) * width + x;
                        out[i] = image[i];
                        spread[i] = guide.variance[i];
                        if (!guide.cover[i])
                            continue;
                        const Vector3 p = guide.position[i], n = guide.normal[i];
                        const float mine = luma(image[i]);
                        float weight = kKernel[0] * kKernel[0];
                        Vector3 total = image[i] * weight;
                        float sharp = guide.variance[i] * weight * weight;
                        const float noise = 2.5f * std::sqrt(around(x, y)) + 0.004f;
                        for (int dy = -2; dy <= 2; ++dy)
                            for (int dx = -2; dx <= 2; ++dx)
                            {
                                const int ax = static_cast<int>(x) + dx * step, ay = static_cast<int>(y) + dy * step;
                                if ((!dx && !dy) || ax < 0 || ay < 0 || ax >= static_cast<int>(width) || ay >= static_cast<int>(height))
                                    continue;
                                const size_t k = static_cast<size_t>(ay) * width + static_cast<uint32_t>(ax);
                                if (!guide.cover[k])
                                    continue;
                                float facing = std::max(0.0f, std::min(1.0f, n.dot(guide.normal[k])));
                                for (int q = 0; q < 5; ++q)
                                    facing *= facing;
                                if (facing < 1e-3f)
                                    continue;
                                const Vector3 offset = guide.position[k] - p;
                                const float reach = texel * static_cast<float>(step) * (std::sqrt(static_cast<float>(dx * dx + dy * dy)) + 1.0f);
                                const float away = std::max(std::sqrt(offset.lengthSquared()) / (reach * 2.0f) - 1.0f, 0.0f);
                                const float unlike = std::fabs(luma(image[k]) - mine) / (noise + 0.04f * mine);
                                const float w = kKernel[std::abs(dx)] * kKernel[std::abs(dy)] * facing *
                                                std::exp(-std::fabs(offset.dot(n)) / (texel * 1.5f) - away - unlike);
                                total += image[k] * w;
                                weight += w;
                                sharp += guide.variance[k] * w * w;
                            }
                        out[i] = total * (1.0f / weight);
                        spread[i] = sharp / (weight * weight);
                    }
                });
                image.swap(out);
                guide.variance.swap(spread);
            }
        }

        inline void dilate(std::vector<Vector3> &image, std::vector<uint8_t> cover, uint32_t width, uint32_t height, uint32_t passes)
        {
            for (uint32_t pass = 0; pass < passes; ++pass)
            {
                std::vector<uint8_t> next = cover;
                bool grew = false;
                for (uint32_t y = 0; y < height; ++y)
                    for (uint32_t x = 0; x < width; ++x)
                    {
                        const size_t i = static_cast<size_t>(y) * width + x;
                        if (cover[i])
                            continue;
                        Vector3 sum;
                        int count = 0;
                        const auto add = [&](size_t k) {
                            if (cover[k])
                            {
                                sum += image[k];
                                ++count;
                            }
                        };
                        if (x)
                            add(i - 1);
                        if (x + 1 < width)
                            add(i + 1);
                        if (y)
                            add(i - width);
                        if (y + 1 < height)
                            add(i + width);
                        if (count)
                        {
                            image[i] = sum * (1.0f / static_cast<float>(count));
                            next[i] = 1;
                            grew = true;
                        }
                    }
                cover.swap(next);
                if (!grew)
                    break;
            }
        }
    }
}
