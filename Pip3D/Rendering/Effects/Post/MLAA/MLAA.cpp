#include "Rendering/Effects/Post/MLAA/Shared.hpp"

namespace pip3D::detail::aa
{
    PIP3D_FORCE_INLINE bool zClear(const uint16_t *z, int pixels) noexcept
    {
#if PIP3D_SIMD
        return !Simd::aaZAny(z, static_cast<uint32_t>(pixels) / 16);
#else
        const uint32_t *w = reinterpret_cast<const uint32_t *>(z);
        for (int i = 0; i < pixels / 2; ++i)
            if (w[i])
                return false;
        return true;
#endif
    }

    PIP3D_FORCE_INLINE void zeroHalfMask(uint8_t *p) noexcept { std::memset(p, 0, kChunks); }

    PIP3D_FORCE_INLINE void flagsOf(AaScratch &m, const uint16_t *row, int h, uint8_t *mask) noexcept
    {
        const int off = h * kHalf;
        int8_t *pl = m.pl[h] + kPad;
        {
            int q0, q1, q2;
            planesOf(row[off > 0 ? off - 1 : 0], q0, q1, q2);
            pl[-1] = static_cast<int8_t>(q0);
            pl[kPlane - 1] = static_cast<int8_t>(q1);
            pl[2 * kPlane - 1] = static_cast<int8_t>(q2);
        }
        AaFlagArgs a = {row + off, pl, mask, &m.prm, kChunks / 2};
#if PIP3D_SIMD
        Simd::aaFlags(a);
#else
        aaFlagsRef(a);
#endif
    }

    IRAM_ATTR PIP3D_NOINLINE void produce(AaScratch &m, const uint16_t *row, int y, int h) noexcept
    {
        uint8_t *mask = reinterpret_cast<uint8_t *>(&m.rows[rowOf(y)]) + h * kChunks;
        if (m.z)
        {
            const bool sky = zClear(m.z + static_cast<size_t>(y) * kW + h * kHalf, kHalf);
            const bool skip = sky && (y == 0 || m.skyPrev[h]);
            m.skyPrev[h] = sky;
            if (skip)
            {
                zeroHalfMask(mask);
                zeroHalfMask(mask + AAM_WT);
                zeroHalfMask(mask + AAM_SL);
                zeroHalfMask(mask + AAM_WL);
                return;
            }
            if (y > 0 && m.plRow[h] != y - 1)
            {
                alignas(4) uint8_t scrap[sizeof(AaMaskRow)];
                flagsOf(m, row - kW, h, scrap);
            }
            m.plRow[h] = y;
        }
        flagsOf(m, row, h, mask);
        if (y == 0)
        {
            std::memset(mask, 0, kChunks);
            std::memset(mask + AAM_WT, 0, kChunks);
        }
    }

    struct AaJob
    {
        AaScratch *mem;
        uint16_t *band;
    };

    IRAM_ATTR void work(void *user, int part)
    {
        const AaJob &j = *static_cast<const AaJob *>(user);
        AaScratch &m = *j.mem;
        for (;;)
        {
            const int b = m.doneB;
            if (b > kRows)
                return;
            const int a = m.doneA;
            if (a > (b < kRows ? b : kRows - 1) && tryLock(&m.lockB))
            {
                if (m.doneB == b)
                {
                    vertical(m, j.band, b);
                    fence();
                    m.doneB = b + 1;
                }
                unlock(&m.lockB);
                continue;
            }
            const int need = a + 1 < kRows ? a + 1 : kRows - 1;
            if (a < kRows && m.doneP[0] > need && m.doneP[1] > need && tryLock(&m.lockA))
            {
                if (m.doneA == a)
                {
                    horizontal(m, j.band, a);
                    fence();
                    m.doneA = a + 1;
                }
                unlock(&m.lockA);
                continue;
            }
            for (int k = 0; k < 2; ++k)
            {
                const int h = (part ^ k) & 1;
                const int y = m.doneP[h];
                if (y < kRows && y - b <= kRing - 2 && y - a <= kRing - 3 && tryLock(&m.lockP[h]))
                {
                    if (m.doneP[h] == y && y - m.doneB <= kRing - 2 && y - m.doneA <= kRing - 3)
                    {
                        produce(m, j.band + static_cast<size_t>(y) * kW, y, h);
                        fence();
                        m.doneP[h] = y + 1;
                    }
                    unlock(&m.lockP[h]);
                    break;
                }
            }
        }
    }
}

