#include <atomic>
#include <cstring>

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Lighting/Gloss/Gloss.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Simd/Lighting/Gloss.hpp"

namespace pip3D
{
    namespace detail
    {
        const GlossPass *g_gloss = nullptr;

        namespace
        {
            constexpr int kStep = 16;

            struct View
            {
                Vector3 eye, right, up, forward;
                float kx, ky, cx, cy, wScale;
            };

            struct Knot
            {
                float x, z;
                float s, t;
                int face;
                int32_t level;
                Vector3 dir;
                bool in;
            };

            struct Pass
            {
                const GlossFloor *floor;
                const GlossFloor *holes;
                int holeCount;
                View v;
                float depth;
                uint16_t *frame;
                const uint16_t *cells;
                int firstRow, lastRow;
            };

            PIP3D_FORCE_INLINE Vector3 rayOf(const View &v, float px, float py)
            {
                const float a = (px - v.cx) * v.kx, b = (v.cy - py) * v.ky;
                return Vector3(v.forward.x + v.right.x * a + v.up.x * b, v.forward.y + v.right.y * a + v.up.y * b,
                               v.forward.z + v.right.z * a + v.up.z * b);
            }

            PIP3D_FORCE_INLINE bool onFace(int face, float x, float y, float z, float &s, float &t)
            {
                float major, sc, tc;
                switch (face)
                {
                case 0:
                    major = x, sc = -z, tc = -y;
                    break;
                case 1:
                    major = -x, sc = z, tc = -y;
                    break;
                case 2:
                    major = y, sc = x, tc = z;
                    break;
                case 3:
                    major = -y, sc = x, tc = -z;
                    break;
                case 4:
                    major = z, sc = x, tc = -y;
                    break;
                default:
                    major = -z, sc = -x, tc = -y;
                    break;
                }
                if (major < 1e-3f)
                    return false;
                const float k = 0.5f * fastReciprocal(major);
                s = clamp(sc * k + 0.5f, -0.5f, 1.5f);
                t = clamp(tc * k + 0.5f, -0.5f, 1.5f);
                return true;
            }

            PIP3D_FORCE_INLINE void knotAt(const Pass &p, const Vector3 &d, float w, Knot &k)
            {
                const GlossFloor &f = *p.floor;
                const float hx = p.v.eye.x + d.x * w, hz = p.v.eye.z + d.z * w;
                k.x = hx;
                k.z = hz;
                float rx = d.x, ry = -d.y, rz = d.z;
                const float c = ry * fastInvSqrt(rx * rx + ry * ry + rz * rz);
                const float m = 1.0f - c, m2 = m * m;
                k.level = static_cast<int32_t>((f.amount + (f.edge - f.amount) * m2 * m2) * 65536.0f);
                if (f.map->hasBox())
                    cubeProject(f.map->box, hx, f.corner.y, hz, rx, ry, rz);
                const CubeHit h = cubeLookup(rx, ry, rz);
                k.face = h.face;
                k.s = h.s;
                k.t = h.t;
                k.dir = Vector3(rx, ry, rz);
            }

            PIP3D_FORCE_INLINE bool inside(const GlossFloor &f, float x, float z)
            {
                return x >= f.corner.x && x <= f.corner.x + f.sizeX && z >= f.corner.z && z <= f.corner.z + f.sizeZ;
            }

            bool covered(const Pass &p, float x, float z)
            {
                if (!inside(*p.floor, x, z))
                    return false;
                for (int i = 0; i < p.holeCount; ++i)
                    if (p.holes[i].hole && inside(p.holes[i], x, z))
                        return false;
                return true;
            }

