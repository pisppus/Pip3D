#pragma once

#include <cmath>
#include <cstring>
#include <new>

#if defined(_MSC_VER)
#include <atomic>
#include <intrin.h>
#endif

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Rendering/Effects/Post/MLAA/MLAA.hpp"
#include "Rendering/Simd/Effects/MLAA.hpp"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os,no-unroll-loops")
#endif

namespace pip3D::detail
{
    namespace aa
    {
        constexpr int kW = kAaWidth;
        constexpr int kRows = kAaRows;
        constexpr int kChunks = kAaChunks;
        constexpr int kPlane = kAaPlane;
        constexpr int kPad = kAaPad;
        constexpr int kRing = 6;
        constexpr int kHalf = kW / 2;
        constexpr int kWords = kW / 32;

        static_assert(kChunks % 2 == 0, "the two cores split the row in halves of whole chunks");
        static_assert(kW % 32 == 0, "edge masks are 32-bit words");
        static_assert(kHalf % 16 == 0, "the z test reads 32-byte blocks");
        static_assert(kAaRows <= 63, "a vertical run start is kept in 6 bits");
    }
    using namespace aa;

    struct AaScratch
    {
        AaParams prm = AaParams(6);
        int level = -1;
        alignas(16) int8_t pl[2][3 * kPlane];
        AaMaskRow rows[kRing + 1];
        alignas(16) uint16_t save[kW];
        uint8_t vA[kW];
        uint8_t vInfo[kW];
        uint32_t vCorner[kWords];
        uint32_t vStrong[kWords];
        uint32_t carryL[kWords];
        uint8_t acc[kRing];
        uint8_t vLive;
        uint8_t carryOut;
        int bandY;
        int nextY;
        const uint16_t *z;
        int plRow[2];
        uint8_t skyPrev[2];
        uint32_t lowMod[2][kWords];
        volatile int doneP[2];
        volatile int doneA;
        volatile int doneB;
        volatile int lockP[2];
        volatile int lockA;
        volatile int lockB;
    };

    namespace aa
    {
        PIP3D_FORCE_INLINE constexpr int invOf(int n) noexcept { return (1 << 24) / n; }

        PIP3D_FORCE_INLINE uint16_t mix565(uint32_t c, uint32_t x, uint32_t a) noexcept
        {
            const uint32_t ce = (c | (c << 16)) & 0x07E0F81Fu;
            const uint32_t xe = (x | (x << 16)) & 0x07E0F81Fu;
            const uint32_t r = ((ce * (32u - a) + xe * a + 0x02008010u) >> 5) & 0x07E0F81Fu;
            return static_cast<uint16_t>((r | (r >> 16)) & 0xFFFFu);
        }

        constexpr int kCapU = 4;
        constexpr int kCapL = 8;
        constexpr int kWeakU = 2;
        constexpr int kWeakL = 16;
        constexpr int kBothOne = 2;
        constexpr int kShort = 8;
        constexpr int kBoth = 64;
        constexpr int kCorner = 1;

        static_assert(kCapL <= kShort && 2 * kCapU <= kShort, "the ramp table holds runs up to kShort");

        template <typename F>
        constexpr void ramps(int L, int c0, int c1, F &&emit) noexcept
        {
            if (c0 == c1)
            {
                const int n = L < kCapU ? L : kCapU;
                for (int i = 0; i < n; ++i)
                {
                    const int dd = 2 * i + 1;
                    emit(i, c0 * kWeakU * (2 * kCapU - dd));
                }
                for (int i = L - n > n ? L - n : n; i < L; ++i)
                {
                    const int dd = 2 * L - 2 * i - 1;
                    emit(i, c0 * kWeakU * (2 * kCapU - dd));
                }
            }
            else if (c0 && c1)
            {
                const int inv = (1 << 24) / (2 * L);
                int num = 32 * (c0 * (2 * L - 1) + c1);
                const int step = 64 * (c1 - c0);
                for (int i = 0; i < L; ++i, num += step)
                    emit(i, num >= 0 ? (num * inv + (1 << 23)) >> 24 : -((-num * inv + (1 << 23)) >> 24));
                if (L == 1)
                    emit(0, kBoth + kBothOne);
            }
            else
            {
                const int span = L < kCapL ? L : kCapL;
                const int inv = (1 << 24) / (2 * span);
                if (c0)
                    for (int i = 0; i < span; ++i)
                        emit(i, c0 * ((kWeakL * (2 * span - (2 * i + 1)) * inv + (1 << 23)) >> 24));
                else
                    for (int i = L - span; i < L; ++i)
                        emit(i, c1 * ((kWeakL * (2 * span - (2 * (L - i) - 1)) * inv + (1 << 23)) >> 24));
            }
        }

