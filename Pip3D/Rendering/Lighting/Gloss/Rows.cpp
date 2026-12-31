#include <cstring>

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Buffers/ZCurve.hpp"
#include "Rendering/Lighting/Gloss/Matte.hpp"
#include "Rendering/Lighting/Gloss/Shared.hpp"
#include "Rendering/Simd/Lighting/Gloss.hpp"
#include "Resources/CubeMap.hpp"

namespace pip3D::detail::gloss
{
    namespace
    {
        constexpr int kBlock = 16, kCell = 32;
        constexpr unsigned kNearTol = 2;
        alignas(16) constexpr uint16_t kRound8[8] = {128, 128, 128, 128, 128, 128, 128, 128};

        struct Rect
        {
            float left, right, back, front;
        };

        struct Floor
        {
            const CubeMap &map;
            Rect box, probe, walls;
            Vector3 offset;
            float drop, y, ceiling, amount, edge;
            bool boxed, local;
        };

        struct Sample
        {
            float s, t, w;
            uint16_t weight;
            uint8_t face, wall;
        };

        struct Probes
        {
            float eyeX, eyeZ, scaleX, scaleZ;
            int cols, rows;
        };

        PIP3D_FORCE_INLINE bool insideBox(const GlossFloor &floor)
        {
            const CubeMap &map = *floor.map;
            const float *box = map.box;
            return map.hasBox() && floor.corner.y >= box[1] - box[4] && floor.corner.y < box[1] + box[4];
        }

        Rect bounds(const GlossFloor &floor, const Vector3 &eye, float invDrop)
        {
            const float x = floor.corner.x - eye.x, z = floor.corner.z - eye.z;
            return {x * invDrop, (x + floor.sizeX) * invDrop, z * invDrop, (z + floor.sizeZ) * invDrop};
        }

        PIP3D_FORCE_INLINE bool clip(float a, float b, float &lo, float &hi)
        {
            const float first = a + b * lo, last = a + b * hi;
            if (first >= 0 && last >= 0)
                return true;
            if (first < 0 && last < 0)
                return false;
            const float inv = fastReciprocal(b);
            float x = -a * inv;
            x -= (a + b * x) * inv;
            if (first < 0)
                lo = x;
            else
                hi = x;
            return lo <= hi;
        }

        PIP3D_FORCE_INLINE bool clipAxis(float from, float to, float origin, float inverse, float &lo, float &hi)
        {
            if (inverse == 0)
                return from <= origin && origin <= to;
            const float a = (from - origin) * inverse, b = (to - origin) * inverse;
            lo = maxf(lo, inverse > 0 ? a : b);
            hi = minf(hi, inverse > 0 ? b : a);
            return lo <= hi;
        }

        Span spanOf(const Rect &rect, const Vector3 &r, const View &view, Span limit)
        {
            float lo = static_cast<float>(limit.lo), hi = static_cast<float>(limit.hi - 1);
            const Vector3 &dx = view.across;
            if (dx.y == 0.0f)
            {
                const float down = -r.y;
                if (!clipAxis(rect.left * down, rect.right * down, r.x, view.invX, lo, hi) ||
                    !clipAxis(rect.back * down, rect.front * down, r.z, view.invZ, lo, hi))
                    return {0, 0};
            }
            else if (!clip(r.x + rect.left * r.y, dx.x + rect.left * dx.y, lo, hi) ||
                     !clip(-r.x - rect.right * r.y, -dx.x - rect.right * dx.y, lo, hi) ||
                     !clip(r.z + rect.back * r.y, dx.z + rect.back * dx.y, lo, hi) ||
                     !clip(-r.z - rect.front * r.y, -dx.z - rect.front * dx.y, lo, hi))
                return {0, 0};
            return {fastCeil(lo), static_cast<int>(hi) + 1};
        }

