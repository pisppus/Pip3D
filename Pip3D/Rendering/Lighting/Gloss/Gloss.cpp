#include <atomic>
#include <cmath>

#include "Core/Display.hpp"
#include "Rendering/Lighting/Gloss/Shared.hpp"
#include "Rendering/Renderer.hpp"
#include "Resources/CubeMap.hpp"

namespace pip3D::detail::gloss
{
    const Pass *g_pass = nullptr;
    namespace
    {
        constexpr int kUnitRows = 8, kProbeRows = 16;
        enum class SideState : uint8_t
        {
            Idle,
            Drawing,
            Ready
        };

        struct Work
        {
            Band band;
            Span window[2];
            std::atomic<int> next[2];
            std::atomic<SideState> state[2];
            uint8_t rows;
        };

        static_assert(sizeof(void *) != 4 || sizeof(Work) <= 112);
        Work g_work;

        bool valid(const GlossFloor &floor)
        {
            return floor.sizeX > 0 && floor.sizeZ > 0 &&
                   std::isfinite(floor.corner.x) && std::isfinite(floor.corner.y) && std::isfinite(floor.corner.z) &&
                   std::isfinite(floor.corner.x + floor.sizeX) && std::isfinite(floor.corner.z + floor.sizeZ);
        }

        bool validProbes(const GlossFloor &floor)
        {
            return (!floor.probesX && !floor.probesZ) ||
                   (floor.soft && floor.probesX > 1 && floor.probesZ > 1);
        }

        bool inBand(const ScreenProjector &pr, const GlossFloor &floor)
        {
            const Vector3 from = floor.corner;
            const auto edge = [&](float y, bool lower) {
                const float dy = y - pr.centerY;
                const float a = pr.bx - dy * pr.wx, b = pr.by - dy * pr.wy, c = pr.bz - dy * pr.wz;
                const float d = pr.bty - dy * pr.wtx;
                const float dx = (lower ? minf(a, 0.0f) : maxf(a, 0.0f)) * floor.sizeX;
                const float dz = (lower ? minf(c, 0.0f) : maxf(c, 0.0f)) * floor.sizeZ;
                return a * from.x + b * from.y + c * from.z + d + dx + dz;
            };
            const float top = static_cast<float>(g_bandOffsetY) - 1.0f;
            const float end = static_cast<float>(g_bandOffsetY + g_bandHeight) + 1.0f;
            return !(edge(top, false) < 0.0f || edge(end, true) > 0.0f);
        }

        Band plan(Renderer &r, const GlossFloor *list, int count, unsigned cuts)
        {
            Band b{};
            b.list = list;
            b.cuts = cuts;
            const auto &cam = r.getCamera();
            const auto &pr = r.getProjector();
            for (int i = 0; i < count; ++i)
            {
                const GlossFloor &f = list[i];
                if (!(cuts & (1u << i)) && valid(f) && f.map && f.map->valid() && validProbes(f) &&
                    (f.amount > 0 || f.edge > 0) && std::isfinite(f.amount) && std::isfinite(f.edge) &&
                    cam.eye.y - f.corner.y > 1e-4f && inBand(pr, f))
                    b.floors |= 1u << i;
            }
            if (!b.floors)
                return b;
            const Vector3 right = cam.right(), forward = cam.forward(), up = right.cross(forward);
            Vector3 dx = right * (1.0f / Vector3(pr.ax, pr.ay, pr.az).dot(right));
            if (absf(dx.y) < 1e-8f)
                dx.y = 0.0f;
            const Vector3 dy = up * (1.0f / Vector3(pr.bx, pr.by, pr.bz).dot(up));
            const float invX = absf(dx.x) > 1e-9f ? 1.0f / dx.x : 0.0f;
            const float invZ = absf(dx.z) > 1e-9f ? 1.0f / dx.z : 0.0f;
            b.view = {cam.eye, forward + dx * (0.5f - pr.centerX) + dy * (0.5f - pr.centerY), dx, dy, pr.wScale, invX, invZ};
            b.frame = r.getFrameBuffer();
            b.depth = r.getZBuffer().data();
            return b;
        }

        void paint(const Band &band, Span window, int from, int to)
        {
            if (window.lo >= window.hi)
                return;
            for (unsigned floors = band.floors; floors; floors &= floors - 1)
                paintFloor(band, band.list[__builtin_ctz(floors)], window, from, to);
        }