            PIP3D_FORCE_INLINE uint16_t lay(uint32_t px, uint32_t c, uint32_t k, uint32_t d)
            {
                const uint32_t r = px >> 11, g = (px >> 5) & 63u, b = px & 31u;
                const uint32_t cr = c >> 11, cg = (c >> 5) & 63u, cb = c & 31u;
                const uint32_t ar = (31u - r) * cr * k, ag = (63u - g) * cg * k, ab = (31u - b) * cb * k;
                const uint32_t r8 = r + ((((ar * 33u) >> 10) + d) >> 8);
                const uint32_t g8 = g + ((((ag * 65u) >> 12) + d) >> 8);
                const uint32_t b8 = b + ((((ab * 33u) >> 10) + d) >> 8);
                return static_cast<uint16_t>((r8 << 11) | (g8 << 5) | b8);
            }

#if PIP3D_SIMD
            PIP3D_FORCE_INLINE void fill(uint16_t *v, uint32_t value)
            {
                uint32_t *d = reinterpret_cast<uint32_t *>(v);
                d[0] = d[1] = d[2] = d[3] = (value & 0xFFFFu) * 0x10001u;
            }

            void prepare(Simd::GlossJob &j, uint32_t shift)
            {
                for (int i = 0; i < 8; ++i)
                    j.ks[i] = static_cast<int16_t>(i * 4096);
                fill(j.depth, kZDepthMask);
                fill(reinterpret_cast<uint16_t *>(j.limit), (64u << shift) - 1u);
                fill(j.index[0], 1u << 7);
                fill(j.index[1], 1u << (shift + 7));
                fill(j.index[2], (1u << (shift - 1)) - 1u);
                fill(j.index[3], ((1u << shift) - 1u) << (shift - 1));
                fill(j.index[4], 64u);
                fill(j.index[5], 0xFF00u);
                static constexpr uint16_t kFixed[14] = {1, 0, 31, 0, 256, 0xFF00, 8, 63, 0, 256, 0xFF00, 31, 0, 256};
                for (int i = 0; i < 14; ++i)
                    fill(j.blend[i], kFixed[i]);
            }
#endif

            PIP3D_FORCE_INLINE uint32_t codeAt(const Pass &p, const Vector3 &d, float &w)
            {
                w = p.depth * fastReciprocal(d.y < -1e-4f ? d.y : -1e-4f);
                return zCode(p.v.wScale * fastReciprocal(w));
            }

            PIP3D_NOINLINE void blend(const Pass &p, int from, int to, float py, const uint16_t *zr, uint16_t *fr, const uint16_t *dm)
            {
                const CubeMap &map = *p.floor->map;
                const int32_t size = 1 << map.shift;
                for (int x = from; x < to; ++x)
                {
                    const Vector3 d = rayOf(p.v, static_cast<float>(x) + 0.5f, py);
                    float w;
                    const uint32_t code = codeAt(p, d, w), tol = 3u + (code >> 10);
                    if ((zr[x] & kZDepthMask) - (code - tol) > 2u * tol)
                        continue;
                    Knot n;
                    knotAt(p, d, w, n);
                    if (!covered(p, n.x, n.z))
                        continue;
                    const uint32_t m = dm[x & 3];
                    const int32_t u = clamp(static_cast<int32_t>(n.s * static_cast<float>(size) + static_cast<float>(m) * (1.0f / 256.0f) - 0.5f), 0, size - 1);
                    const int32_t v = clamp(static_cast<int32_t>(n.t * static_cast<float>(size) + static_cast<float>((m * 5u) & 255u) * (1.0f / 256.0f) - 0.5f), 0, size - 1);
                    const uint32_t c = map.face(n.face)[(v << map.shift) + u];
                    if (c)
                        fr[x] = lay(fr[x], c, static_cast<uint32_t>(n.level) >> 8, m);
                }
            }