        PIP3D_NOINLINE Sample sample(const Floor &f, const View &view, Vector3 ray)
        {
            ray.y = -ray.y;
            const float m = 1.0f - clamp(ray.y * fastInvSqrt(ray.lengthSquared()), 0.0f, 1.0f);
            const float m2 = m * m;
            const int weight = static_cast<int>(f.amount + f.edge * m2 * m2);
            const float *box = f.map.box;
            const Rect &p = f.probe;
            const bool inside = f.local || (f.boxed && ray.x >= p.left * ray.y && ray.x <= p.right * ray.y &&
                                            ray.z >= p.back * ray.y && ray.z <= p.front * ray.y);
            uint8_t wall = 0;
            if (inside && ray.y > 0.0f)
            {
                float distance = f.ceiling;
                float major = ray.y;
                wall = 3;
                const float x = absf(ray.x), z = absf(ray.z);
                const float farX = ray.x >= 0 ? f.walls.right : f.walls.left;
                const float farZ = ray.z >= 0 ? f.walls.front : f.walls.back;
                if (farX * major < distance * x)
                {
                    distance = farX;
                    major = x;
                    wall = ray.x >= 0 ? 1 : 2;
                }
                if (farZ * major < distance * z)
                {
                    distance = farZ;
                    major = z;
                    wall = ray.z >= 0 ? 4 : 5;
                }
                ray = f.offset * major + ray * distance;
            }
            else if (f.map.hasBox() && ray.y > 0.0f)
            {
                const float w = f.drop * fastReciprocal(ray.y);
                cubeProject(box, view.eye.x + ray.x * w, f.y, view.eye.z + ray.z * w, ray.x, ray.y, ray.z);
                wall = 255;
            }
            const CubeHit hit = cubeLookup(ray.x, ray.y, ray.z);
            const float major = maxf(absf(ray.x), maxf(absf(ray.y), absf(ray.z)));
            return {hit.s, hit.t, major, static_cast<uint16_t>(weight), static_cast<uint8_t>(hit.face), wall};
        }

        PIP3D_FORCE_INLINE bool sameFace(const Sample &a, const Sample &b)
        {
            return a.face == b.face && a.wall == b.wall && a.wall != 255;
        }

        PIP3D_FORCE_INLINE Sample midpoint(const Floor &floor, const View &view, const Vector3 &ray,
                                           int x, const Sample &a, const Sample &b)
        {
            if (a.wall == b.wall && a.face == b.face && a.w + b.w > 1e-6f)
            {
                const float t = b.w * fastReciprocal(a.w + b.w);
                return {a.s + (b.s - a.s) * t, a.t + (b.t - a.t) * t, (a.w + b.w) * 0.5f,
                        static_cast<uint16_t>((a.weight + b.weight + 1) >> 1), a.face, a.wall};
            }
            return sample(floor, view, ray + view.across * static_cast<float>(x));
        }

        PIP3D_FORCE_INLINE uint16_t mix(int dst, int src, int weight, int dither)
        {
            const auto rb = [](unsigned c) { return ((c & 0xf800u) << 5) | (c & 31u); };
            const unsigned keep = 256 - weight;
            const unsigned pair = (rb(dst) * keep + rb(src) * weight + dither * 0x10001u) >> 8;
            const unsigned green = (((dst & 0x07e0u) * keep + (src & 0x07e0u) * weight + (dither << 5)) >> 8) & 0x07e0u;
            return static_cast<uint16_t>(((pair >> 5) & 0xf800u) | green | (pair & 31u));
        }

        struct Row
        {
            Vector3 ray;
            uint16_t *frame;
            const uint16_t *depth;
            const uint16_t *dither;
            float z, dz;
            unsigned low, range;
        };

        PIP3D_FORCE_INLINE bool matches(const Row &row, int x)
        {
            const unsigned cell = row.depth[x] & kZDepthMask;
            if (row.dz == 0.0f)
                return cell - row.low <= row.range;
            const float z = row.z + row.dz * static_cast<float>(x);
            const unsigned code = zCode(z);
            const unsigned tol = z > g_zCurve.knee ? kNearTol : 3u + (code >> 10);
            return cell && cell + tol - code <= 2u * tol;
        }

        PIP3D_FORCE_INLINE unsigned texel(const CubeMap &map, const uint16_t *face, int u, int v)
        {
            const int last = (1 << map.shift) - 1;
            const int s = clamp(u >> 6, 0, last);
            const int t = clamp(v >> 6, 0, last);
            return face[(t << map.shift) + s];
        }

        void matteScalar(const Row &row, Span span, const MatteRamp &ramp, int origin)
        {
            for (int x = span.lo; x < span.hi; ++x)
            {
                if (!matches(row, x))
                    continue;
                const int i = x - origin;
                const auto level = [&](int channel) {
                    return ramp.channel[channel][0] + ((ramp.channel[channel][1] * i) >> 2);
                };
                row.frame[x] = mattePixel(row.frame[x], level(0), level(1), level(2), level(3) >> 6, row.dither[x & 3]);
            }
        }

