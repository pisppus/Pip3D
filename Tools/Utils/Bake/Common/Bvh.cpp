#include "Common/Bvh.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr uint32_t kLeaf = 4, kBins = 16;

            float axisOf(const Vector3 &v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y
                                                                                          : v.z; }

            struct Box
            {
                Vector3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};

                void add(const Vector3 &p)
                {
                    lo = Vector3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
                    hi = Vector3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
                }

                void add(const Box &b)
                {
                    add(b.lo);
                    add(b.hi);
                }

                void add(const BakeTri &t)
                {
                    add(t.v0);
                    add(t.v0 + t.e1);
                    add(t.v0 + t.e2);
                }

                float area() const
                {
                    const Vector3 d = hi - lo;
                    return d.x * d.y + d.y * d.z + d.z * d.x;
                }
            };

            bool enters(const BakeBVH::Node &n, const Vector3 &from, const Vector3 &inverse, float far)
            {
                float near = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    const float a = (axisOf(n.lo, k) - axisOf(from, k)) * axisOf(inverse, k);
                    const float b = (axisOf(n.hi, k) - axisOf(from, k)) * axisOf(inverse, k);
                    near = std::max(near, std::min(a, b));
                    far = std::min(far, std::max(a, b));
                }
                return near <= far;
            }

            bool meets(const BakeTri &t, const Vector3 &from, const Vector3 &dir, float &far)
            {
                const Vector3 p = dir.cross(t.e2);
                const float det = t.e1.dot(p);
                if (std::fabs(det) < 1e-12f)
                    return false;
                const Vector3 s = from - t.v0, q = s.cross(t.e1);
                const float u = s.dot(p) / det, v = dir.dot(q) / det, d = t.e2.dot(q) / det;
                if (u < 0.0f || v < 0.0f || u + v > 1.0f || d <= 1e-4f || d >= far)
                    return false;
                far = d;
                return true;
            }

            Vector3 inverted(const Vector3 &d)
            {
                const auto one = [](float v) { return 1.0f / (std::fabs(v) < 1e-12f ? 1e-12f : v); };
                return Vector3(one(d.x), one(d.y), one(d.z));
            }
        }

        uint32_t packNormal(const Vector3 &n)
        {
            const float sum = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
            float x = n.x / sum, y = n.y / sum;
            if (n.z < 0.0f)
            {
                const float a = (1.0f - std::fabs(y)) * (x < 0.0f ? -1.0f : 1.0f);
                y = (1.0f - std::fabs(x)) * (y < 0.0f ? -1.0f : 1.0f);
                x = a;
            }
            const auto half = [](float v) { return static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(std::lround(v * 32767.0f)))); };
            return half(x) | half(y) << 16;
        }

        void tangentBasis(const Vector3 &n, Vector3 &t, Vector3 &b)
        {
            t = (std::fabs(n.y) < 0.9f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f)).cross(n);
            t.normalize();
            b = n.cross(t);
        }

        bool BakeTri::set(const Vector3 &a, const Vector3 &b, const Vector3 &c)
        {
            v0 = a;
            e1 = b - a;
            e2 = c - a;
            flat = e1.cross(e2);
            const float twice = flat.length();
            if (twice < 1e-12f)
                return false;
            flat = flat * (1.0f / twice);
            normal[0] = normal[1] = normal[2] = flat;
            return true;
        }

        BakeBVH::BakeBVH(const std::vector<BakeTri> &tris) : tris_(tris), centers_(tris.size()), order_(tris.size())
        {
            for (uint32_t i = 0; i < order_.size(); ++i)
            {
                order_[i] = i;
                centers_[i] = tris[i].v0 + (tris[i].e1 + tris[i].e2) * (1.0f / 3.0f);
            }
            nodes_.reserve(tris.size() + 1);
            if (!tris.empty())
                split(0, static_cast<uint32_t>(tris.size()));
        }

        uint32_t BakeBVH::split(uint32_t first, uint32_t count)
        {
            const uint32_t index = static_cast<uint32_t>(nodes_.size());
            nodes_.emplace_back();
            Box all, middle;
            for (uint32_t i = first; i < first + count; ++i)
            {
                all.add(tris_[order_[i]]);
                middle.add(centers_[order_[i]]);
            }
            nodes_[index].lo = all.lo;
            nodes_[index].hi = all.hi;

            const Vector3 size = middle.hi - middle.lo;
            const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1
                                                                                         : 2;
            const float from = axisOf(middle.lo, axis), extent = axisOf(size, axis);
            if (count <= kLeaf || extent < 1e-6f)
            {
                nodes_[index].first = first;
                nodes_[index].count = count;
                return index;
            }

            const auto binOf = [&](uint32_t tri) {
                return std::min(kBins - 1, static_cast<uint32_t>((axisOf(centers_[tri], axis) - from) / extent * kBins));
            };
            std::array<Box, kBins> boxes, right;
            std::array<uint32_t, kBins> counts{};
            for (uint32_t i = first; i < first + count; ++i)
            {
                const uint32_t bin = binOf(order_[i]);
                boxes[bin].add(tris_[order_[i]]);
                ++counts[bin];
            }
            Box sum;
            for (uint32_t i = kBins; i-- > 0;)
            {
                if (counts[i])
                    sum.add(boxes[i]);
                right[i] = sum;
            }
            sum = Box();
            float cheapest = 1e30f;
            uint32_t cut = 0, passed = 0;
            for (uint32_t i = 0; i + 1 < kBins; ++i)
            {
                if (counts[i])
                    sum.add(boxes[i]);
                passed += counts[i];
                if (!passed || passed == count)
                    continue;
                const float cost = sum.area() * static_cast<float>(passed) + right[i + 1].area() * static_cast<float>(count - passed);
                if (cost < cheapest)
                {
                    cheapest = cost;
                    cut = i;
                }
            }
            const auto at = std::partition(order_.begin() + first, order_.begin() + first + count, [&](uint32_t tri) { return binOf(tri) <= cut; });
            const uint32_t half = static_cast<uint32_t>(at - order_.begin()) - first;
            const uint32_t left = split(first, half), other = split(first + half, count - half);
            nodes_[index].left = left;
            nodes_[index].right = other;
            return index;
        }

        bool BakeBVH::trace(const Vector3 &from, const Vector3 &dir, float far, BakeHit &hit) const
        {
            const Vector3 inverse = inverted(dir);
            std::vector<uint32_t> stack;
            if (!nodes_.empty())
                stack.push_back(0);
            bool found = false;
            while (!stack.empty())
            {
                const Node &n = nodes_[stack.back()];
                stack.pop_back();
                if (!enters(n, from, inverse, far))
                    continue;
                if (!n.count)
                {
                    stack.push_back(n.left);
                    stack.push_back(n.right);
                    continue;
                }
                for (uint32_t i = n.first; i < n.first + n.count; ++i)
                    if (meets(tris_[order_[i]], from, dir, far))
                    {
                        hit = {order_[i], far};
                        found = true;
                    }
            }
            return found;
        }

        bool BakeBVH::occluded(const Vector3 &from, const Vector3 &dir, float far) const
        {
            BakeHit hit;
            return trace(from, dir, far, hit);
        }
    }
}
