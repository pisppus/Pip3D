#include <algorithm>
#include <cmath>
#include <cstring>

#include "Rendering/Lighting/Shadow/Build.hpp"
#include "Core/Mem.hpp"

namespace pip3D::detail::shadows
{
    namespace
    {
        constexpr int kMaxVerts = 24;
    }

    void fitPlane(const P3 *p, int n, float &g0, float &gu, float &gv)
    {
        float mu = 0.0f, mv = 0.0f, ms = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            mu += p[i].x;
            mv += p[i].y;
            ms += p[i].s;
        }
        const float inv = 1.0f / static_cast<float>(n);
        mu *= inv;
        mv *= inv;
        ms *= inv;
        float suu = 0.0f, suv = 0.0f, svv = 0.0f, sus = 0.0f, svs = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float du = p[i].x - mu, dv = p[i].y - mv, ds = p[i].s - ms;
            suu += du * du;
            suv += du * dv;
            svv += dv * dv;
            sus += du * ds;
            svs += dv * ds;
        }
        const float ridge = 0.02f * (suu + svv) + 1e-9f;
        suu += ridge;
        svv += ridge;
        const float det = suu * svv - suv * suv;
        gu = (sus * svv - svs * suv) / det;
        gv = (svs * suu - sus * suv) / det;
        g0 = ms - gu * mu - gv * mv;
    }

    uint32_t meshSig(const Mesh &m)
    {
        union {
            float f;
            uint32_t u;
        } q = {detail::MeshAccess::getQScale(m)};
        return m.numVertices() * 2654435761u ^ (m.numFaces() << 11) ^ (detail::MeshAccess::numChunks(m) << 23) ^ q.u;
    }

    static Proxy *buildProxy(const Mesh &mesh)
    {
        const MeshChunk *chunks = detail::MeshAccess::chunkData(mesh);
        const int nChunks = static_cast<int>(detail::MeshAccess::numChunks(mesh));
        if (nChunks == 0)
            return nullptr;
        const float qs = detail::MeshAccess::getQScale(mesh);

        int total = 0;
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (int i = 0; i < nChunks; ++i)
        {
            total += chunks[i].posCount;
            const float a[3] = {chunks[i].minX * qs, chunks[i].minY * qs, chunks[i].minZ * qs};
            const float b[3] = {chunks[i].maxX * qs, chunks[i].maxY * qs, chunks[i].maxZ * qs};
            for (int k = 0; k < 3; ++k)
            {
                lo[k] = std::min(lo[k], a[k]);
                hi[k] = std::max(hi[k], b[k]);
            }
        }
        if (total == 0)
            return nullptr;

        int groups = std::min(std::min(nChunks, kMaxPieces), total / 96 + 1);
        groups = std::max(groups, 1);
        const int per = kProxyPoints / groups;

        const size_t tmpBytes = sizeof(float) * 4u * kProxyPoints + sizeof(Vector3) * kProxyPoints;
        uint8_t *tmp = static_cast<uint8_t *>(memAllocHot(tmpBytes, 4));
        Proxy *px = static_cast<Proxy *>(memAllocHot(Proxy::bytes(kProxyPoints), 4));
        if (!tmp || !px)
        {
            memFree(tmp);
            memFree(px);
            return nullptr;
        }
        float *bestD = reinterpret_cast<float *>(tmp);
        Vector3 *bestP = reinterpret_cast<Vector3 *>(bestD + kProxyPoints);
        Vector3 *dir = bestP + kProxyPoints;
        std::memset(px, 0, sizeof(Proxy));
        px->mesh = &mesh;
        px->sig = meshSig(mesh);
        px->ox = 0.5f * (lo[0] + hi[0]);
        px->oy = 0.5f * (lo[1] + hi[1]);
        px->oz = 0.5f * (lo[2] + hi[2]);
        px->hx = std::max(0.5f * (hi[0] - lo[0]), 1e-4f);
        px->hy = std::max(0.5f * (hi[1] - lo[1]), 1e-4f);
        px->hz = std::max(0.5f * (hi[2] - lo[2]), 1e-4f);
        px->groups = static_cast<uint8_t>(groups);

        const float ihx = 32767.0f / px->hx, ihy = 32767.0f / px->hy, ihz = 32767.0f / px->hz;
        int16_t *out = px->pts();
        int written = 0, ci = 0, seen = 0;
        for (int g = 0; g < groups; ++g)
        {
            const int endVerts = (g + 1) * total / groups;
            const int firstChunk = ci;
            int groupVerts = 0;
            for (int c = ci; c < nChunks && (seen + groupVerts < endVerts || c == ci); ++c)
                groupVerts += chunks[c].posCount;
            const bool all = groupVerts <= per;
            const int nd = all ? 0 : per;
            for (int k = 0; k < nd; ++k)
            {
                const float z = 1.0f - 2.0f * (static_cast<float>(k) + 0.5f) / static_cast<float>(nd);
                const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
                const float phi = static_cast<float>(k) * 2.3999632f;
                dir[k] = Vector3(r * std::cos(phi), r * std::sin(phi), z);
                bestD[k] = -1e30f;
            }
            int count = 0;
            const auto put = [&](const Vector3 &q) {
                out[written * 3 + 0] = static_cast<int16_t>(std::clamp((q.x - px->ox) * ihx, -32767.0f, 32767.0f));
                out[written * 3 + 1] = static_cast<int16_t>(std::clamp((q.y - px->oy) * ihy, -32767.0f, 32767.0f));
                out[written * 3 + 2] = static_cast<int16_t>(std::clamp((q.z - px->oz) * ihz, -32767.0f, 32767.0f));
                ++written;
                ++count;
            };
            for (; ci < nChunks && (seen < endVerts || ci == firstChunk); ++ci)
            {
                const MeshChunk &c = chunks[ci];
                const detail::ChunkPosDecode d = detail::chunkPosDecode(c, qs);
                const uint8_t *rec = detail::MeshAccess::chunkPositions(mesh, c);
                const uint32_t recSize = detail::posRecordSize(c);
                for (int i = 0; i < c.posCount; ++i, rec += recSize)
                {
                    const Vector3 q = detail::chunkPosition(c, d, rec);
                    if (all)
                    {
                        put(q);
                        continue;
                    }
                    for (int k = 0; k < nd; ++k)
                    {
                        const float dd = dir[k].x * q.x + dir[k].y * q.y + dir[k].z * q.z;
                        if (dd > bestD[k])
                        {
                            bestD[k] = dd;
                            bestP[k] = q;
                        }
                    }
                }
                seen += c.posCount;
            }
            for (int k = 0; k < nd; ++k)
            {
                bool dup = false;
                for (int j = 0; j < k && !dup; ++j)
                    dup = bestP[j].x == bestP[k].x && bestP[j].y == bestP[k].y && bestP[j].z == bestP[k].z;
                if (!dup && bestD[k] > -1e29f)
                    put(bestP[k]);
            }
            px->count[g] = static_cast<uint8_t>(std::min(count, 255));
        }
        px->total = static_cast<uint16_t>(written);
        memFree(tmp);
        return px;
    }

    Proxy *proxyFor(Context &ctx, const Mesh &mesh)
    {
        const uint32_t sig = meshSig(mesh);
        Proxy **freeSlot = nullptr;
        for (int i = 0; i < ctx.cap; ++i)
        {
            Proxy *&p = ctx.proxies[i];
            if (p && p->mesh == &mesh && p->sig == sig)
            {
                p->used = ctx.stamp;
                return p;
            }
            if (!freeSlot && (!p || ctx.stamp - p->used > 1))
                freeSlot = &p;
        }
        if (!freeSlot)
            return nullptr;
        memFree(*freeSlot);
        *freeSlot = buildProxy(mesh);
        if (*freeSlot)
            (*freeSlot)->used = ctx.stamp;
        return *freeSlot;
    }

    PIP3D_FORCE_INLINE static Vector3 proxyPoint(const Proxy &px, const int16_t *p)
    {
        return Vector3(px.ox + px.hx * (static_cast<float>(p[0]) * (1.0f / 32767.0f)),
                       px.oy + px.hy * (static_cast<float>(p[1]) * (1.0f / 32767.0f)),
                       px.oz + px.hz * (static_cast<float>(p[2]) * (1.0f / 32767.0f)));
    }

    static int emitEdges(const P3 *v, int n, Edge *edges)
    {
        for (int i = 0; i < n; ++i)
        {
            const P3 &a = v[i], &b = v[(i + 1) % n];
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float inv = 1.0f / (std::sqrt(dx * dx + dy * dy) + 1e-9f);
            const float nx = dy * inv, ny = -dx * inv;
            edges[i] = {nx, ny, nx * a.x + ny * a.y, 0.5f * (a.s + b.s)};
        }
        return n;
    }

    static void thicken(P3 *v, int &n)
    {
        if (n >= 3)
            return;
        if (n == 0)
            v[0] = {0.0f, 0.0f, 0.0f};
        const P3 a = v[0], b = v[n > 1 ? n - 1 : 0];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        float nx = 0.01f, ny = 0.0f, ex = 0.0f, ey = 0.0f;
        if (len > 1e-6f)
        {
            nx = -dy / len * 0.01f;
            ny = dx / len * 0.01f;
        }
        else
        {
            ex = 0.01f;
            ey = 0.01f;
            nx = 0.0f;
            ny = 0.01f;
        }
        v[0] = {a.x - nx - ex, a.y - ny - ey, a.s};
        v[1] = {b.x - nx + ex, b.y - ny - ey, b.s};
        v[2] = {b.x + nx + ex, b.y + ny + ey, b.s};
        v[3] = {a.x + nx - ex, a.y + ny + ey, a.s};
        n = 4;
    }

    static bool insideAny(P3 *const *polys, const int *counts, int np, float x, float y)
    {
        for (int i = 0; i < np; ++i)
        {
            bool in = true;
            for (int k = 0; k < counts[i] && in; ++k)
            {
                const P3 &a = polys[i][k], &b = polys[i][(k + 1) % counts[i]];
                in = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) >= 0.0f;
            }
            if (in)
                return true;
        }
        return false;
    }

    Shape *buildShape(Shape *into, int &cap, const Proxy &px, const PlaneMap &pm)
    {
        const int total = px.total;
        constexpr int kStore = kMaxPieces * (kMaxVerts + 4);
        const size_t count = static_cast<size_t>(total + 8) * 3u + 2u * kMaxVerts + kStore;
        P3 *mem = static_cast<P3 *>(memAllocHot(sizeof(P3) * count, 4));
        if (!mem)
            return into;
        P3 *pts = mem;
        P3 *in = pts + total + 8;
        P3 *hv = in + total + 8;
        P3 *uni = hv + total + 8;
        P3 *store = uni + 2 * kMaxVerts;
        P3 *polys[kMaxPieces];
        int pc[kMaxPieces];
        Piece pcs[kMaxPieces];
        Piece whole;
        Edge edges[kMaxPieces * kLightEdges];
        int nEdge = 0, nPiece = 0;

        for (int i = 0; i < total; ++i)
        {
            const Vector3 q = proxyPoint(px, px.pts() + 3 * i);
            pts[i] = {pm.a1[0] * q.x + pm.a1[1] * q.y + pm.a1[2] * q.z + pm.o1,
                      pm.a2[0] * q.x + pm.a2[1] * q.y + pm.a2[2] * q.z + pm.o2,
                      pm.a3[0] * q.x + pm.a3[1] * q.y + pm.a3[2] * q.z + pm.o3};
        }

        const auto makePiece = [&](const P3 *src, int n, P3 *dst, int maxV, Piece &out) -> int {
            for (int i = 0; i < n; ++i)
                in[i] = src[i];
            int hn = hull(in, n, hv);
            float smin = 1e9f, smax = -1e9f;
            for (int i = 0; i < n; ++i)
            {
                smin = std::min(smin, src[i].s);
                smax = std::max(smax, src[i].s);
            }
            fitPlane(src, n, out.g0, out.gu, out.gv);
            thicken(hv, hn);
            hn = std::min(simplify(hv, hn, maxV), kMaxVerts);
            float cx = 0.0f, cy = 0.0f;
            float umin = 1e9f, umax = -1e9f, vmin = 1e9f, vmax = -1e9f;
            for (int i = 0; i < hn; ++i)
            {
                dst[i] = hv[i];
                cx += hv[i].x;
                cy += hv[i].y;
                umin = std::min(umin, hv[i].x);
                umax = std::max(umax, hv[i].x);
                vmin = std::min(vmin, hv[i].y);
                vmax = std::max(vmax, hv[i].y);
            }
            cx /= static_cast<float>(hn);
            cy /= static_cast<float>(hn);
            float r = 0.0f;
            for (int i = 0; i < hn; ++i)
                r = std::max(r, std::hypot(dst[i].x - cx, dst[i].y - cy));
            out.cx = cx;
            out.cy = cy;
            out.r = r;
            out.sMin = smin;
            out.sMax = smax;
            out.umin = umin;
            out.umax = umax;
            out.vmin = vmin;
            out.vmax = vmax;
            return hn;
        };

        int off = 0;
        P3 *dstNext = store;
        for (int g = 0; g < px.groups; ++g)
        {
            const int n = px.count[g];
            if (n == 0)
                continue;
            const int hn = makePiece(pts + off, n, dstNext, px.groups > 1 ? 8 : kLightEdges, pcs[nPiece]);
            off += n;
            polys[nPiece] = dstNext;
            pc[nPiece] = hn;
            dstNext += hn;
            ++nPiece;
        }

        if (nPiece > 1)
        {
            const int un = makePiece(pts, total, uni, kLightEdges, whole);
            float cx = 0.0f, cy = 0.0f;
            for (int i = 0; i < un; ++i)
            {
                cx += uni[i].x;
                cy += uni[i].y;
            }
            cx /= static_cast<float>(un);
            cy /= static_cast<float>(un);
            bool solid = un >= 3;
            for (int i = 0; i < un && solid; ++i)
                for (int k = 0; k < 3 && solid; ++k)
                {
                    const float t = k == 0 ? 0.0f : (k == 1 ? 0.4f : 0.75f);
                    solid = insideAny(polys, pc, nPiece, cx + (uni[i].x - cx) * t, cy + (uni[i].y - cy) * t);
                }
            if (solid)
            {
                pcs[0] = whole;
                polys[0] = uni;
                pc[0] = un;
                nPiece = 1;
            }
        }

        if (nPiece == 0)
        {
            memFree(mem);
            return into;
        }

        float sMin = 1e9f, sMax = -1e9f;
        for (int i = 0; i < nPiece; ++i)
        {
            pcs[i].first = static_cast<uint8_t>(nEdge);
            pcs[i].count = static_cast<uint8_t>(pc[i]);
            pcs[i].pad = 0;
            nEdge += emitEdges(polys[i], pc[i], edges + nEdge);
            sMin = std::min(sMin, pcs[i].sMin);
            sMax = std::max(sMax, pcs[i].sMax);
        }

        const size_t need = Shape::bytes(nPiece, nEdge);
        if (!into || static_cast<size_t>(cap) < need || static_cast<size_t>(cap) > 2 * need + 128)
        {
            memFree(into);
            into = static_cast<Shape *>(memAllocHot(need, 4));
            cap = into ? static_cast<int>(need) : 0;
            if (!into)
            {
                memFree(mem);
                return nullptr;
            }
        }
        into->pieces = static_cast<uint8_t>(nPiece);
        into->edges = static_cast<uint8_t>(nEdge);
        into->pad = 0;
        into->sMin = sMin;
        into->sMax = sMax;
        std::memcpy(into->piece(), pcs, sizeof(Piece) * nPiece);
        std::memcpy(into->edge(), edges, sizeof(Edge) * nEdge);
        memFree(mem);
        return into;
    }
}