        PIP3D_NOINLINE void exact(const Floor &f, const View &view, const Row &row, Span span)
        {
            const float scale = static_cast<float>(64 << f.map.shift);
            for (int x = span.lo; x < span.hi; ++x)
            {
                if (!matches(row, x))
                    continue;
                const Sample s = sample(f, view, row.ray + view.across * static_cast<float>(x));
                const int d = row.dither[x & 3];
                const int c = texel(f.map, f.map.face(s.face), static_cast<int>(s.s * scale), static_cast<int>(s.t * scale));
                row.frame[x] = mix(row.frame[x], c, (s.weight + 32) >> 6, d);
            }
        }

        PIP3D_NOINLINE MatteColor probeColor(const CubeMap &map, const Probes &probes, Vector3 ray, const Sample &sample)
        {
            const float dist = fastReciprocal(-ray.y);
            const float px = clamp(probes.eyeX + ray.x * dist * probes.scaleX, 0.0f, static_cast<float>(probes.cols - 1));
            const float pz = clamp(probes.eyeZ + ray.z * dist * probes.scaleZ, 0.0f, static_cast<float>(probes.rows - 1));
            const int x = static_cast<int>(px), z = static_cast<int>(pz);
            const int dx = static_cast<int>((px - x) * 256.0f), dz = static_cast<int>((pz - z) * 256.0f);
            const int stride = probes.cols * probes.rows;
            const uint16_t *const origin = map.data + z * probes.cols + x;
            const uint16_t *face = origin + (static_cast<unsigned>(sample.face * stride) << (2 * map.shift));
            const MatteQuad q = [&] {
                if (map.hasBox())
                {
                    const int scale = 16 << map.shift;
                    const int u = static_cast<int>(sample.s * scale) - 8, v = static_cast<int>(sample.t * scale) - 8;
                    const unsigned end = static_cast<unsigned>(scale - 16);
                    if (static_cast<unsigned>(u) >= end || static_cast<unsigned>(v) >= end)
                    {
                        face = origin;
                        return acrossFaces(sample.face, map.shift, u, v);
                    }
                }
                return matteQuad(map.shift, sample.s, sample.t);
            }();
            const uint16_t *a = face + q.a * stride, *b = face + q.b * stride;
            const uint16_t *c = face + q.c * stride, *d = face + q.d * stride;
            struct Light
            {
                unsigned rb, green;
            };
            const auto unpack = [](unsigned c) -> Light {
                return {((c & 0xf800u) << 5) | (c & 31u), (c >> 5) & 63u};
            };
            const auto angular = [&](int offset) -> Light {
                const Light ul = unpack(a[offset]), ur = unpack(b[offset]);
                const Light ll = unpack(c[offset]), lr = unpack(d[offset]);
                return {ul.rb * q.wa + ur.rb * q.wb + ll.rb * q.wc + lr.rb * q.wd,
                        ul.green * q.wa + ur.green * q.wb + ll.green * q.wc + lr.green * q.wd};
            };
            const auto mixProbe = [](Light a, Light b, unsigned t) -> Light {
                const unsigned blue = ((a.rb & 65535u) * (256 - t) + (b.rb & 65535u) * t) >> 8;
                const unsigned red = ((a.rb >> 16) * (256 - t) + (b.rb >> 16) * t) >> 8;
                return {(red << 16) | blue, (a.green * (256 - t) + b.green * t) >> 8};
            };
            const auto row = [&](int offset) {
                const Light first = angular(offset);
                return dx ? mixProbe(first, angular(offset + 1), dx) : first;
            };
            const Light top = row(0);
            const Light light = dz ? mixProbe(top, row(probes.cols), dz) : top;
            const unsigned weight = sample.weight;
            return {static_cast<int16_t>(((light.rb & 65535u) * weight) >> 14),
                    static_cast<int16_t>((light.green * weight) >> 14),
                    static_cast<int16_t>(((light.rb >> 16) * weight) >> 14),
                    static_cast<int16_t>(16384 - weight)};
        }

        MatteColor softColor(const CubeMap &map, const Probes &probes, Vector3 ray, const Sample &s)
        {
            return probes.cols ? probeColor(map, probes, ray, s)
                               : matteColor(map.face(s.face), map.shift, s.s, s.t, s.weight);
        }

