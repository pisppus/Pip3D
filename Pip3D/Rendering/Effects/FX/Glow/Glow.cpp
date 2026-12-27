#include <cmath>
#include <cstring>
#include <utility>

#include "Rendering/Effects/FX/Glow/Shared.hpp"

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Mesh/Chunk/Project.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Mesh/Instance.hpp"

#pragma GCC optimize("Os")

namespace pip3D
{
    using namespace detail::glow;
    using detail::mesh::kBandShift;
    using detail::mesh::kBehind;
    using detail::mesh::kBroken;

    namespace
    {
        constexpr int kCols = detail::kBloomCols;
        constexpr int kCellRows = detail::kBloomBandCells;
        constexpr int kPlane = kCols * kCellRows;
        constexpr float kTinyArea = 24.0f;
        constexpr int kFaceStep = 4;
        constexpr int kRectStep = 2;
        constexpr float kSmallRect = 32.0f * 32.0f;
        constexpr float kDualPixels = 16000.0f;

        struct Sums
        {
            uint16_t *p;
            int part;

            PIP3D_FORCE_INLINE void add(int cell, uint32_t r, uint32_t g, uint32_t b, uint32_t k) const noexcept
            {
                const int row = cell / kCols, col = cell - row * kCols;
                uint16_t *range = p + 3 * kPlane + ((part & 1) * kCellRows + row) * 2;
                range[0] = static_cast<uint16_t>(col < range[0] ? col : range[0]);
                range[1] = static_cast<uint16_t>(col + 1 > range[1] ? col + 1 : range[1]);
                uint16_t *c = p + cell;
                const uint32_t vr = c[0] + ((r * k) >> 8), vg = c[kPlane] + ((g * k) >> 8), vb = c[2 * kPlane] + ((b * k) >> 8);
                c[0] = static_cast<uint16_t>(vr > 0xFFFFu ? 0xFFFFu : vr);
                c[kPlane] = static_cast<uint16_t>(vg > 0xFFFFu ? 0xFFFFu : vg);
                c[2 * kPlane] = static_cast<uint16_t>(vb > 0xFFFFu ? 0xFFFFu : vb);
            }
        };

        struct Acc
        {
            uint32_t cell[kPlane];
            int lo, hi;

            PIP3D_FORCE_INLINE void clear(int r0 = 0, int r1 = kCellRows - 1) noexcept
            {
                std::memset(cell + r0 * kCols, 0, sizeof(uint32_t) * kCols * static_cast<size_t>(r1 - r0 + 1));
                lo = kPlane;
                hi = -1;
            }

            PIP3D_FORCE_INLINE void flush(Sums sums, uint32_t k, int step) noexcept
            {
                for (int i = lo; i <= hi; ++i)
                    if (const uint32_t v = cell[i])
                    {
                        sums.add(i, v & 1023u, (v >> 10) & 1023u, v >> 20, k * static_cast<uint32_t>(step * step));
                        cell[i] = 0;
                    }
                lo = kPlane;
                hi = -1;
            }
        };

        PIP3D_FORCE_INLINE uint32_t packPixel(uint32_t p) noexcept { return (p >> 11) | ((p & 0x07E0u) << 5) | ((p & 0x1Fu) << 20); }
        PIP3D_FORCE_INLINE float codeOf(float z) noexcept
        {
            const ZCurve &c = g_zCurve;
            return (z <= c.knee ? c.farK * z : c.nearK * z + c.nearBias) * 256.0f;
        }

        constexpr int kAllCells = 2;
        struct Row
        {
            const uint16_t *px;
            const uint16_t *z;
            uint32_t *acc;
            int part;
            int step;
            int32_t tol;
        };

