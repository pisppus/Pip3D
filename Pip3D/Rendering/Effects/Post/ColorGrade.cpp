#include <cmath>

#include "Rendering/Effects/Post/ColorGrade.hpp"

#include "Math/Dither.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"
#include "Rendering/Simd/Effects/Post.hpp"

namespace pip3D
{
    namespace
    {
        constexpr float kIn[3] = {7936.0f, 2016.0f, 248.0f};
        constexpr float kOut[3] = {31.0f, 63.0f, 31.0f};
        constexpr float kLuma[3] = {0.299f, 0.587f, 0.114f};
        constexpr float kMaxCoef = 32000.0f;
        constexpr int kMaxShift = 20;
    }

    namespace
    {
        struct ToneDither
        {
            uint16_t grade[4][8];
            uint16_t gain[4][24];

            constexpr ToneDither() : grade(), gain()
            {
                for (int y = 0; y < 4; ++y)
                    for (int i = 0; i < 8; ++i)
                    {
                        const int d = kDitherMatrix8[y][i];
                        grade[y][i] = static_cast<uint16_t>(d >> 2);
                        gain[y][i] = static_cast<uint16_t>(d * 8);
                        gain[y][8 + i] = static_cast<uint16_t>(d * 32);
                        gain[y][16 + i] = static_cast<uint16_t>(d);
                    }
            }
        };

        alignas(16) constexpr ToneDither kToneDither;

        struct GradeVectors
        {
            uint16_t masks[3][8];
            uint16_t stream[6][8];

            constexpr GradeVectors() : masks(), stream()
            {
                const uint16_t m[3] = {0x1F00, 0x00F8, 0x07E0};
                const uint16_t s[6] = {31, 16384, 63, 256, 31, 8};
                for (int j = 0; j < 8; ++j)
                {
                    for (int i = 0; i < 3; ++i)
                        masks[i][j] = m[i];
                    for (int i = 0; i < 6; ++i)
                        stream[i][j] = s[i];
                }
            }
        };

        alignas(16) constexpr GradeVectors kGradeVectors;

        PIP3D_FORCE_INLINE uint32_t gradeChannel(const detail::GradeTable &t, int row, int ir, int ig, int ib, int dith) noexcept
        {
            const int16_t *k = t.k + 4 * row;
            int64_t v = (static_cast<int64_t>(k[0]) * ir + static_cast<int64_t>(k[1]) * ig + static_cast<int64_t>(k[2]) * ib +
                         static_cast<int64_t>(k[3] + dith) * t.unit[row]) >>
                        t.shift[row];
            v = v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
            v = v < 0 ? 0 : v;
            const int highest = kGradeVectors.stream[2 * row][0];
            v = v > highest ? highest : v;
            return static_cast<uint32_t>((v * kGradeVectors.stream[2 * row + 1][0]) >> 3);
        }
    }

    void ColorGrade::setTint(Color color, float amount) noexcept
    {
        tint_ = color;
        tintAmount_ = clamp(amount, 0.0f, 1.0f);
        dirty_ = true;
    }

    void ColorGrade::reset() noexcept
    {
        tint_ = WHITE;
        tintAmount_ = 1.0f;
        saturation_ = 1.0f;
        contrast_ = 1.0f;
        brightness_ = 0.0f;
        dirty_ = true;
    }

    void ColorGrade::setLook(GradeLook look) noexcept
    {
        reset();
        switch (look)
        {
        case GradeLook::Warm:
            saturation_ = 1.2f;
            contrast_ = 1.12f;
            setTint(rgb(255, 232, 200), 0.8f);
            break;
        case GradeLook::Cold:
            saturation_ = 0.7f;
            brightness_ = -0.06f;
            setTint(rgb(180, 195, 225), 0.8f);
            break;
        case GradeLook::Night:
            saturation_ = 0.7f;
            brightness_ = -0.08f;
            setTint(rgb(150, 180, 255), 0.9f);
            break;
        case GradeLook::Sepia:
            saturation_ = 0.0f;
            contrast_ = 1.15f;
            setTint(rgb(255, 225, 180), 0.9f);
            break;
        default:
            break;
        }
    }

    bool ColorGrade::active() const noexcept
    {
        if (!enabled_)
            return false;
        const bool tinted = tint_.rgb565 != 0xFFFFu && tintAmount_ > 0.0f;
        return saturation_ != 1.0f || contrast_ != 1.0f || brightness_ != 0.0f || tinted;
    }