        void draw(Renderer &r, const GlossFloor *list, int count, uint8_t cuts)
        {
            const Band b = plan(r, list, count, cuts);
            if (!b.floors)
                return;
            int rows = b.view.across.y == 0.0f && g_bandHeight > kProbeRows ? (g_bandHeight + 1) / 2 : kProbeRows;
            for (unsigned floors = b.floors; floors; floors &= floors - 1)
            {
                const GlossFloor &floor = list[__builtin_ctz(floors)];
                if (!floor.probesX || !floor.map->hasBox())
                {
                    rows = kUnitRows;
                    break;
                }
            }
            std::atomic<int> next{0};
            r.forEachWindow([&](const DisplayConfig &) {
                for (int y = next.fetch_add(rows, std::memory_order_relaxed); y < g_bandHeight;
                     y = next.fetch_add(rows, std::memory_order_relaxed))
                    paint(b, {0, SURFACE_WIDTH}, y, y + rows < g_bandHeight ? y + rows : g_bandHeight);
            });
        }

        bool begin(Renderer &r, const GlossFloor *list, int count, uint8_t cuts, const DisplayConfig *windows)
        {
            Work &work = g_work;
            work.band = plan(r, list, count, cuts);
            if (!work.band.floors)
                return false;
            work.rows = kUnitRows;
            if (work.band.view.across.y == 0.0f)
            {
                bool soft = false, onlyGrid = true;
                for (unsigned floors = work.band.floors; floors; floors &= floors - 1)
                {
                    const GlossFloor &floor = list[__builtin_ctz(floors)];
                    soft |= floor.soft;
                    onlyGrid &= floor.probesX != 0;
                }
                work.rows = onlyGrid ? kProbeRows : soft ? kUnitRows
                                                         : 4;
            }
            for (int side = 0; side < 2; ++side)
            {
                work.window[side] = {windows[side].minX, windows[side].width};
                work.next[side].store(0, std::memory_order_relaxed);
                work.state[side].store(SideState::Idle, std::memory_order_relaxed);
            }
            return true;
        }

        void units(Work &work, int side)
        {
            auto &next = work.next[side];
            for (int y = next.fetch_add(work.rows, std::memory_order_relaxed); y < g_bandHeight;
                 y = next.fetch_add(work.rows, std::memory_order_relaxed))
            {
                const int end = y + work.rows;
                paint(work.band, work.window[side], y, end < g_bandHeight ? end : g_bandHeight);
            }
        }

        void enter(int side)
        {
            g_work.state[side].store(SideState::Drawing, std::memory_order_relaxed);
        }

        uint32_t finish(int side)
        {
            Work &work = g_work;
            work.state[side].store(SideState::Ready, std::memory_order_release);
            const uint32_t start = cpuCycles();
            units(work, side);
            const uint32_t own = cpuCycles() - start;
            const int other = side ^ 1;
            if (work.window[other].lo >= work.window[other].hi)
                return own;
            SideState state = work.state[other].load(std::memory_order_acquire);
            while (state == SideState::Drawing)
                state = work.state[other].load(std::memory_order_acquire);
            if (state == SideState::Ready && work.next[other].load(std::memory_order_relaxed) < g_bandHeight)
            {
                const uint32_t steal = cpuCycles();
                units(work, other);
                return own + (cpuCycles() - steal);
            }
            return own;
        }

        constexpr Pass kPass{draw, begin, enter, finish};
    }
}

namespace pip3D
{
    int Gloss::add(const GlossFloor &floor)
    {
        if (n_ >= kMax || !detail::gloss::valid(floor) || !floor.map || !floor.map->valid() || !detail::gloss::validProbes(floor))
            return -1;
        list_[n_] = floor;
        return n_++;
    }

    bool Gloss::cut(const Vector3 &corner, float sizeX, float sizeZ)
    {
        const GlossFloor area{corner, sizeX, sizeZ};
        if (n_ >= kMax || !detail::gloss::valid(area))
            return false;
        cuts_ |= 1u << n_;
        list_[n_++] = area;
        return true;
    }

    void Gloss::setEnabled(bool on)
    {
        if (on)
            detail::gloss::g_pass = &detail::gloss::kPass;
        enabled_ = on;
    }

    void Renderer::applyGloss()
    {
        if (glossDone_)
            glossDone_ = false;
        else if (gloss_.enabled_ && gloss_.n_)
            detail::gloss::g_pass->draw(*this, gloss_.list_, gloss_.n_, gloss_.cuts_);
    }

    bool Renderer::beginGloss()
    {
        if (!gloss_.enabled_ || !gloss_.n_ || activeSides_ != 2)
            return false;
        const DisplayConfig windows[2] = {sides_[0].cfg, sides_[1].cfg};
        return detail::gloss::g_pass->begin(*this, gloss_.list_, gloss_.n_, gloss_.cuts_, windows);
    }
}
