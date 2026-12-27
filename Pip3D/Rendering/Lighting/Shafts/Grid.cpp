#include <atomic>

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Buffers/ZCurve.hpp"
#include "Rendering/Lighting/Shafts/Shared.hpp"

#pragma GCC optimize("Os")

namespace pip3D::detail
{
    namespace shafts
    {
        namespace
        {
            constexpr int kBandRows = SCREEN_BAND_HEIGHT;
            constexpr int kThreadedPixels = 4000;

            struct Weights
            {
                alignas(16) int16_t row[kSliceRows][16];
            };
            constexpr Weights kWeights = []() consteval {
                Weights w = {};
                for (int y = 0; y < kSliceRows; ++y)
                    for (int i = 0; i < 8; ++i)
                    {
                        const int lower = (y * 256 + kSliceRows / 2) / kSliceRows;
                        w.row[y][i] = static_cast<int16_t>(256 - lower);
                        w.row[y][8 + i] = static_cast<int16_t>(lower);
                    }
                return w;
            }();

            struct Pass
            {
                uint16_t *band;
                const uint16_t *depth;
                int bandTop;
                float centerX, centerY, invFocal, scale, perScale;
                const Beam *beams;
                int count;
                std::atomic<int> next;
                Consts consts;
            };

            struct Line
            {
                float plane[kPlanes];
                float mid, num, cx, cy, cz, cap, axis, ee, u0, step;
            };

            PIP3D_FORCE_INLINE float falloff(float x, bool prism)
            {
                x = x > 0.0f ? (x < 1.0f ? x : 1.0f) : 0.0f;
                const float rest = 1.0f - x;
                return prism ? rest * rest : rest * rest * smooth01(x * 6.0f);
            }

            PIP3D_FORCE_INLINE float lightPerDepth(const Pass &ps, const Beam &b, float u, float m, float axis, float ee,
                                                   float q0, float q1, bool &lit)
            {
                lit = q0 > q1 && q0 > b.qMin;
                const float qm = maxf(minf(0.5f * (q0 + q1), b.qMax), b.qMin);
                const float qa = lit ? maxf(q0, b.qMin) : qm;
                const float qb = lit ? maxf(q1, b.qMin) : qm;
                float wa, wb;
                fastReciprocal2(qa, qb, wa, wb);
                const float step = wb - wa;
                const float along = m * b.invLength;
                const float f = falloff((wa + step * 0.2113f) * along - b.start, b.prism) +
                                falloff((wa + step * 0.7887f) * along - b.start, b.prism);

                const float su = ps.invFocal * u;
                const float r2 = su * su + ee;
                const float length = r2 * fastInvSqrt(r2);
                return b.gain * f * wa * wb * (length - b.glare * axis) * ps.perScale;
            }

