#include "Light/Encode/Pack.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr uint32_t kMaxNodes = 32600;
            constexpr uint32_t kQuad = 16u;
            constexpr float kLevels[3] = {31.0f, 63.0f, 31.0f};

            struct Levels
            {
                int c[3];
            };

            Levels quantize(const Vector3 &c)
            {
                const float rgb[3] = {c.x, c.y, c.z};
                Levels l;
                for (int k = 0; k < 3; ++k)
                    l.c[k] = static_cast<int>(std::fmax(0.0f, std::fmin(1.0f, rgb[k])) * kLevels[k] + 0.5f);
                return l;
            }

            uint16_t pack(const Levels &l)
            {
                return static_cast<uint16_t>((l.c[0] << 11) | (l.c[1] << 5) | l.c[2]);
            }

            Levels unpack(uint16_t v)
            {
                return {{(v >> 11) & 31, (v >> 5) & 63, v & 31}};
            }

            struct Encoder
            {
                const std::vector<Vector3> &ref;
                const std::vector<uint8_t> &need;
                uint32_t w, h;
                float tol;
                std::vector<uint16_t> nodes;
                std::map<std::vector<uint16_t>, uint32_t> shared;

                const Vector3 &texel(uint32_t x, uint32_t y) const
                {
                    return ref[static_cast<size_t>(std::min(y, h - 1)) * w + std::min(x, w - 1)];
                }

                std::vector<uint16_t> block(uint32_t x0, uint32_t y0, uint32_t size, uint32_t m) const
                {
                    const uint32_t c = size / m;
                    std::vector<uint16_t> b;
                    b.reserve((m + 1) * (m + 1));
                    for (uint32_t j = 0; j <= m; ++j)
                        for (uint32_t i = 0; i <= m; ++i)
                            b.push_back(pack(quantize(texel(x0 + i * c, y0 + j * c))));
                    return b;
                }

                bool fits(uint32_t x0, uint32_t y0, uint32_t size, uint32_t m, const std::vector<uint16_t> &b) const
                {
                    const uint32_t c = size / m;
                    for (uint32_t y = 0; y < size; ++y)
                        for (uint32_t x = 0; x < size; ++x)
                        {
                            const uint32_t X = x0 + x, Y = y0 + y;
                            if (X >= w || Y >= h || !need[static_cast<size_t>(Y) * w + X])
                                continue;
                            const uint32_t ci = x / c, cj = y / c;
                            const float fx = static_cast<float>(x % c) / c, fy = static_cast<float>(y % c) / c;
                            const Levels a = unpack(b[cj * (m + 1) + ci]), bb = unpack(b[cj * (m + 1) + ci + 1]);
                            const Levels d = unpack(b[(cj + 1) * (m + 1) + ci]), e = unpack(b[(cj + 1) * (m + 1) + ci + 1]);
                            const float t[3] = {texel(X, Y).x, texel(X, Y).y, texel(X, Y).z};
                            for (int k = 0; k < 3; ++k)
                            {
                                const float top = a.c[k] + (bb.c[k] - a.c[k]) * fx;
                                const float bot = d.c[k] + (e.c[k] - d.c[k]) * fx;
                                const float truth = std::fmax(0.0f, std::fmin(1.0f, t[k])) * kLevels[k];
                                if (std::fabs(top + (bot - top) * fy - truth) > tol)
                                    return false;
                            }
                        }
                    return true;
                }

                std::vector<uint16_t> best(uint32_t x0, uint32_t y0, uint32_t size, uint32_t &m) const
                {
                    for (m = 1; m < size; m <<= 1)
                    {
                        std::vector<uint16_t> b = block(x0, y0, size, m);
                        if (fits(x0, y0, size, m, b))
                            return b;
                    }
                    m = size;
                    return block(x0, y0, size, m);
                }

                uint32_t store(const std::vector<uint16_t> &b, bool even)
                {
                    auto it = shared.find(b);
                    if (it != shared.end() && (!even || (it->second & 1) == 0))
                        return it->second;
                    if (even && (nodes.size() & 1))
                        nodes.push_back(nodes.back());
                    const uint32_t off = static_cast<uint32_t>(nodes.size());
                    nodes.insert(nodes.end(), b.begin(), b.end());
                    if (it == shared.end() || even)
                        shared[b] = off;
                    return off;
                }
            };

            bool encodeOnce(const Unwrap &map, const std::vector<Vector3> &ref, const std::vector<uint8_t> &need,
                            float tol, TiledLightmap &out)
            {
                const uint32_t w = map.width, h = map.height;
                const uint32_t tw = ((w - 1) >> 3) + 1, th = ((h - 1) >> 3) + 1;
                Encoder enc{ref, need, w, h, tol, {}, {}};

                out = TiledLightmap();
                out.tilesX = tw;
                std::vector<uint16_t> table(static_cast<size_t>(tw) * th);
                std::vector<uint32_t> descs;

                for (uint32_t ty = 0; ty < th; ++ty)
                    for (uint32_t tx = 0; tx < tw; ++tx)
                    {
                        uint32_t m;
                        std::vector<uint16_t> b = enc.best(tx * 8, ty * 8, 8, m);
                        uint16_t &entry = table[static_cast<size_t>(ty) * tw + tx];
                        if (m < 8)
                        {
                            const uint32_t code = m >> 1;
                            entry = static_cast<uint16_t>((code << 14) | (enc.store(b, true) >> 1));
                            ++out.count[code];
                            continue;
                        }
                        std::vector<uint16_t> qb[4];
                        uint32_t qm[4], qcost = 0;
                        for (uint32_t q = 0; q < 4; ++q)
                        {
                            qb[q] = enc.best(tx * 8 + (q & 1) * 4, ty * 8 + (q >> 1) * 4, 4, qm[q]);
                            qcost += static_cast<uint32_t>(qb[q].size());
                        }
                        entry = static_cast<uint16_t>((3u << 14) | descs.size());
                        if (qcost < 82)
                        {
                            for (uint32_t q = 0; q < 4; ++q)
                                descs.push_back(enc.store(qb[q], false) | (((qm[q] * 2) | kQuad) << 16));
                            ++out.count[4];
                        }
                        else
                        {
                            const uint32_t off = enc.store(b, false) | (8u << 16);
                            descs.insert(descs.end(), 4, off);
                            ++out.count[3];
                        }
                    }

                if (enc.nodes.size() > kMaxNodes || descs.size() > 16380)
                    return false;
                if (descs.empty())
                    descs.push_back(0);
                out.descs = static_cast<uint32_t>(descs.size());
                out.tableWords = static_cast<uint32_t>((table.size() + 1) / 2);
                out.words.clear();
                for (size_t i = 0; i < table.size(); i += 2)
                    out.words.push_back(table[i] | (i + 1 < table.size() ? static_cast<uint32_t>(table[i + 1]) << 16 : 0u));
                out.words.insert(out.words.end(), descs.begin(), descs.end());
                for (size_t i = 0; i < enc.nodes.size(); i += 2)
                    out.words.push_back(enc.nodes[i] |
                                        (i + 1 < enc.nodes.size() ? static_cast<uint32_t>(enc.nodes[i + 1]) << 16 : 0u));
                out.words.push_back(0);
                return true;
            }
        }

        TiledLightmap encodeTiles(const Unwrap &map, const std::vector<Vector3> &color, float tolerance)
        {
            const int w = static_cast<int>(map.width), h = static_cast<int>(map.height);
            const auto around = [&](int x, int y, auto visit) {
                for (int yy = std::max(y - 1, 0); yy <= std::min(y + 1, h - 1); ++yy)
                    for (int xx = std::max(x - 1, 0); xx <= std::min(x + 1, w - 1); ++xx)
                        visit(static_cast<size_t>(yy) * map.width + static_cast<uint32_t>(xx), (xx == x ? 2.0f : 1.0f) * (yy == y ? 2.0f : 1.0f));
            };
            std::vector<uint8_t> need(map.cells.size(), 0);
            std::vector<Vector3> ref = color;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const size_t cell = static_cast<size_t>(y) * map.width + static_cast<uint32_t>(x);
                    if (map.cells[cell].face == kNoFace)
                        continue;
                    Vector3 sum;
                    float weight = 0.0f;
                    around(x, y, [&](size_t k, float share) {
                        need[k] = 1;
                        if (map.cells[k].face == kNoFace)
                            return;
                        sum += color[k] * share;
                        weight += share;
                    });
                    ref[cell] = sum * (1.0f / weight);
                }
            TiledLightmap out;
            for (float t = std::max(tolerance, 0.05f); !encodeOnce(map, ref, need, t, out);)
                t *= 1.5f;
            return out;
        }

        std::vector<uint16_t> decodeTiles(const TiledLightmap &t, uint32_t w, uint32_t h)
        {
            std::vector<uint16_t> out(static_cast<size_t>(w) * h);
            const size_t descBase = t.tableWords, nodeBase = descBase + t.descs;
            auto node = [&](uint32_t n) {
                const uint32_t word = t.words[nodeBase + (n >> 1)];
                return static_cast<uint16_t>((n & 1) ? word >> 16 : word & 0xFFFFu);
            };
            for (uint32_t y = 0; y < h; ++y)
                for (uint32_t x = 0; x < w; ++x)
                {
                    const uint32_t ti = (y >> 3) * t.tilesX + (x >> 3);
                    const uint32_t v = (t.words[ti >> 1] >> ((ti & 1) * 16)) & 0xFFFFu;
                    const uint32_t code = v >> 14, val = v & 0x3FFFu;
                    uint32_t desc = val * 2 | ((1u << code) << 16);
                    if (code == 3)
                        desc = t.words[descBase + val + ((x >> 2) & 1) + ((y >> 2) & 1) * 2];
                    const uint32_t info = desc >> 16;
                    const uint32_t size = (info & kQuad) ? 4 : 8, m = (info & 15) * size / 8, c = size / m;
                    const uint32_t lx = x & (size - 1), ly = y & (size - 1);
                    const uint32_t n0 = (desc & 0xFFFFu) + (ly / c) * (m + 1) + lx / c, n1 = n0 + m + 1;
                    const float fx = static_cast<float>(lx % c) / c, fy = static_cast<float>(ly % c) / c;
                    const Levels a = unpack(node(n0)), b = unpack(node(n0 + 1)), d = unpack(node(n1)), e = unpack(node(n1 + 1));
                    Levels r;
                    for (int k = 0; k < 3; ++k)
                    {
                        const float top = a.c[k] + (b.c[k] - a.c[k]) * fx;
                        const float bot = d.c[k] + (e.c[k] - d.c[k]) * fx;
                        r.c[k] = static_cast<int>(top + (bot - top) * fy + 0.5f);
                    }
                    out[static_cast<size_t>(y) * w + x] = pack(r);
                }
            return out;
        }

        PackedProbes packProbes(const ProbeBake &probes)
        {
            PackedProbes out;
            const uint32_t dx = probes.dx, dy = probes.dy, dz = probes.dz;
            if (!probes.valid())
                return out;

            std::map<uint16_t, uint32_t> freq;
            for (uint16_t v : probes.probes)
                ++freq[v];
            std::vector<std::pair<uint32_t, uint16_t>> order;
            for (const auto &kv : freq)
                order.push_back({kv.second, kv.first});
            std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
            std::map<uint16_t, uint8_t> index;
            for (size_t i = 0; i < order.size() && i < 256; ++i)
            {
                index[order[i].second] = static_cast<uint8_t>(i);
                out.palette.push_back(order[i].second);
            }
            const auto field = [](uint16_t v, int k) { return k == 0 ? v >> 11 : k == 1 ? v >> 6 & 31
                                                                             : k == 2   ? v >> 2 & 15
                                                                                        : (v & 3) * 64; };
            for (size_t i = 256; i < order.size(); ++i)
            {
                const uint16_t v = order[i].second;
                int best = 0, bestD = 1 << 30;
                for (size_t j = 0; j < out.palette.size(); ++j)
                {
                    int d = 0;
                    for (int k = 0; k < 4; ++k)
                        d += std::abs(static_cast<int>(field(v, k)) - static_cast<int>(field(out.palette[j], k)));
                    if (d < bestD)
                    {
                        bestD = d;
                        best = static_cast<int>(j);
                    }
                }
                index[v] = static_cast<uint8_t>(best);
            }

            const uint32_t bx = (dx + 3) >> 2, by = (dy + 3) >> 2, bz = (dz + 3) >> 2;
            std::map<std::vector<uint8_t>, uint16_t> shared;
            std::vector<uint8_t> brick(64);
            for (uint32_t z = 0; z < bz; ++z)
                for (uint32_t y = 0; y < by; ++y)
                    for (uint32_t x = 0; x < bx; ++x)
                    {
                        for (uint32_t k = 0; k < 64; ++k)
                        {
                            const uint32_t px = std::min(x * 4 + (k & 3), dx - 1);
                            const uint32_t py = std::min(y * 4 + ((k >> 2) & 3), dy - 1);
                            const uint32_t pz = std::min(z * 4 + (k >> 4), dz - 1);
                            brick[k] = index[probes.probes[(static_cast<size_t>(pz) * dy + py) * dx + px]];
                        }
                        if (std::all_of(brick.begin(), brick.end(), [&](uint8_t c) { return c == brick[0]; }))
                        {
                            out.bricks.push_back(static_cast<uint16_t>(0x8000u | brick[0]));
                            continue;
                        }
                        auto it = shared.find(brick);
                        if (it == shared.end())
                        {
                            it = shared.emplace(brick, static_cast<uint16_t>(out.cells.size() / 64)).first;
                            out.cells.insert(out.cells.end(), brick.begin(), brick.end());
                        }
                        out.bricks.push_back(it->second);
                    }
            if (out.cells.empty())
                out.cells.push_back(0);
            return out;
        }
    }
}
