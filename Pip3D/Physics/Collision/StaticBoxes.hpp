#pragma once

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Math/FastMath.hpp"
#include "Math/Shapes.hpp"
#include "Physics/Body/Body.hpp"

namespace pip3D
{
    struct StaticBox
    {
        int16_t x0, y0, z0, x1, y1, z1;
    };

    class StaticBoxes
    {
    public:
        void reserve(size_t boxes)
        {
            boxes_.reserve(boxes);
        }

        void add(const StaticBox *piece, int count, const Vector3 &origin, int turns = 0)
        {
            const int ox = static_cast<int>(lroundf(origin.x * 100.0f));
            const int oy = static_cast<int>(lroundf(origin.y * 100.0f));
            const int oz = static_cast<int>(lroundf(origin.z * 100.0f));
            turns &= 3;
            for (int i = 0; i < count; ++i)
            {
                int x0 = piece[i].x0, x1 = piece[i].x1, z0 = piece[i].z0, z1 = piece[i].z1;
                int rx0, rx1, rz0, rz1;
                switch (turns)
                {
                case 1:
                    rx0 = z0;
                    rx1 = z1;
                    rz0 = -x1;
                    rz1 = -x0;
                    break;
                case 2:
                    rx0 = -x1;
                    rx1 = -x0;
                    rz0 = -z1;
                    rz1 = -z0;
                    break;
                case 3:
                    rx0 = -z1;
                    rx1 = -z0;
                    rz0 = x0;
                    rz1 = x1;
                    break;
                default:
                    rx0 = x0;
                    rx1 = x1;
                    rz0 = z0;
                    rz1 = z1;
                    break;
                }
                boxes_.push_back({static_cast<int16_t>(rx0 + ox), static_cast<int16_t>(piece[i].y0 + oy), static_cast<int16_t>(rz0 + oz),
                                  static_cast<int16_t>(rx1 + ox), static_cast<int16_t>(piece[i].y1 + oy), static_cast<int16_t>(rz1 + oz)});
            }
            built_ = false;
        }

        size_t size() const { return boxes_.size(); }
        size_t bytes() const { return boxes_.capacity() * sizeof(StaticBox) + cells_.capacity() * 2 + items_.capacity() * 2; }
        AABB box(int i) const
        {
            const StaticBox &b = boxes_[i];
            return AABB(Vector3(b.x0 * 0.01f, b.y0 * 0.01f, b.z0 * 0.01f), Vector3(b.x1 * 0.01f, b.y1 * 0.01f, b.z1 * 0.01f));
        }

        template <class F>
        void query(const AABB &q, F fn) const
        {
            if (boxes_.empty())
                return;
            if (!built_)
                const_cast<StaticBoxes *>(this)->build();
            const int x0 = -fastCeil(-q.min.x * 100.0f), x1 = fastCeil(q.max.x * 100.0f);
            const int y0 = -fastCeil(-q.min.y * 100.0f), y1 = fastCeil(q.max.y * 100.0f);
            const int z0 = -fastCeil(-q.min.z * 100.0f), z1 = fastCeil(q.max.z * 100.0f);
            int cx0, cx1, cz0, cz1;
            if (!cells(x0, x1, z0, z1, cx0, cx1, cz0, cz1))
                return;
            for (int cz = cz0; cz <= cz1; ++cz)
                for (int cx = cx0; cx <= cx1; ++cx)
                {
                    const size_t c = static_cast<size_t>(cz * nx_ + cx);
                    for (uint16_t k = cells_[c]; k < cells_[c + 1]; ++k)
                    {
                        const uint16_t i = items_[k];
                        const StaticBox &b = boxes_[i];
                        if (!first(b, cx, cz, cx0, cz0) || b.x0 > x1 || b.x1 < x0 || b.y0 > y1 || b.y1 < y0 || b.z0 > z1 || b.z1 < z0)
                            continue;
                        fn(static_cast<int>(i));
                    }
                }
        }

        void build()
        {
            built_ = true;
            cells_.clear();
            items_.clear();
            if (boxes_.empty())
                return;
            int lo[2] = {32767, 32767}, hi[2] = {-32768, -32768};
            for (const StaticBox &b : boxes_)
            {
                lo[0] = b.x0 < lo[0] ? b.x0 : lo[0];
                lo[1] = b.z0 < lo[1] ? b.z0 : lo[1];
                hi[0] = b.x1 > hi[0] ? b.x1 : hi[0];
                hi[1] = b.z1 > hi[1] ? b.z1 : hi[1];
            }
            minX_ = lo[0];
            minZ_ = lo[1];
            nx_ = (hi[0] - lo[0]) / kCell + 1;
            nz_ = (hi[1] - lo[1]) / kCell + 1;
            std::vector<uint16_t> count(static_cast<size_t>(nx_ * nz_) + 1, 0);
            for (int pass = 0; pass < 2; ++pass)
            {
                if (pass == 1)
                {
                    cells_.assign(count.size(), 0);
                    for (size_t c = 0; c < count.size() - 1; ++c)
                        cells_[c + 1] = static_cast<uint16_t>(cells_[c] + count[c]);
                    items_.assign(cells_.back(), 0);
                    std::fill(count.begin(), count.end(), 0);
                }
                for (size_t i = 0; i < boxes_.size(); ++i)
                {
                    const StaticBox &b = boxes_[i];
                    const int cx0 = (b.x0 - minX_) / kCell, cx1 = (b.x1 - minX_) / kCell;
                    const int cz0 = (b.z0 - minZ_) / kCell, cz1 = (b.z1 - minZ_) / kCell;
                    for (int cz = cz0; cz <= cz1; ++cz)
                        for (int cx = cx0; cx <= cx1; ++cx)
                        {
                            const size_t c = static_cast<size_t>(cz * nx_ + cx);
                            if (pass == 0)
                                ++count[c];
                            else
                                items_[cells_[c] + count[c]++] = static_cast<uint16_t>(i);
                        }
                }
            }
            boxes_.shrink_to_fit();
        }

