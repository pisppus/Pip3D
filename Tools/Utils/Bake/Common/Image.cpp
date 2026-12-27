#include "Common/Image.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr int kSide = 64, kCells = kSide * kSide, kReach = 7;

            class BlueNoise
            {
            public:
                BlueNoise()
                {
                    std::array<uint8_t, kCells> on{};
                    const int start = kCells / 10;
                    for (int n = 0; n < start; ++n)
                        flip(on, extreme(on, 0), 1.0f);
                    for (int n = 0; n < kCells; ++n)
                    {
                        const int crowded = extreme(on, 1);
                        flip(on, crowded, -1.0f);
                        const int empty = extreme(on, 0);
                        flip(on, empty, 1.0f);
                        if (empty == crowded)
                            break;
                    }
                    const auto pattern = on;
                    const auto energy = energy_;
                    for (int n = start - 1; n >= 0; --n)
                    {
                        const int cell = extreme(on, 1);
                        flip(on, cell, -1.0f);
                        rank_[cell] = static_cast<float>(n);
                    }
                    on = pattern;
                    energy_ = energy;
                    for (int n = start; n < kCells; ++n)
                    {
                        const int cell = extreme(on, 0);
                        flip(on, cell, 1.0f);
                        rank_[cell] = static_cast<float>(n);
                    }
                }

                float at(uint32_t x, uint32_t y) const { return (rank_[(y % kSide) * kSide + x % kSide] + 0.5f) / kCells - 0.5f; }

            private:
                int extreme(const std::array<uint8_t, kCells> &on, uint8_t state) const
                {
                    int best = -1;
                    for (int i = 0; i < kCells; ++i)
                        if (on[i] == state && (best < 0 || (state ? energy_[i] > energy_[best] : energy_[i] < energy_[best])))
                            best = i;
                    return best;
                }

                void flip(std::array<uint8_t, kCells> &on, int cell, float sign)
                {
                    on[cell] = sign > 0.0f;
                    for (int dy = -kReach; dy <= kReach; ++dy)
                        for (int dx = -kReach; dx <= kReach; ++dx)
                            energy_[((cell / kSide + dy) & (kSide - 1)) * kSide + ((cell + dx) & (kSide - 1))] +=
                                sign * std::exp(static_cast<float>(dx * dx + dy * dy) / -7.22f);
                }

                std::array<float, kCells> energy_{}, rank_{};
            };

            uint32_t level(float value, float top, float noise)
            {
                return static_cast<uint32_t>(std::clamp(value * top + noise, 0.0f, top) + 0.5f);
            }

            class PngFile
            {
            public:
                explicit PngFile(const char *path) : file_(std::fopen(path, "wb")) {}
                ~PngFile()
                {
                    if (file_)
                        std::fclose(file_);
                }
                explicit operator bool() const { return file_ != nullptr; }

                void raw(const std::vector<uint8_t> &data) { std::fwrite(data.data(), 1, data.size(), file_); }

                void chunk(const char *type, const std::vector<uint8_t> &data)
                {
                    std::vector<uint8_t> body(type, type + 4);
                    body.insert(body.end(), data.begin(), data.end());
                    uint32_t crc = ~0u;
                    for (const uint8_t byte : body)
                    {
                        crc ^= byte;
                        for (int k = 0; k < 8; ++k)
                            crc = crc & 1u ? 0xEDB88320u ^ (crc >> 1) : crc >> 1;
                    }
                    raw(big(static_cast<uint32_t>(data.size())));
                    raw(body);
                    raw(big(~crc));
                }

                static std::vector<uint8_t> big(uint32_t v)
                {
                    return {static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
                }

            private:
                std::FILE *file_;
            };
        }

        float luma(const Vector3 &c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

        float toSrgb(float v)
        {
            v = std::clamp(v, 0.0f, 1.0f);
            return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
        }

        uint16_t dither565(const Vector3 &c, uint32_t x, uint32_t y)
        {
            static const BlueNoise noise;
            return static_cast<uint16_t>(level(c.x, 31.0f, noise.at(x, y)) << 11 | level(c.y, 63.0f, noise.at(x + 23, y + 41)) << 5 |
                                         level(c.z, 31.0f, noise.at(x + 47, y + 17)));
        }

        bool writePng(const char *path, uint32_t width, uint32_t height, const std::vector<uint16_t> &pixels)
        {
            PngFile file(path);
            if (!file || pixels.size() < static_cast<size_t>(width) * height)
                return false;
            file.raw({0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A});
            std::vector<uint8_t> head = PngFile::big(width);
            for (const uint8_t byte : PngFile::big(height))
                head.push_back(byte);
            head.insert(head.end(), {8, 2, 0, 0, 0});
            file.chunk("IHDR", head);

            std::vector<uint8_t> rows;
            rows.reserve(static_cast<size_t>(height) * (width * 3u + 1u));
            for (uint32_t y = 0; y < height; ++y)
            {
                rows.push_back(0);
                for (uint32_t x = 0; x < width; ++x)
                {
                    const uint32_t c = pixels[static_cast<size_t>(y) * width + x];
                    rows.push_back(static_cast<uint8_t>((c >> 11) * 255u / 31u));
                    rows.push_back(static_cast<uint8_t>((c >> 5 & 63u) * 255u / 63u));
                    rows.push_back(static_cast<uint8_t>((c & 31u) * 255u / 31u));
                }
            }
            std::vector<uint8_t> data = {0x78, 0x01};
            uint32_t a = 1, b = 0;
            for (const uint8_t byte : rows)
            {
                a = (a + byte) % 65521u;
                b = (b + a) % 65521u;
            }
            for (size_t at = 0; at < rows.size();)
            {
                const size_t n = std::min<size_t>(65535, rows.size() - at);
                data.insert(data.end(), {static_cast<uint8_t>(at + n == rows.size()), static_cast<uint8_t>(n), static_cast<uint8_t>(n >> 8),
                                         static_cast<uint8_t>(~n), static_cast<uint8_t>(~n >> 8)});
                data.insert(data.end(), rows.begin() + static_cast<long>(at), rows.begin() + static_cast<long>(at + n));
                at += n;
            }
            for (const uint8_t byte : PngFile::big(b << 16 | a))
                data.push_back(byte);
            file.chunk("IDAT", data);
            file.chunk("IEND", {});
            return true;
        }
    }
}
