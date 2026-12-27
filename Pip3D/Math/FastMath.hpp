#pragma once

#include <cmath>
#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_TARGET_ESP32 && defined(__XTENSA__)
#include <xtensa/config/core-isa.h>
#endif

namespace pip3D
{
    inline constexpr float kPi = 3.1415927f;
    inline constexpr float kTwoPi = 6.2831855f;
    inline constexpr float kHalfPi = 1.5707963f;
    inline constexpr float kDegToRad = 0.017453292f;
    inline constexpr float kRadToDeg = 57.29578f;

    namespace detail
    {
        inline const float kSinTable[256] PIP3D_FAST_DATA = {
            0.000000f, 0.024541f, 0.049068f, 0.073565f, 0.098017f, 0.122411f, 0.146730f, 0.170962f,
            0.195090f, 0.219101f, 0.242980f, 0.266713f, 0.290285f, 0.313682f, 0.336890f, 0.359895f,
            0.382683f, 0.405241f, 0.427555f, 0.449611f, 0.471397f, 0.492898f, 0.514103f, 0.534998f,
            0.555570f, 0.575808f, 0.595699f, 0.615232f, 0.634393f, 0.653173f, 0.671559f, 0.689541f,
            0.707107f, 0.724247f, 0.740951f, 0.757209f, 0.773010f, 0.788346f, 0.803208f, 0.817585f,
            0.831470f, 0.844854f, 0.857729f, 0.870087f, 0.881921f, 0.893224f, 0.903989f, 0.914210f,
            0.923880f, 0.932993f, 0.941544f, 0.949528f, 0.956940f, 0.963776f, 0.970031f, 0.975702f,
            0.980785f, 0.985278f, 0.989177f, 0.992480f, 0.995185f, 0.997290f, 0.998795f, 0.999699f,
            1.000000f, 0.999699f, 0.998795f, 0.997290f, 0.995185f, 0.992480f, 0.989177f, 0.985278f,
            0.980785f, 0.975702f, 0.970031f, 0.963776f, 0.956940f, 0.949528f, 0.941544f, 0.932993f,
            0.923880f, 0.914210f, 0.903989f, 0.893224f, 0.881921f, 0.870087f, 0.857729f, 0.844854f,
            0.831470f, 0.817585f, 0.803208f, 0.788346f, 0.773010f, 0.757209f, 0.740951f, 0.724247f,
            0.707107f, 0.689541f, 0.671559f, 0.653173f, 0.634393f, 0.615232f, 0.595699f, 0.575808f,
            0.555570f, 0.534998f, 0.514103f, 0.492898f, 0.471397f, 0.449611f, 0.427555f, 0.405241f,
            0.382683f, 0.359895f, 0.336890f, 0.313682f, 0.290285f, 0.266713f, 0.242980f, 0.219101f,
            0.195090f, 0.170962f, 0.146730f, 0.122411f, 0.098017f, 0.073565f, 0.049068f, 0.024541f,
            0.000000f, -0.024541f, -0.049068f, -0.073565f, -0.098017f, -0.122411f, -0.146730f, -0.170962f,
            -0.195090f, -0.219101f, -0.242980f, -0.266713f, -0.290285f, -0.313682f, -0.336890f, -0.359895f,
            -0.382683f, -0.405241f, -0.427555f, -0.449611f, -0.471397f, -0.492898f, -0.514103f, -0.534998f,
            -0.555570f, -0.575808f, -0.595699f, -0.615232f, -0.634393f, -0.653173f, -0.671559f, -0.689541f,
            -0.707107f, -0.724247f, -0.740951f, -0.757209f, -0.773010f, -0.788346f, -0.803208f, -0.817585f,
            -0.831470f, -0.844854f, -0.857729f, -0.870087f, -0.881921f, -0.893224f, -0.903989f, -0.914210f,
            -0.923880f, -0.932993f, -0.941544f, -0.949528f, -0.956940f, -0.963776f, -0.970031f, -0.975702f,
            -0.980785f, -0.985278f, -0.989177f, -0.992480f, -0.995185f, -0.997290f, -0.998795f, -0.999699f,
            -1.000000f, -0.999699f, -0.998795f, -0.997290f, -0.995185f, -0.992480f, -0.989177f, -0.985278f,
            -0.980785f, -0.975702f, -0.970031f, -0.963776f, -0.956940f, -0.949528f, -0.941544f, -0.932993f,
            -0.923880f, -0.914210f, -0.903989f, -0.893224f, -0.881921f, -0.870087f, -0.857729f, -0.844854f,
            -0.831470f, -0.817585f, -0.803208f, -0.788346f, -0.773010f, -0.757209f, -0.740951f, -0.724247f,
            -0.707107f, -0.689541f, -0.671559f, -0.653173f, -0.634393f, -0.615232f, -0.595699f, -0.575808f,
            -0.555570f, -0.534998f, -0.514103f, -0.492898f, -0.471397f, -0.449611f, -0.427555f, -0.405241f,
            -0.382683f, -0.359895f, -0.336890f, -0.313682f, -0.290285f, -0.266713f, -0.242980f, -0.219101f,
            -0.195090f, -0.170962f, -0.146730f, -0.122411f, -0.098017f, -0.073565f, -0.049068f, -0.024541f};
    }