            IRAM_ATTR PIP3D_NOINLINE void node(const Pass &ps, const Beam &b, const Line &l, NodeRow &out, int i)
            {
                const float u = l.u0 + static_cast<float>(i) * l.step;
                float q0 = b.qMax, q1 = -b.qMax, v;
                int enterBy = kOpen, leaveBy = kOpen;
                if (b.prism)
                {
                    const float ex = b.cx.a * u + l.cx, ey = b.cy.a * u + l.cy;
                    const float inv = fastInvSqrt(ex * ex + ey * ey + 1e-12f);
                    const float diagonal = 2.0f * ex * ey * inv * inv;
                    v = (b.num.a * u + l.num) * inv * (1.0f - 0.29f * diagonal * diagonal) * (1.0f - b.soften);
                }
                else
                {
                    const float cx = b.cx.a * u + l.cx, cy = b.cy.a * u + l.cy, cz = b.cz.a * u + l.cz;
                    const float cr2 = cx * cx + cy * cy + cz * cz + 1e-12f;
                    const float invLen = fastInvSqrt(cr2);
                    v = (b.num.a * u + l.num) * invLen;
                    float half = b.halfK * cr2 * invLen;
                    if (b.soften > 0.0f)
                    {
                        const float t = 1.0f - v * v;
                        const float s = t > 0.0f ? t * fastInvSqrt(t) : 0.0f;
                        half *= 1.0f + b.soften * (s - 1.0f);
                    }
                    const float mid = b.mid.a * u + l.mid;
                    if (!b.inside)
                    {
                        q0 = mid + half;
                        q1 = mid - half;
                    }
                    else if (b.backward)
                        q0 = mid - half;
                    else
                        q1 = mid + half;
                }
                for (int p = b.prism ? 0 : 4; p < kPlanes; ++p)
                {
                    const float q = b.plane[p].a * u + l.plane[p];
                    if (b.entries >> p & 1)
                    {
                        if (q < q0)
                        {
                            q0 = q;
                            enterBy = p;
                        }
                    }
                    else if (q > q1)
                    {
                        q1 = q;
                        leaveBy = p;
                    }
                }
                if (!b.prism)
                    enterBy = leaveBy = kOpen;
                q0 = maxf(minf(q0, b.qMax), -b.qMax);
                q1 = maxf(minf(q1, b.qMax), -b.qMax);
                out.enter[i] = static_cast<uint8_t>(enterBy);
                out.leave[i] = static_cast<uint8_t>(leaveBy);
                const float m = b.cap.a * u + l.cap;

                float light0 = q0, light1 = q1;
                if (b.prism && absf(v) > 0.5f)
                {
                    const float side = v > 0.0f ? 1.0f : -1.0f;
                    const float du = -side * b.inwardU, dv = -side * b.inwardV;
                    float a = b.qMax, z = -b.qMax;
                    int in = -1, out = -1;
                    for (int p = 0; p < kPlanes; ++p)
                    {
                        const float q = b.plane[p].a * (u + du) + l.plane[p] + b.plane[p].b * dv;
                        if (b.entries >> p & 1)
                        {
                            if (q < a)
                            {
                                a = q;
                                in = p;
                            }
                        }
                        else if (q > z)
                        {
                            z = q;
                            out = p;
                        }
                    }
                    if (a > z)
                    {
                        light0 = in < 0 ? b.qMax : maxf(minf(b.plane[in].a * u + l.plane[in], b.qMax), -b.qMax);
                        light1 = out < 0 ? -b.qMax : maxf(minf(b.plane[out].a * u + l.plane[out], b.qMax), -b.qMax);
                    }
                }
                bool unused;
                const float h = lightPerDepth(ps, b, u, m, b.axis.a * u + l.axis, l.ee, light0, light1, unused);
                const bool lit = q0 > q1 && q0 > b.qMin;

                out.q0[i] = q0 * ps.scale;
                out.q1[i] = q1 * ps.scale;
                out.h[i] = lit ? h : -(h + 1e-30f);
                out.v[i] = maxf(minf(v * kOutside, kCrossMax), -kCrossMax);
            }

            void spread(float *h, int lo, int hi)
            {
                float near = -1.0f;
                for (int i = lo; i <= hi; ++i)
                {
                    if (h[i] >= 0.0f)
                        near = h[i];
                    else if (near >= 0.0f)
                    {
                        h[i] = near;
                        near = -1.0f;
                    }
                }
                near = -1.0f;
                for (int i = hi; i >= lo; --i)
                {
                    if (h[i] >= 0.0f)
                        near = h[i];
                    else
                        h[i] = near >= 0.0f ? near : h[i];
                }
            }

            PIP3D_FORCE_INLINE float lightAt(const NodeRow &row, const NodeRow &other, int i)
            {
                return row.h[i] >= 0.0f ? row.h[i] : (other.h[i] >= 0.0f ? other.h[i] : -row.h[i]);
            }