        __attribute__((optimize("O2", "no-unroll-loops"))) IRAM_ATTR PIP3D_NOINLINE void span(const Row &s, int x0, int x1, int32_t code, int32_t step) noexcept
        {
            const int n = s.step;
            int x = (x0 + n - 1) & ~(n - 1);
            if (s.part != kAllCells && ((x >> 3) & 1) != s.part)
                x = (x | 7) + 1;
            const int cellStep = s.part == kAllCells ? 1 : 2;
            int32_t c = code + step * (x - x0);
            const int32_t stepN = step * n;
            const uint32_t tol = static_cast<uint32_t>(s.tol), span2 = 2u * tol;
            while (x <= x1)
            {
                const int end = (x | 7) < x1 ? (x | 7) : x1;
                uint32_t sum = 0;
                for (; x <= end; x += n, c += stepN)
                {
                    const uint32_t d = static_cast<uint32_t>(static_cast<int32_t>(s.z[x] & kZDepthMask) - (c >> 8)) + tol;
                    if (d <= span2)
                        sum += packPixel(s.px[x]);
                }
                if (sum)
                    s.acc[end >> 3] += sum;
                const int next = ((end >> 3) + cellStep) << 3;
                c += step * (next - x);
                x = next;
            }
        }

        struct Face
        {
            float x[3], y[3], z[3];
        };

        struct BandView
        {
            const uint16_t *band;
            const uint16_t *z;
            int top;
        };

        PIP3D_FORCE_INLINE void centre(const Face &f, float area2, const BandView &v, Sums sums, uint32_t k, int part) noexcept
        {
            const int bandBottom = v.top + SCREEN_BAND_HEIGHT;
            const float fx = (f.x[0] + f.x[1] + f.x[2]) * (1.0f / 3.0f), fy = (f.y[0] + f.y[1] + f.y[2]) * (1.0f / 3.0f);
            if (!(fx >= 0.0f && fx < static_cast<float>(SCREEN_WIDTH) && fy >= static_cast<float>(v.top) && fy < static_cast<float>(bandBottom)))
                return;
            const int x = static_cast<int>(fx), y = static_cast<int>(fy) - v.top;
            if (part != kAllCells && ((x >> 3) & 1) != part)
                return;
            const float zLo = minf(f.z[0], minf(f.z[1], f.z[2])), zHi = maxf(f.z[0], maxf(f.z[1], f.z[2]));
            const ZCurve &cv = g_zCurve;
            const int32_t d = static_cast<int32_t>(v.z[y * ZBuffer::kStride + x] & kZDepthMask) -
                              static_cast<int32_t>(codeOf((zLo + zHi) * 0.5f) * (1.0f / 256.0f));
            const int32_t tol = 4 + static_cast<int32_t>((zHi - zLo) * (zLo <= cv.knee ? cv.farK : cv.nearK));
            if (d > tol || d < -tol)
                return;
            const uint32_t p = v.band[y * SURFACE_WIDTH + x];
            const uint32_t kk = static_cast<uint32_t>(static_cast<float>(k) * maxf(absf(area2) * 0.5f, 0.25f));
            sums.add((y >> 3) * kCols + (x >> 3), p >> 11, (p >> 5) & 0x3Fu, p & 0x1Fu, kk);
        }