        void exactMatte(const Floor &floor, const View &view, const Probes &probes, const Row &row, Span span)
        {
            for (int x = span.lo; x < span.hi; ++x)
            {
                if (!matches(row, x))
                    continue;
                const Vector3 ray = row.ray + view.across * static_cast<float>(x);
                const Sample s = sample(floor, view, ray);
                const MatteColor c = softColor(floor.map, probes, ray, s);
                row.frame[x] = mattePixel(row.frame[x], c.b, c.g, c.r, (c.keep + 32) >> 6, row.dither[x & 3]);
            }
        }

        struct Block
        {
            int u, v, du, dv, weight, dw, ddu, ddv;
            const uint16_t *face;
        };

        PIP3D_FORCE_INLINE Block spanBlock(const CubeMap &map, const Sample &a, const Sample &b, int width, int offset, float bend = 0)
        {
            const float q = static_cast<float>(64 << map.shift);
            const int shift = __builtin_ctz(static_cast<unsigned>(width));
            const float step = static_cast<float>((256 << map.shift) >> shift);
            const float su = (b.s - a.s) * step, sv = (b.t - a.t) * step;
            const float group = static_cast<float>(32 >> shift) * 0.25f;
            const float chord = bend * (1.0f - group), curve = -2.0f * bend * group;
            const int du = static_cast<int>(su + su * chord), dv = static_cast<int>(sv + sv * chord);
            const int ddu = static_cast<int>(su * curve), ddv = static_cast<int>(sv * curve);
            const int n = offset >> 3, pairs = n * (n - 1);
            const int dw = (b.weight - a.weight) >> shift;
            return {static_cast<int>(a.s * q) + du * (offset >> 2) + ddu * pairs,
                    static_cast<int>(a.t * q) + dv * (offset >> 2) + ddv * pairs,
                    du + n * ddu, dv + n * ddv, a.weight + 32 + dw * offset, dw, ddu, ddv, map.face(a.face)};
        }

        PIP3D_FORCE_INLINE void scalarSpan(const CubeMap &map, const Row &row, const Block &p, Span span,
                                           int u, int v, int du, int dv, int weight)
        {
            for (int x = span.lo; x < span.hi; ++x, u += du, v += dv, weight += p.dw)
            {
                if (!matches(row, x))
                    continue;
                const int d = row.dither[x & 3];
                const int c = texel(map, p.face, u >> 2, v >> 2);
                row.frame[x] = mix(row.frame[x], c, weight >> 6, d);
            }
        }

        PIP3D_NOINLINE void scalar(const CubeMap &map, const Row &row, const Block &p, int start, Span span)
        {
            const int lane = span.lo - start;
            if (p.ddu == 0 && p.ddv == 0)
            {
                scalarSpan(map, row, p, span, 4 * p.u + p.du * lane, 4 * p.v + p.dv * lane,
                           p.du, p.dv, p.weight + p.dw * lane);
                return;
            }
            for (int x = span.lo; x < span.hi;)
            {
                const int i = x - start;
                const int n = i >> 3, phase = i & 7;
                const int curve = n * (4 * (n - 1) + phase);
                const int next = x + 8 - phase;
                const int end = next < span.hi ? next : span.hi;
                scalarSpan(map, row, p, {x, end}, 4 * p.u + p.du * i + p.ddu * curve,
                           4 * p.v + p.dv * i + p.ddv * curve, p.du + n * p.ddu, p.dv + n * p.ddv,
                           p.weight + p.dw * i);
                x = end;
            }
        }

#if PIP3D_SIMD
        PIP3D_FORCE_INLINE void fill(uint16_t *lanes, unsigned value)
        {
            const uint32_t pair = value * 0x10001u;
            std::memcpy(lanes, &pair, sizeof(pair));
            std::memcpy(lanes + 2, &pair, sizeof(pair));
            std::memcpy(lanes + 4, &pair, sizeof(pair));
            std::memcpy(lanes + 6, &pair, sizeof(pair));
        }

