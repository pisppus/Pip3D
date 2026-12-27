#include "Rendering/Effects/Post/MLAA/Shared.hpp"

namespace pip3D::detail::aa
{
    IRAM_ATTR PIP3D_NOINLINE void horizontal(AaScratch &m, uint16_t *band, int y) noexcept
    {
        const uint32_t *S = m.rows[rowOf(y)].sT;
        uint32_t *T = m.rows[rowOf(y)].wT;
        uint32_t *lm = m.lowMod[y & 1];
        const uint32_t *lq = m.lowMod[(y & 1) ^ 1];
        uint32_t any = 0;
        for (int w = 0; w < kWords; ++w)
        {
            lm[w] = 0;
            any |= S[w];
        }
        const int ri = rowOf(y);
        m.acc[ri] = any && y > 0;
        if (!m.acc[ri])
            return;

        const uint32_t *LP = m.rows[rowOf(y - 1)].sL;
        const uint32_t *LC = m.rows[rowOf(y)].sL;
        const uint32_t *LQ = m.rows[rowOf(y - 2)].sL;
        const uint32_t *LN = m.rows[rowOf(y + 1)].sL;
        uint16_t *upper = band + static_cast<size_t>(y - 1) * kW;
        uint16_t *lower = upper + kW;
        uint16_t *save = m.save;

        const auto blend = [&](int x, int h) {
            if (h > 0)
            {
                if (h > kBoth / 2)
                {
                    const int a = h - kBoth;
                    const uint16_t pu = upper[x], pl = lower[x];
                    upper[x] = mix565(pu, pl, a);
                    lower[x] = mix565(pl, marked(lq, x) ? save[x] : pu, a);
                    save[x] = pl;
                    mark(lm, x);
                }
                else
                    upper[x] = mix565(upper[x], lower[x], h);
            }
            else if (h < 0)
            {
                const uint16_t px = lower[x];
                lower[x] = mix565(px, marked(lq, x) ? save[x] : upper[x], -h);
                save[x] = px;
                mark(lm, x);
            }
        };

        int a = -1, c0 = 0, k0 = 0;
        for (int w = 0; w <= kWords; ++w)
        {
            uint32_t t = w < kWords ? T[w] : 0u;
            if (!t && a < 0)
                continue;
            const uint32_t lp = LP[w], lc = LC[w], lq2 = LQ[w], ln = LN[w];
            for (;;)
            {
                int e;
                if (a >= 0)
                {
                    const uint32_t gap = ~t;
                    if (!gap)
                        break;
                    e = ctz32(gap);
                }
                else
                {
                    if (!t)
                        break;
                    const int st = ctz32(t);
                    a = w * 32 + st;
                    c0 = cornerCut(lp, lc, lq2, ln, st, k0);
                    const uint32_t gap = ~(t | ((1u << st) - 1u));
                    if (!gap)
                        break;
                    e = ctz32(gap);
                }
                int k1;
                const int c1 = cornerCut(lp, lc, lq2, ln, e, k1);
                e += w * 32;
                const int L = e - a;
                if (!strongIn(S, a, e))
                {
                    clearBits(T, a, e);
                    a = -1;
                    t &= 0xFFFFFFFEu << (e & 31);
                    continue;
                }
                const int kk = k0 | (k1 << 1), q0 = k0 ? kCorner : 4, q1 = k1 ? kCorner : 4;
                if (c0 | c1)
                {
                    if (L <= kShort)
                    {
                        const int8_t *r = rampOf(L, c0, c1, kk);
                        for (int i = 0; i < L; ++i)
                            blend(a + i, r[i]);
                    }
                    else if (c0 && c1 && c0 != c1)
                    {
#if PIP3D_SIMD
                        if (!kk && L >= 48)
                        {
                            const int inv = invOf(2 * L);
                            const int step = 64 * (c1 - c0);
                            const int num0 = 32 * (c0 * (2 * L - 1) + c1);
                            int m = c0 > 0 ? num0 / -step + 1 : (step - num0 - 1) / step;
                            if (m > L)
                                m = L;
                            const int D = step * inv, P0 = num0 * inv + 0x1800000, Q0 = 0x1800000 - num0 * inv;
                            for (int pass = 0; pass < 2; ++pass)
                            {
                                const bool isUpper = (pass == 0) == (c0 > 0);
                                const int xs = pass ? a + m : a, xe = pass ? e : a + m;
                                const int P = isUpper ? P0 : Q0, Dd = isUpper ? D : -D;
                                const auto scalar = [&](int x0, int x1) {
                                    int acc = P + (x0 - a) * Dd;
                                    if (isUpper)
                                    {
                                        for (; x0 < x1; ++x0, acc += Dd)
                                        {
                                            int aw = acc >> 25;
                                            if (kk)
                                                aw = scaled(aw, 2 * (x0 - a) < L ? q0 : q1);
                                            if (aw)
                                                upper[x0] = mix565(upper[x0], lower[x0], aw);
                                        }
                                    }
                                    else
                                    {
                                        for (; x0 < x1; ++x0, acc += Dd)
                                        {
                                            int aw = acc >> 25;
                                            if (kk)
                                                aw = scaled(aw, 2 * (x0 - a) < L ? q0 : q1);
                                            if (aw)
                                            {
                                                const uint16_t px = lower[x0];
                                                lower[x0] = mix565(px, marked(lq, x0) ? save[x0] : upper[x0], aw);
                                                save[x0] = px;
                                                mark(lm, x0);
                                            }
                                        }
                                    }
                                };
                                int x = xs;
#if PIP3D_SIMD
                                const int xh = (xs + 7) & ~7, groups = (xe - xh) >> 3;
                                if (!kk && groups >= 3 && (isUpper || noneMarked(lq, xh, xh + 8 * groups)))
                                {
                                    scalar(x, xh);
                                    alignas(16) int32_t w8[8];
                                    alignas(16) uint16_t dummy[8];
                                    for (int k = 0; k < 8; ++k)
                                        w8[k] = P + (xh - a + k) * Dd;
                                    AaZArgs z = {isUpper ? upper + xh : lower + xh, isUpper ? lower + xh : upper + xh, isUpper ? dummy : save + xh,
                                                 w8, 8 * Dd, static_cast<uint32_t>(groups), kZConst, isUpper ? 0 : 16};
                                    Simd::aaZRow(z);
                                    if (!isUpper)
                                    {
                                        const int base = xh - a, last = base + 8 * groups - 1;
                                        const int lim = 1 << 25;
                                        int k0 = base, k1 = last;
                                        if (Dd > 0)
                                        {
                                            if (P + base * Dd < lim)
                                                k0 = (lim - P + Dd - 1) / Dd;
                                        }
                                        else if (Dd < 0)
                                        {
                                            k1 = P >= lim ? (P - lim) / -Dd : -1;
                                            if (k1 > last)
                                                k1 = last;
                                        }
                                        else if (P < lim)
                                            k0 = last + 1;
                                        if (k0 < base)
                                            k0 = base;
                                        if (k0 <= k1)
                                            markRange(lm, a + k0, a + k1 + 1);
                                    }
                                    x = xh + 8 * groups;
                                }
#endif
                                scalar(x, xe);
                            }
                        }
                        else
#endif
                        {
                            const int inv = invOf(2 * L);
                            const int step = 64 * (c1 - c0);
                            int num = 32 * (c0 * (2 * L - 1) + c1);
                            int m = c0 > 0 ? num / -step + 1 : (step - num - 1) / step;
                            if (m > L)
                                m = L;
                            int x = a;
                            for (int pass = 0; pass < 2; ++pass)
                            {
                                const int xe = pass ? e : a + m;
                                if ((pass == 0) == (c0 > 0))
                                {
                                    for (; x < xe; ++x, num += step)
                                    {
                                        int aw = (num * inv + 0x1800000) >> 25;
                                        if (kk)
                                            aw = scaled(aw, 2 * (x - a) < L ? q0 : q1);
                                        if (aw)
                                            upper[x] = mix565(upper[x], lower[x], aw);
                                    }
                                }
                                else
                                {
                                    for (; x < xe; ++x, num += step)
                                    {
                                        int aw = (0x1800000 - num * inv) >> 25;
                                        if (kk)
                                            aw = scaled(aw, 2 * (x - a) < L ? q0 : q1);
                                        if (aw)
                                        {
                                            const uint16_t px = lower[x];
                                            lower[x] = mix565(px, marked(lq, x) ? save[x] : upper[x], aw);
                                            save[x] = px;
                                            mark(lm, x);
                                        }
                                    }
                                }
                            }
                        }
                    }
                    else
                    {
                        Plan pl;
                        int8_t zb[16];
                        const int8_t *wt;
                        int at, n;
                        planRun(pl, L, c0, c1);
                        while (nextSlice(pl, zb, wt, at, n))
                            for (int i = 0; i < n; ++i)
                                blend(a + at + i, kk ? scaled(wt[i], 2 * (at + i) < L ? q0 : q1) : wt[i]);
                    }
                }
                a = -1;
                t &= 0xFFFFFFFEu << (e & 31);
            }
        }
    }
}