        PIP3D_FORCE_INLINE void face(const Face &f, const BandView &v, Acc &acc, Sums sums, uint32_t k, int part) noexcept
        {
            const float area2 = (f.x[1] - f.x[0]) * (f.y[2] - f.y[0]) - (f.x[2] - f.x[0]) * (f.y[1] - f.y[0]);
            const float yMin = minf(f.y[0], minf(f.y[1], f.y[2])), yMax = maxf(f.y[0], maxf(f.y[1], f.y[2]));
            const int bandBottom = v.top + SCREEN_BAND_HEIGHT;
            if (yMax < static_cast<float>(v.top) - 0.5f || yMin > static_cast<float>(bandBottom) + 0.5f)
                return;

            if (absf(area2) < 2.0f * kTinyArea)
            {
                centre(f, area2, v, sums, k, part);
                return;
            }

            const float inv = fastReciprocal(area2);
            const float dz1 = f.z[1] - f.z[0], dz2 = f.z[2] - f.z[0];
            const float a = (dz1 * (f.y[2] - f.y[0]) - dz2 * (f.y[1] - f.y[0])) * inv;
            const float b = (dz2 * (f.x[1] - f.x[0]) - dz1 * (f.x[2] - f.x[0])) * inv;
            const float zc = f.z[0] - a * f.x[0] - b * f.y[0];
            const ZCurve &cv = g_zCurve;
            const float zLo = minf(f.z[0], minf(f.z[1], f.z[2])), zHi = maxf(f.z[0], maxf(f.z[1], f.z[2]));
            const bool straight = (zLo <= cv.knee) == (zHi <= cv.knee);
            const float gain = (zLo <= cv.knee ? cv.farK : cv.nearK) * 256.0f;
            const float bias = zLo <= cv.knee ? 0.0f : cv.nearBias * 256.0f;
            const int32_t step = static_cast<int32_t>(a * gain);
            Row s{nullptr, nullptr, acc.cell, part, kFaceStep, 3 + static_cast<int32_t>((absf(a) + absf(b)) * gain * (1.0f / 256.0f))};

            int i0 = 0, i1 = 1, i2 = 2;
            if (f.y[i1] < f.y[i0])
                std::swap(i0, i1);
            if (f.y[i2] < f.y[i0])
                std::swap(i0, i2);
            if (f.y[i2] < f.y[i1])
                std::swap(i1, i2);
            const float ty = f.y[i2] - f.y[i0];
            if (ty < 1e-4f)
                return;
            const float sLong = (f.x[i2] - f.x[i0]) * fastReciprocal(ty);
            const bool longLeft = f.x[i0] + sLong * (f.y[i1] - f.y[i0]) < f.x[i1];
            const float h01 = f.y[i1] - f.y[i0], h12 = f.y[i2] - f.y[i1];
            const float s01 = h01 > 1e-4f ? (f.x[i1] - f.x[i0]) * fastReciprocal(h01) : 0.0f;
            const float s12 = h12 > 1e-4f ? (f.x[i2] - f.x[i1]) * fastReciprocal(h12) : 0.0f;
            int y0 = static_cast<int>(yMin + 0.5f), y1 = static_cast<int>(yMax + 0.5f) - 1;
            y0 = y0 < v.top ? v.top : (y0 + kFaceStep - 1) & ~(kFaceStep - 1);
            y1 = y1 > bandBottom - 1 ? bandBottom - 1 : y1;
            for (int y = y0; y <= y1; y += kFaceStep)
            {
                const float yc = static_cast<float>(y) + 0.5f;
                const float xLong = f.x[i0] + sLong * (yc - f.y[i0]);
                const float xShort = yc < f.y[i1] ? f.x[i0] + s01 * (yc - f.y[i0]) : f.x[i1] + s12 * (yc - f.y[i1]);
                const float xl = longLeft ? xLong : xShort, xr = longLeft ? xShort : xLong;
                const int xa = xl < 0.0f ? 0 : static_cast<int>(xl + 0.5f);
                int xb = static_cast<int>(xr + 0.5f) - 1;
                xb = xb > SCREEN_WIDTH - 1 ? SCREEN_WIDTH - 1 : xb;
                if (xa > xb)
                    continue;
                const int row = y - v.top;
                s.px = v.band + row * SURFACE_WIDTH;
                s.z = v.z + row * ZBuffer::kStride;
                s.acc = acc.cell + (row >> 3) * kCols;
                const int c0 = (row >> 3) * kCols + (xa >> 3), c1 = (row >> 3) * kCols + (xb >> 3);
                acc.lo = c0 < acc.lo ? c0 : acc.lo;
                acc.hi = c1 > acc.hi ? c1 : acc.hi;
                const float za = zc + a * (static_cast<float>(xa) + 0.5f) + b * yc;
                if (straight)
                {
                    span(s, xa, xb, static_cast<int32_t>(za * gain + bias), step);
                    continue;
                }
                const float zb = za + a * static_cast<float>(xb - xa);
                const float ca = codeOf(za), cb = codeOf(zb);
                if ((za <= cv.knee) == (zb <= cv.knee) || xa == xb)
                {
                    span(s, xa, xb, static_cast<int32_t>(ca), xb > xa ? static_cast<int32_t>((cb - ca) / static_cast<float>(xb - xa)) : 0);
                    continue;
                }
                int xk = xa + static_cast<int>((cv.knee - za) / a);
                xk = xk < xa ? xa : (xk > xb - 1 ? xb - 1 : xk);
                const float zk = za + a * static_cast<float>(xk - xa);
                const float c1k = codeOf(zk), c2k = codeOf(zk + a);
                span(s, xa, xk, static_cast<int32_t>(ca), xk > xa ? static_cast<int32_t>((c1k - ca) / static_cast<float>(xk - xa)) : 0);
                span(s, xk + 1, xb, static_cast<int32_t>(c2k), xb > xk + 1 ? static_cast<int32_t>((cb - c2k) / static_cast<float>(xb - xk - 1)) : 0);
            }
        }
    }

