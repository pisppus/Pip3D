#include <algorithm>

#include "Core/Display.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Mesh/Chunk/Project.hpp"

namespace pip3D::detail::mesh
{
    namespace
    {
        constexpr uint32_t kMaxLods = 1024;
        void pickLods(const Mesh &mesh, const AffineMatrix &world, const CameraView &view, uint32_t *draw) noexcept
        {
            const MeshLod *PIP3D_RESTRICT n = MeshAccess::lods(mesh);
            const uint32_t count = MeshAccess::numLods(mesh);
            const float qs = MeshAccess::getQScale(mesh);
            const float *m = world.m;
            const float sx = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
            const float sy = m[3] * m[3] + m[4] * m[4] + m[5] * m[5];
            const float sz = m[6] * m[6] + m[7] * m[7] + m[8] * m[8];
            const float s2 = maxf(sx, maxf(sy, sz));
            const Culling::CullView &cv = *view.cull;
            const float k = qs * s2 * fastInvSqrt(s2) * cv.projScale;
            const float nearZ = cv.zMin;
            const Vector3 fq(qs * (cv.fwd.x * m[0] + cv.fwd.y * m[1] + cv.fwd.z * m[2]),
                             qs * (cv.fwd.x * m[3] + cv.fwd.y * m[4] + cv.fwd.z * m[5]),
                             qs * (cv.fwd.x * m[6] + cv.fwd.y * m[7] + cv.fwd.z * m[8]));
            const float f0 = (world.pos.x - cv.pos.x) * cv.fwd.x + (world.pos.y - cv.pos.y) * cv.fwd.y +
                             (world.pos.z - cv.pos.z) * cv.fwd.z;

            uint32_t ok[kMaxLods / 32];
            const uint32_t words = (count + 31) / 32;
            for (uint32_t w = 0; w < words; ++w)
                ok[w] = 0;
            for (uint32_t i = 0; i < count; ++i)
            {
                const MeshLod &d = n[i];
                bool fine = d.error == 0;
                if (!fine)
                {
                    const float z = f0 + fq.x * static_cast<float>(fq.x > 0.0f ? d.minX : d.maxX) +
                                    fq.y * static_cast<float>(fq.y > 0.0f ? d.minY : d.maxY) +
                                    fq.z * static_cast<float>(fq.z > 0.0f ? d.minZ : d.maxZ);
                    fine = z > nearZ && static_cast<float>(d.error) * k <= view.lod * z;
                }
                ok[i >> 5] |= static_cast<uint32_t>(fine) << (i & 31);
            }
            for (uint32_t w = 0; w < words; ++w)
                draw[w] = 0;
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t p = n[i].parent;
                const bool on = ((ok[i >> 5] >> (i & 31)) & 1u) &&
                                (p >= count || !((ok[p >> 5] >> (p & 31)) & 1u));
                draw[i >> 5] |= static_cast<uint32_t>(on) << (i & 31);
            }
        }
    }

    bool buildChunkList(const MeshInstance &inst, ChunkList &list, ChunkPool *const *pools,
                        const CameraView &view, uint32_t viewVersion)
    {
        const Mesh *mesh = inst.mesh();
        const uint32_t lodCount = MeshAccess::numLods(*mesh);
        const bool lod = lodCount && lodCount <= kMaxLods && view.lod > 0.0f && !inst.hasLightmap() && !inst.bakedTexture();
        const uint32_t chunkCount = lod ? MeshAccess::drawChunks(*mesh) : MeshAccess::numChunks(*mesh);
        const MeshChunk *PIP3D_RESTRICT chunks = detail::MeshAccess::chunkData(*mesh);
        const float qs = detail::MeshAccess::getQScale(*mesh);
        const ScreenRect portal = inst.portal();

        for (int s = 0; s < kRenderSides; ++s)
        {
            ChunkPool &pool = *pools[s];
            if (list.poolStamp[s] == pool.stamp())
            {
                for (uint16_t i = 0; i < list.count; ++i)
                {
                    const ChunkRef &ref = list.refs[i];
                    if (ref.slot[s] != ChunkRef::kNoSlot &&
                        static_cast<int>(pool.lastRankOf(ref.bands[s])) >= pool.band())
                        pool.release(ref.slot[s]);
                }
            }
            list.poolStamp[s] = pool.stamp();
        }
        list.viewVersion = viewVersion;
        list.count = 0;

        if (chunkCount == 0)
            return true;

        const Vector3 camPos = view.cull->pos;
        const float zNear = view.cull->zMin;
        const float zFar = view.cull->zMax;
        const AffineMatrix &world = inst.transform();
        ScreenProjector ip;
        ScreenProjector::compose(*view.proj, world, ip);
        const float cx = ip.centerX, cy = ip.centerY;
        const float rx = view.width - cx, ry = static_cast<float>(SCREEN_HEIGHT) - cy;
        const float wScale = ip.wScale;

        const float r00 = fabsf(world.m[0]), r01 = fabsf(world.m[3]), r02 = fabsf(world.m[6]);
        const float r10 = fabsf(world.m[1]), r11 = fabsf(world.m[4]), r12 = fabsf(world.m[7]);
        const float r20 = fabsf(world.m[2]), r21 = fabsf(world.m[5]), r22 = fabsf(world.m[8]);

        const auto test = [&](uint32_t i, ChunkRef *ref) noexcept -> bool {
            const MeshChunk &chunk = chunks[i];
            const float lx = static_cast<float>(chunk.minX) * qs;
            const float ly = static_cast<float>(chunk.minY) * qs;
            const float lz = static_cast<float>(chunk.minZ) * qs;
            const float sx = static_cast<float>(chunk.maxX - chunk.minX) * qs;
            const float sy = static_cast<float>(chunk.maxY - chunk.minY) * qs;
            const float sz = static_cast<float>(chunk.maxZ - chunk.minZ) * qs;

            const float w0 = ip.wx * lx + ip.wy * ly + ip.wz * lz + ip.wtx;
            const float wdx = ip.wx * sx, wdy = ip.wy * sy, wdz = ip.wz * sz;
            const float wMin = w0 + (wdx < 0.0f ? wdx : 0.0f) + (wdy < 0.0f ? wdy : 0.0f) + (wdz < 0.0f ? wdz : 0.0f);
            const float wMax = w0 + (wdx > 0.0f ? wdx : 0.0f) + (wdy > 0.0f ? wdy : 0.0f) + (wdz > 0.0f ? wdz : 0.0f);
            if (wMax <= zNear || wMin >= zFar)
                return false;

            const float x0 = ip.ax * lx + ip.ay * ly + ip.az * lz + ip.atx;
            const float y0 = ip.bx * lx + ip.by * ly + ip.bz * lz + ip.bty;
            const float xdx = ip.ax * sx, xdy = ip.ay * sy, xdz = ip.az * sz;
            const float ydx = ip.bx * sx, ydy = ip.by * sy, ydz = ip.bz * sz;

            if (view.frustum)
            {
                const auto top = [](float v0, float a, float b, float c) noexcept { return v0 + (a > 0.0f ? a : 0.0f) + (b > 0.0f ? b : 0.0f) + (c > 0.0f ? c : 0.0f); };
                if (top(x0 + cx * w0, xdx + cx * wdx, xdy + cx * wdy, xdz + cx * wdz) < 0.0f ||
                    top(rx * w0 - x0, rx * wdx - xdx, rx * wdy - xdy, rx * wdz - xdz) < 0.0f ||
                    top(y0 + cy * w0, ydx + cy * wdx, ydy + cy * wdy, ydz + cy * wdz) < 0.0f ||
                    top(ry * w0 - y0, ry * wdx - ydx, ry * wdy - ydy, ry * wdz - ydz) < 0.0f)
                    return false;
            }

            if (chunk.coneSin > 0 && view.backfaces)
            {
                const Vector3 worldCenter = world.transformPoint(Vector3(lx + sx * 0.5f, ly + sy * 0.5f, lz + sz * 0.5f));
                const float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
                const float eX = r00 * hx + r01 * hy + r02 * hz;
                const float eY = r10 * hx + r11 * hy + r12 * hz;
                const float eZ = r20 * hx + r21 * hy + r22 * hz;
                const float radiusSq = eX * eX + eY * eY + eZ * eZ;
                const float toCamX = camPos.x - worldCenter.x;
                const float toCamY = camPos.y - worldCenter.y;
                const float toCamZ = camPos.z - worldCenter.z;
                const float dist2 = toCamX * toCamX + toCamY * toCamY + toCamZ * toCamZ;
                if (dist2 > 4.0f * radiusSq)
                {
                    const Vector3 axisW = world.transformDir(PackedNormal(chunk.coneNormal).unpack());
                    const float axSq = axisW.x * axisW.x + axisW.y * axisW.y + axisW.z * axisW.z;
                    if (axSq > 1e-16f)
                    {
                        const float invDist = fastInvSqrt(dist2);
                        const float invAx = fastInvSqrt(axSq);
                        const float radius = radiusSq * fastInvSqrt(radiusSq);
                        const float dot = (axisW.x * toCamX + axisW.y * toCamY + axisW.z * toCamZ) * invAx * invDist;
                        if (dot <= -(static_cast<float>(chunk.coneSin) * (1.0f / 255.0f) + radius * invDist))
                            return false;
                    }
                }
            }

            if (!ref)
                return true;

            int16_t xMin = -30000, xMax = 30000, yMin = -30000, yMax = 30000;
            uint16_t depth = ChunkRef::kNoDepth;
            if (wMin > zNear)
            {
                float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
                for (int c = 0; c < 8; c += 2)
                {
                    const float ex = ((c & 2) ? xdy : 0.0f) + ((c & 4) ? xdz : 0.0f) + x0;
                    const float ey = ((c & 2) ? ydy : 0.0f) + ((c & 4) ? ydz : 0.0f) + y0;
                    const float ew = ((c & 2) ? wdy : 0.0f) + ((c & 4) ? wdz : 0.0f) + w0;
                    float ia, ib;
                    fastReciprocal2(ew, ew + wdx, ia, ib);
                    const float pxa = ex * ia, pya = ey * ia, pxb = (ex + xdx) * ib, pyb = (ey + ydx) * ib;
                    minX = pxa < minX ? pxa : minX;
                    maxX = pxa > maxX ? pxa : maxX;
                    minY = pya < minY ? pya : minY;
                    maxY = pya > maxY ? pya : maxY;
                    minX = pxb < minX ? pxb : minX;
                    maxX = pxb > maxX ? pxb : maxX;
                    minY = pyb < minY ? pyb : minY;
                    maxY = pyb > maxY ? pyb : maxY;
                }
                xMin = static_cast<int16_t>(clamp(cx + minX - 1.0f, -30000.0f, 30000.0f));
                xMax = static_cast<int16_t>(clamp(cx + maxX + 1.0f, -30000.0f, 30000.0f));
                yMin = static_cast<int16_t>(clamp(cy + minY - 1.0f, -30000.0f, 30000.0f));
                yMax = static_cast<int16_t>(clamp(cy + maxY + 1.0f, -30000.0f, 30000.0f));
                const float z = wScale * fastReciprocal(wMin) * 1.001f + 2.0f;
                depth = z < static_cast<float>(ChunkRef::kNoDepth) ? static_cast<uint16_t>(z) : ChunkRef::kNoDepth;
            }

            xMin = xMin > portal.x0 ? xMin : portal.x0;
            xMax = xMax < portal.x1 ? xMax : portal.x1;
            yMin = yMin > portal.y0 ? yMin : portal.y0;
            yMax = yMax < portal.y1 ? yMax : portal.y1;
            if (xMin > xMax || yMin > yMax)
                return false;
            if (yMax < 0 || yMin >= static_cast<int32_t>(SURFACE_HEIGHT) || xMax < 0 ||
                xMin >= static_cast<int32_t>(view.width))
                return false;

            constexpr int32_t kCols = SURFACE_WIDTH / ChunkRef::kCell, kRows = SURFACE_HEIGHT / ChunkRef::kCell;
            const auto cell = [](int32_t v, int32_t n) -> uint8_t {
                const int32_t c = v < 0 ? 0 : v / ChunkRef::kCell;
                return static_cast<uint8_t>(c < n ? c : n - 1);
            };
            ref->chunk = static_cast<uint16_t>(i);
            ref->depth = depth;
            ref->cx0 = cell(xMin, kCols);
            ref->cx1 = cell(xMax, kCols);
            ref->cy0 = cell(yMin, kRows);
            ref->cy1 = cell(yMax, kRows);
            return true;
        };

        uint32_t pick[kMaxLods / 32];
        const MeshLod *lods = MeshAccess::lods(*mesh);
        if (lod)
            pickLods(*mesh, world, view, pick);

        const auto fill = [&]() noexcept -> uint32_t {
            uint32_t posBase = 0, attrBase = 0, missed = 0;
            uint32_t node = 0, nodeEnd = lod ? lods[0].firstChunk + lods[0].chunkCount : chunkCount;
            bool on = !lod || (pick[0] & 1u);
            for (uint32_t i = 0; i < chunkCount; ++i)
            {
                const MeshChunk &chunk = chunks[i];
                if (unlikely(i >= nodeEnd))
                {
                    do
                    {
                        ++node;
                        nodeEnd = node < lodCount ? lods[node].firstChunk + lods[node].chunkCount : chunkCount;
                    } while (i >= nodeEnd);
                    on = node >= lodCount || ((pick[node >> 5] >> (node & 31)) & 1u);
                }
                if (on && list.count < list.capacity)
                {
                    ChunkRef &ref = list.refs[list.count];
                    if (test(i, &ref))
                    {
                        ref.posBase = static_cast<uint16_t>(posBase);
                        ref.attrBase = static_cast<uint16_t>(attrBase);
                        ref.culledCounted = 0;
                        for (int s = 0; s < kRenderSides; ++s)
                            ref.resetSide(s);
                        ++list.count;
                    }
                }
                else if (on)
                    missed += test(i, nullptr) ? 1u : 0u;
                posBase += chunk.posCount;
                attrBase += chunk.attrCount;
            }
            return missed;
        };

        if (chunkCount <= ChunkList::kReserveAll && !lod)
        {
            if (!list.ensure(static_cast<uint16_t>(chunkCount)))
                return false;
            fill();
        }
        else
        {
            if (!list.refs && !list.fit(32, static_cast<uint16_t>(chunkCount)))
                return false;
            const uint32_t missed = fill();
            const uint32_t visible = list.count + missed;
            if (missed || list.capacity > 2u * visible + ChunkList::kReserveAll)
            {
                if (!list.fit(static_cast<uint16_t>(visible), static_cast<uint16_t>(chunkCount)))
                    return false;
                fill();
            }
        }

        std::sort(list.refs, list.refs + list.count,
                  [](const ChunkRef &a, const ChunkRef &b) { return a.depth > b.depth; });
        int32_t bx0 = INT16_MAX, bx1 = INT16_MIN, by0 = INT16_MAX, by1 = INT16_MIN;
        for (uint16_t k = 0; k < list.count; ++k)
        {
            const ChunkRef &r = list.refs[k];
            bx0 = r.xMin() < bx0 ? r.xMin() : bx0;
            bx1 = r.xMax() > bx1 ? r.xMax() : bx1;
            by0 = r.yMin() < by0 ? r.yMin() : by0;
            by1 = r.yMax() > by1 ? r.yMax() : by1;
        }
        list.xMin = static_cast<int16_t>(bx0);
        list.xMax = static_cast<int16_t>(bx1);
        list.yMin = static_cast<int16_t>(by0);
        list.yMax = static_cast<int16_t>(by1);
        list.depth = list.count ? list.refs[0].depth : 0;
        return true;
    }

    namespace
    {
        PIP3D_NOINLINE BandMask clipBands(const ProjectK &k, float wNear, const uint8_t *rec, uint32_t recSize,
                                          const uint8_t *f) noexcept
        {
            float hx[3], hy[3], hw[3];
            for (int v = 0; v < 3; ++v)
            {
                float qx, qy, qz;
                chunkRecord(rec + f[v] * recSize, recSize, qx, qy, qz);
                hx[v] = k.kx0 * qx + k.kx1 * qy + k.kx2 * qz + k.kxt;
                hy[v] = k.ky0 * qx + k.ky1 * qy + k.ky2 * qz + k.kyt;
                hw[v] = k.kw0 * qx + k.kw1 * qy + k.kw2 * qz + k.kwt;
            }
            float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
            const auto add = [&](float x, float y, float w) noexcept {
                const float iw = fastReciprocal(w);
                x *= iw;
                y *= iw;
                x0 = minf(x0, x);
                x1 = maxf(x1, x);
                y0 = minf(y0, y);
                y1 = maxf(y1, y);
            };
            for (int v = 0; v < 3; ++v)
            {
                const int n = v == 2 ? 0 : v + 1;
                const bool in = hw[v] >= wNear;
                if (in)
                    add(hx[v], hy[v], hw[v]);
                if (in != (hw[n] >= wNear))
                {
                    const float t = (wNear - hw[v]) * fastReciprocal(hw[n] - hw[v]);
                    add(hx[v] + t * (hx[n] - hx[v]), hy[v] + t * (hy[n] - hy[v]), wNear);
                }
            }
            if (x1 < x0 || y1 < -1.0f || y0 > static_cast<float>(k.heightM1 + 1) || x1 < static_cast<float>(k.left - 1) ||
                x0 > static_cast<float>(k.rightM1 + 1))
                return 0;
            const int32_t r0 = y0 < 1.0f ? 0 : static_cast<int32_t>(y0) - 1;
            const int32_t r1 = y1 > static_cast<float>(k.heightM1) ? k.heightM1 : static_cast<int32_t>(y1) + 1;
            const uint32_t b0 = (static_cast<uint32_t>(r0) * k.bandMul) >> 20;
            const uint32_t b1 = (static_cast<uint32_t>(r1 < k.heightM1 ? r1 : k.heightM1) * k.bandMul) >> 20;
            return bandSpan(b0, b1);
        }

        PIP3D_FORCE_INLINE BandMask classifyFaces(const InstanceJob &j, const MeshChunk &chunk,
                                                  const Vector3 *PIP3D_RESTRICT scr,
                                                  const uint16_t *PIP3D_RESTRICT code,
                                                  BandMask *PIP3D_RESTRICT mask, bool countCulled, const ProjectK &k,
                                                  const uint8_t *rec, uint32_t recSize) noexcept
        {
            const uint32_t stride = j.faceStride;
            const uint8_t *PIP3D_RESTRICT f = j.faces + static_cast<size_t>(chunk.faceOffset) * stride;
            const bool cull = j.cull;
            uint32_t culled = 0;
            BandMask reach = 0;
#if PIP3D_SIMD
            if constexpr (sizeof(BandMask) == sizeof(uint16_t) && kBandCount < 15)
            {
                Simd::ClassifyJob job{f, stride, chunk.faceCount, code, &scr[0].x, mask, cull ? 1u : 0u, 0, 0, 0};
                Simd::classify(job);
                reach = static_cast<BandMask>(job.reach);
                if (unlikely(job.clip))
                {
                    for (uint32_t i = 0; i < chunk.faceCount; ++i)
                    {
                        if (mask[i] != Simd::kClassifyClip)
                            continue;
                        const BandMask m = clipBands(k, fastReciprocal(j.nearZ), rec, recSize, f + i * stride);
                        mask[i] = m ? static_cast<BandMask>(kClipFace | m) : BandMask(0);
                        reach = static_cast<BandMask>(reach | m);
                    }
                }
                if (countCulled)
                    *j.culled += job.culled;
                return reach;
            }
#endif

            for (uint32_t i = 0; i < chunk.faceCount; ++i, f += stride)
            {
                const uint32_t a = f[0], b = f[1], c = f[2];
                const uint32_t c0 = code[a], c1 = code[b], c2 = code[c];
                const uint32_t any = c0 | c1 | c2;

                if (unlikely(any & (kBehind | kBroken)))
                {
                    if ((c0 & c1 & c2) & kBehind)
                    {
                        mask[i] = 0;
                        ++culled;
                    }
                    else if (any & kBehind)
                    {
                        const BandMask m = clipBands(k, fastReciprocal(j.nearZ), rec, recSize, f);
                        mask[i] = m ? static_cast<BandMask>(kClipFace | m) : BandMask(0);
                        reach = static_cast<BandMask>(reach | m);
                    }
                    else
                    {
                        mask[i] = 0;
                    }
                    continue;
                }

                if ((c0 & c1 & c2) & kOutside)
                {
                    mask[i] = 0;
                    continue;
                }

                if (cull)
                {
                    const Vector3 &p0 = scr[a], &p1 = scr[b], &p2 = scr[c];
                    const float e1x = p1.x - p0.x, e1y = p1.y - p0.y;
                    const float e2x = p2.x - p0.x, e2y = p2.y - p0.y;
                    if (e1x * e2y - e1y * e2x >= 0.0f)
                    {
                        mask[i] = 0;
                        ++culled;
                        continue;
                    }
                }

                unsigned first = c0 >> kBandShift, last = first;
                const unsigned b1 = c1 >> kBandShift, b2 = c2 >> kBandShift;
                if (b1 < first)
                    first = b1;
                if (b1 > last)
                    last = b1;
                if (b2 < first)
                    first = b2;
                if (b2 > last)
                    last = b2;
                const BandMask m = bandSpan(first, last);
                mask[i] = m;
                reach = static_cast<BandMask>(reach | m);
            }
            if (countCulled)
                *j.culled += culled;
            return reach;
        }
    }

    PIP3D_IRAM_TEX __attribute__((optimize("Os"))) BandMask projectChunk(const InstanceJob &j, const ScreenProjector &instanceProj, const MeshChunk &chunk,
                                                                         const uint8_t *posRecords, ChunkView out, bool countCulled)
    {
        const ChunkPosDecode dec = chunkPosDecode(chunk, j.qScale);
        ChunkProjector proj;
        ChunkProjector::composeChunk(instanceProj, dec.baseX, dec.baseY, dec.baseZ, dec.k, proj);
        const ProjectK k = projectK(proj, j.winL, j.winR, j.nearZ);
        uint16_t code[256];
        projectRecords(k, posRecords, posRecordSize(chunk), chunk.posCount, out.scr, code);
        return classifyFaces(j, chunk, out.scr, code, out.mask, countCulled, k, posRecords, posRecordSize(chunk));
    }
}
