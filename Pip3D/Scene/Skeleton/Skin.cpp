#include <algorithm>
#include <cmath>
#include <utility>
#include <cstring>

#include "Scene/Skeleton/Skin.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"

namespace pip3D
{
    namespace
    {
        void bindPose(const Bone *bones, int count, Quaternion *rot, Vector3 *pos)
        {
            for (int i = 0; i < count; ++i)
            {
                const int p = bones[i].parent;
                const Vector3 at(bones[i].x, bones[i].y, bones[i].z);
                rot[i] = p < 0 ? bones[i].rot : rot[p] * bones[i].rot;
                pos[i] = p < 0 ? at : pos[p] + rot[p].rotate(at);
            }
        }

        PIP3D_FORCE_INLINE uint16_t packDir(float x, float y, float z)
        {
            const float l1 = absf(x) + absf(y) + absf(z);
            if (l1 <= 1e-6f)
                return 0;
            const float inv = fastReciprocal(l1);
            float ox = x * inv, oy = y * inv;
            if (z < 0.0f)
            {
                const float ax = absf(ox), ay = absf(oy);
                ox = ox < 0.0f ? ay - 1.0f : 1.0f - ay;
                oy = oy < 0.0f ? ax - 1.0f : 1.0f - ax;
            }
            const int32_t px = static_cast<int32_t>(ox * 127.5f + 128.0f);
            const int32_t py = static_cast<int32_t>(oy * 127.5f + 128.0f);
            return static_cast<uint16_t>(((px > 255 ? 255 : px) << 8) | (py > 255 ? 255 : py));
        }

        PIP3D_FORCE_INLINE uint16_t clampCode(float v)
        {
            const int32_t i = static_cast<int32_t>(v);
            return static_cast<uint16_t>(static_cast<uint32_t>(i) > 65535u ? (i < 0 ? 0 : 65535) : i);
        }