    namespace detail
    {
        GlowCollect g_glowCollect = nullptr;
    }

    void Glow::setEnabled(bool on) noexcept
    {
        enabled_ = on;
        if (on)
            detail::g_glowCollect = [](Glow &g, Renderer &r, const uint16_t *band, int bandTop, uint16_t *sums) { return g.collect(r, band, bandTop, sums); };
    }

    int Glow::add(const Vector3 &position, float radius, Color color, float intensity)
    {
        if (radius <= 0.0f || points_.size() >= kMaxPoints)
            return -1;
        GlowPoint p;
        p.position = position;
        p.color = color;
        p.radius = radius;
        p.intensity = intensity;
        if (!points_.push_back(p))
            return -1;
        return static_cast<int>(points_.size() - 1);
    }

    GlowPoint *Glow::get(int id) noexcept
    {
        return id >= 0 && static_cast<size_t>(id) < points_.size() ? &points_[static_cast<size_t>(id)] : nullptr;
    }

    void Glow::remove(int id) noexcept
    {
        if (id >= 0)
            points_.erase(static_cast<size_t>(id));
    }

    void Glow::plan(Renderer &r)
    {
        frame_ = g_frameStamp;
        items_.clear();
        const Culling::CullView &cv = r.cullView_;
        for (MeshInstance *inst : r.opaqueQueue_)
        {
            if (!inst->isEmissive() || inst->emissiveIntensity() <= 0.02f)
                continue;
            const Mesh *mesh = inst->mesh();
            if (!mesh || detail::MeshAccess::numChunks(*mesh) == 0)
                continue;
            const Vector3 centre = inst->center();
            const float radius = inst->radius();
            const float eyeZ = cv.eyeZ(centre);
            if (eyeZ + radius <= cv.zMin)
                continue;
            float x0 = 0.0f, y0 = 0.0f, x1 = static_cast<float>(SCREEN_WIDTH), y1 = static_cast<float>(SCREEN_HEIGHT), z0 = 0.0f, z1 = kZUnits;
            const bool behind = eyeZ - radius <= cv.zMin + 0.01f;
            if (!behind)
            {
                const Vector3 q = r.projector_.project(centre);
                const float rad = cv.screenRadius(radius, eyeZ - radius);
                x0 = q.x - rad;
                x1 = q.x + rad;
                y0 = q.y - rad;
                y1 = q.y + rad;
                z0 = q.z * eyeZ * fastReciprocal(eyeZ + radius);
                z1 = q.z * eyeZ * fastReciprocal(eyeZ - radius);
            }
            if (x1 < 0.0f || y1 < 0.0f || x0 > static_cast<float>(SCREEN_WIDTH) || y0 > static_cast<float>(SCREEN_HEIGHT))
                continue;
            Item it;
            it.inst = inst;
            it.x0 = static_cast<int16_t>(maxf(x0, 0.0f));
            it.x1 = static_cast<int16_t>(minf(x1, static_cast<float>(SCREEN_WIDTH - 1)));
            it.y0 = static_cast<int16_t>(maxf(y0, -1.0f));
            it.y1 = static_cast<int16_t>(minf(y1, static_cast<float>(SCREEN_HEIGHT)));
            it.codeLo = static_cast<uint16_t>(zCode(clamp(z0, 0.0f, kZUnits)));
            it.codeHi = static_cast<uint16_t>(zCode(clamp(z1, 0.0f, kZUnits)));
            it.small = !behind && (x1 - x0) * (y1 - y0) <= kSmallRect;
            it.seen = false;
            items_.push_back(it);
        }
        const float ease = clamp(r.frameStep_ * 12.0f, 0.0f, 1.0f);
        for (GlowPoint &p : points_)
        {
            const float want = p.seen_ ? 255.0f : 0.0f;
            p.shown_ = static_cast<uint8_t>(static_cast<float>(p.shown_) + (want - static_cast<float>(p.shown_)) * ease + (want > p.shown_ ? 0.5f : 0.0f));
            const float eyeZ = cv.eyeZ(p.position);
            p.on_ = p.radius > 0.0f && eyeZ > cv.zMin + 0.01f;
            if (!p.on_)
            {
                p.seen_ = false;
                continue;
            }
            const Vector3 sc = r.projector_.project(p.position);
            const float rad = maxf(cv.screenRadius(p.radius, eyeZ), 1.0f);
            p.sx_ = sc.x;
            p.sy_ = sc.y;
            p.code_ = static_cast<uint16_t>(zCode(clamp(sc.z, 0.0f, kZUnits)));
            p.reach_ = maxf(rad, 6.0f) * (1.0f / 8.0f);
            const float cx = sc.x * (1.0f / 8.0f) - 0.5f, cy = sc.y * (1.0f / 8.0f) - 0.5f, reach = p.reach_;
            float total = 0.0f;
            for (int j = static_cast<int>(cy - reach) - 1; j <= static_cast<int>(cy + reach) + 1; ++j)
                for (int i = static_cast<int>(cx - reach) - 1; i <= static_cast<int>(cx + reach) + 1; ++i)
                {
                    const float dx = static_cast<float>(i) - cx, dy = static_cast<float>(j) - cy;
                    total += maxf(0.0f, 1.0f - (dx * dx + dy * dy) / (reach * reach));
                }
            p.light_ = total > 0.0f ? p.intensity * intensity_ * kPi * rad * rad / total : 0.0f;
            if (sc.x < -rad || sc.x > SCREEN_WIDTH + rad || sc.y < -rad || sc.y > SCREEN_HEIGHT + rad)
                p.seen_ = false;
        }
    }

