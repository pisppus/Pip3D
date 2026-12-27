#include "Light/Geometry/Unwrap.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>

#include "Common/Bvh.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr float kFold = 0.85f, kSmooth = 0.5f;
            constexpr float kReach = 0.75f;
            constexpr uint32_t kMostTexels = 65536, kFewFaces = 64, kManyCharts = 1500;

            struct Point
            {
                float x = 0.0f, y = 0.0f;
            };

            struct Chart
            {
                std::vector<uint32_t> faces;
                Vector3 normal;
                Point lo, size;
                uint32_t x = 0, y = 0, w = 0, h = 0;
            };

            struct Edge
            {
                uint32_t a, b, face, side;
            };

            class Unwrapper
            {
            public:
                Unwrapper(const std::vector<Vector3> &positions, const std::vector<uint32_t> &corners)
                    : positions_(positions), corners_(corners), faces_(static_cast<uint32_t>(corners.size() / 3)), flat_(faces_), chartOf_(faces_),
                      plane_(corners.size())
                {
                    for (uint32_t f = 0; f < faces_; ++f)
                    {
                        const Vector3 &a = at(f, 0);
                        flat_[f] = (at(f, 1) - a).cross(at(f, 2) - a);
                    }
                    join();
                    for (Chart &c : charts_)
                        project(c);
                }

                Unwrap build(const UnwrapSize &size)
                {
                    gap_ = size.power ? 4 : 2;
                    float texels = size.texels;
                    const double most = size.power ? static_cast<double>(size.most) * size.most : std::min<double>(kMostTexels, static_cast<double>(size.most) * size.most);
                    if (padded(0.0f) > most * 0.5)
                        return {};
                    while (padded(texels) > most)
                        texels *= 0.97f;
                    if (size.waste > 0.0f && faces_ > kFewFaces && padded(size.texels) > size.waste * surface() * size.texels * size.texels)
                        return {};
                    while (!fit(texels, size))
                        texels *= 0.93f;
                    if (size.power)
                        for (float step = 1.5f; step > 1.01f; step = 1.0f + (step - 1.0f) * 0.6f)
                            while (pack(texels * step, width_) && height_ <= tall_)
                                texels *= step;
                    pack(texels, width_);
                    if (size.power)
                        height_ = tall_;
                    return raster(texels);
                }

            private:
                const Vector3 &at(uint32_t face, uint32_t corner) const { return positions_[corners_[face * 3 + corner]]; }

                void join()
                {
                    std::map<std::array<int64_t, 3>, uint32_t> welded;
                    std::vector<uint32_t> same(positions_.size());
                    for (size_t i = 0; i < positions_.size(); ++i)
                    {
                        const Vector3 &p = positions_[i];
                        const std::array<int64_t, 3> key = {std::llround(p.x * 4096.0), std::llround(p.y * 4096.0), std::llround(p.z * 4096.0)};
                        same[i] = welded.emplace(key, static_cast<uint32_t>(welded.size())).first->second;
                    }
                    for (uint32_t f = 0; f < faces_; ++f)
                        for (uint32_t k = 0; k < 3; ++k)
                        {
                            const uint32_t a = same[corners_[f * 3 + k]], b = same[corners_[f * 3 + (k + 1) % 3]];
                            if (a != b)
                                edges_.push_back({std::min(a, b), std::max(a, b), f, a < b ? k : k + 3});
                        }
                    std::sort(edges_.begin(), edges_.end(), [](const Edge &x, const Edge &y) { return x.a != y.a ? x.a < y.a : x.b != y.b ? x.b < y.b
                                                                                                                                          : x.face < y.face; });

                    std::vector<uint32_t> parent(faces_);
                    std::iota(parent.begin(), parent.end(), 0u);
                    std::vector<Vector3> sum = flat_;
                    const auto root = [&](uint32_t f) {
                        while (parent[f] != f)
                            f = parent[f] = parent[parent[f]];
                        return f;
                    };
                    const auto agree = [](const Vector3 &a, const Vector3 &b, float least) { return a.dot(b) >= least * a.length() * b.length(); };
                    size_t charts = faces_;
                    for (const float least : {0.999f, kFold, 0.7f, 0.5f, 0.3f})
                    {
                        if (least < kFold && charts <= kManyCharts)
                            break;
                        for (size_t i = 1; i < edges_.size(); ++i)
                        {
                            const Edge &x = edges_[i - 1], &y = edges_[i];
                            if (x.a != y.a || x.b != y.b || (x.side < 3) == (y.side < 3))
                                continue;
                            const uint32_t p = root(x.face), q = root(y.face);
                            if (p == q || !agree(flat_[x.face], flat_[y.face], least) || !agree(sum[p], sum[q], least) || !agree(sum[p], flat_[y.face], least) ||
                                !agree(sum[q], flat_[x.face], least))
                                continue;
                            parent[p] = q;
                            sum[q] += sum[p];
                            --charts;
                        }
                    }

                    std::vector<uint32_t> chart(faces_, kNoFace);
                    for (uint32_t f = 0; f < faces_; ++f)
                    {
                        const uint32_t r = root(f);
                        if (chart[r] == kNoFace)
                        {
                            chart[r] = static_cast<uint32_t>(charts_.size());
                            charts_.emplace_back();
                            charts_.back().normal = sum[r];
                        }
                        chartOf_[f] = chart[r];
                        charts_[chart[r]].faces.push_back(f);
                    }
                }

                void project(Chart &c)
                {
                    if (c.normal.lengthSquared() < 1e-24f)
                        c.normal = Vector3(0.0f, 1.0f, 0.0f);
                    c.normal.normalize();
                    Vector3 t, b;
                    tangentBasis(c.normal, t, b);
                    float smallest = 1e30f;
                    for (int step = 0; step < 18; ++step)
                    {
                        const float angle = static_cast<float>(step) * 5.0f * kDegToRad, cosA = std::cos(angle), sinA = std::sin(angle);
                        const Vector3 u = t * cosA + b * sinA, v = b * cosA - t * sinA;
                        Point lo{1e30f, 1e30f}, hi{-1e30f, -1e30f};
                        for (const uint32_t f : c.faces)
                            for (uint32_t k = 0; k < 3; ++k)
                            {
                                const float x = at(f, k).dot(u), y = at(f, k).dot(v);
                                lo = {std::min(lo.x, x), std::min(lo.y, y)};
                                hi = {std::max(hi.x, x), std::max(hi.y, y)};
                            }
                        const float area = (hi.x - lo.x) * (hi.y - lo.y);
                        if (area > smallest * 0.97f)
                            continue;
                        smallest = area;
                        c.lo = lo;
                        c.size = {hi.x - lo.x, hi.y - lo.y};
                        for (const uint32_t f : c.faces)
                            for (uint32_t k = 0; k < 3; ++k)
                                plane_[f * 3 + k] = {at(f, k).dot(u), at(f, k).dot(v)};
                    }
                }

                double padded(float texels) const
                {
                    double area = 0.0;
                    for (const Chart &c : charts_)
                        area += (std::ceil(c.size.x * texels) + 1.0 + gap_) * (std::ceil(c.size.y * texels) + 1.0 + gap_);
                    return area;
                }

                double surface() const
                {
                    double area = 0.0;
                    for (const Vector3 &n : flat_)
                        area += n.length() * 0.5;
                    return area;
                }

                bool pack(float texels, uint32_t width)
                {
                    width_ = width;
                    height_ = 0;
                    std::vector<uint32_t> order(charts_.size());
                    std::iota(order.begin(), order.end(), 0u);
                    for (Chart &c : charts_)
                    {
                        c.w = static_cast<uint32_t>(std::ceil(c.size.x * texels)) + 1 + gap_;
                        c.h = static_cast<uint32_t>(std::ceil(c.size.y * texels)) + 1 + gap_;
                        if (c.w > width)
                            return false;
                    }
                    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return charts_[a].h != charts_[b].h ? charts_[a].h > charts_[b].h : charts_[a].w > charts_[b].w; });
                    std::vector<uint32_t> skyline(width, 0), window(width);
                    for (const uint32_t i : order)
                    {
                        Chart &c = charts_[i];
                        uint32_t best = kNoFace;
                        for (uint32_t x = 0, head = 0, tail = 0; x < width; ++x)
                        {
                            while (tail > head && skyline[window[tail - 1]] <= skyline[x])
                                --tail;
                            window[tail++] = x;
                            if (window[head] + c.w <= x)
                                ++head;
                            if (x + 1 >= c.w && skyline[window[head]] < best)
                            {
                                best = skyline[window[head]];
                                c.x = x + 1 - c.w;
                            }
                        }
                        c.y = best;
                        std::fill(skyline.begin() + c.x, skyline.begin() + c.x + c.w, best + c.h);
                        height_ = std::max(height_, best + c.h);
                    }
                    return true;
                }

                bool fit(float texels, const UnwrapSize &size)
                {
                    const double area = padded(texels);
                    uint32_t widest = 8;
                    for (const Chart &c : charts_)
                        widest = std::max(widest, static_cast<uint32_t>(std::ceil(c.size.x * texels)) + 1 + gap_);
                    uint32_t best = 0, bestWidth = 0, bestTall = 0;
                    const auto attempt = [&](uint32_t width) {
                        if (width > size.most || !pack(texels, width))
                            return;
                        uint32_t tall = std::max(height_, 8u);
                        if (size.power)
                            for (tall = 8; tall < height_;)
                                tall <<= 1;
                        if (tall <= size.most && (!best || width * tall < best))
                        {
                            best = width * tall;
                            bestWidth = width;
                            bestTall = tall;
                        }
                    };
                    if (size.power)
                        for (uint32_t w = 8; w <= size.most; w <<= 1)
                            attempt(w);
                    else
                        for (float k = 0.7f; k < 2.4f; k *= 1.12f)
                            attempt(std::max(widest, static_cast<uint32_t>(std::sqrt(area) * k + 7.0) & ~7u));
                    if (!best || (!size.power && best > kMostTexels))
                        return false;
                    tall_ = bestTall;
                    return pack(texels, bestWidth);
                }

                Point place(uint32_t corner, float texels) const
                {
                    const Chart &c = charts_[chartOf_[corner / 3]];
                    const float slackX = static_cast<float>(c.w - gap_) - c.size.x * texels, slackY = static_cast<float>(c.h - gap_) - c.size.y * texels;
                    return {static_cast<float>(c.x) + slackX * 0.5f + (plane_[corner].x - c.lo.x) * texels,
                            static_cast<float>(c.y) + slackY * 0.5f + (plane_[corner].y - c.lo.y) * texels};
                }

                Unwrap raster(float texels) const
                {
                    Unwrap out;
                    out.width = width_;
                    out.height = height_;
                    out.texels = texels;
                    out.uv.resize(corners_.size());
                    out.cells.resize(static_cast<size_t>(out.width) * out.height);
                    out.across.resize(faces_);
                    out.down.resize(faces_);
                    std::vector<Point> spot(corners_.size());
                    for (uint32_t i = 0; i < spot.size(); ++i)
                    {
                        spot[i] = place(i, texels);
                        out.uv[i].u = static_cast<uint16_t>(std::lround(std::clamp(spot[i].x / static_cast<float>(out.width), 0.0f, 1.0f) * 65535.0f));
                        out.uv[i].v = static_cast<uint16_t>(std::lround(std::clamp(spot[i].y / static_cast<float>(out.height), 0.0f, 1.0f) * 65535.0f));
                    }
                    std::vector<float> nearest(out.cells.size(), kReach * kReach);
                    for (uint32_t f = 0; f < faces_; ++f)
                        cover(out, nearest, f, &spot[f * 3]);
                    for (size_t i = 1; i < edges_.size(); ++i)
                    {
                        const Edge &x = edges_[i - 1], &y = edges_[i];
                        if (x.a != y.a || x.b != y.b || chartOf_[x.face] == chartOf_[y.face] || flat_[x.face].dot(flat_[y.face]) < kSmooth * flat_[x.face].length() * flat_[y.face].length())
                            continue;
                        const auto end = [&](const Edge &e, bool second) {
                            const uint32_t k = e.side % 3;
                            return spot[e.face * 3 + ((e.side >= 3) != second ? (k + 1) % 3 : k)];
                        };
                        const Point a0 = end(x, false), a1 = end(x, true), b0 = end(y, false), b1 = end(y, true);
                        out.seams.push_back({{a0.x, a0.y}, {a1.x, a1.y}, {b0.x, b0.y}, {b1.x, b1.y}});
                    }
                    return out;
                }

                static void cover(Unwrap &out, std::vector<float> &nearest, uint32_t face, const Point *p)
                {
                    const Point d1{p[1].x - p[0].x, p[1].y - p[0].y}, d2{p[2].x - p[0].x, p[2].y - p[0].y};
                    const float det = d1.x * d2.y - d2.x * d1.y;
                    if (std::fabs(det) < 1e-9f)
                        return;
                    out.across[face] = Vector3(d2.y / det, -d1.y / det, 0.0f);
                    out.down[face] = Vector3(-d2.x / det, d1.x / det, 0.0f);
                    const auto low = [](float a, float b, float c) { return std::max(0, static_cast<int>(std::floor(std::min({a, b, c}) - 1.0f))); };
                    const auto high = [](float a, float b, float c, uint32_t most) { return std::min(static_cast<int>(most) - 1, static_cast<int>(std::ceil(std::max({a, b, c})))); };
                    for (int y = low(p[0].y, p[1].y, p[2].y); y <= high(p[0].y, p[1].y, p[2].y, out.height); ++y)
                        for (int x = low(p[0].x, p[1].x, p[2].x); x <= high(p[0].x, p[1].x, p[2].x, out.width); ++x)
                        {
                            const Point c{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
                            Point q = c;
                            const auto weights = [&](const Point &s, float &b1, float &b2) {
                                b1 = ((s.x - p[0].x) * d2.y - (s.y - p[0].y) * d2.x) / det;
                                b2 = ((s.y - p[0].y) * d1.x - (s.x - p[0].x) * d1.y) / det;
                            };
                            float b1, b2, away = 0.0f;
                            weights(q, b1, b2);
                            if (b1 < 0.0f || b2 < 0.0f || b1 + b2 > 1.0f)
                            {
                                away = 1e30f;
                                for (int k = 0; k < 3; ++k)
                                {
                                    const Point &a = p[k], &b = p[(k + 1) % 3];
                                    const Point e{b.x - a.x, b.y - a.y};
                                    const float t = std::clamp(((c.x - a.x) * e.x + (c.y - a.y) * e.y) / std::max(e.x * e.x + e.y * e.y, 1e-12f), 0.0f, 1.0f);
                                    const Point s{a.x + e.x * t, a.y + e.y * t};
                                    const float d = (s.x - c.x) * (s.x - c.x) + (s.y - c.y) * (s.y - c.y);
                                    if (d < away)
                                    {
                                        away = d;
                                        q = s;
                                    }
                                }
                                weights(q, b1, b2);
                                b1 = std::clamp(b1, 0.0f, 1.0f);
                                b2 = std::clamp(b2, 0.0f, 1.0f - b1);
                            }
                            const size_t cell = static_cast<size_t>(y) * out.width + static_cast<uint32_t>(x);
                            if (away < nearest[cell])
                            {
                                nearest[cell] = away;
                                out.cells[cell] = {face, b1, b2};
                            }
                        }
                }

                const std::vector<Vector3> &positions_;
                const std::vector<uint32_t> &corners_;
                uint32_t faces_;
                std::vector<Vector3> flat_;
                std::vector<uint32_t> chartOf_;
                std::vector<Point> plane_;
                std::vector<Edge> edges_;
                std::vector<Chart> charts_;
                uint32_t width_ = 0, height_ = 0, tall_ = 0, gap_ = 2;
            };
        }

        Unwrap unwrap(const std::vector<Vector3> &positions, const std::vector<uint32_t> &corners, const UnwrapSize &size)
        {
            return Unwrapper(positions, corners).build(size);
        }
    }
}
