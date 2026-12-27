#include "Core/Display.hpp"
#include "Rendering/Lighting/Lamps/Shared.hpp"

namespace pip3D::detail::lamps
{
    namespace
    {
        constexpr int kRunTiles = kRun / kTile;
        static_assert(kRun % kTile == 0);

        struct ExpandTable
        {
            uint16_t v[8][7][8];
            constexpr ExpandTable() : v()
            {
                for (int set = 0; set < 8; ++set)
                {
                    const int wB = (set & 4) ? (set & 3) * 4 / 3 : (set & 3);
                    const int vals[7] = {4 - wB, wB, 1, 2, 3, 0, 1023};
                    for (int i = 0; i < 7; ++i)
                        for (int j = 0; j < 8; ++j)
                            v[set][i][j] = static_cast<uint16_t>(vals[i]);
                }
            }
        };

        alignas(16) constexpr ExpandTable kExpand;

        PIP3D_FORCE_INLINE void expandRun(int16_t *out, const int16_t *top, const int16_t *bot, int tiles, int set)
        {
#if PIP3D_SIMD
            Simd::expandCells(out, top, bot, static_cast<uint32_t>(tiles), &kExpand.v[set][0][0]);
#else
            const int wB = (set & 4) ? (set & 3) * 4 / 3 : (set & 3);
            const int wT = 4 - wB;
            for (int n = 0; n < tiles * 8; ++n)
            {
                const int c = ((wT * top[n]) >> 2) + ((wB * bot[n]) >> 2);
                const int cn = ((wT * top[n + 1]) >> 2) + ((wB * bot[n + 1]) >> 2);
                for (int k = 0; k < kCell; ++k)
                    out[n * kCell + k] = static_cast<int16_t>(std::clamp(c + (((cn - c) * k) >> 2), 0, 1023));
            }
#endif
        }

        constexpr uint8_t kLit = 1, kExact = 2;
        template <bool Spot>
        __attribute__((noinline, noclone)) void PIP3D_IRAM_LIT nodeLevels(const float *__restrict__ qs, int16_t *__restrict__ out, int n, Run &run,
                                                                          const Prep &s)
        {
            float a = run.a, b = run.b, db = run.db, aq = run.aq;
            const float da = run.da, ddb = run.ddb, e0 = run.e0, daq = run.daq;

#pragma GCC unroll 1
            for (int i = 0; i < n; i += 4)
            {
                const float q0 = qs[i], q1 = qs[i + 1], q2 = qs[i + 2], q3 = qs[i + 3];

                const float a1 = a + da, a2 = a1 + da, a3 = a2 + da;
                const float b1 = b + db, db1 = db + ddb;
                const float b2 = b1 + db1, db2 = db1 + ddb;
                const float b3 = b2 + db2, db3 = db2 + ddb;
                const float e[4] = {e0 + q0 * (a - q0 * b), e0 + q1 * (a1 - q1 * b1),
                                    e0 + q2 * (a2 - q2 * b2), e0 + q3 * (a3 - q3 * b3)};
                if constexpr (Spot)
                {
                    const float p1 = aq + daq, p2 = p1 + daq, p3 = p2 + daq;
                    const float ax[4] = {q0 * aq - s.ac0, q1 * p1 - s.ac0, q2 * p2 - s.ac0, q3 * p3 - s.ac0};
                    float h[4];
                    for (int k = 0; k < 4; ++k)
                        h[k] = std::max(s.range2 * (1.0f - e[k] * s.ki), s.range2 * 1e-5f);
                    float r[4];
                    fastReciprocal4(h[0], h[1], h[2], h[3], r[0], r[1], r[2], r[3]);
                    for (int k = 0; k < 4; ++k)
                    {
                        const int fi = ax[k] > 0.0f ? shapeCone((ax[k] * ax[k] * r[k] - s.cos2) * s.invRamp) : 0;
                        out[i + k] = static_cast<int16_t>((shapeLevel(e[k], s.invPower, s.peak) * fi) >> 10);
                    }
                    aq = p3 + daq;
                }
                else
                {
                    out[i] = static_cast<int16_t>(distanceTerm(e[0], s.invPower));
                    out[i + 1] = static_cast<int16_t>(distanceTerm(e[1], s.invPower));
                    out[i + 2] = static_cast<int16_t>(distanceTerm(e[2], s.invPower));
                    out[i + 3] = static_cast<int16_t>(distanceTerm(e[3], s.invPower));
                }
                a = a3 + da;
                b = b3 + db3;
                db = db3 + ddb;
            }
        }