    struct Glow::Pass
    {
        Glow *glow;
        BandView view;
        uint16_t *sums;
        const uint8_t *faces;
        uint32_t faceCount, stride, k;
        int row0, row1;
        float nearZ;
        bool cull;
        bool hit[2];
    };

    IRAM_ATTR void Glow::facePart(void *user, int part)
    {
        Pass &ps = *static_cast<Pass *>(user);
        const Vector3 *scr = ps.glow->verts_;
        const uint16_t *code = ps.glow->codes_;
        Acc acc;
        acc.clear(ps.row0, ps.row1);
        const uint8_t *f = ps.faces;
        const uint32_t band = static_cast<uint32_t>(ps.view.top / SCREEN_BAND_HEIGHT);
        for (uint32_t i = 0; i < ps.faceCount; ++i, f += ps.stride)
        {
            const uint32_t c0 = code[f[0]], c1 = code[f[1]], c2 = code[f[2]];
            if ((c0 | c1 | c2) & (kBehind | kBroken))
                continue;
            const uint32_t b0 = c0 >> kBandShift, b1 = c1 >> kBandShift, b2 = c2 >> kBandShift;
            if ((b0 < band && b1 < band && b2 < band) || (b0 > band && b1 > band && b2 > band))
                continue;
            const Vector3 &q0 = scr[f[0]], &q1 = scr[f[1]], &q2 = scr[f[2]];
            if (ps.cull && (q1.x - q0.x) * (q2.y - q0.y) - (q2.x - q0.x) * (q1.y - q0.y) >= 0.0f)
                continue;
            const Face fc = {{q0.x, q1.x, q2.x}, {q0.y, q1.y, q2.y}, {q0.z, q1.z, q2.z}};
            face(fc, ps.view, acc, Sums{ps.sums, part}, ps.k, part);
        }
        if (acc.hi >= acc.lo)
            ps.hit[part & 1] = true;
        acc.flush(Sums{ps.sums, part}, ps.k, kFaceStep);
    }