            bool span(const Pass &ps, const Beam &b, int y, float &from, float &to)
            {
                from = -1e9f;
                to = 1e9f;
                if (b.inside)
                    return true;
                const float v = static_cast<float>(ps.bandTop + y) + 0.5f - ps.centerY;

                if (!b.prism)
                {
                    const float num = b.num.row(v), cx = b.cx.row(v), cy = b.cy.row(v), cz = b.cz.row(v);
                    const float a = b.num.a * b.num.a - (b.cx.a * b.cx.a + b.cy.a * b.cy.a + b.cz.a * b.cz.a);
                    const float half = b.num.a * num - (b.cx.a * cx + b.cy.a * cy + b.cz.a * cz);
                    const float c = num * num - (cx * cx + cy * cy + cz * cz);
                    const float disc = half * half - a * c;
                    if (a <= 0.0f)
                        return true;
                    if (disc <= 0.0f)
                        return false;
                    const float root = fastSqrt(disc);
                    const float inv = fastReciprocal(a);
                    from = (-half - root) * inv;
                    to = (-half + root) * inv;
                    return true;
                }

                float at[kPlanes];
                for (int p = 0; p < kPlanes; ++p)
                    at[p] = b.plane[p].row(v);
                for (int e = 0; e < kPlanes; ++e)
                {
                    if (!(b.entries >> e & 1))
                        continue;
                    for (int x = 0; x <= kPlanes; ++x)
                    {
                        if (x < kPlanes && (b.entries >> x & 1))
                            continue;
                        const float a = b.plane[e].a - (x < kPlanes ? b.plane[x].a : 0.0f);
                        const float c = at[e] - (x < kPlanes ? at[x] : 0.0f);
                        if (absf(a) < 1e-12f)
                        {
                            if (c <= 0.0f)
                                return false;
                            continue;
                        }
                        const float root = -c * fastReciprocal(a);
                        if (a > 0.0f)
                            from = maxf(from, root);
                        else
                            to = minf(to, root);
                    }
                }
                return from < to;
            }

            IRAM_ATTR void evalRow(const Pass &ps, const Beam &b, int x0, int y, int step, int first, int last, int lo, int hi,
                                   NodeRow &out)
            {
                const float v = static_cast<float>(ps.bandTop + y) + 0.5f - ps.centerY;
                const float sv = ps.invFocal * v;
                Line l;
                for (int p = 0; p < kPlanes; ++p)
                    l.plane[p] = b.plane[p].row(v);
                l.mid = b.mid.row(v);
                l.num = b.num.row(v);
                l.cx = b.cx.row(v);
                l.cy = b.cy.row(v);
                l.cz = b.cz.row(v);
                l.cap = b.cap.row(v);
                l.axis = b.axis.row(v);
                l.ee = 1.0f + sv * sv;
                l.u0 = static_cast<float>(x0) + 0.5f - ps.centerX;
                l.step = static_cast<float>(step);
                lo = std::max(lo, first);
                hi = std::min(hi, last);

                const auto skip = [&](int i) {
                    const float u = l.u0 + static_cast<float>(i) * l.step;
                    out.q0[i] = out.q1[i] = out.h[i] = 0.0f;
                    out.enter[i] = out.leave[i] = kUnknown;
                    out.v[i] = b.num.a * u + l.num < 0.0f ? -kCrossMax : kCrossMax;
                };
                for (int i = first; i < lo && i <= last; ++i)
                    skip(i);
                for (int i = std::max(hi + 1, lo); i <= last; ++i)
                    skip(i);
                if (lo > hi)
                    return;

                for (int i = lo; i <= hi; ++i)
                    node(ps, b, l, out, i);
                spread(out.h, lo, hi);
            }

            struct Cell
            {
                const NodeRow *row[2];
                float u0, step, v[2];
                int blocks;
            };

            PIP3D_FORCE_INLINE void put(int blocks, int16_t (*line)[kLine], int field, int a, int z)
            {
                if (blocks == 1)
                {
                    line[0][field] = static_cast<int16_t>(a);
                    line[0][field + 1] = static_cast<int16_t>(z - a);
                }
                else
                {
                    const int half = (z - a) >> 1;
                    line[0][field] = static_cast<int16_t>(a);
                    line[0][field + 1] = static_cast<int16_t>(half);
                    line[1][field] = static_cast<int16_t>(a + half);
                    line[1][field + 1] = static_cast<int16_t>(z - a - half);
                }
            }