        PIP3D_FORCE_INLINE void nodeLevels(const float *qs, int16_t *out, int n, Run &run, const Prep &s)
        {
            if (s.spot)
                nodeLevels<true>(qs, out, n, run, s);
            else
                nodeLevels<false>(qs, out, n, run, s);
        }

        __attribute__((noinline, noclone)) void PIP3D_IRAM_LIT prismLevels(const float *__restrict__ qs, int16_t *__restrict__ out,
                                                                           int n, const Prism &f, float u, float v, float du)
        {
            float p0 = f.a[0] * u + f.b[0] * v + f.c[0];
            float p1 = f.a[1] * u + f.b[1] * v + f.c[1];
            float p2 = f.a[2] * u + f.b[2] * v + f.c[2];
            const float d0 = f.a[0] * du, d1 = f.a[1] * du, d2 = f.a[2] * du;
            const float k0 = f.k[0], k1 = f.k[1], k2 = f.k[2];
            const float e0 = f.edge[0], e1 = f.edge[1], invLead = f.invLead;

#pragma GCC unroll 1
            for (int i = 0; i < n; ++i)
            {
                const float q = qs[i];
                const float x = q * p0 - k0, y = q * p1 - k1, t = q * p2 - k2;
                const float ex = minf(maxf((1.0f - absf(x)) * e0, 0.0f), 1.0f);
                const float ey = minf(maxf((1.0f - absf(y)) * e1, 0.0f), 1.0f);
                const float way = t < 0.0f ? 1.0f + t * invLead : 1.0f - t * t;
                out[i] = static_cast<int16_t>(ex * ey * maxf(way, 0.0f) * 1024.0f);
                p0 += d0;
                p1 += d1;
                p2 += d2;
            }
        }

        PIP3D_NOINLINE void PIP3D_IRAM_LIT nodeDepth(const Pass &ps, int ly, int lo, int count, uint16_t *D)
        {
            constexpr int width = SURFACE_WIDTH;
            const uint16_t *zrow = ps.depth + std::min(ly, SCREEN_BAND_HEIGHT - 1) * width;
            const ZDecode units;
            const int inside = std::clamp(width / kCell - lo, 0, count);
            const uint16_t *z = zrow + lo * kCell;
            uint16_t *out = D + lo;
            for (int i = 0; i < inside; ++i, z += kCell)
                out[i] = static_cast<uint16_t>(units(*z));
            const uint16_t last = static_cast<uint16_t>(units(zrow[width - 1]));
            for (int i = inside; i < count; ++i)
                out[i] = last;
        }

        PIP3D_NOINLINE void PIP3D_IRAM_LIT roughCells(const uint16_t *top, const uint16_t *bot, const uint16_t *zMid, int nA,
                                                      int nB, uint8_t *cell)
        {
            const ZDecode units;
            for (int n = nA; n < nB; ++n)
            {
                const int dAvg = (top[n] + top[n + 1] + bot[n] + bot[n + 1]) >> 2;
                const uint32_t z = zMid[n * kCell + kCell / 2];
                const int dc = (z & kZDepthMask) ? static_cast<int>(units(z)) : 0;
                if (std::abs(dc - dAvg) > (dAvg >> 6) + 2)
                    cell[n] = kExact;
            }
        }

        void nodeRecip(const uint16_t *D, int c0, int c1, float *Q)
        {
            for (int i = c0; i < c1; i += 4)
                fastReciprocal4(static_cast<float>(D[i]), static_cast<float>(D[i + 1]),
                                static_cast<float>(D[i + 2]), static_cast<float>(D[i + 3]), Q[i - c0],
                                Q[i - c0 + 1], Q[i - c0 + 2], Q[i - c0 + 3]);
        }

        void lampNodes(const Pass &ps, const Prep &s, int ly, int start, int end, const float *Q, int16_t *L)
        {
            const float g = ps.g;
            const int count = (end - start + 3) & ~3;
            const float v = static_cast<float>(ps.bandTop + ly) + 0.5f - ps.centerY;
            if (s.prism)
            {
                prismLevels(Q, L + start, count, *s.prism, static_cast<float>(start * kCell) + 0.5f - ps.centerX, v, kCell);
                return;
            }
            const float a0 = s.gnb * v + s.w;
            const float b0 = g * v * v + 1.0f;
            const float u0 = static_cast<float>(start * kCell) + 0.5f - ps.centerX;
            const float bStep = s.bScale * g;
            Run run;
            run.a = s.aScale * (a0 + s.a1 * u0);
            run.da = s.aScale * s.a1 * kCell;
            run.b = s.bScale * (b0 + g * u0 * u0);
            run.db = bStep * (8.0f * u0 + 16.0f);
            run.ddb = 32.0f * bStep;
            run.e0 = s.e0;
            run.aq = s.sDy * v + s.sDz + s.sDx * u0;
            run.daq = s.sDx * kCell;
            nodeLevels(Q, L + start, count, run, s);
        }