    const detail::GradeTable &ColorGrade::table(uint32_t exposureGain) noexcept
    {
        if (dirty_ || exposureGain != tableGain_)
        {
            dirty_ = false;
            tableGain_ = exposureGain;
            detail::buildGrade(table_, saturation_, contrast_, brightness_, tint_, tintAmount_, static_cast<float>(exposureGain) * (1.0f / 256.0f));
        }
        return table_;
    }

    void detail::buildGrade(GradeTable &out, float saturation, float contrast, float brightness, Color tint, float amount, float exposure) noexcept
    {
        const float tintMax[3] = {31.0f, 63.0f, 31.0f};
        const uint32_t p = tint.rgb565;
        const float tintChannel[3] = {static_cast<float>(p >> 11), static_cast<float>((p >> 5) & 0x3Fu), static_cast<float>(p & 0x1Fu)};

        for (int i = 0; i < 3; ++i)
        {
            const float gain = 1.0f + amount * (tintChannel[i] / tintMax[i] - 1.0f);
            float coef[3];
            float biggest = 1.0f / 1024.0f;
            for (int j = 0; j < 3; ++j)
            {
                const float m = exposure * gain * contrast * ((i == j ? saturation : 0.0f) + (1.0f - saturation) * kLuma[j]);
                coef[j] = m * kOut[i] / kIn[j];
                if (fabsf(coef[j]) > biggest)
                    biggest = fabsf(coef[j]);
            }

            int shift = 8;
            while (shift < kMaxShift && biggest * static_cast<float>(2 << shift) <= kMaxCoef)
                ++shift;

            const int unit = 1 << (shift - 6);
            const float levels = kOut[i] * gain * (0.5f * (1.0f - contrast) + brightness);

            int16_t *row = out.k + 4 * i;
            for (int j = 0; j < 3; ++j)
                row[j] = static_cast<int16_t>(lroundf(coef[j] * static_cast<float>(1 << shift)));
            row[3] = static_cast<int16_t>(lroundf(levels * 64.0f < -30000.0f ? -30000.0f : (levels * 64.0f > 30000.0f ? 30000.0f : levels * 64.0f)));
            out.unit[i] = static_cast<int16_t>(unit);
            out.shift[i] = static_cast<uint8_t>(shift);
        }
        out.k[12] = out.k[0];
        out.k[13] = out.k[1];
    }

    namespace detail
    {
        void gradeBlocksRef(uint16_t *px, uint32_t blocks, const GradeTable &t, int y) noexcept
        {
            const uint16_t *amount = kToneDither.grade[y & 3];
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const uint32_t p = px[i];
                const int ir = static_cast<int>((p >> 3) & 0x1F00u);
                const int ig = static_cast<int>(p & 0x07E0u);
                const int ib = static_cast<int>((p << 3) & 0x00F8u);
                const int d = amount[i & 7];
                px[i] = static_cast<uint16_t>(gradeChannel(t, 0, ir, ig, ib, d) | gradeChannel(t, 1, ir, ig, ib, d) | gradeChannel(t, 2, ir, ig, ib, d));
            }
        }

        void gradeBlocks(uint16_t *px, uint32_t blocks, const GradeTable &t, int y) noexcept
        {
#if PIP3D_SIMD
            Simd::grade565(px, blocks, t.k, t.unit, kGradeVectors.masks[0], kGradeVectors.stream[0], t.shift[0], t.shift[1], t.shift[2],
                           kToneDither.grade[y & 3]);
#else
            gradeBlocksRef(px, blocks, t, y);
#endif
        }

        void gainBlocksRef(uint16_t *px, uint32_t blocks, uint32_t gain, int y) noexcept
        {
            const uint16_t *amount = kToneDither.gain[y & 3];
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const uint32_t p = px[i];
                const uint32_t d = amount[16 + (i & 7)];
                uint32_t r = ((p >> 11) * gain + d) >> 8;
                uint32_t g = (((p >> 5) & 0x3Fu) * gain + d) >> 8;
                uint32_t b = ((p & 0x1Fu) * gain + d) >> 8;
                r = r > 31u ? 31u : r;
                g = g > 63u ? 63u : g;
                b = b > 31u ? 31u : b;
                px[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }
        }

        void gainBlocks(uint16_t *px, uint32_t blocks, uint32_t gain, int y) noexcept
        {
#if PIP3D_SIMD
            Simd::gain565(px, blocks, gain, kToneDither.gain[y & 3]);
#else
            gainBlocksRef(px, blocks, gain, y);
#endif
        }
    }
}