    PIP3D_FORCE_INLINE uint16_t fastRadToBin(float rad) noexcept
    {
        return static_cast<uint16_t>(static_cast<int32_t>(rad * 10430.378f));
    }

    PIP3D_FORCE_INLINE void fastSinCosBin(uint16_t angle,
                                          float &outSin, float &outCos) noexcept
    {
        const uint8_t idx = static_cast<uint8_t>(angle >> 8);
        const uint8_t idxNext = static_cast<uint8_t>(idx + 1);
        const uint8_t idxCos = static_cast<uint8_t>(idx + 64);
        const uint8_t idxCosN = static_cast<uint8_t>(idxCos + 1);
        const float f = static_cast<float>(angle & 0xFF) * 0.00390625f;

        const float ys0 = detail::kSinTable[idx];
        const float ys1 = detail::kSinTable[idxNext];
        const float yc0 = detail::kSinTable[idxCos];
        const float yc1 = detail::kSinTable[idxCosN];

        outSin = ys0 + f * (ys1 - ys0);
        outCos = yc0 + f * (yc1 - yc0);
    }

    PIP3D_FORCE_INLINE float fastSinBin(uint16_t angle) noexcept
    {
        const uint8_t idx = static_cast<uint8_t>(angle >> 8);
        const uint8_t idxNext = static_cast<uint8_t>(idx + 1);
        const float f = static_cast<float>(angle & 0xFF) * 0.00390625f;

        const float y0 = detail::kSinTable[idx];
        const float y1 = detail::kSinTable[idxNext];
        return y0 + f * (y1 - y0);
    }

    PIP3D_FORCE_INLINE float fastSin(float rad) noexcept
    {
        return fastSinBin(fastRadToBin(rad));
    }

    PIP3D_FORCE_INLINE float fastCos(float rad) noexcept
    {
        return fastSinBin(static_cast<uint16_t>(fastRadToBin(rad) + 16384u));
    }

    PIP3D_FORCE_INLINE void fastSinCos(float rad,
                                       float &outSin, float &outCos) noexcept
    {
        fastSinCosBin(fastRadToBin(rad), outSin, outCos);
    }

    PIP3D_FORCE_INLINE float fastReciprocal(float input) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP && XCHAL_HAVE_FP_RECIP
        float result, temp;
        __asm__(
            "recip0.s %0, %2\n"
            "const.s %1, 1\n"
            "msub.s %1, %2, %0\n"
            "madd.s %0, %0, %1\n"
            : "=&f"(result), "=&f"(temp) : "f"(input));
        return result;
#else
        return 1.0f / input;
#endif
    }

    PIP3D_FORCE_INLINE int fastCeil(float x) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP
        int result;
        __asm__("ceil.s %0, %1, 0" : "=r"(result) : "f"(x));
        return result;
#else
        const int i = static_cast<int>(x);
        return i + (x > static_cast<float>(i));
#endif
    }

    PIP3D_FORCE_INLINE void fastReciprocal2(float a, float b, float &ra, float &rb) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP && XCHAL_HAVE_FP_RECIP
        float t0, t1;
        __asm__(
            "recip0.s %0, %4\n"
            "recip0.s %1, %5\n"
            "const.s %2, 1\n"
            "const.s %3, 1\n"
            "msub.s %2, %4, %0\n"
            "msub.s %3, %5, %1\n"
            "madd.s %0, %0, %2\n"
            "madd.s %1, %1, %3\n"
            : "=&f"(ra), "=&f"(rb), "=&f"(t0), "=&f"(t1)
            : "f"(a), "f"(b));
#else
        ra = 1.0f / a;
        rb = 1.0f / b;