            bool limit(const Pass &ps, const Beam &b, const Cell &c, bool entry, int i, int16_t (*top)[kLine],
                       int16_t (*bottom)[kLine], int field)
            {
                const NodeRow &t = *c.row[0], &m = *c.row[1];
                const uint8_t *tk = entry ? t.enter : t.leave, *mk = entry ? m.enter : m.leave;
                const float *tq = entry ? t.q0 : t.q1, *mq = entry ? m.q0 : m.q1;
                const int k0 = tk[i], k1 = tk[i + 1], k2 = mk[i], k3 = mk[i + 1];
                if (k0 == k1 && k0 == k2 && k0 == k3 && (k0 != kUnknown || !b.prism))
                {
                    const int a = static_cast<int>(tq[i]), z = static_cast<int>(tq[i + 1]);
                    const int d = static_cast<int>(mq[i]), e = static_cast<int>(mq[i + 1]);
                    put(c.blocks, top, field, a, z);
                    put(c.blocks, top, field + 4, a, z);
                    put(c.blocks, bottom, field, d, e);
                    put(c.blocks, bottom, field + 4, d, e);
                    return false;
                }
                int kinds[4], count = 0;
                for (const int k : {k0, k1, k2, k3})
                {
                    bool seen = k == kUnknown;
                    for (int n = 0; n < count && !seen; ++n)
                        seen = kinds[n] == k;
                    if (!seen)
                        kinds[count++] = k;
                }
                if (!count)
                    kinds[count++] = kOpen;

                int face[4][4];
                const float u = c.u0 + static_cast<float>(i) * c.step;
                for (int n = 0; n < count; ++n)
                {
                    float q[4];
                    if (kinds[n] < kPlanes)
                    {
                        const Form &f = b.plane[kinds[n]];
                        const float across = f.a * c.step;
                        q[0] = f.a * u + f.row(c.v[0]);
                        q[2] = f.a * u + f.row(c.v[1]);
                        q[1] = q[0] + across;
                        q[3] = q[2] + across;
                    }
                    else
                        q[0] = q[1] = q[2] = q[3] = entry ? b.qMax : -b.qMax;
                    for (int k = 0; k < 4; ++k)
                        face[n][k] = static_cast<int>(maxf(minf(q[k], b.qMax), -b.qMax) * ps.scale);
                }

                int one = 0, two = count > 1 ? 1 : 0;
                if (count > 2)
                {
                    int best = INT32_MIN, next = INT32_MIN;
                    for (int n = 0; n < count; ++n)
                    {
                        int out = INT32_MIN;
                        for (int k = 0; k < 4; ++k)
                        {
                            int other = entry ? INT32_MAX : INT32_MIN;
                            for (int j = 0; j < count; ++j)
                                if (j != n)
                                    other = entry ? std::min(other, face[j][k]) : std::max(other, face[j][k]);
                            out = std::max(out, entry ? other - face[n][k] : face[n][k] - other);
                        }
                        if (out > best)
                        {
                            two = one;
                            next = best;
                            one = n;
                            best = out;
                        }
                        else if (out > next)
                        {
                            two = n;
                            next = out;
                        }
                    }
                }
                put(c.blocks, top, field, face[one][0], face[one][1]);
                put(c.blocks, top, field + 4, face[two][0], face[two][1]);
                put(c.blocks, bottom, field, face[one][2], face[one][3]);
                put(c.blocks, bottom, field + 4, face[two][2], face[two][3]);
                return one != two;
            }

            void pack(const Pass &ps, const Beam &b, const Cell &c, float lightScale, float flat, int first, int last,
                      int16_t (*top)[kLine], int16_t (*bottom)[kLine])
            {
                const NodeRow &t = *c.row[0], &m = *c.row[1];
                const auto light = [&](float h) { return static_cast<int>(minf(h * lightScale, 32767.0f)); };
                for (int i = first; i <= last; ++i)
                {
                    int16_t (*up)[kLine] = top + c.blocks * i, (*down)[kLine] = bottom + c.blocks * i;
                    put(c.blocks, up, 8, light(lightAt(t, m, i)), light(lightAt(t, m, i + 1)));
                    put(c.blocks, down, 8, light(lightAt(m, t, i)), light(lightAt(m, t, i + 1)));
                    put(c.blocks, up, 10, static_cast<int>(t.v[i]), static_cast<int>(t.v[i + 1]));
                    put(c.blocks, down, 10, static_cast<int>(m.v[i]), static_cast<int>(m.v[i + 1]));
                    const bool exits = limit(ps, b, c, false, i, up, down, 0);
                    const bool entries = limit(ps, b, c, true, i, up, down, 2);
                    const float across = maxf(maxf(absf(t.v[i]), absf(t.v[i + 1])), maxf(absf(m.v[i]), absf(m.v[i + 1])));
                    const int16_t flags = static_cast<int16_t>((exits || entries ? kTwoFaces : 0) | (across > flat ? kSoftEdge : 0));
                    for (int k = 0; k < c.blocks; ++k)
                        up[k][kFlags] = down[k][kFlags] = flags;
                }
            }