    IRAM_ATTR void Glow::rectPart(void *user, int part)
    {
        Pass &ps = *static_cast<Pass *>(user);
        const int top = ps.view.top, bottom = top + SCREEN_BAND_HEIGHT;
        Acc acc;
        acc.clear();
        for (Item &it : ps.glow->items_)
        {
            if (!it.small || it.y1 < top || it.y0 >= bottom)
                continue;
            const int ya = it.y0 > top ? it.y0 : top, yb = it.y1 < bottom - 1 ? it.y1 : bottom - 1;
            const int32_t lo = it.codeLo, hi = it.codeHi;
            Row s{nullptr, nullptr, acc.cell, part, kRectStep, ((hi - lo) >> 1) + 2 + (hi >> 6)};
            for (int y = (ya + kRectStep - 1) & ~(kRectStep - 1); y <= yb; y += kRectStep)
            {
                const int row = y - top;
                s.px = ps.view.band + row * SURFACE_WIDTH;
                s.z = ps.view.z + row * ZBuffer::kStride;
                s.acc = acc.cell + (row >> 3) * kCols;
                span(s, it.x0, it.x1, ((lo + hi) >> 1) << 8, 0);
            }
            acc.lo = ((ya - top) >> 3) * kCols + (it.x0 >> 3);
            acc.hi = ((yb - top) >> 3) * kCols + (it.x1 >> 3);
            if (acc.lo <= acc.hi)
            {
                bool any = false;
                for (int i = acc.lo; i <= acc.hi && !any; ++i)
                    any = acc.cell[i] != 0;
                if (any)
                    it.seen = true;
            }
            acc.flush(Sums{ps.sums, part}, static_cast<uint32_t>(minf(it.inst->emissiveIntensity(), 4.0f) * 256.0f), kRectStep);
        }
    }

    void Glow::collectMesh(Renderer &r, Item &it, Pass &ps)
    {
        MeshInstance &inst = *it.inst;
        const Mesh &mesh = *inst.mesh();
        ScreenProjector pw;
        ScreenProjector::compose(r.projector_, inst.transform(), pw);
        ps.stride = detail::MeshAccess::faceStride(mesh);
        const uint8_t *faceBase = reinterpret_cast<const uint8_t *>(detail::MeshAccess::faceData(mesh));
        const float qScale = detail::MeshAccess::getQScale(mesh);
        ps.k = static_cast<uint32_t>(minf(inst.emissiveIntensity(), 4.0f) * 256.0f);
        ps.hit[0] = ps.hit[1] = false;
        const float top = static_cast<float>(ps.view.top);
        const detail::mesh::ChunkList &list = detail::InstanceAccess::chunks(inst);
        const detail::MeshChunk *chunks = detail::MeshAccess::chunkData(mesh);
        const int bandTop = ps.view.top, bandBottom = bandTop + SCREEN_BAND_HEIGHT;
        for (uint16_t ri = 0; ri < list.count; ++ri)
        {
            const detail::mesh::ChunkRef &ref = list.refs[ri];
            if (ref.yMax() < bandTop || ref.yMin() >= bandBottom)
                continue;
            const detail::MeshChunk &c = chunks[ref.chunk];
            const uint32_t recSize = detail::posRecordSize(c);
            const uint8_t *recBase = detail::MeshAccess::chunkPositions(mesh, c);
            const detail::ChunkPosDecode d = detail::chunkPosDecode(c, qScale);
            ChunkProjector cp;
            ChunkProjector::composeChunk(pw, d.baseX, d.baseY, d.baseZ, d.k, cp);
            detail::mesh::projectRecords(detail::mesh::projectK(cp, 0.0f, static_cast<float>(SCREEN_WIDTH), ps.nearZ), recBase, recSize, c.posCount, verts_, codes_);
            const float xLo = maxf(static_cast<float>(ref.xMin()), 0.0f), xHi = minf(static_cast<float>(ref.xMax() + 1), static_cast<float>(SCREEN_WIDTH));
            const float yLo = maxf(static_cast<float>(ref.yMin()), top), yHi = minf(static_cast<float>(ref.yMax() + 1), top + SCREEN_BAND_HEIGHT);
            const float w = xHi - xLo, h = yHi - yLo;
            ps.faces = faceBase + static_cast<size_t>(c.faceOffset) * ps.stride;
            ps.faceCount = c.faceCount;
            ps.row0 = clamp(static_cast<int>(yLo - top) >> 3, 0, kCellRows - 1);
            ps.row1 = clamp(static_cast<int>(yHi - top - 1.0f) >> 3, 0, kCellRows - 1);
            if (w * h > kDualPixels)
                detail::JobSystem::runTwo(&Glow::facePart, &ps);
            else
            {
                facePart(&ps, kAllCells);
            }
        }
        if (ps.hit[0] || ps.hit[1])
            it.seen = true;
    }