namespace pip3D::detail
{
    using namespace aa;
    void aaFlagsRef(const AaFlagArgs &a) noexcept
    {
        const int ts = a.prm->ts[0];
        const int tw = a.prm->tw[0];
        const auto absInt = [](int v) { return v < 0 ? -v : v; };
        for (int c = 0; c < static_cast<int>(a.chunks); ++c)
        {
            uint32_t st = 0, wt = 0, sl = 0, wl = 0;
            for (int i = 0; i < 16; ++i)
            {
                const int x = c * 16 + i;
                int q0, q1, q2;
                planesOf(a.px[x], q0, q1, q2);
                int dt = absInt(q0 - a.pl[x]);
                int d1 = absInt(q1 - a.pl[kPlane + x]), d2 = absInt(q2 - a.pl[2 * kPlane + x]);
                dt = d1 > dt ? d1 : dt;
                dt = d2 > dt ? d2 : dt;
                a.pl[x] = static_cast<int8_t>(q0);
                a.pl[kPlane + x] = static_cast<int8_t>(q1);
                a.pl[2 * kPlane + x] = static_cast<int8_t>(q2);
                int dl = absInt(q0 - a.pl[x - 1]);
                d1 = absInt(q1 - a.pl[kPlane + x - 1]);
                d2 = absInt(q2 - a.pl[2 * kPlane + x - 1]);
                dl = d1 > dl ? d1 : dl;
                dl = d2 > dl ? d2 : dl;
                st |= dt > ts ? 1u << i : 0u;
                wt |= dt > tw ? 1u << i : 0u;
                sl |= dl > ts ? 1u << i : 0u;
                wl |= dl > tw ? 1u << i : 0u;
            }
            a.mask[2 * c] = static_cast<uint8_t>(st);
            a.mask[2 * c + 1] = static_cast<uint8_t>(st >> 8);
            a.mask[AAM_WT + 2 * c] = static_cast<uint8_t>(wt);
            a.mask[AAM_WT + 2 * c + 1] = static_cast<uint8_t>(wt >> 8);
            a.mask[AAM_SL + 2 * c] = static_cast<uint8_t>(sl);
            a.mask[AAM_SL + 2 * c + 1] = static_cast<uint8_t>(sl >> 8);
            a.mask[AAM_WL + 2 * c] = static_cast<uint8_t>(wl);
            a.mask[AAM_WL + 2 * c + 1] = static_cast<uint8_t>(wl >> 8);
        }
    }

    AaScratch *aaCreate() noexcept
    {
        void *mem = memAllocHot(sizeof(AaScratch), 16);
        return mem ? new (mem) AaScratch{} : nullptr;
    }

    size_t aaScratchSize() noexcept { return sizeof(AaScratch); }

    void aaDestroy(AaScratch *mem) noexcept { memFree(mem); }

    static void aaSlice(AaScratch &m, uint16_t *band, int level, int bandY, const uint16_t *z) noexcept
    {
        if (m.level != level)
        {
            m.prm = AaParams(level);
            m.level = level;
        }
        if (z)
        {
            const bool clear = zClear(z, kW * kRows);
            if (clear)
            {
                m.nextY = 0;
                return;
            }
        }
        const bool carryIn = bandY > 0 && bandY == m.nextY;
        if (!carryIn)
        {
            std::memset(m.vStrong, 0, sizeof(m.vStrong));
            std::memset(m.carryL, 0, sizeof(m.carryL));
            m.vLive = 0;
        }
        m.bandY = bandY;
        m.z = z;
        m.plRow[0] = m.plRow[1] = -1;
        m.skyPrev[0] = m.skyPrev[1] = 0;
        m.carryOut = bandY + kRows < SURFACE_HEIGHT;
        m.nextY = m.carryOut ? bandY + kRows : 0;
        m.doneP[0] = 0;
        m.doneP[1] = 0;
        m.doneA = 0;
        m.doneB = 0;
        m.lockP[0] = 0;
        m.lockP[1] = 0;
        m.lockA = 0;
        m.lockB = 0;
        fence();
        AaJob job = {&m, band};
        JobSystem::runTwo(&work, &job);
    }
}

namespace pip3D::detail
{
    void aaBand(AaScratch &m, uint16_t *band, int level, int bandY, const uint16_t *z) noexcept
    {
        for (int r = 0; r < kAaBandRows; r += kRows)
            aaSlice(m, band + static_cast<size_t>(r) * kW, level, bandY + r, z ? z + static_cast<size_t>(r) * kW : nullptr);
    }
}

namespace pip3D
{
    namespace detail
    {
        AaBandFn g_aaBand = nullptr;
    }

    Antialias::~Antialias()
    {
        detail::aaDestroy(mem_);
    }

    void Antialias::setEnabled(bool on) noexcept
    {
        if (on == (mem_ != nullptr))
            return;
        if (on)
        {
            detail::g_aaBand = &detail::aaBand;
            mem_ = detail::aaCreate();
        }
        else
        {
            detail::aaDestroy(mem_);
            mem_ = nullptr;
        }
    }

    void Antialias::setStrength(float strength) noexcept
    {
        strength_ = strength < 0.0f ? 0.0f : (strength > 1.0f ? 1.0f : strength);
        level_ = static_cast<int>(lroundf(3.0f * powf(5.5f, 1.0f - strength_)));
    }
}