#endif
    }

    PIP3D_FORCE_INLINE void fastReciprocal3(float a, float b, float c,
                                            float &ra, float &rb, float &rc) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP && XCHAL_HAVE_FP_RECIP
        float t0, t1, t2;
        __asm__(
            "recip0.s %0, %6\n"
            "recip0.s %1, %7\n"
            "recip0.s %2, %8\n"
            "const.s %3, 1\n"
            "const.s %4, 1\n"
            "const.s %5, 1\n"
            "msub.s %3, %6, %0\n"
            "msub.s %4, %7, %1\n"
            "msub.s %5, %8, %2\n"
            "madd.s %0, %0, %3\n"
            "madd.s %1, %1, %4\n"
            "madd.s %2, %2, %5\n"
            : "=&f"(ra), "=&f"(rb), "=&f"(rc), "=&f"(t0), "=&f"(t1), "=&f"(t2)
            : "f"(a), "f"(b), "f"(c));
#else
        ra = 1.0f / a;
        rb = 1.0f / b;
        rc = 1.0f / c;
#endif
    }

    PIP3D_FORCE_INLINE void fastReciprocal4(float a, float b, float c, float d,
                                            float &ra, float &rb, float &rc,
                                            float &rd) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP && XCHAL_HAVE_FP_RECIP
        float t0, t1, t2, t3;
        __asm__(
            "recip0.s %0, %8\n"
            "recip0.s %1, %9\n"
            "recip0.s %2, %10\n"
            "recip0.s %3, %11\n"
            "const.s %4, 1\n"
            "const.s %5, 1\n"
            "const.s %6, 1\n"
            "const.s %7, 1\n"
            "msub.s %4, %8, %0\n"
            "msub.s %5, %9, %1\n"
            "msub.s %6, %10, %2\n"
            "msub.s %7, %11, %3\n"
            "madd.s %0, %0, %4\n"
            "madd.s %1, %1, %5\n"
            "madd.s %2, %2, %6\n"
            "madd.s %3, %3, %7\n"
            : "=&f"(ra), "=&f"(rb), "=&f"(rc), "=&f"(rd),
              "=&f"(t0), "=&f"(t1), "=&f"(t2), "=&f"(t3)
            : "f"(a), "f"(b), "f"(c), "f"(d));
#else
        ra = 1.0f / a;
        rb = 1.0f / b;
        rc = 1.0f / c;
        rd = 1.0f / d;
#endif
    }

    PIP3D_FORCE_INLINE float fastInvSqrt(float input) noexcept
    {
#if PIP3D_TARGET_ESP32 && defined(__XTENSA__) && XCHAL_HAVE_FP && XCHAL_HAVE_FP_RSQRT
        float result, f2, f3, f4;
        __asm__(
            "rsqrt0.s %0, %4\n"
            "mul.s %1, %4, %0\n"
            "const.s %2, 3\n"
            "mul.s %2, %2, %0\n"
            "const.s %3, 1\n"
            "msub.s %3, %1, %0\n"
            "maddn.s %0, %2, %3\n"
            : "=&f"(result), "=&f"(f2), "=&f"(f3), "=&f"(f4)
            : "f"(input));
        return result;
#elif PIP3D_TARGET_ESP32 && defined(__riscv_flen) && (__riscv_flen >= 32)
        return 1.0f / sqrtf(input);
#elif PIP3D_TARGET_ESP32
        uint32_t i = __builtin_bit_cast(uint32_t, input);
        i = 0x5F1FFFF9u - (i >> 1);
        const float y = __builtin_bit_cast(float, i);
        return (0.703952253f * y) * (2.38924456f - (input * y) * y);
#else
        return 1.0f / sqrtf(input);
#endif
    }

    PIP3D_FORCE_INLINE float fastSqrt(float x) noexcept
    {
        return x > 0.0f ? x * fastInvSqrt(x) : 0.0f;
    }

    PIP3D_FORCE_INLINE constexpr float fastPow2(int e) noexcept
    {
        return __builtin_bit_cast(float, static_cast<uint32_t>(127 + e) << 23);
    }

    PIP3D_FORCE_INLINE float fastFmod(float x, float y) noexcept
    {
#if PIP3D_TARGET_ESP32
        const float invY = fastReciprocal(y);
        const float q = x * invY;
        if (unlikely(absf(q) > 2.0e9f))
            return fmodf(x, y);

        const int qi = static_cast<int>(q);
        return x - static_cast<float>(qi) * y;
#else
        return fmodf(x, y);
#endif
    }

    PIP3D_FORCE_INLINE float fastWrapCentered(float x, float range) noexcept
    {
        const float half = range * 0.5f;
        float r = fastFmod(x + half, range);
        if (r < 0.0f)
            r += range;
        return r - half;
    }
}
