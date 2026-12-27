#include <cstring>
#include <new>

#include "Geometry/Builder.hpp"
#include "Core/Logging.hpp"

namespace pip3D
{
    MeshBuilder::MeshBuilder(bool hasUV, bool hasNormals) noexcept
        : verts_(nullptr), uv_(nullptr), faces_(nullptr),
          vCount_(0), fCount_(0), vCap_(0), fCap_(0),
          hasUV_(hasUV), hasNormals_(hasNormals),
          armedN_(0), armed_(false), explicitCount_(0), lost_(0)
    {
    }

    MeshBuilder::~MeshBuilder()
    {
        memFree(verts_);
        memFree(uv_);
        memFree(faces_);
    }

    PIP3D_COLD bool MeshBuilder::growVerts(uint32_t want)
    {
        const uint16_t newCap = static_cast<uint16_t>(want > 0xFFFFu ? 0xFFFFu : want);
        FloatVert *grown = static_cast<FloatVert *>(
            memAlloc(static_cast<size_t>(newCap) * sizeof(FloatVert), 16));
        if (unlikely(!grown))
            return false;
        if (hasUV_)
        {
            float *uv = static_cast<float *>(memAlloc(static_cast<size_t>(newCap) * 2u * sizeof(float), 4));
            if (unlikely(!uv))
            {
                memFree(grown);
                return false;
            }
            if (vCount_)
                memcpy(uv, uv_, static_cast<size_t>(vCount_) * 2u * sizeof(float));
            memFree(uv_);
            uv_ = uv;
        }
        if (vCount_)
            memcpy(grown, verts_, static_cast<size_t>(vCount_) * sizeof(FloatVert));
        memFree(verts_);
        verts_ = grown;
        vCap_ = newCap;
        return true;
    }

    PIP3D_COLD bool MeshBuilder::growFaces(uint32_t want)
    {
        const uint16_t newCap = static_cast<uint16_t>(want > 0xFFFFu ? 0xFFFFu : want);
        Face16 *grown = static_cast<Face16 *>(
            memAlloc(static_cast<size_t>(newCap) * sizeof(Face16), 4));
        if (unlikely(!grown))
            return false;
        if (fCount_)
            memcpy(grown, faces_, static_cast<size_t>(fCount_) * sizeof(Face16));
        memFree(faces_);
        faces_ = grown;
        fCap_ = newCap;
        return true;
    }

    PIP3D_COLD bool MeshBuilder::reserve(uint16_t vertices, uint16_t faces)
    {
        return (vertices <= vCap_ || growVerts(vertices)) && (faces <= fCap_ || growFaces(faces));
    }

    PIP3D_COLD uint16_t MeshBuilder::vertex(float x, float y, float z, float u, float v)
    {
        if (vCount_ >= 0xFFFFu || (vCount_ >= vCap_ && !growVerts(vCap_ ? vCap_ * 2u : 32u)))
            return 0xFFFFu;
        FloatVert &dst = verts_[vCount_];
        dst.x = x;
        dst.y = y;
        dst.z = z;
        if (hasUV_)
        {
            uv_[vCount_ * 2u] = u;
            uv_[vCount_ * 2u + 1u] = v;
        }
        if (hasNormals_ && armed_)
        {
            dst.n = armedN_;
            dst.hasN = true;
            ++explicitCount_;
            armed_ = false;
        }
        else
        {
            dst.hasN = false;
        }
        return vCount_++;
    }

    PIP3D_COLD void MeshBuilder::normal(float x, float y, float z)
    {
        if (!hasNormals_)
            return;
        armedN_ = detail::packNormal(x, y, z);
        armed_ = true;
    }

    PIP3D_COLD void MeshBuilder::triangle(uint16_t a, uint16_t b, uint16_t c)
    {
        if (fCount_ >= 0xFFFFu || (fCount_ >= fCap_ && !growFaces(fCap_ ? fCap_ * 2u : 64u)))
        {
            ++lost_;
            return;
        }
        faces_[fCount_++] = Face16(a, b, c);
    }