        void shapeNodes(const Pass &ps, const Prep &s, int16_t *nodes, int from, int to)
        {
#if PIP3D_SIMD
            const int first = from & ~7;
            Simd::lampShape(nodes + first, static_cast<uint32_t>((to - first + 7) >> 3), &ps.shape[&s - ps.lamps][0][0]);
#else
            for (int n = from; n < to; ++n)
                nodes[n] = static_cast<int16_t>(shapeInt(nodes[n], s.peak));
#endif
        }

        struct Line
        {
            const Pass *ps;
            int count;
            const Prep *s[kBatch];
            const int16_t *top[kBatch];
            const int16_t *bot[kBatch];
            const uint16_t (*kOne[kBatch])[8];
            const uint8_t *cell;
            uint16_t *row;
            const uint16_t *zrow;
            int ly, rowY, set;
            int xa[kBatch], xb[kBatch];
            float a0[kBatch], aq[kBatch], b0;
        };

        PIP3D_FORCE_INLINE void exactCell(const Line &L, int i, int x, const float *q, int16_t *out)
        {
            const Pass &ps = *L.ps;
            const Prep &s = *L.s[i];
            const float u = static_cast<float>(x) + 0.5f - ps.centerX;
            if (s.prism)
                prismLevels(q, out, kCell, *s.prism, u, static_cast<float>(ps.bandTop + L.ly) + 0.5f - ps.centerY, 1.0f);
            else
            {
                const float bStep = s.bScale * ps.g;
                Run run;
                run.a = s.aScale * (L.a0[i] + s.a1 * u);
                run.da = s.aScale * s.a1;
                run.b = s.bScale * (L.b0 + ps.g * u * u);
                run.db = bStep * (2.0f * u + 1.0f);
                run.ddb = 2.0f * bStep;
                run.e0 = s.e0;
                run.aq = L.aq[i] + s.sDx * u;
                run.daq = s.sDx;
                nodeLevels(q, out, kCell, run, s);
            }
            if (!s.spot)
            {
                alignas(16) int16_t cell[8] = {out[0], out[1], out[2], out[3], 0, 0, 0, 0};
                shapeNodes(ps, s, cell, 0, kCell);
                for (int k = 0; k < kCell; ++k)
                    out[k] = cell[k];
            }
        }