    void Glow::collectPoint(Renderer &r, GlowPoint &p, int bandTop, uint16_t *sums)
    {
        if (!p.on_)
            return;
        const int bandBottom = bandTop + SCREEN_BAND_HEIGHT;
        const int sx = static_cast<int>(p.sx_), sy = static_cast<int>(p.sy_);
        if (p.sy_ >= 0.0f && sy >= bandTop && sy < bandBottom && p.sx_ >= 0.0f && sx < SCREEN_WIDTH)
            p.seen_ = (r.zBuffer_.data()[(sy - bandTop) * ZBuffer::kStride + sx] & kZDepthMask) <= p.code_ + 2u + p.code_ / 32u;
        const float cx = p.sx_ * (1.0f / 8.0f) - 0.5f, cy = p.sy_ * (1.0f / 8.0f) - 0.5f, reach = p.reach_;
        const int row0 = bandTop / 8;
        const int j0 = static_cast<int>(cy - reach) - 1, j1 = static_cast<int>(cy + reach) + 1;
        if (!p.shown_ || j1 < row0 || j0 >= row0 + kCellRows)
            return;
        const uint32_t c = p.color.rgb565;
        const float scale = p.light_ * static_cast<float>(p.shown_) * (1.0f / 255.0f);
        const float cr = static_cast<float>(c >> 11) * scale, cg = static_cast<float>((c >> 5) & 0x3Fu) * scale,
                    cb = static_cast<float>(c & 0x1Fu) * scale;
        const int i0 = static_cast<int>(cx - reach) - 1, i1 = static_cast<int>(cx + reach) + 1;
        for (int j = j0 > row0 ? j0 : row0; j <= j1 && j < row0 + kCellRows; ++j)
            for (int i = i0 > 0 ? i0 : 0; i <= i1 && i < kCols; ++i)
            {
                const float dx = static_cast<float>(i) - cx, dy = static_cast<float>(j) - cy;
                const float w = 1.0f - (dx * dx + dy * dy) / (reach * reach);
                if (w > 0.0f)
                    Sums{sums, 0}.add((j - row0) * kCols + i, static_cast<uint32_t>(cr * w), static_cast<uint32_t>(cg * w), static_cast<uint32_t>(cb * w), 256u);
            }
    }

    bool Glow::collect(Renderer &r, const uint16_t *band, int bandTop, uint16_t *sums)
    {
        if (frame_ != g_frameStamp)
            plan(r);
        if (items_.empty() && points_.empty())
            return false;
        if (!items_.empty() && !reserve())
            return false;
        std::memset(sums, 0, sizeof(uint16_t) * 3 * kPlane);
        for (int i = 0; i < 2 * kCellRows; ++i)
        {
            sums[3 * kPlane + 2 * i] = kCols;
            sums[3 * kPlane + 2 * i + 1] = 0;
        }
        Pass ps = {};
        ps.glow = this;
        ps.view = {band, r.zBuffer_.data(), bandTop};
        ps.sums = sums;
        ps.nearZ = g_wBufferScale * fastReciprocal(r.cullView_.zMin + 1e-4f);
        ps.cull = r.cullBackfaces_;
        const int bandBottom = bandTop + SCREEN_BAND_HEIGHT;
        int smallPixels = 0;
        for (Item &it : items_)
        {
            if (it.y1 < bandTop || it.y0 >= bandBottom)
                continue;
            if (it.small)
                smallPixels += (it.x1 - it.x0 + 1) * (it.y1 - it.y0 + 1);
            else
                collectMesh(r, it, ps);
        }
        if (smallPixels > static_cast<int>(kDualPixels))
            detail::JobSystem::runTwo(&Glow::rectPart, &ps);
        else if (smallPixels)
        {
            rectPart(&ps, kAllCells);
        }
        for (GlowPoint &p : points_)
            collectPoint(r, p, bandTop, sums);
        int seen = 0;
        for (const Item &it : items_)
            seen += it.seen ? 1 : 0;
        for (const GlowPoint &p : points_)
            seen += p.shown_ ? 1 : 0;
        shown_ = seen;
        return true;
    }

    bool Glow::reserve() noexcept
    {
        if (!verts_)
        {
            verts_ = static_cast<Vector3 *>(memAllocHot((sizeof(Vector3) + sizeof(uint16_t)) * 256, 4));
            codes_ = reinterpret_cast<uint16_t *>(verts_ + 256);
        }
        return verts_ != nullptr;
    }

    void Glow::release() noexcept
    {
        memFree(verts_);
        verts_ = nullptr;
        codes_ = nullptr;
        items_.clear();
    }
}