    PIP3D_COLD void MeshBuilder::quad(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
    {
        triangle(a, b, c);
        triangle(a, c, d);
    }

    PIP3D_COLD Mesh *MeshBuilder::finish(float worldSize)
    {
        uint32_t kept = 0;
        for (uint32_t i = 0; i < fCount_; ++i)
        {
            const Face16 &face = faces_[i];
            if (face.v0 < vCount_ && face.v1 < vCount_ && face.v2 < vCount_)
                faces_[kept++] = face;
        }
        lost_ += fCount_ - kept;
        fCount_ = static_cast<uint16_t>(kept);
        if (unlikely(lost_))
            LOGW(::pip3D::LOG_MODULE_RESOURCES, "MeshBuilder: %u faces lost (out of memory or bad vertex index)",
                 static_cast<unsigned>(lost_));
        lost_ = 0;
        if (unlikely(fCount_ == 0 || vCount_ == 0))
            return nullptr;

        float maxAbs = 0.0f, extent = 0.0f;
        {
            Vector3 lo(verts_[0].x, verts_[0].y, verts_[0].z), hi = lo;
            for (uint32_t i = 0; i < vCount_; ++i)
            {
                const FloatVert &v = verts_[i];
                maxAbs = maxf(maxAbs, maxf(absf(v.x), maxf(absf(v.y), absf(v.z))));
                lo = Vector3(minf(lo.x, v.x), minf(lo.y, v.y), minf(lo.z, v.z));
                hi = Vector3(maxf(hi.x, v.x), maxf(hi.y, v.y), maxf(hi.z, v.z));
            }
            extent = maxf(hi.x - lo.x, maxf(hi.y - lo.y, hi.z - lo.z));
        }
        if (maxAbs <= 1e-8f)
            maxAbs = 1.0f;
        if (unlikely(maxAbs > extent * 16.0f))
            LOGW(::pip3D::LOG_MODULE_RESOURCES,
                 "MeshBuilder: the shape (%.2f across) sits %.1f from the origin, so its 16-bit grid is coarse; "
                 "build it around (0, 0, 0) and move the instance instead",
                 static_cast<double>(extent), static_cast<double>(maxAbs));
        const float q = 32767.0f / maxAbs;

        const uint32_t count = vCount_;
        const bool smooth = hasNormals_ && explicitCount_ < count;
        uint8_t *explicitBits = nullptr;
        if (smooth && explicitCount_ > 0)
            explicitBits = static_cast<uint8_t *>(memAlloc((count + 7) / 8, 4));
        if (explicitBits)
            memset(explicitBits, 0, (count + 7) / 8);

        Vertex *packed = reinterpret_cast<Vertex *>(verts_);
        for (uint32_t i = 0; i < count; ++i)
        {
            FloatVert v;
            __builtin_memcpy(&v, &verts_[i], sizeof(v));
            Vertex p;
            p.px = static_cast<int16_t>(clamp(detail::quantRoundF(v.x * q), -32767.0f, 32767.0f));
            p.py = static_cast<int16_t>(clamp(detail::quantRoundF(v.y * q), -32767.0f, 32767.0f));
            p.pz = static_cast<int16_t>(clamp(detail::quantRoundF(v.z * q), -32767.0f, 32767.0f));
            p.tu = uv_ ? uv_[i * 2u] : 0.0f;
            p.tv = uv_ ? uv_[i * 2u + 1u] : 0.0f;
            p.normal = (hasNormals_ && v.hasN) ? PackedNormal(v.n) : PackedNormal(0x0000u);
            if (explicitBits && v.hasN)
                explicitBits[i >> 3] |= static_cast<uint8_t>(1u << (i & 7));
            __builtin_memcpy(&packed[i], &p, sizeof(p));
        }
        memFree(uv_);
        uv_ = nullptr;

        if (smooth)
        {
            Vector3 *acc = static_cast<Vector3 *>(memAlloc(static_cast<size_t>(count) * sizeof(Vector3), 4));
            if (likely(acc))
            {
                for (uint32_t i = 0; i < count; ++i)
                    new (acc + i) Vector3(0.0f, 0.0f, 0.0f);
                for (uint32_t i = 0; i < fCount_; ++i)
                {
                    const Face16 &f = faces_[i];
                    const Vertex &a = packed[f.v0];
                    const Vertex &b = packed[f.v1];
                    const Vertex &c = packed[f.v2];
                    const float e1x = static_cast<float>(b.px - a.px);
                    const float e1y = static_cast<float>(b.py - a.py);
                    const float e1z = static_cast<float>(b.pz - a.pz);
                    const float e2x = static_cast<float>(c.px - a.px);
                    const float e2y = static_cast<float>(c.py - a.py);
                    const float e2z = static_cast<float>(c.pz - a.pz);

                    const Vector3 n(e1y * e2z - e1z * e2y, e1z * e2x - e1x * e2z, e1x * e2y - e1y * e2x);
                    acc[f.v0] += n;
                    acc[f.v1] += n;
                    acc[f.v2] += n;
                }
                for (uint32_t i = 0; i < count; ++i)
                {
                    if (explicitBits && (explicitBits[i >> 3] & (1u << (i & 7))))
                        continue;
                    const Vector3 &n = acc[i];
                    const float lenSq = n.lengthSquared();
                    if (lenSq > 1e-20f)
                        packed[i].normal = PackedNormal(n * fastInvSqrt(lenSq));
                    else
                        packed[i].normal = PackedNormal(0.0f, 1.0f, 0.0f);
                }
                memFree(acc);
            }
        }
        memFree(explicitBits);

        Mesh *mesh = new Mesh(hasUV_, hasNormals_);
        mesh->autoScale(worldSize > 0.0f ? worldSize : maxAbs * 2.0f);
        mesh->build(packed, count, faces_, fCount_);
        memFree(verts_);
        memFree(faces_);
        verts_ = nullptr;
        faces_ = nullptr;
        vCap_ = 0;
        fCap_ = 0;
        vCount_ = 0;
        fCount_ = 0;
        armed_ = false;
        explicitCount_ = 0;
        return mesh;
    }
}