        PIP3D_NOINLINE void rowLine(const Line &L, int gFirst, int gLast)
        {
            constexpr int width = SURFACE_WIDTH;
            alignas(16) uint16_t lv[kBatch][kRun];
            const int m = L.count;
            int ga[kBatch], gb[kBatch];
            for (int i = 0; i < m; ++i)
            {
                const bool any = L.xa[i] <= L.xb[i];
                ga[i] = any ? L.xa[i] / kTile : 1;
                gb[i] = any ? L.xb[i] / kTile : 0;
            }

            for (int g = gFirst; g <= gLast;)
            {
                const int run = g / kRunTiles;
                const int gEnd = std::min(gLast, run * kRunTiles + kRunTiles - 1);
                int tA = -1, tB = -1;
                for (int t = g; t <= gEnd; ++t)
                {
                    bool reach = false;
                    for (int i = 0; i < m; ++i)
                        reach |= ga[i] <= t && t <= gb[i];
                    const uint32_t *f = reinterpret_cast<const uint32_t *>(L.cell + t * 8);
                    if (!reach || (f[0] | f[1]) == 0)
                        continue;
                    if (tA < 0)
                        tA = t;
                    tB = t;
                }
                g = gEnd + 1;
                if (tA < 0)
                    continue;

                const int base = run * kRun;
                const int xA = tA * kTile, xB = tB * kTile + kTile - 1;
                int lx0[kBatch], lx1[kBatch];
                int active = 0, only = 0, u0 = xB + 1, u1 = xA - 1;
                for (int i = 0; i < m; ++i)
                {
                    if (ga[i] <= tB && gb[i] >= tA)
                    {
                        lx0[i] = std::max(xA, L.xa[i]);
                        lx1[i] = std::min(xB, L.xb[i]);
                        ++active;
                        only = i;
                        u0 = std::min(u0, lx0[i]);
                        u1 = std::max(u1, lx1[i]);
                    }
                    else
                    {
                        lx0[i] = 1;
                        lx1[i] = 0;
                    }
                }

                for (int i = 0; i < m; ++i)
                    if (lx0[i] <= lx1[i])
                        expandRun(reinterpret_cast<int16_t *>(lv[i]) + (xA - base), L.top[i] + tA * 8, L.bot[i] + tA * 8,
                                  tB - tA + 1, L.set);

                for (int t = tA; t <= tB; ++t)
                {
                    const uint32_t *f = reinterpret_cast<const uint32_t *>(L.cell + t * 8);
                    if (!((f[0] | f[1]) & 0x02020202u))
                        continue;
                    for (int c = 0; c < 8; ++c)
                    {
                        const int x = t * kTile + c * kCell;
                        if (!(L.cell[t * 8 + c] & kExact) || x + kCell <= u0 || x > u1)
                            continue;
                        alignas(16) float q[kCell];
                        const ZDecode units;
                        for (int k = 0; k < kCell; ++k)
                            q[k] = static_cast<float>(units(L.zrow[std::min(x + k, width - 1)]));
                        fastReciprocal4(q[0], q[1], q[2], q[3], q[0], q[1], q[2], q[3]);
                        for (int i = 0; i < m; ++i)
                            if (x + kCell > lx0[i] && x <= lx1[i])
                                exactCell(L, i, x, q, reinterpret_cast<int16_t *>(lv[i]) + (x - base));
                    }
                }

                if (active == 1)
                {
                    addLamps(*L.ps, 1, L.row + lx0[only], lv[only] + (lx0[only] - base), lx1[only] - lx0[only] + 1,
                             L.rowY, L.kOne[only], &L.s[only]);
                }
                else
                {
                    for (int i = 0; i < m; ++i)
                    {
                        uint16_t *v = lv[i];
                        if (lx0[i] > lx1[i])
                            std::memset(v + (u0 - base), 0, (u1 - u0 + 1) * sizeof(uint16_t));
                        else
                        {
                            if (lx0[i] > u0)
                                std::memset(v + (u0 - base), 0, (lx0[i] - u0) * sizeof(uint16_t));
                            if (lx1[i] < u1)
                                std::memset(v + (lx1[i] + 1 - base), 0, (u1 - lx1[i]) * sizeof(uint16_t));
                        }
                    }
                    addLamps(*L.ps, m, L.row + u0, lv[0] + (u0 - base), u1 - u0 + 1, L.rowY, L.ps->kMerge, L.s);
                }
            }
        }
    }