            void rows(const Pass &p, const DisplayConfig &win, int from, int to)
            {
                const CubeMap &map = *p.floor->map;
                const uint32_t shift = map.shift;
                const int32_t size = 1 << shift, top = (size << 16) - 1;
                const float k = static_cast<float>(size) * 65536.0f;
                const int x0 = win.minX, x1 = win.width;
                const bool level = absf(p.v.right.y) < 1e-4f;
#if PIP3D_SIMD
                Simd::GlossJob job;
                const bool fast = level && (SURFACE_WIDTH & 15) == 0 && x1 - x0 <= 512;
                const int ax0 = (x0 + 15) & ~15, ax1 = x1 & ~15;
                constexpr int kCells = SURFACE_WIDTH / 32 + 2;
                Knot knots[kCells];
                uint32_t made = 0;
                int pair = -1;
                static_assert(kCells <= 32);
                if (fast)
                    prepare(job, shift);
#endif
                from = from > p.firstRow ? from : p.firstRow;
                to = to < p.lastRow ? to : p.lastRow;
                for (int y = from; y < to; ++y)
                {
                    const float py = static_cast<float>(g_bandOffsetY + y) + 0.5f;
                    const uint16_t *zr = p.cells + y * SURFACE_WIDTH;
                    uint16_t *fr = p.frame + y * SURFACE_WIDTH;
                    const uint16_t *dm = ditherRow8(y);
                    Knot a{}, b{};
                    int done = -1;
                    float w0 = 0.0f, w1 = 0.0f;
                    uint32_t code = 0;
                    int32_t slope = 0;
                    if (level)
                    {
                        code = codeAt(p, rayOf(p.v, p.v.cx, py), w0);
                        w1 = w0;
                    }
#if PIP3D_SIMD
                    if (fast)
                    {
                        const uint32_t tol = 3u + (code >> 10);
                        fill(job.low, code - tol - 1u);
                        fill(job.high, code + tol + 1u);
                        if (ax0 > x0)
                            blend(p, x0, ax0, py, zr, fr, dm);
                        if (ax1 < x1)
                            blend(p, ax1, x1, py, zr, fr, dm);
                        uint32_t hits = Simd::glossFind(job, zr + ax0, static_cast<uint32_t>(ax1 - ax0) >> 4);
                        if (!hits)
                            continue;
                        std::memcpy(job.blend[1], dm, 16);
                        for (int i = 0; i < 8; ++i)
                        {
                            job.softU[i] = static_cast<int16_t>((dm[i] >> 2) - 32);
                            job.softV[i] = static_cast<int16_t>((((dm[i] * 5) & 255) >> 2) - 32);
                        }
                        const float q = static_cast<float>(size) * 64.0f;
                        const int twin = (g_bandOffsetY + y) >> 1;
                        if (twin != pair)
                        {
                            pair = twin;
                            made = 0;
                        }
                        const auto knot = [&](int c) -> const Knot & {
                            if (!(made >> c & 1u))
                            {
                                made |= 1u << c;
                                const float my = static_cast<float>(twin * 2) + 1.0f;
                                const Vector3 d = rayOf(p.v, static_cast<float>(c * 32) + 0.5f, my);
                                float w;
                                codeAt(p, d, w);
                                knotAt(p, d, w, knots[c]);
                                knots[c].in = covered(p, knots[c].x, knots[c].z);
                            }
                            return knots[c];
                        };
                        bool in0 = false, in1 = false, joined = false;
                        float s1 = 0.0f, t1 = 0.0f;
                        done = -64;
                        while (hits)
                        {
                            const int i = __builtin_ctz(hits), gx = ax0 + i * 16;
                            hits &= hits - 1;
                            const int cell = gx & ~31;
                            const Knot &a = knot(cell >> 5), &b = knot((cell >> 5) + 1);
                            if (done != cell)
                            {
                                done = cell;
                                in0 = a.in;
                                in1 = b.in;
                                s1 = b.s;
                                t1 = b.t;
                                joined = a.face == b.face || onFace(a.face, b.dir.x, b.dir.y, b.dir.z, s1, t1);
                            }
                            if (!in0 || !in1 || !joined)
                            {
                                if (in0 || in1 || covered(p, 0.5f * (a.x + b.x), 0.5f * (a.z + b.z)))
                                    blend(p, gx, gx + 16, py, zr, fr, dm);
                                continue;
                            }
                            const uint32_t weight = static_cast<uint32_t>((a.level + b.level) >> 9);
                            fill(job.blend[3], (weight * 64u) / 31u);
                            fill(job.blend[8], (weight * 128u) / 63u);
                            fill(job.blend[12], (weight * 64u) / 31u);
                            const float at = gx == cell ? 0.0f : 0.5f;
                            job.u = static_cast<int16_t>((a.s + (s1 - a.s) * at) * q);
                            job.v = static_cast<int16_t>((a.t + (t1 - a.t) * at) * q);
                            job.du = static_cast<int16_t>((s1 - a.s) * q * 0.125f);
                            job.dv = static_cast<int16_t>((t1 - a.t) * q * 0.125f);
                            job.fb = fr + gx;
                            job.zb = zr + gx;
                            job.tex = map.face(a.face);
                            Simd::glossBlock(job);
                        }
                        continue;
                    }
#endif
                    for (int gx = x0 & ~(kStep - 1); gx < x1; gx += kStep)
                    {
                        const int s = gx < x0 ? x0 : gx, e = gx + kStep < x1 ? gx + kStep : x1;
                        if (!level)
                        {
                            code = codeAt(p, rayOf(p.v, static_cast<float>(gx) + 0.5f, py), w0);
                            slope = (static_cast<int32_t>(codeAt(p, rayOf(p.v, static_cast<float>(gx + kStep) + 0.5f, py), w1)) - static_cast<int32_t>(code)) * (65536 / kStep);
                        }
                        const uint32_t tol = 3u + (code >> 10), span = 2u * tol;
                        int32_t want = (static_cast<int32_t>(code - tol) << 16) + slope * (s - gx) + 32768;
                        int first = s;
                        while (first < e && (zr[first] & kZDepthMask) - static_cast<uint32_t>(want >> 16) > span)
                        {
                            ++first;
                            want += slope;
                        }
                        if (first == e)
                            continue;
                        if (done == gx)
                            a = b;
                        else
                            knotAt(p, rayOf(p.v, static_cast<float>(gx) + 0.5f, py), w0, a);
                        knotAt(p, rayOf(p.v, static_cast<float>(gx + kStep) + 0.5f, py), w1, b);
                        done = gx + kStep;
                        const bool in0 = covered(p, a.x, a.z), in1 = covered(p, b.x, b.z);
                        if (!in0 && !in1 && !covered(p, 0.5f * (a.x + b.x), 0.5f * (a.z + b.z)))
                            continue;
                        if (!in0 || !in1 || a.face != b.face)
                        {
                            blend(p, s, e, py, zr, fr, dm);
                            continue;
                        }
                        const int at = first - gx;
                        int32_t u = static_cast<int32_t>(a.s * k), v = static_cast<int32_t>(a.t * k), l = a.level;
                        const int32_t du = static_cast<int32_t>((b.s - a.s) * k) / kStep, dv = static_cast<int32_t>((b.t - a.t) * k) / kStep;
                        const int32_t dl = (b.level - a.level) / kStep;
                        u += du * at;
                        v += dv * at;
                        l += dl * at;
                        const uint16_t *src = map.face(a.face);
                        for (int x = first; x < e; ++x, want += slope, u += du, v += dv, l += dl)
                        {
                            if ((zr[x] & kZDepthMask) - static_cast<uint32_t>(want >> 16) > span)
                                continue;
                            int32_t tu = u, tv = v;
                            const int32_t m = dm[x & 3];
                            tu += (m << 8) - 32768;
                            tv += (((m * 5) & 255) << 8) - 32768;
                            tu = tu < 0 ? 0 : (tu > top ? top : tu);
                            tv = tv < 0 ? 0 : (tv > top ? top : tv);
                            const uint32_t c = src[((tv >> 16) << shift) + (tu >> 16)];
                            if (c)
                                fr[x] = lay(fr[x], c, static_cast<uint32_t>(l) >> 8, static_cast<uint32_t>(m));
                        }
                    }
                }
            }