        template <bool Soft>
        void prepare(Simd::GlossJob &job, unsigned shift)
        {
            for (int i = 0; i < 8; ++i)
                job.ks[i] = static_cast<int16_t>(i * 4096);
            fill(job.depth, kZDepthMask);
            if constexpr (!Soft)
            {
                fill(job.limit, (64u << shift) - 1u);
                fill(job.index[0], 1u << 7);
                fill(job.index[1], 1u << (shift + 7));
                fill(job.index[2], ((1u << shift) - 1u) << (shift - 1));
                fill(job.index[3], 64u);
                fill(job.index[4], 0xFF00u);
            }
            fill(job.redBlue, 31);
            fill(job.green, 63);
            fill(job.ones, 1);
        }

        bool rollingBounds(Simd::GlossJob &job, const Row &row, int x)
        {
            const float first = row.z + row.dz * static_cast<float>(x);
            const float last = row.z + row.dz * static_cast<float>(x + 15);
            const auto &curve = g_zCurve;
            const bool far = first <= curve.knee && last <= curve.knee;
            const bool near = first > curve.knee && last > curve.knee;
            const float gain = far ? curve.farK : curve.nearK;
            const float bias = far ? 0.0f : curve.nearBias;
            const float low = minf(first, last) * gain + bias, high = maxf(first, last) * gain + bias;
            const float slope = row.dz * gain;
            unsigned seen = 0;
            if ((far || near) && low >= 2.0f && high < static_cast<float>(kZDepthMax - 1) && absf(slope) < 1023.0f)
            {
                const int code = static_cast<int>((first * gain + bias) * 32.0f);
                const int step = static_cast<int>(slope * 32.0f);
                const int mask = Simd::glossRoll(job, row.depth + x, code, step, near ? 15 : 10);
                if (mask != 2)
                    return mask != 0;
            }
            for (int i = 0; i < 16; ++i)
            {
                const bool keep = matches(row, x + i);
                job.bounds[i >> 3][0][i & 7] = keep ? 0 : kZDepthMask;
                seen |= keep;
            }
            return seen != 0;
        }

        PIP3D_FORCE_INLINE void drawBlock(Simd::GlossJob &job, const Row &row, const Block &p, Span span)
        {
            job.u = static_cast<int16_t>(p.u);
            job.v = static_cast<int16_t>(p.v);
            job.du = static_cast<int16_t>(p.du);
            job.dv = static_cast<int16_t>(p.dv);
            job.weight = static_cast<uint16_t>(p.weight);
            job.dw = static_cast<int16_t>(p.dw);
            job.ddu = static_cast<int16_t>(p.ddu);
            job.ddv = static_cast<int16_t>(p.ddv);
            job.fb = row.frame + span.lo;
            job.zb = row.depth + span.lo;
            job.tex = p.face;
            Simd::glossBlock(job, (span.hi - span.lo) >> 3);
        }
#endif

        void seam(const Floor &f, const View &view, const Row &row, const Vector3 &ray,
                  Span span, int x, int width, const Sample &a, const Sample &b, Simd::GlossJob *job)
        {
            if (span.lo >= span.hi)
                return;
            if (a.face == b.face && a.wall != 255 && b.wall != 255)
            {
                const Block p = spanBlock(f.map, a, b, width, 0);
#if PIP3D_SIMD
                if (job && width == 8 && span.lo == x && span.hi == x + 8)
                {
                    drawBlock(*job, row, p, span);
                    return;
                }
#endif
                scalar(f.map, row, p, x, span);
                return;
            }
            if (width == 4 || a.wall == 255 || b.wall == 255)
            {
                exact(f, view, row, span);
                return;
            }
            const int half = width >> 1, split = x + half;
            const Sample mid = midpoint(f, view, ray, split, a, b);
            seam(f, view, row, ray, {span.lo, span.hi < split ? span.hi : split}, x, half, a, mid, job);
            seam(f, view, row, ray, {span.lo > split ? span.lo : split, span.hi}, split, half, mid, b, job);
        }