        constexpr int scaled(int h, int q) noexcept
        {
            if (q >= 4 || !h)
                return h;
            if (h > kBoth / 2)
            {
                const int a = ((h - kBoth) * q + 2) >> 2;
                return a ? a + kBoth : 0;
            }
            return h > 0 ? (h * q + 2) >> 2 : -(((-h) * q + 2) >> 2);
        }

        struct RampTable
        {
            int8_t w[4][9][kShort][kShort];

            constexpr RampTable() : w()
            {
                for (int kk = 0; kk < 4; ++kk)
                    for (int c0 = -1; c0 <= 1; ++c0)
                        for (int c1 = -1; c1 <= 1; ++c1)
                            for (int L = 1; L <= kShort; ++L)
                                ramps(L, c0, c1, [&](int i, int h) {
                                    const int a = h > kBoth ? h : (h > 0 ? (h + 1) >> 1 : -((1 - h) >> 1));
                                    const int q = 2 * i < L ? ((kk & 1) ? kCorner : 4) : ((kk & 2) ? kCorner : 4);
                                    w[kk][(c0 + 1) * 3 + c1 + 1][L - 1][i] = static_cast<int8_t>(scaled(a, q));
                                });
            }
        };

        inline constexpr RampTable kRamp;

        alignas(16) constexpr uint16_t kZConst[32] = {0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F,
                                                      16, 16, 16, 16, 16, 16, 16, 16, 32, 32, 32, 32, 32, 32, 32, 32};

        PIP3D_FORCE_INLINE int rampRow(int c0, int c1) noexcept { return (c0 + 1) * 3 + c1 + 1; }

#if defined(_MSC_VER)
        PIP3D_FORCE_INLINE int ctz32(uint32_t w) noexcept
        {
            unsigned long i;
            _BitScanForward(&i, w);
            return static_cast<int>(i);
        }
        PIP3D_FORCE_INLINE bool tryLock(volatile int *l) noexcept { return _InterlockedExchange(reinterpret_cast<volatile long *>(l), 1) == 0; }
        PIP3D_FORCE_INLINE void unlock(volatile int *l) noexcept { _InterlockedExchange(reinterpret_cast<volatile long *>(l), 0); }
        PIP3D_FORCE_INLINE void fence() noexcept { std::atomic_thread_fence(std::memory_order_seq_cst); }
#else
        PIP3D_FORCE_INLINE int ctz32(uint32_t w) noexcept { return 31 - __builtin_clz(w & (0u - w)); }
        PIP3D_FORCE_INLINE bool tryLock(volatile int *l) noexcept { return !__sync_lock_test_and_set(l, 1); }
        PIP3D_FORCE_INLINE void unlock(volatile int *l) noexcept { __sync_lock_release(l); }
        PIP3D_FORCE_INLINE void fence() noexcept { __sync_synchronize(); }
#endif

        PIP3D_FORCE_INLINE void planesOf(uint32_t px, int &q0, int &q1, int &q2) noexcept
        {
            const int r = static_cast<int>(px >> 11), g = static_cast<int>((px >> 6) & 0x1Fu), b = static_cast<int>(px & 0x1Fu);
            q0 = ((r + g + b) * 192) >> 8;
            q1 = r - b;
            q2 = ((2 * g - r - b) * 127) >> 8;
        }

        PIP3D_FORCE_INLINE bool strongIn(const uint32_t *S, int a, int e) noexcept
        {
            const int wa = a >> 5, we = (e - 1) >> 5;
            const uint32_t ma = ~0u << (a & 31), me = ~0u >> (31 - ((e - 1) & 31));
            if (wa == we)
                return (S[wa] & ma & me) != 0;
            if (S[wa] & ma)
                return true;
            for (int w = wa + 1; w < we; ++w)
                if (S[w])
                    return true;
            return (S[we] & me) != 0;
        }

        PIP3D_FORCE_INLINE void clearBits(uint32_t *T, int a, int e) noexcept
        {
            const int wa = a >> 5, we = (e - 1) >> 5;
            const uint32_t ma = ~0u << (a & 31), me = ~0u >> (31 - ((e - 1) & 31));
            if (wa == we)
            {
                T[wa] &= ~(ma & me);
                return;
            }
            T[wa] &= ~ma;
            for (int w = wa + 1; w < we; ++w)
                T[w] = 0;
            T[we] &= ~me;
        }

        PIP3D_FORCE_INLINE int rowOf(int y) noexcept { return y < 0 || y >= kRows ? kRing : y % kRing; }