            uint32_t liveCells(const NodeRow &t, const NodeRow &b, int first, int last, float &peak)
            {
                uint32_t live = 0;
                peak = 0.0f;
                for (int i = first; i <= last; ++i)
                {
                    const float h = maxf(maxf(lightAt(t, b, i), lightAt(t, b, i + 1)), maxf(lightAt(b, t, i), lightAt(b, t, i + 1)));
                    const float vLo = minf(minf(t.v[i], t.v[i + 1]), minf(b.v[i], b.v[i + 1]));
                    const float vHi = maxf(maxf(t.v[i], t.v[i + 1]), maxf(b.v[i], b.v[i + 1]));
                    const float chord = maxf(maxf(t.q0[i] - t.q1[i], t.q0[i + 1] - t.q1[i + 1]),
                                             maxf(b.q0[i] - b.q1[i], b.q0[i + 1] - b.q1[i + 1]));
                    if (h <= 0.0f || vLo >= kOutside || vHi <= -kOutside || chord <= 0.0f)
                        continue;
                    live |= 1u << i;
                    peak = maxf(peak, h);
                }
                return live;
            }

            struct Rect
            {
                int x0, x1, y0, y1;
            };

            IRAM_ATTR void beamCells(const Pass &ps, const Beam &b, int x0, int sliceTop, const Rect &area, const Rect &hole, int blocks,
                                     Consts &consts)
            {
                const int kStep = blocks * kBlock;
                const int kHigh = blocks == 2 ? kSliceRows : kSliceRows / 2;
                const int bx0 = std::max(area.x0, x0), bx1 = std::min(area.x1, std::min(x0 + kStripPixels, static_cast<int>(SURFACE_WIDTH)) - 1);
                const int by0 = std::max(area.y0, sliceTop);
                const int by1 = std::min(area.y1, std::min(sliceTop + kSliceRows, static_cast<int>(kBandRows)) - 1);
                if (bx0 > bx1 || by0 > by1)
                    return;
                const int first = (bx0 - x0) / kStep, last = (bx1 - x0) / kStep;
                const int j0 = (by0 - sliceTop) / kHigh, j1 = (by1 - sliceTop) / kHigh;

                uint32_t punched = 0;
                if (hole.x0 <= hole.x1)
                    for (int i = first; i <= last; ++i)
                        if (x0 + i * kStep >= hole.x0 && x0 + i * kStep <= hole.x1)
                            punched |= 1u << i;

                const float u0 = static_cast<float>(x0) + 0.5f - ps.centerX;
                float from = 1e9f, to = -1e9f;
                for (int j = j0; j <= j1 + 1; ++j)
                {
                    float a, z;
                    if (span(ps, b, sliceTop + j * kHigh, a, z))
                    {
                        from = minf(from, a);
                        to = maxf(to, z);
                    }
                }
                if (from > to)
                    return;
                const float perStep = blocks == 2 ? 1.0f / (2 * kBlock) : 1.0f / kBlock;
                const float a = (from - u0) * perStep, z = (to - u0) * perStep;
                const int lo = a > -1.0f ? static_cast<int>(minf(a, 100.0f)) - 1 : -1;
                const int hi = z < 100.0f ? static_cast<int>(maxf(z, -100.0f)) + 2 : 100;

                const float flat = static_cast<float>(4096 - (1048576 + b.soft - 1) / b.soft);

                NodeRow rows[2];
                alignas(16) int16_t top[kStripBlocks][kLine], bottom[kStripBlocks][kLine], line[kStripBlocks][kLine];
                evalRow(ps, b, x0, sliceTop + j0 * kHigh, kStep, first, last + 1, lo, hi, rows[0]);
                for (int j = j0; j <= j1; ++j)
                {
                    NodeRow &t = rows[(j - j0) & 1], &m = rows[(j - j0 + 1) & 1];
                    const int rowTop = sliceTop + j * kHigh;
                    evalRow(ps, b, x0, rowTop + kHigh, kStep, first, last + 1, lo, hi, m);

                    float peak;
                    uint32_t lit = liveCells(t, m, first, last, peak);
                    if (punched && rowTop >= hole.y0 && rowTop <= hole.y1)
                        lit &= ~punched;
                    if (!lit)
                        continue;
                    uint32_t bits;
                    __builtin_memcpy(&bits, &peak, sizeof(bits));
                    const int shift = clamp(141 - static_cast<int>(bits >> 23), 0, 30);
                    consts.lightShift = shift;

                    const float v0 = static_cast<float>(ps.bandTop + rowTop) + 0.5f - ps.centerY;
                    const Cell cell = {{&t, &m}, u0, static_cast<float>(kStep), {v0, v0 + static_cast<float>(kHigh)}, blocks};
                    pack(ps, b, cell, fastPow2(shift), flat, __builtin_ctz(lit), 31 - __builtin_clz(lit), top, bottom);

                    uint32_t live = lit;
                    if (blocks == 2)
                    {
                        live = 0;
                        for (uint32_t rest = lit; rest; rest &= rest - 1)
                            live |= 3u << (2 * __builtin_ctz(rest));
                    }
                    for (uint32_t rest = live; rest; rest &= rest - 1)
                    {
                        const int s = __builtin_ctz(rest);
                        const int v0 = top[s][10], v1 = v0 + top[s][11], v2 = bottom[s][10], v3 = v2 + bottom[s][11];
                        if (std::min(std::min(v0, v1), std::min(v2, v3)) >= static_cast<int>(kOutside) ||
                            std::max(std::max(v0, v1), std::max(v2, v3)) <= -static_cast<int>(kOutside))
                            live &= ~(1u << s);
                    }
                    if (!live)
                        continue;
                    const int yStart = std::max(rowTop, by0);
                    const int weightStep = kSliceRows / kHigh;
                    Simd::ShaftRows job;
                    job.weights = kWeights.row[(yStart - rowTop) * weightStep];
                    job.weightStep = static_cast<uint32_t>(weightStep) * sizeof(kWeights.row[0]);
                    job.dither = kDitherMatrix10[0];
                    job.row = static_cast<uint32_t>(ps.bandTop + yStart + (&b - ps.beams));
                    job.rows = static_cast<uint32_t>(std::min(rowTop + kHigh - 1, by1) - yStart + 1);
                    job.consts = &consts;
                    uint16_t *fb = ps.band + yStart * SURFACE_WIDTH + x0;
                    const uint16_t *zRow = ps.depth + yStart * SURFACE_WIDTH + x0;
                    for (uint32_t rest = live; rest;)
                    {
                        const int s = __builtin_ctz(rest);
                        const int n = __builtin_ctz(~(rest >> s));
                        rest &= ~(((1u << n) - 1u) << s);
                        job.dst = fb + s * kBlock;
                        job.depth = zRow + s * kBlock;
                        job.top = top[s];
                        job.bottom = bottom[s];
                        job.line = line[s];
                        job.blocks = static_cast<uint32_t>(n);
#if PIP3D_SIMD
                        pip3d_shaft_rows(&job);
#else
                        rowsScalar(job);
#endif
                    }
                }
            }