        template <bool Soft, bool Fine = false>
        void rows(const Band &band, const GlossFloor &entry, Span window, int from, int to)
        {
            const View &view = band.view;
            const float drop = view.eye.y - entry.corner.y;
            const float invDrop = 1.0f / drop;
            const CubeMap &map = *entry.map;
            const float *box = map.box;
            const bool boxed = Fine || insideBox(entry);
            const bool local = boxed && entry.corner.x >= box[0] - box[3] &&
                               entry.corner.x + entry.sizeX <= box[0] + box[3] && entry.corner.z >= box[2] - box[5] &&
                               entry.corner.z + entry.sizeZ <= box[2] + box[5];
            const float amount = clamp(entry.amount, 0.0f, 1.0f);
            const float x = box[0] - view.eye.x, zOffset = box[2] - view.eye.z;
            const Floor floor{map, bounds(entry, view.eye, invDrop), {(x - box[3]) * invDrop, (x + box[3]) * invDrop, (zOffset - box[5]) * invDrop, (zOffset + box[5]) * invDrop}, {box[3] - x, box[3] + x, box[5] - zOffset, box[5] + zOffset}, view.eye - Vector3(box[6], 2.0f * drop + box[7], box[8]), drop, entry.corner.y, box[1] + box[4] - view.eye.y + 2.0f * drop, amount * 16384.0f + 0.5f, (clamp(entry.edge, 0.0f, 1.0f) - amount) * 16384.0f, boxed, local};
            Probes probes{};
            if constexpr (Soft)
            {
                if (entry.probesX)
                {
                    const float sx = entry.probesX / entry.sizeX, sz = entry.probesZ / entry.sizeZ;
                    probes = {(view.eye.x - entry.corner.x) * sx - 0.5f, (view.eye.z - entry.corner.z) * sz - 0.5f,
                              sx * drop, sz * drop, entry.probesX, entry.probesZ};
                }
            }
            Rect holes[Gloss::kMax - 1];
            int holeCount = 0;
            for (unsigned cuts = band.cuts; cuts; cuts &= cuts - 1)
            {
                const GlossFloor &hole = band.list[__builtin_ctz(cuts)];
                if (absf(hole.corner.y - entry.corner.y) < 1e-4f &&
                    hole.corner.x < entry.corner.x + entry.sizeX && hole.corner.x + hole.sizeX > entry.corner.x &&
                    hole.corner.z < entry.corner.z + entry.sizeZ && hole.corner.z + hole.sizeZ > entry.corner.z)
                    holes[holeCount++] = bounds(hole, view.eye, invDrop);
            }

            const float gain = -view.scale * invDrop, dz = view.across.y * gain;
#if PIP3D_SIMD
            Simd::GlossJob job;
            prepare<Soft>(job, map.shift);
            if (dz != 0.0f)
            {
                fill(job.bounds[0][1], kZDepthMask);
                fill(job.bounds[1][1], kZDepthMask);
            }
#endif
            constexpr int cellShift = Fine ? 4 : 5;
            constexpr int cellWidth = 1 << cellShift;
            constexpr int kKnots = (SURFACE_WIDTH + cellWidth - 1) / cellWidth + 1;
            int anchor = -1;
            Sample knots[Soft ? 1 : kKnots];
            MatteNode grid[2][Soft ? kKnots : 1];
            bool cached[kKnots]{};
            bool lower[Soft ? kKnots : 1]{};
            int upper = 0;
            for (int y = from; y < to; ++y)
            {
                const int sy = g_bandOffsetY + y;
                const Vector3 ray = view.ray + view.down * static_cast<float>(sy);
                const float z = ray.y * gain;
                Span limits = window;
                if (dz != 0.0f)
                {
                    float lo = static_cast<float>(window.lo), hi = static_cast<float>(window.hi - 1);
                    if (!clip(z - 0.001f, dz, lo, hi))
                        continue;
                    limits = {fastCeil(lo), static_cast<int>(hi) + 1};
                    if (limits.lo >= limits.hi)
                        continue;
                }
                else if (z <= 0.001f)
                    continue;
                Span spans[Gloss::kMax];
                spans[0] = spanOf(floor.box, ray, view, limits);
                if (spans[0].lo >= spans[0].hi)
                    continue;
                int count = 1;
                for (int h = 0; h < holeCount; ++h)
                {
                    const Span cut = spanOf(holes[h], ray, view, limits);
                    const int before = count;
                    for (int i = 0; i < before && cut.lo < cut.hi; ++i)
                    {
                        Span &s = spans[i];
                        if (cut.lo >= s.hi || cut.hi <= s.lo)
                            continue;
                        if (cut.lo <= s.lo)
                            s.lo = cut.hi;
                        else
                        {
                            if (cut.hi < s.hi)
                                spans[count++] = {cut.hi, s.hi};
                            s.hi = cut.lo;
                        }
                    }
                }

                const unsigned code = dz == 0.0f ? zCode(z) : 0;
                const unsigned tol = z > g_zCurve.knee ? kNearTol : 3u + (code >> 10);
                const unsigned low = code > tol ? code - tol : 1;
                const unsigned high = code + tol;
                const Row row{ray, band.frame + y * SURFACE_WIDTH, band.depth + y * SURFACE_WIDTH,
                              Fine ? kRound8 : ditherRow8(sy), z, dz, low, high - low};
#if PIP3D_SIMD
                if (dz == 0.0f)
                {
                    const unsigned upper = high < 32767u ? high + 1 : 32767u;
                    fill(job.bounds[0][0], low - 1);
                    fill(job.bounds[1][0], low - 1);
                    fill(job.bounds[0][1], upper);
                    fill(job.bounds[1][1], upper);
                }
                std::memcpy(job.dither, row.dither, sizeof(job.dither));
#endif
                const bool pairRows = !Soft && dz == 0.0f;
                const int p = Soft ? sy & ~7 : (pairRows ? sy & ~1 : sy);
                const Vector3 mid = pairRows ? view.ray + view.down * (static_cast<float>(p) + 0.5f) : ray;
                if (p != anchor)
                {
                    if constexpr (Soft)
                    {
                        upper ^= 1;
                        if (anchor >= 0 && p == anchor + 8)
                            std::memcpy(lower, cached, sizeof(lower));
                        else
                            std::memset(lower, 0, sizeof(lower));
                    }
                    anchor = p;
                    std::memset(cached, 0, sizeof(cached));
                }
                MatteColor next;
                int nextCell = -1;
                const auto draw = [&](int x, Span s, bool vector) __attribute__((noinline)) {
                    const int cell = x >> cellShift;
                    if constexpr (Soft)
                    {
                        const auto knot = [&](int c) {
                            if (!cached[c])
                            {
                                cached[c] = true;
                                const Vector3 root = view.ray + view.across * static_cast<float>(c << cellShift);
                                for (int i = lower[c] ? 1 : 0; i < 2; ++i)
                                {
                                    const Vector3 direction = root + view.down * static_cast<float>(anchor + i * 8);
                                    MatteNode &node = grid[upper ^ i][c];
                                    node.valid = direction.y < -1e-5f;
                                    if (node.valid)
                                    {
                                        const Sample a = sample(floor, view, direction);
                                        node.valid = a.wall != 255;
                                        node.color = softColor(map, probes, direction, a);
                                    }
                                }
                            }
                            return grid[0][c].valid && grid[1][c].valid;
                        };
                        if ((cell != nextCell && !knot(cell)) || !knot(cell + 1))
                        {
                            exactMatte(floor, view, probes, row, s);
                            return;
                        }
                        const int phase = sy - anchor;
                        const MatteColor a = cell == nextCell ? next : mixMatte(grid[upper][cell].color, grid[upper ^ 1][cell].color, phase);
                        const MatteColor b = mixMatte(grid[upper][cell + 1].color, grid[upper ^ 1][cell + 1].color, phase);
                        next = b;
                        nextCell = cell + 1;
                        const int origin = cell << cellShift;
                        const int offset = vector ? s.lo - origin : 0;
                        const MatteRamp levels = matteRamp(a, b, cellWidth, offset);
#if PIP3D_SIMD
                        if (vector)
                        {
                            Simd::GlossMatte soft{row.frame + s.lo, row.depth + s.lo, &job, {}};
                            std::memcpy(soft.ramp, levels.channel, sizeof(soft.ramp));
                            Simd::glossMatte(soft, (s.hi - s.lo) >> 3);
                            return;
                        }
#endif
                        matteScalar(row, s, levels, origin);
                        return;
                    }
                    const auto knot = [&](int c) -> const Sample & {
                        if (!cached[c])
                        {
                            cached[c] = true;
                            knots[c] = sample(floor, view, mid + view.across * static_cast<float>(c * kCell));
                        }
                        return knots[c];
                    };
                    const auto shade = [&](const Block &block, int x, Span part, bool vector) {
#if PIP3D_SIMD
                        if (vector)
                        {
                            drawBlock(job, row, block, part);
                            return;
                        }
#else
                        (void)vector;
#endif
                        scalar(map, row, block, x, part);
                    };
                    const Sample &a = knot(cell), &b = knot(cell + 1);
                    if (a.wall == 255 || b.wall == 255)
                    {
                        exact(floor, view, row, s);
                        return;
                    }
                    if (sameFace(a, b))
                    {
                        const float change = b.w - a.w, sum = a.w + b.w;
                        if (absf(change) <= sum * 0.18f && sum > 1e-6f)
                        {
                            const float bend = 2.0f * change * fastReciprocal(sum);
                            const int start = vector ? s.lo : x;
                            shade(spanBlock(map, a, b, kCell, start & (kCell - 1), bend), start, s, vector);
                            return;
                        }
                    }
                    const int split = cell * kCell + kBlock;
                    const Sample center = midpoint(floor, view, mid, split, a, b);
                    const auto half = [&](Span part, int start, const Sample &a, const Sample &b) {
                        if (a.face == b.face && a.wall != 255 && b.wall != 255)
                        {
                            const bool lanes = vector && (part.lo & 7) == 0 && (part.hi - part.lo) >= 8;
                            const int at = lanes ? part.lo : start;
                            shade(spanBlock(map, a, b, kBlock, at - start), at, part, lanes);
                        }
                        else
                        {
#if PIP3D_SIMD
                            seam(floor, view, row, mid, part, start, kBlock, a, b, dz == 0.0f ? &job : nullptr);
#else
                            seam(floor, view, row, mid, part, start, kBlock, a, b, nullptr);
#endif
                        }
                    };
                    if (s.lo < split)
                        half({s.lo, s.hi < split ? s.hi : split}, split - kBlock, a, center);
                    if (s.hi > split)
                        half({s.lo > split ? s.lo : split, s.hi}, split, center, b);
                };
#if PIP3D_SIMD
                const auto drawEdge = [&](int x, Span part) {
                    if (dz == 0.0f)
                    {
                        int at = part.lo;
                        while (at < part.hi && !matches(row, at))
                            ++at;
                        if (at == part.hi)
                            return;
                        if ((part.lo & 7) == 0 && part.hi - part.lo == 8)
                        {
                            draw(x, part, true);
                            return;
                        }
                    }
                    draw(x, part, false);
                };
#endif
                for (int i = 0; i < count; ++i)
                {
                    const Span s = spans[i];
                    if (s.lo >= s.hi)
                        continue;
                    int x = s.lo & ~(kBlock - 1);
#if PIP3D_SIMD
                    const int begin = (s.lo + kBlock - 1) & ~(kBlock - 1), end = s.hi & ~(kBlock - 1);
                    if (x < begin)
                        drawEdge(x, {s.lo, s.hi < begin ? s.hi : begin});
                    if (dz == 0.0f)
                    {
                        for (x = begin; x < end;)
                        {
                            const unsigned blocks = static_cast<unsigned>(end - x) / kBlock;
                            const unsigned scan = blocks < 32 ? blocks : 32;
                            unsigned hits = Simd::glossFind(job, row.depth + x, scan);
                            while (hits)
                            {
                                const int bit = __builtin_ctz(hits), at = x + bit * kBlock;
                                const bool pairHit = !Fine && (at & (kCell - 1)) == 0 && ((hits >> bit) & 3u) == 3u;
                                draw(at, {at, at + (pairHit ? kCell : kBlock)}, true);
                                hits &= ~((pairHit ? 3u : 1u) << bit);
                            }
                            x += static_cast<int>(scan) * kBlock;
                        }
                    }
                    else
                    {
                        for (x = begin; x < end; x += kBlock)
                            if (rollingBounds(job, row, x))
                                draw(x, {x, x + kBlock}, true);
                    }
                    if (x < s.hi)
                        drawEdge(x, {x, s.hi});
#else
                    for (; x < s.hi; x += kBlock)
                    {
                        const Span part{x < s.lo ? s.lo : x, x + kBlock < s.hi ? x + kBlock : s.hi};
                        for (int px = part.lo; px < part.hi; ++px)
                            if (matches(row, px))
                            {
                                draw(x, {px, part.hi}, false);
                                break;
                            }
                    }
#endif
                }
            }
        }
    }

    void paintFloor(const Band &band, const GlossFloor &floor, Span window, int from, int to)
    {
        if (!floor.soft)
            rows<false>(band, floor, window, from, to);
        else if (floor.probesX && insideBox(floor))
            rows<true, true>(band, floor, window, from, to);
        else
            rows<true>(band, floor, window, from, to);
    }
}