        PIP3D_FORCE_INLINE int cornerCut(uint32_t up, uint32_t down, uint32_t farUp, uint32_t farDown, int s, int &corner) noexcept
        {
            const int u = static_cast<int>((up >> s) & 1u), d = static_cast<int>((down >> s) & 1u);
            const int c = u - d;
            corner = (c > 0 && ((farUp >> s) & 1u)) || (c < 0 && ((farDown >> s) & 1u));
            return c;
        }

        PIP3D_FORCE_INLINE bool noneMarked(const uint32_t *bits, int x0, int x1) noexcept
        {
            const int wa = x0 >> 5, we = (x1 - 1) >> 5;
            const uint32_t ma = ~0u << (x0 & 31), me = ~0u >> (31 - ((x1 - 1) & 31));
            if (wa == we)
                return (bits[wa] & ma & me) == 0;
            if (bits[wa] & ma)
                return false;
            for (int w = wa + 1; w < we; ++w)
                if (bits[w])
                    return false;
            return (bits[we] & me) == 0;
        }

        PIP3D_FORCE_INLINE void markRange(uint32_t *bits, int x0, int x1) noexcept
        {
            const int wa = x0 >> 5, we = (x1 - 1) >> 5;
            const uint32_t ma = ~0u << (x0 & 31), me = ~0u >> (31 - ((x1 - 1) & 31));
            if (wa == we)
            {
                bits[wa] |= ma & me;
                return;
            }
            bits[wa] |= ma;
            for (int w = wa + 1; w < we; ++w)
                bits[w] = ~0u;
            bits[we] |= me;
        }

        PIP3D_FORCE_INLINE bool marked(const uint32_t *bits, int x) noexcept { return (bits[x >> 5] >> (x & 31)) & 1u; }
        PIP3D_FORCE_INLINE void mark(uint32_t *bits, int x) noexcept { bits[x >> 5] |= 1u << (x & 31); }

        PIP3D_FORCE_INLINE const int8_t *rampOf(int L, int c0, int c1, int kk) noexcept
        {
            return kRamp.w[kk][rampRow(c0, c1)][(L < kShort ? L : kShort) - 1];
        }

        struct Plan
        {
            const int8_t *w[2];
            int at[2];
            int n[2];
            int np;
            int zNum, zStep, zInv, zAt, zLeft;
        };

        PIP3D_FORCE_INLINE void planRun(Plan &p, int L, int c0, int c1) noexcept
        {
            p.np = 0;
            p.zLeft = 0;
            p.zNum = 0;
            p.zStep = 0;
            p.zInv = 0;
            p.zAt = 0;
            if (L <= kShort)
            {
                p.w[0] = rampOf(L, c0, c1, 0);
                p.at[0] = 0;
                p.n[0] = L;
                p.np = 1;
            }
            else if (c0 && c1 && c0 != c1)
            {
                p.zInv = invOf(2 * L);
                p.zNum = 32 * (c0 * (2 * L - 1) + c1);
                p.zStep = 64 * (c1 - c0);
                p.zAt = 0;
                p.zLeft = L;
            }
            else
            {
                const int8_t *r = rampOf(kShort, c0, c1, 0);
                if (c0 == c1)
                {
                    p.w[0] = r;
                    p.at[0] = 0;
                    p.n[0] = kCapU;
                    p.w[1] = r + kShort - kCapU;
                    p.at[1] = L - kCapU;
                    p.n[1] = kCapU;
                    p.np = 2;
                }
                else if (c0)
                {
                    p.w[0] = r;
                    p.at[0] = 0;
                    p.n[0] = kCapL;
                    p.np = 1;
                }
                else
                {
                    p.w[0] = r + kShort - kCapL;
                    p.at[0] = L - kCapL;
                    p.n[0] = kCapL;
                    p.np = 1;
                }
            }
        }

        PIP3D_FORCE_INLINE bool nextSlice(Plan &p, int8_t *zbuf, const int8_t *&wt, int &at, int &n) noexcept
        {
            if (p.np)
            {
                --p.np;
                wt = p.w[p.np];
                at = p.at[p.np];
                n = p.n[p.np];
                return true;
            }
            if (p.zLeft <= 0)
                return false;
            n = p.zLeft < 16 ? p.zLeft : 16;
            at = p.zAt;
            for (int i = 0; i < n; ++i, p.zNum += p.zStep)
                zbuf[i] = static_cast<int8_t>(p.zNum >= 0 ? (p.zNum * p.zInv + 0x1800000) >> 25 : -((0x1800000 - p.zNum * p.zInv) >> 25));
            p.zAt += n;
            p.zLeft -= n;
            wt = zbuf;
            return true;
        }

        void horizontal(AaScratch &m, uint16_t *band, int y) noexcept;
        void vertical(AaScratch &m, uint16_t *band, int y) noexcept;
    }
}