        bool raycast(const Ray &ray, RaycastHit &out, float maxDistance = 200.0f) const
        {
            if (boxes_.empty())
                return false;
            if (!built_)
                const_cast<StaticBoxes *>(this)->build();
            if (maxDistance > 200.0f)
                maxDistance = 200.0f;
            const Vector3 &o = ray.origin;
            const Vector3 &d = ray.direction;
            const Vector3 e = o + d * maxDistance;
            int cx0, cx1, cz0, cz1;
            if (!cells(-fastCeil(-(o.x < e.x ? o.x : e.x) * 100.0f), fastCeil((o.x > e.x ? o.x : e.x) * 100.0f),
                       -fastCeil(-(o.z < e.z ? o.z : e.z) * 100.0f), fastCeil((o.z > e.z ? o.z : e.z) * 100.0f),
                       cx0, cx1, cz0, cz1))
                return false;
            const float oo[3] = {o.x, o.y, o.z};
            const float dd[3] = {d.x, d.y, d.z};
            float inv[3];
            for (int a = 0; a < 3; ++a)
                inv[a] = absf(dd[a]) < 1e-9f ? 0.0f : 1.0f / dd[a];
            float best = maxDistance;
            int axis = -1;
            for (int cz = cz0; cz <= cz1; ++cz)
                for (int cx = cx0; cx <= cx1; ++cx)
                {
                    const size_t c = static_cast<size_t>(cz * nx_ + cx);
                    for (uint16_t k = cells_[c]; k < cells_[c + 1]; ++k)
                    {
                        const StaticBox &b = boxes_[items_[k]];
                        if (!first(b, cx, cz, cx0, cz0))
                            continue;
                        const float lo[3] = {b.x0 * 0.01f, b.y0 * 0.01f, b.z0 * 0.01f};
                        const float hi[3] = {b.x1 * 0.01f, b.y1 * 0.01f, b.z1 * 0.01f};
                        float t0 = 0.0f, t1 = best;
                        int ax = -1;
                        bool miss = false;
                        for (int a = 0; a < 3; ++a)
                        {
                            if (inv[a] == 0.0f)
                            {
                                if (oo[a] < lo[a] || oo[a] > hi[a])
                                {
                                    miss = true;
                                    break;
                                }
                                continue;
                            }
                            float ta = (lo[a] - oo[a]) * inv[a], tb = (hi[a] - oo[a]) * inv[a];
                            if (ta > tb)
                            {
                                const float t = ta;
                                ta = tb;
                                tb = t;
                            }
                            if (ta > t0)
                            {
                                t0 = ta;
                                ax = a;
                            }
                            if (tb < t1)
                                t1 = tb;
                            if (t0 > t1)
                            {
                                miss = true;
                                break;
                            }
                        }
                        if (!miss && ax >= 0 && t0 < best)
                        {
                            best = t0;
                            axis = ax;
                        }
                    }
                }
            if (axis < 0)
                return false;
            out.hit = true;
            out.distance = best;
            out.point = o + d * best;
            out.normal = Vector3(axis == 0 ? (dd[0] > 0.0f ? -1.0f : 1.0f) : 0.0f, axis == 1 ? (dd[1] > 0.0f ? -1.0f : 1.0f) : 0.0f,
                                 axis == 2 ? (dd[2] > 0.0f ? -1.0f : 1.0f) : 0.0f);
            out.body = nullptr;
            return true;
        }

    private:
        static constexpr int kCell = 400;

        bool cells(int x0, int x1, int z0, int z1, int &cx0, int &cx1, int &cz0, int &cz1) const
        {
            cx0 = (x0 - minX_) >= 0 ? (x0 - minX_) / kCell : -1;
            cz0 = (z0 - minZ_) >= 0 ? (z0 - minZ_) / kCell : -1;
            cx1 = (x1 - minX_) / kCell;
            cz1 = (z1 - minZ_) / kCell;
            if (x1 < minX_ || z1 < minZ_ || cx0 >= nx_ || cz0 >= nz_)
                return false;
            cx0 = cx0 < 0 ? 0 : cx0;
            cz0 = cz0 < 0 ? 0 : cz0;
            cx1 = cx1 >= nx_ ? nx_ - 1 : cx1;
            cz1 = cz1 >= nz_ ? nz_ - 1 : cz1;
            return true;
        }

        bool first(const StaticBox &b, int cx, int cz, int cx0, int cz0) const
        {
            const int bx = (b.x0 - minX_) / kCell, bz = (b.z0 - minZ_) / kCell;
            return cx == (bx > cx0 ? bx : cx0) && cz == (bz > cz0 ? bz : cz0);
        }

        std::vector<StaticBox> boxes_;
        std::vector<uint16_t> cells_;
        std::vector<uint16_t> items_;
        int minX_ = 0, minZ_ = 0, nx_ = 0, nz_ = 0;
        bool built_ = false;
    };
}