            void beamUnit(const Pass &ps, const Beam &b, int x0, int sliceTop, Consts &consts)
            {
                const Rect area = {b.x0, b.x1, b.y0 - ps.bandTop, b.y1 - ps.bandTop};
                if (area.x1 < x0 || area.x0 >= x0 + kStripPixels || area.y1 < sliceTop || area.y0 >= sliceTop + kSliceRows)
                    return;
                setConst(consts, kSoft, b.soft);
                setConst(consts, kBlue, b.blue);
                setConst(consts, kGreen, b.green);
                setConst(consts, kRed, b.red);

                const Rect none = {1, 0, 0, 0};
                Rect tip = none;
                if (b.tipX0 <= b.tipX1 && b.tipY1 >= ps.bandTop + sliceTop && b.tipY0 < ps.bandTop + sliceTop + kSliceRows)
                    tip = {b.tipX0, b.tipX1, sliceTop, sliceTop + kSliceRows - 1};
                beamCells(ps, b, x0, sliceTop, area, tip, 2, consts);
                if (tip.x0 <= tip.x1)
                    beamCells(ps, b, x0, sliceTop, Rect{std::max(area.x0, tip.x0), std::min(area.x1, tip.x1), area.y0, area.y1},
                              none, 1, consts);
            }

            void drawUnits(void *data, int)
            {
                Pass &ps = *static_cast<Pass *>(data);
                Consts consts = ps.consts;
                for (int u; (u = ps.next.fetch_add(1, std::memory_order_relaxed)) < kStrips * kSlices;)
                {
                    const int x0 = (u / kSlices) * kStripPixels, sliceTop = (u % kSlices) * kSliceRows;
                    for (int i = 0; i < ps.count; ++i)
                        beamUnit(ps, ps.beams[i], x0, sliceTop, consts);
                }
            }

