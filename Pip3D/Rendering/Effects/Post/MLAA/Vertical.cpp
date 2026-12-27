#include "Rendering/Effects/Post/MLAA/Shared.hpp"

namespace pip3D::detail::aa
{
    IRAM_ATTR PIP3D_NOINLINE void vertical(AaScratch &m, uint16_t *band, int y) noexcept
    {
        const bool flush = y == kRows, carry = flush && m.carryOut;
        const uint32_t *LC = m.rows[rowOf(y)].wL;
        const uint32_t *LP = y ? m.rows[rowOf(y - 1)].wL : m.carryL;
        const uint32_t *SL = m.rows[rowOf(y)].sL;
        const uint32_t *T = y < kRows && m.acc[rowOf(y)] ? m.rows[rowOf(y)].wT : m.rows[kRing].wT;
        uint32_t live = 0;
        for (int w = 0; w < kWords; ++w)
        {
            live |= LC[w];
            if (carry)
                m.carryL[w] = LP[w];
        }
        if (!live && !m.vLive)
            return;
        m.vLive = live != 0;
        uint32_t open = 0;
        for (int w = 0; w < kWords; ++w)
        {
            const uint32_t lc = LC[w], vs = m.vStrong[w];
            uint32_t d = lc ^ LP[w];
            open |= carry ? LP[w] : 0u;
            if (!(lc | d | vs))
                continue;
            if (!carry)
                m.vStrong[w] = ((vs & ~(d & lc)) | SL[w]) & lc;
            if (!d)
                continue;
            const uint32_t t = T[w];
            const uint32_t tp = (t << 1) | (w ? T[w - 1] >> 31 : 0u);
            const uint32_t tp2 = (t << 2) | (w ? T[w - 1] >> 30 : 0u);
            const uint32_t tn = (t >> 1) | (T[w + 1] << 31);
            do
            {
                const int s = ctz32(d);
                d &= d - 1;
                const int x = w * 32 + s;
                int kc;
                const int c = cornerCut(tp, t, tp2, tn, s, kc);
                if ((lc >> s) & 1u)
                {
                    int est = 0;
                    const int xp = x - c;
                    if (c && xp >= 0 && xp < kW && ((LP[xp >> 5] >> (xp & 31)) & 1u) && !((LC[xp >> 5] >> (xp & 31)) & 1u) && (m.vInfo[xp] & 3) != 1)
                    {
                        est = (m.bandY + y - m.vA[xp]) & 255;
                        est = est < 32 ? est : 32 + ((est - 32) >> 3);
                    }
                    m.vA[x] = static_cast<uint8_t>(m.bandY + y);
                    m.vInfo[x] = static_cast<uint8_t>((c + 1) | (est << 2));
                    if (kc)
                        m.vCorner[w] |= 1u << s;
                    else
                        m.vCorner[w] &= ~(1u << s);
                    continue;
                }
                if (!((vs >> s) & 1u))
                    continue;
                const int kt = (m.vCorner[w] >> s) & 1u;
                const int info = m.vInfo[x];
                const int c0 = (info & 3) - 1;
                const int aRel = ((static_cast<int>(m.vA[x]) - m.bandY + 128) & 255) - 128;
                int L = y - aRel, cE = c, kcE = kc, iEnd = L;
                if (carry && c0 && (info >> 2))
                {
                    int est = info >> 2;
                    est = est < 32 ? est : 32 + ((est - 32) << 3) + 4;
                    L = est >= L ? est : L + 1;
                    cE = -c0;
                    kcE = 0;
                }
                if (L <= 0 || !(c0 | cE))
                    continue;
                const int i0 = aRel < 0 ? -aRel : 0;
                const int kk = kt | (kcE << 1), q0 = kt ? kCorner : 4, q1 = kcE ? kCorner : 4;
                uint16_t *col = band + static_cast<ptrdiff_t>(aRel) * kW + x;

                const auto blend = [&](int i, int h) {
                    uint16_t *p = col + i * kW;
                    if (h > 0)
                    {
                        if (h > kBoth / 2)
                        {
                            const int ab = h - kBoth;
                            const uint16_t p0 = p[-1], p1 = p[0];
                            p[-1] = mix565(p0, p1, ab);
                            p[0] = mix565(p1, p0, ab);
                        }
                        else
                            p[-1] = mix565(p[-1], p[0], h);
                    }
                    else if (h < 0)
                        p[0] = mix565(p[0], p[-1], -h);
                };

                if (L <= kShort)
                {
                    const int8_t *r = rampOf(L, c0, cE, kk);
                    for (int i = i0; i < iEnd; ++i)
                        blend(i, r[i]);
                }
                else if (c0 && cE && c0 != cE)
                {
                    const int inv = invOf(2 * L);
                    const int step = 64 * (cE - c0);
                    int num = 32 * (c0 * (2 * L - 1) + cE);
                    int m = c0 > 0 ? num / -step + 1 : (step - num - 1) / step;
                    if (m > L)
                        m = L;
                    const int stop = iEnd;
                    uint16_t *p = col + i0 * kW;
                    num += i0 * step;
                    for (int pass = 0; pass < 2; ++pass)
                    {
                        const int lim = pass ? L : m;
                        uint16_t *pe = col + (lim < stop ? lim : stop) * kW;
                        if ((pass == 0) == (c0 > 0))
                        {
                            for (; p < pe; p += kW, num += step)
                            {
                                int aw = (num * inv + 0x1800000) >> 25;
                                if (kk)
                                    aw = scaled(aw, 2 * ((p - col) / kW) < L ? q0 : q1);
                                if (aw)
                                    p[-1] = mix565(p[-1], p[0], aw);
                            }
                        }
                        else
                        {
                            for (; p < pe; p += kW, num += step)
                            {
                                int aw = (0x1800000 - num * inv) >> 25;
                                if (kk)
                                    aw = scaled(aw, 2 * ((p - col) / kW) < L ? q0 : q1);
                                if (aw)
                                    p[0] = mix565(p[0], p[-1], aw);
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
                    planRun(pl, L, c0, cE);
                    while (nextSlice(pl, zb, wt, at, n))
                        for (int i = at > i0 ? 0 : i0 - at; i < n && at + i < iEnd; ++i)
                            blend(at + i, kk ? scaled(wt[i], 2 * (at + i) < L ? q0 : q1) : wt[i]);
                }
            } while (d);
        }
        if (carry)
            m.vLive = open != 0;
    }
}
