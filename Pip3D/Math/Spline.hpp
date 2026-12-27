#pragma once

#include <cmath>

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    PIP3D_FORCE_INLINE Vector3 catmullRom(const Vector3 &p0, const Vector3 &p1,
                                          const Vector3 &p2, const Vector3 &p3,
                                          float t) noexcept
    {
        const Vector3 d2 = p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3;
        const Vector3 d3 = p3 - p0 + (p1 - p2) * 3.0f;
        return p1 + (p2 - p0 + (d2 + d3 * t) * t) * (0.5f * t);
    }

    namespace detail
    {
        PIP3D_FORCE_INLINE Vector3 splineSlope(const Vector3 &p0, const Vector3 &p1,
                                               const Vector3 &p2, const Vector3 &p3,
                                               float t) noexcept
        {
            const Vector3 d2 = p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3;
            const Vector3 d3 = (p3 - p0 + (p1 - p2) * 3.0f) * 1.5f;
            return (d3 * t + d2) * t + (p2 - p0) * 0.5f;
        }
    }

    class CatmullRomPath
    {
    public:
        CatmullRomPath() noexcept = default;

        void setPoints(const Vector3 *pts, int n, bool looped = false) noexcept
        {
            points_ = pts;
            count_ = (pts && n > 0) ? n : 0;
            looped_ = looped;
        }

        int pointCount() const noexcept { return count_; }
        bool isLooped() const noexcept { return looped_; }

        Vector3 pos(float t) const noexcept
        {
            if (count_ == 0)
                return Vector3();
            if (count_ == 1 || t <= 0.0f)
                return points_[0];
            if (!looped_ && t >= 1.0f)
                return points_[count_ - 1];
            if (looped_)
            {
                t -= floorf(t);
                if (t <= 0.0f)
                    return points_[0];
            }
            if (count_ == 2 && !looped_)
                return points_[0] + (points_[1] - points_[0]) * t;

            int i0, i1, i2, i3;
            const float local = segmentAt(t, i0, i1, i2, i3);
            return catmullRom(points_[i0], points_[i1], points_[i2], points_[i3], local);
        }

        Vector3 dir(float t) const noexcept
        {
            if (count_ < 2)
                return Vector3(0.0f, 0.0f, 1.0f);
            if (looped_)
            {
                t -= floorf(t);
            }
            else
            {
                t = clamp(t, 0.0f, 1.0f);
                if (count_ == 2)
                    return points_[1] - points_[0];
            }

            int i0, i1, i2, i3;
            const float local = segmentAt(t, i0, i1, i2, i3);
            return detail::splineSlope(points_[i0], points_[i1], points_[i2], points_[i3], local);
        }

    private:
        PIP3D_FORCE_INLINE float segmentAt(float t, int &i0, int &i1, int &i2, int &i3) const noexcept
        {
            const int segCount = looped_ ? count_ : count_ - 1;
            const int seg = static_cast<int>(t * segCount);
            const float local = t * segCount - static_cast<float>(seg);
            i1 = looped_ ? seg % count_ : seg;
            i2 = looped_ ? (seg + 1) % count_ : seg + 1;
            i0 = looped_ ? (seg + count_ - 1) % count_
                         : (seg > 0 ? seg - 1 : 0);
            i3 = looped_ ? (seg + 2) % count_
                         : (seg + 2 < count_ ? seg + 2 : count_ - 1);
            return local;
        }

        const Vector3 *points_ = nullptr;
        int count_ = 0;
        bool looped_ = false;
    };
}