            struct Work
            {
                Pass pass[4];
                int passes;
                DisplayConfig win[2];
                std::atomic<int> next[2];
                std::atomic<bool> ready[2];
            };
            Work g_work;
            constexpr int kUnitRows = 8;

            int plan(Renderer &r, const GlossFloor *list, int count, Pass *out, int most)
            {
                const Camera &cam = r.getCamera();
                const ScreenProjector &pr = r.getProjector();
                View v;
                v.eye = cam.eye;
                v.forward = cam.forward();
                v.right = cam.right();
                v.up = v.right.cross(v.forward);
                v.cx = pr.centerX;
                v.cy = pr.centerY;
                v.kx = fastReciprocal(pr.ax * v.right.x + pr.ay * v.right.y + pr.az * v.right.z);
                v.ky = -fastReciprocal(pr.bx * v.up.x + pr.by * v.up.y + pr.bz * v.up.z);
                v.wScale = pr.wScale;
                int first = SCREEN_BAND_HEIGHT, last = 0;
                for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
                {
                    const float py = static_cast<float>(g_bandOffsetY + y) + 0.5f;
                    if (rayOf(v, 0.0f, py).y > -0.02f && rayOf(v, static_cast<float>(SCREEN_WIDTH), py).y > -0.02f)
                        continue;
                    first = y < first ? y : first;
                    last = y + 1;
                }
                int n = 0;
                for (int i = 0; i < count && n < most && first < last; ++i)
                {
                    const GlossFloor &f = list[i];
                    const float depth = f.corner.y - v.eye.y;
                    if (f.hole || !f.map || !f.map->valid() || f.amount <= 0.0f || depth > -0.05f)
                        continue;
                    Pass &p = out[n++];
                    p.v = v;
                    p.frame = r.getFrameBuffer();
                    p.cells = r.getZBuffer().data();
                    p.holes = list;
                    p.holeCount = count;
                    p.floor = &f;
                    p.depth = depth;
                    p.firstRow = first;
                    p.lastRow = last;
                }
                return n;
            }