        float segDistSq(const Vector3 &p, const Vector3 &a, const Vector3 &b)
        {
            const Vector3 ab = b - a;
            const float len2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
            float t = 0.0f;
            if (len2 > 1e-9f)
            {
                t = ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y + (p.z - a.z) * ab.z) / len2;
                t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            }
            const float dx = p.x - (a.x + ab.x * t), dy = p.y - (a.y + ab.y * t), dz = p.z - (a.z + ab.z * t);
            return dx * dx + dy * dy + dz * dz;
        }
    }

    namespace
    {
        struct PaletteEntry
        {
            float m[9];
            float t[3];
        };

        template <bool kNormals>
        void skinChunks(const detail::MeshChunk *chunks, uint32_t from, uint32_t to, uint32_t step, const SkinRec *recs, uint8_t *data,
                        const PaletteEntry *pal)
        {
            for (uint32_t ci = from; ci < to; ci += step)
            {
                const detail::MeshChunk &c = chunks[ci];
                const SkinRec *r = recs + c.dataOffset / 8u;
                uint16_t *pos = reinterpret_cast<uint16_t *>(data + c.dataOffset);
                uint16_t *nrm = pos + static_cast<size_t>(c.posCount) * 3;
                for (uint32_t i = 0; i < c.posCount; ++i, ++r, pos += 3)
                {
                    const float x = static_cast<float>(r->q[0]), y = static_cast<float>(r->q[1]), z = static_cast<float>(r->q[2]);
                    const PaletteEntry &a = pal[r->b0];
                    float px = a.m[0] * x + a.m[3] * y + a.m[6] * z + a.t[0];
                    float py = a.m[1] * x + a.m[4] * y + a.m[7] * z + a.t[1];
                    float pz = a.m[2] * x + a.m[5] * y + a.m[8] * z + a.t[2];
                    const PaletteEntry *b = nullptr;
                    float w = 0.0f;
                    if (r->w1)
                    {
                        w = static_cast<float>(r->w1) * (1.0f / 255.0f);
                        b = &pal[r->b1];
                        px += (b->m[0] * x + b->m[3] * y + b->m[6] * z + b->t[0] - px) * w;
                        py += (b->m[1] * x + b->m[4] * y + b->m[7] * z + b->t[1] - py) * w;
                        pz += (b->m[2] * x + b->m[5] * y + b->m[8] * z + b->t[2] - pz) * w;
                    }
                    pos[0] = clampCode(px);
                    pos[1] = clampCode(py);
                    pos[2] = clampCode(pz);
                    if (kNormals)
                    {
                        const float ox = static_cast<float>(r->n[0]), oy = static_cast<float>(r->n[1]), oz = static_cast<float>(r->n[2]);
                        float nx = a.m[0] * ox + a.m[3] * oy + a.m[6] * oz;
                        float ny = a.m[1] * ox + a.m[4] * oy + a.m[7] * oz;
                        float nz = a.m[2] * ox + a.m[5] * oy + a.m[8] * oz;
                        if (b)
                        {
                            nx += (b->m[0] * ox + b->m[3] * oy + b->m[6] * oz - nx) * w;
                            ny += (b->m[1] * ox + b->m[4] * oy + b->m[7] * oz - ny) * w;
                            nz += (b->m[2] * ox + b->m[5] * oy + b->m[8] * oz - nz) * w;
                        }
                        nrm[i] = packDir(nx, ny, nz);
                    }
                }
            }
        }
    }

    struct SkinMesh::Palette
    {
        PaletteEntry bone[Pose::kMaxBones];
        bool normals;
    };

    struct SkinMesh::Job
    {
        const SkinMesh *mesh;
        const Palette *pal;
    };

    SkinMesh::SkinMesh(const detail::MeshChunk *chunks, uint32_t chunkCount, const uint8_t *stream, const detail::Face *faces,
                       uint32_t faceCount, const detail::SubMesh *subs, uint32_t subCount, void *block)
        : Mesh(chunks, chunkCount, stream, faces, faceCount, false, true, false, subs, subCount)
    {
        heapBlock_ = block;
        data_ = const_cast<uint8_t *>(stream);
        bindDeleter<SkinMesh>();
    }

    SkinMesh::~SkinMesh()
    {
        delete[] bind_;
        if (shared_ && --shared_->refs == 0)
        {
            memFree(shared_->block);
            memFree(shared_->recs);
            delete shared_;
        }
    }

    size_t SkinMesh::streamBytes() const
    {
        size_t n = 0;
        for (uint32_t ci = 0; ci < chunkCount_; ++ci)
            n += static_cast<size_t>(chunks_[ci].posCount) * 8u;
        return n;
    }

    void SkinMesh::setup(const Bind *bind, uint8_t bones, float reach)
    {
        bones_ = bones;
        reach_ = reach;
        bind_ = new Bind[bones];
        for (int i = 0; i < bones; ++i)
            bind_[i] = bind[i];
        autoScale(2.0f * reach);

        uint32_t total = 0;
        for (uint32_t ci = 0; ci < chunkCount_; ++ci)
            for (uint32_t i = 0; i < chunks_[ci].posCount; ++i)
                total += recs_[chunks_[ci].dataOffset / 8u + i].w1 ? 2u : 1u;
        split_ = 0;
        if (total >= 384u)
        {
            uint32_t run = 0;
            while (split_ < chunkCount_ && run * 2u < total)
            {
                const detail::MeshChunk &c = chunks_[split_++];
                for (uint32_t i = 0; i < c.posCount; ++i)
                    run += recs_[c.dataOffset / 8u + i].w1 ? 2u : 1u;
            }
        }

        Palette pal;
        for (int b = 0; b < bones; ++b)
        {
            PaletteEntry &e = pal.bone[b];
            for (int i = 0; i < 9; ++i)
                e.m[i] = (i % 4) == 0 ? 1.0f : 0.0f;
            e.t[0] = e.t[1] = e.t[2] = 32768.5f;
        }
        pal.normals = true;
        apply(pal, 0, 1);
        normals_ = true;
    }

    SkinMesh *SkinMesh::clone() const
    {
        const size_t sb = streamBytes();
        uint8_t *st = static_cast<uint8_t *>(memAlloc(sb, 4));
        if (!st)
            return nullptr;
        SkinMesh *m = new SkinMesh(chunks_, chunkCount_, st, faces_, faceCount_, subMeshes_, subMeshCount_, st);
        m->shared_ = shared_;
        if (shared_)
            ++shared_->refs;
        m->recs_ = recs_;
        m->setup(bind_, bones_, reach_);
        m->finalizeBounds(boundsCenter_, boundsRadius_);
        return m;
    }

    SkinMesh *SkinMesh::fromTables(const Bone *bones, int boneCount, const detail::MeshChunk *chunks, int chunkCount, const detail::Face *faces,
                                   int faceCount, const detail::SubMesh *subs, int subCount, const SkinRec *recs, int recCount,
                                   float reach, const Vector3 &center, float radius)
    {
        (void)recCount;
        if (boneCount > Pose::kMaxBones)
            boneCount = Pose::kMaxBones;
        size_t sb = 0;
        for (int i = 0; i < chunkCount; ++i)
            sb += static_cast<size_t>(chunks[i].posCount) * 8u;
        uint8_t *st = static_cast<uint8_t *>(memAlloc(sb, 4));
        if (!st)
            return nullptr;
        SkinMesh *m = new SkinMesh(chunks, static_cast<uint32_t>(chunkCount), st, faces, static_cast<uint32_t>(faceCount), subs,
                                   static_cast<uint32_t>(subCount), st);
        m->recs_ = recs;
        Quaternion rot[Pose::kMaxBones];
        Vector3 pos[Pose::kMaxBones];
        bindPose(bones, boneCount, rot, pos);
        Bind bind[Pose::kMaxBones];
        for (int i = 0; i < boneCount; ++i)
            bind[i] = {rot[i].conjugate(), rot[i].conjugate().rotate(pos[i] * -1.0f)};
        m->setup(bind, static_cast<uint8_t>(boneCount), reach);
        m->finalizeBounds(center, radius);
        return m;
    }

    void SkinMesh::deform(Skeleton &sk, bool normals, uint32_t hide)
    {
        Palette pal;
        const float inv = 1.0f / qScale_;
        for (int b = 0; b < bones_; ++b)
        {
            PaletteEntry &e = pal.bone[b];
            const Quaternion &q = sk.boneRot(b);
            const Vector3 &p = sk.bonePos(b);
            Vector3 t = p;
            if (hide & (1u << b))
            {
                for (int i = 0; i < 9; ++i)
                    e.m[i] = 0.0f;
            }
            else
            {
                const AffineMatrix m = (q * bind_[b].rot).toMatrix();
                for (int i = 0; i < 9; ++i)
                    e.m[i] = m.m[i];
                t += q.rotate(bind_[b].pos);
            }
            e.t[0] = t.x * inv + 32768.5f;
            e.t[1] = t.y * inv + 32768.5f;
            e.t[2] = t.z * inv + 32768.5f;
        }
        pal.normals = normals;
        if (split_)
        {
            Job job{this, &pal};
            detail::JobSystem::runTwo(&SkinMesh::deformPart, &job);
        }
        else
            apply(pal, 0, 1);
        normals_ = normals;
    }

    void SkinMesh::deformPart(void *job, int part)
    {
        const Job &j = *static_cast<const Job *>(job);
        j.mesh->apply(*j.pal, static_cast<uint32_t>(part), 2);
    }

    void SkinMesh::apply(const Palette &pal, uint32_t first, uint32_t step) const
    {
        if (pal.normals)
            skinChunks<true>(chunks_, first, chunkCount_, step, recs_, data_, pal.bone);
        else
            skinChunks<false>(chunks_, first, chunkCount_, step, recs_, data_, pal.bone);
    }

    void SkinBuilder::group(const Color &color)
    {
        const uint32_t at = static_cast<uint32_t>(f_.size());
        if (!groups_.empty())
            groups_.back().faceCount = at - groups_.back().faceOffset;
        groups_.push_back(detail::SubMesh{at, 0, color});
    }

    uint16_t SkinBuilder::vertex(float x, float y, float z, uint8_t bone)
    {
        v_.push_back({x, y, z, bone, bone, 0, false});
        return static_cast<uint16_t>(v_.size() - 1);
    }

    uint16_t SkinBuilder::vertexW(float x, float y, float z, uint8_t b0, uint8_t b1, uint8_t w1)
    {
        v_.push_back({x, y, z, b0, b1, w1, true});
        return static_cast<uint16_t>(v_.size() - 1);
    }

    void SkinBuilder::triangle(uint16_t a, uint16_t b, uint16_t c) { f_.push_back(Face16(a, b, c)); }

    SkinMesh *SkinBuilder::finish(const Bone *bones, int count)
    {
        if (v_.empty() || f_.empty() || count <= 0)
            return nullptr;
        if (count > Pose::kMaxBones)
            count = Pose::kMaxBones;
        if (groups_.empty())
            group(WHITE);
        groups_.back().faceCount = static_cast<uint32_t>(f_.size()) - groups_.back().faceOffset;

        Quaternion rest[Pose::kMaxBones];
        Vector3 joint[Pose::kMaxBones], tip[Pose::kMaxBones];
        bindPose(bones, count, rest, joint);
        for (int i = 0; i < count; ++i)
        {
            int child = -1;
            for (int j = 0; j < count && child < 0; ++j)
                if (bones[j].parent == i)
                    child = j;
            if (child >= 0)
                tip[i] = joint[child];
            else if (bones[i].parent >= 0)
                tip[i] = joint[i] + (joint[i] - joint[bones[i].parent]) * 0.5f;
            else
                tip[i] = joint[i];
        }

        const size_t nv = v_.size();
        const size_t nf = f_.size();

        std::vector<Vector3> nrm(nv, Vector3(0.0f, 0.0f, 0.0f));
        for (const Face16 &f : f_)
        {
            const Vert &a = v_[f.v0], &b = v_[f.v1], &c = v_[f.v2];
            const Vector3 e1(b.x - a.x, b.y - a.y, b.z - a.z), e2(c.x - a.x, c.y - a.y, c.z - a.z);
            const Vector3 n(e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x);
            nrm[f.v0] += n;
            nrm[f.v1] += n;
            nrm[f.v2] += n;
        }

        float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, maxAbs = 0.0f;
        for (const Vert &v : v_)
        {
            const float c[3] = {v.x, v.y, v.z};
            for (int a = 0; a < 3; ++a)
            {
                mn[a] = minf(mn[a], c[a]);
                mx[a] = maxf(mx[a], c[a]);
                maxAbs = maxf(maxAbs, fabsf(c[a]));
            }
        }
        const Vector3 center((mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f);
        float maxR = 0.0f;
        for (const Vert &v : v_)
        {
            const float dx = v.x - center.x, dy = v.y - center.y, dz = v.z - center.z;
            maxR = maxf(maxR, sqrtf(dx * dx + dy * dy + dz * dz));
        }
        const float reach = maxAbs + 0.8f;
        const float qs = (2.0f * reach) * 0.5f * (1.0f / 32767.0f);

        const std::vector<Face16> f0 = f_;
        {
            const auto spread = [](uint32_t v) -> uint32_t {
                v &= 0x3FFu;
                v = (v | (v << 16)) & 0x030000FFu;
                v = (v | (v << 8)) & 0x0300F00Fu;
                v = (v | (v << 4)) & 0x030C30C3u;
                v = (v | (v << 2)) & 0x09249249u;
                return v;
            };
            const float ext[3] = {maxf(mx[0] - mn[0], 1e-6f), maxf(mx[1] - mn[1], 1e-6f), maxf(mx[2] - mn[2], 1e-6f)};
            std::vector<uint32_t> key(nf);
            for (size_t fi = 0; fi < nf; ++fi)
            {
                const Vert *c[3] = {&v_[f_[fi].v0], &v_[f_[fi].v1], &v_[f_[fi].v2]};
                uint32_t q[3];
                const float mid[3] = {(c[0]->x + c[1]->x + c[2]->x) * (1.0f / 3.0f), (c[0]->y + c[1]->y + c[2]->y) * (1.0f / 3.0f),
                                      (c[0]->z + c[1]->z + c[2]->z) * (1.0f / 3.0f)};
                for (int a2 = 0; a2 < 3; ++a2)
                    q[a2] = static_cast<uint32_t>(minf(maxf((mid[a2] - mn[a2]) / ext[a2], 0.0f), 1.0f) * 1023.0f);
                key[fi] = spread(q[0]) | (spread(q[1]) << 1) | (spread(q[2]) << 2);
            }
            for (const detail::SubMesh &g : groups_)
            {
                std::vector<uint32_t> idx(g.faceCount);
                for (uint32_t i = 0; i < g.faceCount; ++i)
                    idx[i] = g.faceOffset + i;
                std::sort(idx.begin(), idx.end(), [&](uint32_t l, uint32_t r) { return key[l] != key[r] ? key[l] < key[r] : l < r; });
                std::vector<Face16> sorted(g.faceCount);
                for (uint32_t i = 0; i < g.faceCount; ++i)
                    sorted[i] = f_[idx[i]];
                for (uint32_t i = 0; i < g.faceCount; ++i)
                    f_[g.faceOffset + i] = sorted[i];
            }
        }

        struct W
        {
            uint8_t b0, b1, w1;
            int8_t n[3];
        };
        std::vector<W> wts(nv);
        for (size_t i = 0; i < nv; ++i)
        {
            const Vert &v = v_[i];
            const Vector3 p(v.x, v.y, v.z);
            const int own = v.bone < count ? v.bone : 0;
            int cand[8];
            int nc = 0;
            cand[nc++] = own;
            if (bones[own].parent >= 0)
                cand[nc++] = bones[own].parent;
            for (int j = 0; j < count && nc < 8; ++j)
                if (bones[j].parent == own)
                    cand[nc++] = j;

            int b0 = own, b1 = own;
            float s0 = 0.0f, s1 = 0.0f;
            for (int k = 0; k < nc; ++k)
            {
                const int b = cand[k];
                const float s = (b == own ? 1.5f : 1.0f) / (segDistSq(p, joint[b], tip[b]) + 2.5e-5f);
                if (s > s0)
                {
                    b1 = b0;
                    s1 = s0;
                    b0 = b;
                    s0 = s;
                }
                else if (s > s1)
                {
                    b1 = b;
                    s1 = s;
                }
            }
            W &w = wts[i];
            w.b0 = static_cast<uint8_t>(b0);
            const float f = s1 / (s0 + s1);
            if (v.fixed)
            {
                w.b0 = v.bone < count ? v.bone : 0;
                w.b1 = v.b1 < count ? v.b1 : w.b0;
                w.w1 = w.b1 == w.b0 ? 0 : v.w1;
            }
            else if (f < 0.03f || b1 == b0)
            {
                w.b1 = w.b0;
                w.w1 = 0;
            }
            else
            {
                w.b1 = static_cast<uint8_t>(b1);
                w.w1 = static_cast<uint8_t>(f * 255.0f + 0.5f);
            }
            Vector3 n = nrm[i];
            const float l2 = n.x * n.x + n.y * n.y + n.z * n.z;
            if (l2 > 1e-12f)
                n *= 1.0f / sqrtf(l2);
            else
                n = Vector3(0.0f, 1.0f, 0.0f);
            w.n[0] = static_cast<int8_t>(lrintf(n.x * 127.0f));
            w.n[1] = static_cast<int8_t>(lrintf(n.y * 127.0f));
            w.n[2] = static_cast<int8_t>(lrintf(n.z * 127.0f));
        }

        struct ChunkInfo
        {
            uint32_t face0, faces, rec0, recs;
        };
        struct Plan
        {
            std::vector<ChunkInfo> chunks;
            std::vector<uint16_t> srcOf;
            std::vector<uint8_t> local;
        };

        const auto chunkify = [&](const std::vector<Face16> &F) {
            Plan pl;
            pl.local.reserve(nf * 3);
            ChunkInfo cur{0, 0, 0, 0};
            for (size_t fi = 0; fi < nf; ++fi)
            {
                const uint16_t corner[3] = {F[fi].v0, F[fi].v1, F[fi].v2};
                int found[3];
                int fresh = 0;
                for (int k = 0; k < 3; ++k)
                {
                    found[k] = -1;
                    for (uint32_t r = 0; r < cur.recs; ++r)
                        if (pl.srcOf[cur.rec0 + r] == corner[k])
                        {
                            found[k] = static_cast<int>(r);
                            break;
                        }
                    if (found[k] < 0)
                        ++fresh;
                }
                if (cur.faces >= 85 || cur.recs + static_cast<uint32_t>(fresh) > 250)
                {
                    pl.chunks.push_back(cur);
                    cur = ChunkInfo{static_cast<uint32_t>(fi), 0, static_cast<uint32_t>(pl.srcOf.size()), 0};
                    for (int k = 0; k < 3; ++k)
                        found[k] = -1;
                }
                for (int k = 0; k < 3; ++k)
                {
                    int idx = found[k];
                    if (idx < 0)
                    {
                        for (uint32_t r = 0; r < cur.recs; ++r)
                            if (pl.srcOf[cur.rec0 + r] == corner[k])
                            {
                                idx = static_cast<int>(r);
                                break;
                            }
                    }
                    if (idx < 0)
                    {
                        pl.srcOf.push_back(corner[k]);
                        idx = static_cast<int>(cur.recs++);
                    }
                    pl.local.push_back(static_cast<uint8_t>(idx));
                }
                ++cur.faces;
            }
            pl.chunks.push_back(cur);
            return pl;
        };

        Plan planMorton = chunkify(f_);
        Plan planInput = chunkify(f0);
        Plan plan;
        if (planInput.srcOf.size() <= planMorton.srcOf.size())
        {
            f_ = f0;
            plan = std::move(planInput);
        }
        else
        {
            plan = std::move(planMorton);
        }
        std::vector<ChunkInfo> &chunks = plan.chunks;
        std::vector<uint16_t> &srcOf = plan.srcOf;
        std::vector<uint8_t> &local = plan.local;

        const size_t nChunks = chunks.size();
        const size_t nRecs = srcOf.size();
        const size_t chunkBytes = nChunks * sizeof(detail::MeshChunk);
        const size_t subBytes = groups_.size() * sizeof(detail::SubMesh);
        const size_t faceBytes = (nf * sizeof(detail::Face) + 3u) & ~size_t(3);
        const size_t streamBytes = nRecs * 8u;
        uint8_t *block = static_cast<uint8_t *>(memAlloc(chunkBytes + subBytes + faceBytes, 4));
        uint8_t *outStream = static_cast<uint8_t *>(memAlloc(streamBytes, 4));
        SkinRec *recs = static_cast<SkinRec *>(memAlloc(nRecs * sizeof(SkinRec), 4));
        if (!block || !outStream || !recs)
        {
            memFree(block);
            memFree(outStream);
            memFree(recs);
            return nullptr;
        }

        detail::MeshChunk *outChunks = reinterpret_cast<detail::MeshChunk *>(block);
        detail::SubMesh *outSubs = reinterpret_cast<detail::SubMesh *>(block + chunkBytes);
        detail::Face *outFaces = reinterpret_cast<detail::Face *>(block + chunkBytes + subBytes);
        for (size_t i = 0; i < groups_.size(); ++i)
            outSubs[i] = groups_[i];

        const float invQ = 1.0f / qs;
        uint32_t offset = 0;
        for (size_t ci = 0; ci < nChunks; ++ci)
        {
            const ChunkInfo &ch = chunks[ci];
            detail::MeshChunk &c = outChunks[ci];
            c.minX = c.minY = c.minZ = -32768;
            c.maxX = c.maxY = c.maxZ = 32767;
            c.dataOffset = offset;
            c.faceOffset = ch.face0;
            c.posCount = static_cast<uint8_t>(ch.recs);
            c.attrCount = static_cast<uint8_t>(ch.recs);
            c.faceCount = static_cast<uint8_t>(ch.faces);
            c.flags = 0;
            c.coneNormal = 0;
            c.coneSin = 0;
            c.posShift = 0;
            offset += ch.recs * 8u;

            for (uint32_t r = 0; r < ch.recs; ++r)
            {
                const uint16_t s = srcOf[ch.rec0 + r];
                SkinRec &o = recs[ch.rec0 + r];
                const Vert &v = v_[s];
                o.q[0] = static_cast<int16_t>(lrintf(minf(maxf(v.x * invQ, -32767.0f), 32767.0f)));
                o.q[1] = static_cast<int16_t>(lrintf(minf(maxf(v.y * invQ, -32767.0f), 32767.0f)));
                o.q[2] = static_cast<int16_t>(lrintf(minf(maxf(v.z * invQ, -32767.0f), 32767.0f)));
                o.n[0] = wts[s].n[0];
                o.n[1] = wts[s].n[1];
                o.n[2] = wts[s].n[2];
                o.b0 = wts[s].b0;
                o.b1 = wts[s].b1;
                o.w1 = wts[s].w1;
            }
            for (uint32_t k = 0; k < ch.faces; ++k)
            {
                detail::Face &f = outFaces[ch.face0 + k];
                const uint8_t *l = &local[(ch.face0 + k) * 3];
                f.p0 = f.a0 = l[0];
                f.p1 = f.a1 = l[1];
                f.p2 = f.a2 = l[2];
            }
        }

        SkinMesh *mesh = new SkinMesh(outChunks, static_cast<uint32_t>(nChunks), outStream, outFaces,
                                      static_cast<uint32_t>(nf), outSubs, static_cast<uint32_t>(groups_.size()), outStream);
        mesh->shared_ = new SkinMesh::Shared{1, block, recs};
        mesh->recs_ = recs;
        SkinMesh::Bind bind[Pose::kMaxBones];
        for (int i = 0; i < count; ++i)
            bind[i] = {rest[i].conjugate(), rest[i].conjugate().rotate(joint[i] * -1.0f)};
        mesh->setup(bind, static_cast<uint8_t>(count), reach);
        mesh->finalizeBounds(center, maxR + 0.7f);
        std::vector<Vert>().swap(v_);
        std::vector<Face16>().swap(f_);
        std::vector<detail::SubMesh>().swap(groups_);
        return mesh;
    }
}