    void lampGrid(const Pass &ps, int part)
    {
        constexpr int width = SURFACE_WIDTH;
        constexpr int bandRows = SCREEN_BAND_HEIGHT;

        const int m = ps.gridCount;
        const int jBeg = part == 0 ? 0 : kCellRows / 2;
        const int jEnd = part == 0 ? kCellRows / 2 : kCellRows;
        const int rowA = std::max(0, (jBeg - 1) * kCell);
        const int rowB = std::min(bandRows, (jEnd + 1) * kCell);

        Scratch &sc = *ps.scratch[part];
        GridLamp *gl = sc.gl;
        for (int i = 0; i < m; ++i)
        {
            GridLamp &L = gl[i];
            const Prep &s = ps.lamps[ps.gridIdx[i]];
            L.s = &s;
            for (int j = 0; j <= kCellRows; ++j)
            {
                L.cellA[j] = kNodes;
                L.cellB[j] = -1;
            }
            for (int ly = 0; ly < bandRows; ++ly)
            {
                int l = 1, r = 0;
                if (ly >= rowA && ly < rowB && ly >= s.rowBeg && ly <= s.rowEnd && rowSpan(ps, s, ly, l, r))
                {
                    const int j = ly / kCell;
                    L.cellA[j] = std::min<int>(L.cellA[j], l / kCell);
                    L.cellB[j] = std::max<int>(L.cellB[j], std::min(r / kCell + 1, width / kCell));
                }
                else
                {
                    l = 8;
                    r = 7;
                }
                L.xl[ly] = static_cast<uint8_t>(l >> 3);
                L.xr[ly] = static_cast<uint8_t>(r >> 3);
            }
        }

        auto &nodeD = sc.nodeD;
        float *nodeQ = sc.nodeQ;
        uint8_t *cell = sc.cell;
        int haveRow = -1;

        const auto evalRow = [&](int r, int slot) {
            int lo[kBatch], hi[kBatch];
            int uLo = kNodes, uHi = -1;
            for (int i = 0; i < m; ++i)
            {
                lo[i] = kNodes;
                hi[i] = -1;
                for (int j = r - 1; j <= r; ++j)
                    if (j >= 0 && j < kCellRows && gl[i].cellB[j] >= 0)
                    {
                        lo[i] = std::min<int>(lo[i], gl[i].cellA[j]);
                        hi[i] = std::max<int>(hi[i], gl[i].cellB[j]);
                    }
                uLo = std::min(uLo, lo[i]);
                uHi = std::max(uHi, hi[i]);
            }
            if (uHi < 0)
                return;
            const int ly = r == kCellRows ? bandRows - 1 : r * kCell;
            const int countU = ((uHi - uLo + 4) & ~3) + 4;
            nodeDepth(ps, ly, uLo, countU, nodeD[slot]);
            for (int c0 = uLo; c0 <= uHi; c0 += kQChunk)
            {
                nodeRecip(nodeD[slot], c0, std::min(c0 + kQChunk + 4, uLo + countU), nodeQ);
                for (int i = 0; i < m; ++i)
                {
                    if (hi[i] < 0)
                        continue;
                    const int from = std::max(lo[i], c0);
                    const int to = std::min(lo[i] + ((hi[i] - lo[i] + 4) & ~3), c0 + kQChunk);
                    if (to > from)
                        lampNodes(ps, *gl[i].s, ly, from, to, nodeQ + (from - c0), gl[i].node[slot]);
                }
            }
            for (int i = 0; i < m; ++i)
                if (hi[i] >= 0 && !gl[i].s->spot)
                    shapeNodes(ps, *gl[i].s, gl[i].node[slot], lo[i], lo[i] + ((hi[i] - lo[i] + 4) & ~3));
        };

        for (int j = jBeg; j < jEnd; ++j)
        {
            int nA = kNodes, nB = -1;
            for (int i = 0; i < m; ++i)
                if (gl[i].cellB[j] >= 0)
                {
                    nA = std::min<int>(nA, gl[i].cellA[j]);
                    nB = std::max<int>(nB, gl[i].cellB[j]);
                }
            if (nB < 0)
                continue;

            const bool lastRow = j == kCellRows - 1;
            const int top = j & 1, bot = top ^ 1;
            if (haveRow != j)
                evalRow(j, top);
            evalRow(j + 1, bot);
            haveRow = j + 1;

            const int yMid = j * kCell + kCell / 2;
            const uint16_t *zMid = ps.depth + yMid * width;
            std::memset(cell, 0, kNodePad);
            roughCells(nodeD[top], nodeD[bot], zMid, nA, nB, cell);
            for (int i = 0; i < m; ++i)
            {
                const int16_t *t = gl[i].node[top], *b = gl[i].node[bot];
                const auto lit = [&](int n) { return (cell[n] & kExact) || std::max(std::max(t[n], t[n + 1]), std::max(b[n], b[n + 1])) > 0; };
                int n0 = gl[i].cellA[j], n1 = gl[i].cellB[j];
                while (n0 < n1 && !lit(n0))
                    ++n0;
                while (n1 > n0 && !lit(n1 - 1))
                    --n1;
                for (int n = n0; n < n1; ++n)
                    cell[n] |= kLit;
            }

            Line L;
            L.ps = &ps;
            L.count = m;
            L.cell = cell;
            L.b0 = 0.0f;
            for (int i = 0; i < m; ++i)
            {
                L.s[i] = gl[i].s;
                L.top[i] = gl[i].node[top];
                L.bot[i] = gl[i].node[bot];
                L.kOne[i] = ps.kOne[ps.gridIdx[i]];
            }
            for (int fy = 0; fy < kCell; ++fy)
            {
                const int ly = j * kCell + fy;
                int gFirst = kNodePad, gLast = -1;
                for (int i = 0; i < m; ++i)
                {
                    L.xa[i] = gl[i].xl[ly] * 8;
                    L.xb[i] = gl[i].xr[ly] * 8 + 7;
                    if (L.xa[i] <= L.xb[i])
                    {
                        gFirst = std::min(gFirst, L.xa[i] / kTile);
                        gLast = std::max(gLast, L.xb[i] / kTile);
                    }
                }
                if (gLast < 0)
                    continue;

                L.row = ps.band + ly * width;
                L.zrow = ps.depth + ly * width;
                L.ly = ly;
                L.rowY = ps.bandTop + ly + ps.phase;
                L.set = (lastRow ? 4 : 0) + fy;
                const float v = static_cast<float>(ps.bandTop + ly) + 0.5f - ps.centerY;
                L.b0 = ps.g * v * v + 1.0f;
                for (int i = 0; i < m; ++i)
                {
                    L.a0[i] = gl[i].s->gnb * v + gl[i].s->w;
                    L.aq[i] = gl[i].s->sDy * v + gl[i].s->sDz;
                }
                rowLine(L, gFirst, gLast);
            }
        }
    }
}