            void draw(Renderer &r, const GlossFloor *list, int count)
            {
                Work &w = g_work;
                w.passes = plan(r, list, count, w.pass, 4);
                if (w.passes)
                    r.forEachWindow([&w](DisplayConfig &win) {
                        win.minX &= static_cast<uint16_t>(~15u);
                        win.width = win.width < SURFACE_WIDTH ? win.width & static_cast<uint16_t>(~15u) : win.width;
                        for (int i = 0; i < w.passes; ++i)
                            rows(w.pass[i], win, 0, SCREEN_BAND_HEIGHT);
                    });
            }

            bool begin(Renderer &r, const GlossFloor *list, int count, const DisplayConfig *windows)
            {
                Work &w = g_work;
                w.passes = plan(r, list, count, w.pass, 4);
                for (int s = 0; s < 2; ++s)
                {
                    w.win[s] = windows[s];
                    w.next[s].store(0, std::memory_order_relaxed);
                    w.ready[s].store(false, std::memory_order_relaxed);
                }
                return w.passes > 0;
            }

            void units(Work &w, int side)
            {
                for (int y = w.next[side].fetch_add(kUnitRows); y < SCREEN_BAND_HEIGHT; y = w.next[side].fetch_add(kUnitRows))
                    for (int i = 0; i < w.passes; ++i)
                        rows(w.pass[i], w.win[side], y, y + kUnitRows);
            }

            void finish(int part)
            {
                Work &w = g_work;
                w.ready[part].store(true, std::memory_order_release);
                units(w, part);
                const int other = part ^ 1;
                while (w.next[other].load(std::memory_order_relaxed) < SCREEN_BAND_HEIGHT)
                {
                    if (w.ready[other].load(std::memory_order_acquire))
                        units(w, other);
                    else if (PIP3D_TARGET_PC)
                        break;
                }
            }

            constexpr GlossPass kPass{draw, begin, finish};
        }
    }

    void Gloss::setEnabled(bool on)
    {
        if (on)
            detail::g_gloss = &detail::kPass;
        enabled_ = on;
    }

    void Renderer::applyGloss()
    {
        if (glossDone_)
            glossDone_ = false;
        else if (gloss_.isEnabled() && detail::g_gloss && gloss_.n_ > 0)
            detail::g_gloss->draw(*this, gloss_.list_, gloss_.n_);
    }

    bool Renderer::beginGloss()
    {
        if (!gloss_.isEnabled() || !detail::g_gloss || gloss_.n_ == 0 || activeSides_ != 2)
            return false;
        const DisplayConfig windows[2] = {sides_[0].cfg, sides_[1].cfg};
        return detail::g_gloss->begin(*this, gloss_.list_, gloss_.n_, windows);
    }
}
