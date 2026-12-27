#include <algorithm>
#include <array>
#include <cmath>

#include "Core/Display.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Effects/FX/Particles/Particles.hpp"

#include "Core/Mem.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Disc.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kMaxRadius = 2047;
        constexpr int kScreenLimit = 8192;

        enum class Profile
        {
            Linear,
            Squared,
            Flat,
        };

        template <Profile P>
        consteval std::array<uint8_t, Rasterizer::detail::kRadialSize> makeProfile()
        {
            std::array<uint8_t, Rasterizer::detail::kRadialSize> p{};
            for (int i = 0; i < Rasterizer::detail::kRadialSize; ++i)
            {
                const int k = Rasterizer::detail::kRadialSteps - i;
                if constexpr (P == Profile::Linear)
                    p[i] = static_cast<uint8_t>((k * 255 + 64) / 128);
                else if constexpr (P == Profile::Squared)
                    p[i] = static_cast<uint8_t>((k * k * 255 + 8192) / 16384);
                else
                    p[i] = static_cast<uint8_t>(k >= 16 ? 255 : (k * 255 + 8) / 16);
            }
            return p;
        }

        constexpr auto kSoftProfile = makeProfile<Profile::Linear>();
        constexpr auto kGlowProfile = makeProfile<Profile::Squared>();
        constexpr auto kSolidProfile = makeProfile<Profile::Flat>();

        struct Mark
        {
            int16_t x, y;
            int16_t r;
            int16_t tx, ty;
            uint16_t z;
            uint16_t color;
            uint8_t alpha;
            uint8_t pad;
        };
        static_assert(sizeof(Mark) == 16, "Mark must stay 16 bytes");

        struct Target
        {
            uint16_t *fb;
            const uint16_t *depth;
            int top, bottom;
            int left, right;
        };

        PIP3D_FORCE_INLINE int clampScreen(float v) noexcept
        {
            const int i = static_cast<int>(v);
            return i < -kScreenLimit ? -kScreenLimit : (i > kScreenLimit ? kScreenLimit : i);
        }

        const uint8_t *profileOf(ParticleShape shape) noexcept
        {
            switch (shape)
            {
            case ParticleShape::Bright:
                return kGlowProfile.data();
            case ParticleShape::Solid:
                return kSolidProfile.data();
            default:
                return kSoftProfile.data();
            }
        }

        template <bool Add>
        void paintStreak(const Target &t, const Mark &m) noexcept
        {
            int x = m.x;
            int y = m.y;
            const int x1 = m.tx;
            const int y1 = m.ty;
            if (std::max(x, x1) + 1 < t.left || std::min(x, x1) >= t.right ||
                std::max(y, y1) + 1 < t.top || std::min(y, y1) >= t.bottom)
                return;

            const uint32_t a = m.alpha + (m.alpha >> 7);
            if (a == 0)
                return;
            const uint32_t ia = 256u - a;
            const uint32_t pr = (static_cast<uint32_t>(m.color) >> 11) * a;
            const uint32_t pg = ((static_cast<uint32_t>(m.color) >> 5) & 0x3Fu) * a;
            const uint32_t pb = (static_cast<uint32_t>(m.color) & 0x1Fu) * a;
            const int zlim = static_cast<int>(m.z) + 5;
            const unsigned width = static_cast<unsigned>(t.right - t.left);
            const unsigned height = static_cast<unsigned>(t.bottom - t.top);

            auto plot = [&](int px, int py) {
                if (static_cast<unsigned>(px - t.left) >= width || static_cast<unsigned>(py - t.top) >= height)
                    return;
                const int row = py - t.top;
                if (static_cast<int>(t.depth[row * ZBuffer::kStride + px] & kZDepthMask) > zlim)
                    return;
                uint16_t &dst = t.fb[row * SURFACE_WIDTH + px];
                const uint32_t d8 = kDitherMatrix8[py & 3][px & 3];
                const uint32_t d = dst;
                uint32_t r, g, b;
                if (Add)
                {
                    r = std::min<uint32_t>((d >> 11) + ((pr + d8) >> 8), 31u);
                    g = std::min<uint32_t>(((d >> 5) & 0x3Fu) + ((pg + d8) >> 8), 63u);
                    b = std::min<uint32_t>((d & 0x1Fu) + ((pb + d8) >> 8), 31u);
                }
                else
                {
                    r = ((d >> 11) * ia + pr + d8) >> 8;
                    g = (((d >> 5) & 0x3Fu) * ia + pg + d8) >> 8;
                    b = ((d & 0x1Fu) * ia + pb + d8) >> 8;
                }
                dst = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            };

            const int dx = std::abs(x1 - x);
            const int dy = -std::abs(y1 - y);
            const int sx = x < x1 ? 1 : -1;
            const int sy = y < y1 ? 1 : -1;
            const bool wide = dx >= -dy;
            int err = dx + dy;
            for (;;)
            {
                plot(x, y);
                if (wide)
                    plot(x, y + 1);
                else
                    plot(x + 1, y);
                if (x == x1 && y == y1)
                    break;
                const int e2 = 2 * err;
                if (e2 >= dy)
                {
                    err += dy;
                    x += sx;
                }
                if (e2 <= dx)
                {
                    err += dx;
                    y += sy;
                }
            }
        }

        PIP3D_FORCE_INLINE void paintDisc(const Target &t, const Mark &m, const EmitterConfig &c) noexcept
        {
            int tall = static_cast<int>(static_cast<float>(m.r) * c.stretch + 0.5f);
            tall = tall < 1 ? 1 : (tall > 255 ? 255 : tall);
            if (m.y + tall < t.top || m.y - tall >= t.bottom)
                return;
            if (m.r <= 181)
            {
                Rasterizer::detail::DiscParams p;
                p.cx = m.x;
                p.cy = m.y;
                p.rx = m.r;
                p.ry = tall;
                p.shape = c.shape == ParticleShape::Bright  ? Rasterizer::detail::RadialShape::Glow
                          : c.shape == ParticleShape::Solid ? Rasterizer::detail::RadialShape::Solid
                                                            : Rasterizer::detail::RadialShape::Soft;
                p.color = Color(m.color);
                p.alpha = m.alpha;
                p.erode = m.r < 12 ? 0 : static_cast<uint16_t>(c.noise * 1024.0f);
                p.seedA = static_cast<uint16_t>(m.tx);
                p.seedB = static_cast<uint16_t>(m.ty);
                p.pick = m.pad;
                p.hot = c.heat;
                Rasterizer::detail::blitDisc(t.fb, t.depth, m.z + 5, t.left, t.right, p, c.additive, t.top, t.bottom);
                return;
            }
            Rasterizer::detail::blitRadialDepth(t.fb, t.depth, m.z + 5, t.left, t.right, m.x, m.y, m.r, profileOf(c.shape), Color(m.color),
                                                m.alpha, !c.additive, t.top, t.bottom);
        }

        uint32_t bandBits(int minY, int maxY, int height) noexcept
        {
            minY = std::max(minY, 0);
            maxY = std::min(maxY, height - 1);
            if (minY > maxY)
                return 0;
            const int first = minY / SCREEN_BAND_HEIGHT;
            const int last = maxY / SCREEN_BAND_HEIGHT;
            return (2u << last) - (1u << first);
        }
    }

    bool Emitter::shownIn(int bandTop) const noexcept
    {
        if (shown_ == 0)
            return false;
        if (g_bandHeight != SCREEN_BAND_HEIGHT)
            return true;
        return ((bandMask_ >> (bandTop / SCREEN_BAND_HEIGHT)) & 1u) != 0;
    }

    void Emitter::prepare(Renderer &r)
    {
        const uint32_t view = r.getViewProjVersion();
        if (!dirty_ && view == view_)
            return;
        dirty_ = false;
        view_ = view;
        rebuilt_ = true;
        shown_ = 0;
        bandMask_ = 0;
        if (live_ == 0)
            return;

        const uint32_t bytes = static_cast<uint32_t>(capacity_) * sizeof(Mark);
        if (bytes != markBytes_)
        {
            memFree(marks_);
            marks_ = memAlloc(bytes, 16);
            markBytes_ = marks_ ? bytes : 0;
            if (!marks_)
                return;
        }

        const Camera &cam = r.getCamera();
        const Viewport &vp = r.getViewport();
        const ScreenProjector &proj = r.getProjector();
        const float spanSize = config_.sizeTo - config_.sizeFrom;
        const float peak = 255.0f * config_.alpha;
        const float fadeIn = config_.fadeIn;
        const float invFade = fadeIn > 0.0f ? fastReciprocal(fadeIn) : 0.0f;
        const float sizeVar = config_.sizeVar;
        const int height = vp.height;
        const int width = vp.width;

        auto alphaAt = [&](float t) {
            float a = 1.0f - t;
            if (t < fadeIn)
                a *= t * invFade;
            const int v = static_cast<int>(a * peak);
            return v > 255 ? 255 : v;
        };
        auto sizeAt = [&](const Particle &p, float t) {
            float size = config_.sizeFrom + spanSize * t;
            if (sizeVar > 0.0f)
                size *= 1.0f + sizeVar * (static_cast<float>(p.rnd >> 24) * (2.0f / 255.0f) - 1.0f);
            return size;
        };

        const float scale = 0.5f * fastReciprocal(tanf(cam.fovY * kDegToRad * 0.5f)) *
                            (static_cast<float>(height) * 0.5f) / proj.wScale;
        const bool streak = config_.shape == ParticleShape::Spark;
        const bool noisy = config_.noise > 0.0f;
        Mark *marks = static_cast<Mark *>(marks_);
        const bool fogOn = Rasterizer::detail::g_fogState.enabled;
        const bool additive = config_.additive;
        const Rasterizer::detail::FogMix fogMix = Rasterizer::detail::FogMix::now();
        uint16_t n = 0;
        for (uint16_t i = 0; i < live_; ++i)
        {
            const Particle &p = pool_[i];
            const float t = std::min(p.t, 1.0f);
            int alpha = alphaAt(t);
            if (alpha <= 0)
                continue;

            const Vector3 s = proj.project(p.position);
            if (!(s.z > 0.0f && s.z < kZUnits))
                continue;

            Mark &m = marks[n];
            m.x = static_cast<int16_t>(clampScreen(s.x));
            m.y = static_cast<int16_t>(clampScreen(s.y));
            m.z = static_cast<uint16_t>(zCode(s.z));
            m.color = tint(t).rgb565;
            if (fogOn)
            {
                const uint32_t f8 = Rasterizer::detail::g_fogState.level8[Rasterizer::detail::fogIndex(Rasterizer::detail::fogDepth(s.z))];
                if (additive)
                    alpha = static_cast<int>((static_cast<uint32_t>(alpha) * (Rasterizer::detail::kFogFull - f8)) >> 8);
                else
                    m.color = fogMix.blend8(m.color, f8, 128u);
                if (alpha <= 0)
                    continue;
            }
            m.alpha = static_cast<uint8_t>(alpha);

            int minY, maxY;
            if (streak)
            {
                const float tail = std::min(config_.tail, p.t / p.rate);
                const Vector3 e = proj.project(p.position - p.velocity * tail);
                const bool ok = e.z > 0.0f && e.z < kZUnits;
                m.tx = ok ? static_cast<int16_t>(clampScreen(e.x)) : m.x;
                m.ty = ok ? static_cast<int16_t>(clampScreen(e.y)) : m.y;
                m.r = 0;
                if (std::max(m.x, m.tx) < 0 || std::min(m.x, m.tx) >= width ||
                    std::max(m.y, m.ty) < 0 || std::min(m.y, m.ty) >= height)
                    continue;
                minY = std::min<int>(m.y, m.ty);
                maxY = std::max<int>(m.y, m.ty) + 1;
            }
            else
            {
                int radius = static_cast<int>(sizeAt(p, t) * scale * s.z);
                if (radius <= 0)
                    continue;
                radius = std::min(radius, kMaxRadius);
                m.r = static_cast<int16_t>(radius);
                const int tall = std::min(static_cast<int>(static_cast<float>(radius) * config_.stretch + 0.5f), kMaxRadius);
                if (m.x + radius < 0 || m.x - radius >= width || m.y + tall < 0 || m.y - tall >= height)
                    continue;
                minY = m.y - tall;
                maxY = m.y + tall;
                if (noisy)
                {
                    m.tx = static_cast<int16_t>((p.rnd >> 4) + static_cast<uint32_t>(t * 24000.0f));
                    m.ty = static_cast<int16_t>((p.rnd >> 16) - static_cast<uint32_t>(t * 16000.0f));
                    m.pad = static_cast<uint8_t>(p.rnd >> 24);
                }
            }
            bandMask_ |= bandBits(minY, maxY, height);
            ++n;
        }
        shown_ = n;
    }

    void Emitter::paint(Renderer &r, int left, int right) const
    {
        const Target t{r.getFrameBuffer(), r.getZBuffer().data(),
                       g_bandOffsetY, g_bandOffsetY + g_bandHeight, left, right};
        const Mark *marks = static_cast<const Mark *>(marks_);
        const bool add = config_.additive;
        if (config_.shape == ParticleShape::Spark)
        {
            for (uint16_t i = 0; i < shown_; ++i)
                add ? paintStreak<true>(t, marks[i]) : paintStreak<false>(t, marks[i]);
            return;
        }

        for (uint16_t i = 0; i < shown_; ++i)
            paintDisc(t, marks[i], config_);
    }

    void Particles::sortFlat()
    {
        uint32_t total = 0;
        for (const Emitter *e : emitters_)
            total += e->shown_;
        if (total > orderCap_)
        {
            memFree(order_);
            order_ = static_cast<Ref *>(memAlloc(sizeof(Ref) * total, 4));
            orderCap_ = order_ ? total : 0;
        }
        orderLen_ = 0;
        if (!order_)
            return;
        for (size_t em = 0; em < emitters_.size(); ++em)
        {
            const Emitter *e = emitters_[em];
            const Mark *marks = static_cast<const Mark *>(e->marks_);
            for (uint16_t i = 0; i < e->shown_; ++i)
                order_[orderLen_++] = {marks[i].z, i, static_cast<uint16_t>(em)};
        }
        std::sort(order_, order_ + orderLen_, [](const Ref &a, const Ref &b) { return a.z < b.z; });
    }

    void Particles::paintSorted(Renderer &r, int left, int right) const
    {
        const Target t{r.getFrameBuffer(), r.getZBuffer().data(),
                       g_bandOffsetY, g_bandOffsetY + g_bandHeight, left, right};
        const int top = g_bandOffsetY;
        for (uint32_t n = 0; n < orderLen_; ++n)
        {
            const Ref &ref = order_[n];
            const Emitter &e = *emitters_[ref.emitter];
            if (!e.shownIn(top))
                continue;
            const Mark &m = static_cast<const Mark *>(e.marks_)[ref.index];
            const bool add = e.config_.additive;
            if (e.config_.shape == ParticleShape::Spark)
                add ? paintStreak<true>(t, m) : paintStreak<false>(t, m);
            else
                paintDisc(t, m, e.config_);
        }
    }

    void Particles::draw(Renderer &r)
    {
        const int top = g_bandOffsetY;
        bool visible = false;
        bool rebuilt = false;
        int sources = 0;
        bool mixes = false;
        for (Emitter *emitter : emitters_)
        {
            emitter->prepare(r);
            rebuilt |= emitter->rebuilt_;
            emitter->rebuilt_ = false;
            stale_ |= rebuilt;
            visible |= emitter->shownIn(top);
            if (emitter->shown_ != 0)
            {
                ++sources;
                mixes |= !emitter->config_.additive;
            }
        }
        if (!visible)
            return;

        const bool sorted = sources > 1 && mixes;
        if (sorted && stale_)
        {
            sortFlat();
            stale_ = false;
        }
        if (sorted)
            r.forEachWindow([&](const DisplayConfig &win) { paintSorted(r, win.minX, win.width); });
        else
            r.forEachWindow([&](const DisplayConfig &win) {
                for (const Emitter *emitter : emitters_)
                    if (emitter->shownIn(top))
                        emitter->paint(r, win.minX, win.width); });
    }
}
