#pragma once

#include <type_traits>

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Math/Vector.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    class Glow;
    struct ScreenProjector;
    namespace detail
    {
        struct BloomState;
        struct BloomJob;
    }

    class Bloom
    {
    public:
        Bloom() = default;
        ~Bloom();
        Bloom(const Bloom &) = delete;
        Bloom &operator=(const Bloom &) = delete;

        void setEnabled(bool on) noexcept;
        bool isEnabled() const noexcept { return enabled_; }

        void setThreshold(float level) noexcept { threshold_ = clamp(level, 0.0f, 0.95f); }
        float getThreshold() const noexcept { return threshold_; }

        void setIntensity(float value) noexcept { intensity_ = clamp(value, 0.0f, 2.0f); }
        float getIntensity() const noexcept { return intensity_; }

        void setRadius(float value) noexcept { radius_ = clamp(value, 0.0f, 1.0f); }
        float getRadius() const noexcept { return radius_; }

        void setKnee(float value) noexcept { knee_ = clamp(value, 0.0f, 1.0f); }
        float getKnee() const noexcept { return knee_; }

        void setWhite(float value) noexcept { white_ = clamp(value, 0.0f, 1.0f); }
        float getWhite() const noexcept { return white_; }

        void setTint(Color color) noexcept { tint_ = color; }
        Color getTint() const noexcept { return tint_; }

        void reset() noexcept;

    private:
        friend class Renderer;

        bool active() const noexcept { return enabled_ && intensity_ > 0.0f; }
        const detail::BloomJob *begin(Renderer &r, uint16_t *band, int bandTop, Glow *glow) noexcept;
        void startFrame(const ScreenProjector &proj, const Vector3 &eye, const Vector3 &forward, const Glow *glow) noexcept;
        void inject(const uint16_t *sums, int row0) noexcept;
        bool build(int bandTop) noexcept;
        bool reserve() noexcept;
        void release() noexcept;

        detail::BloomState *state_ = nullptr;
        Vector3 lastForward_;
        Color tint_ = WHITE;
        float threshold_ = 0.6f;
        float intensity_ = 0.8f;
        float radius_ = 0.5f;
        float white_ = 0.35f;
        float knee_ = 0.4f;
        float kneeBuilt_ = -1.0f;
        uint32_t frame_ = 0xFFFFFFFFu;
        uint32_t failedAt_ = 0xFFFFFFFFu;
        int32_t fine_[3] = {};
        int32_t haze_[3] = {};
        int16_t whiteK_ = 0;
        uint32_t glowMul_[3] = {};
        bool bright_ = false;
        bool enabled_ = false;
        bool haveLast_ = false;
    };
}

namespace pip3D::detail
{
    inline constexpr int kBloomCell = 8;
    inline constexpr int kBloomCols = SURFACE_WIDTH / kBloomCell;
    inline constexpr int kBloomRows = SURFACE_HEIGHT / kBloomCell;
    inline constexpr int kBloomNodes = kBloomCols + 1;
    inline constexpr int kBloomStride = (kBloomNodes + 7) & ~7;
    inline constexpr int kBloomBandCells = SCREEN_BAND_HEIGHT / kBloomCell;
    inline constexpr int kBloomLines = kBloomBandCells + 2;
    inline constexpr int kBloomChannel = kBloomLines * kBloomStride;
    inline constexpr int kBloomCellStride = (kBloomCols + 3) & ~3;
    inline constexpr int kBloomHazeCols = kBloomCols / 2;
    inline constexpr int kBloomHazeRows = kBloomRows / 2;
    inline constexpr int kBloomHazeStride = (kBloomHazeCols + 3) & ~3;

    inline constexpr int kBloomSplit = ((kBloomStride / 2) + 7) & ~7;
    inline constexpr int kBloomPartNodes = kBloomStride - kBloomSplit > kBloomSplit ? kBloomStride - kBloomSplit : kBloomSplit;

    inline constexpr int kBloomEffRows = kBloomLines + 2;
    inline constexpr int kBloomStaleSlots = 2;

    using BloomIdx = std::conditional_t<(kBloomCols < 255), uint8_t, uint16_t>;
    inline constexpr BloomIdx kBloomNone = static_cast<BloomIdx>(~BloomIdx{0});
    inline constexpr int kBloomFreshWords = (kBloomRows + 63) / 64;

    inline constexpr uint32_t kBloomWordMask = 0x0FF3FCFFu;
    inline constexpr uint32_t kBloomRound1 = 0x00100401u;
    inline constexpr uint32_t kBloomRound2 = 0x00200802u;

    struct BloomJob
    {
        const int16_t *lines;
        BloomIdx first[kBloomBandCells];
        BloomIdx last[kBloomBandCells];
    };

    struct BloomRowIn
    {
        const int16_t *a;
        const int16_t *b;
        const int16_t *c;
        int f;
        int y;
    };

    uint32_t bloomBright(const uint16_t *px, uint32_t blocks, const uint16_t *kv, uint32_t *out) noexcept;
    void bloomBrightRef(const uint16_t *px, uint32_t blocks, const uint16_t *kv, uint32_t *out) noexcept;

    void bloomTri(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps) noexcept;
    void bloomTriRef(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *c, uint32_t steps) noexcept;

    void bloomZip(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps) noexcept;
    void bloomZipRef(uint32_t *dst, const uint32_t *a, const uint32_t *b, uint32_t steps) noexcept;

    struct BloomPlanes
    {
        int16_t *r;
        int16_t *g;
        int16_t *b;
    };
    void bloomNodes(const BloomPlanes &dst, const uint32_t *src, uint32_t groups, const int16_t *p) noexcept;
    void bloomNodesRef(const BloomPlanes &dst, const uint32_t *src, uint32_t groups, const int16_t *p) noexcept;

    void bloomSpan(const BloomPlanes &src, uint32_t groups, uint8_t *flags) noexcept;
    void bloomSpanRef(const BloomPlanes &src, uint32_t groups, uint8_t *flags) noexcept;

    void bloomWhite(const BloomPlanes &dst, uint32_t groups, const int16_t *k) noexcept;
    void bloomWhiteRef(const BloomPlanes &dst, uint32_t groups, const int16_t *k) noexcept;

    void bloomRow(uint16_t *px, uint32_t first, uint32_t blocks, const BloomRowIn &in) noexcept;
    void bloomRowRef(uint16_t *px, uint32_t first, uint32_t blocks, const BloomRowIn &in) noexcept;

    void bloomChunk(const BloomJob &job, uint16_t *band, int chunk, int bandTop) noexcept;
}