            void depthConsts(Consts &c, float scale, float zNear)
            {
                const ZCurve &z = g_zCurve;
                const float perUnit = scale * fastReciprocal(kZUnits * zNear);
                const float perCode = perUnit * z.invFarK;
                int shift = 0;
                while (shift < 20 && 2.0f * perUnit * static_cast<float>(2 << shift) < 32767.0f)
                    ++shift;
                const float one = static_cast<float>(1 << shift);

                for (int i = 0; i < 8; ++i)
                {
                    c.k[kZero][i] = 0;
                    c.k[kRamp][i] = static_cast<int16_t>(i);
                }
                setConst(c, kCodeMask, kZDepthMask);
                setConst(c, kKneeCode, static_cast<int>(z.kneeCodeI));
                setConst(c, kNearMax, static_cast<int>(clamp((kDepthMax - z.knee * perUnit) / (2.0f * perUnit), 0.0f, 32767.0f)));
                setConst(c, kFarMax, static_cast<int>(minf(static_cast<float>(z.kneeCodeI), kDepthMax / perCode)));
                setConst(c, kFarScale, static_cast<int>(perCode * one + 0.5f));
                setConst(c, kNearScale, static_cast<int>(minf(2.0f * perUnit * one + 0.5f, 32767.0f)));
                setConst(c, kBright, 2046);
                setConst(c, kOne, 4096);
                setConst(c, kFull, 256);
                setConst(c, kThree, 768);
                setConst(c, kLevelClamp, 1023);
                setConst(c, kMaskBlue, 0x1F);
                setConst(c, kMaskGreenSum, 0x07FF);
                setConst(c, kMaskGreen, 0x07E0);
                setConst(c, kMaskRed, 0x7C00);
                c.depthShift = shift;
            }
        }
    }

    namespace
    {
        struct Context
        {
            shafts::Beam beams[Shafts::kMax];
            uint32_t stamp;
            int count;
        };
        Context *g_context = nullptr;
    }

    void releaseShafts()
    {
        memFree(g_context);
        g_context = nullptr;
    }

    void drawShafts(const ShaftFrame &frame)
    {
        if (!g_context)
        {
            g_context = static_cast<Context *>(memAllocHot(sizeof(Context)));
            if (!g_context)
                return;
            g_context->stamp = g_frameStamp - 1;
        }
        if (g_context->stamp != g_frameStamp)
        {
            g_context->stamp = g_frameStamp;
            g_context->count = shafts::makeBeams(frame, g_context->beams);
        }

        const int top = g_bandOffsetY;
        int area = 0;
        for (int i = 0; i < g_context->count; ++i)
        {
            const shafts::Beam &b = g_context->beams[i];
            const int rows = std::min<int>(b.y1, top + shafts::kBandRows - 1) - std::max<int>(b.y0, top) + 1;
            if (rows > 0)
                area += rows * (b.x1 - b.x0 + 1);
        }
        if (!area)
            return;

        shafts::Pass ps;
        ps.band = frame.band;
        ps.depth = frame.depth;
        ps.bandTop = top;
        const ScreenProjector &view = *frame.view;
        ps.centerX = view.centerX;
        ps.centerY = view.centerY;
        ps.invFocal = fastInvSqrt(view.bx * view.bx + view.by * view.by + view.bz * view.bz);
        ps.scale = shafts::kDepthMax * maxf(frame.zNear, 0.5f);
        ps.perScale = shafts::kLevelMax * fastReciprocal(ps.scale);
        ps.beams = g_context->beams;
        ps.count = g_context->count;
        ps.next.store(0, std::memory_order_relaxed);
        shafts::depthConsts(ps.consts, ps.scale, frame.zNear);

        if (area >= shafts::kThreadedPixels)
            JobSystem::runTwo(shafts::drawUnits, &ps);
        else
            shafts::drawUnits(&ps, 0);
    }
}
