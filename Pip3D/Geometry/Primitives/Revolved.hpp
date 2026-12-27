#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class Cylinder : public Mesh
    {
    public:
        Cylinder(float radius = 1.0f, float height = 2.0f, uint8_t segments = 16,
                 float uvScaleU = 1.0f, float uvScaleV = 1.0f)
            : Mesh(true, true)
        {
            bindDeleter<Cylinder>();
            const float size = (height > radius * 2.0f) ? height : radius * 2.0f;
            autoScale(size);

            const uint8_t segs = (segments < 3) ? 3 : (segments > 64 ? 64 : segments);
            const float h = height * 0.5f;
            const float halfSize = size * 0.5f;
            const float invHalfSize = fastReciprocal(halfSize);
            const float scaleR = (radius * invHalfSize) * 32767.0f;
            const float scaleH = (h * invHalfSize) * 32767.0f;
            const int16_t qH = static_cast<int16_t>(detail::quantRoundF(scaleH));
            const int16_t mqH = static_cast<int16_t>(-qH);

            const uint16_t angleBinStep = 65536 / segs;
            const float invSegs = fastReciprocal(static_cast<float>(segs));
            const float scaleU = invSegs * uvScaleU;

            constexpr uint16_t topNData = detail::packNormal(0.0f, 1.0f, 0.0f);
            constexpr uint16_t botNData = detail::packNormal(0.0f, -1.0f, 0.0f);

            const uint32_t vertCount = 4u + 4u * segs;
            detail::VertexRows buf(vertCount);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Cylinder: alloc failed");
                return;
            }
            Vertex *verts = buf.rows;

            const uint16_t sideTopStart = 0;
            const uint16_t sideBottomStart = segs + 1;
            const uint16_t topCenterIdx = 2 * segs + 2;
            const uint16_t topCapStart = 2 * segs + 3;
            const uint16_t bottomCenterIdx = 3 * segs + 3;
            const uint16_t bottomCapStart = 3 * segs + 4;

            verts[topCenterIdx] = Vertex(0, qH, 0, topNData, 0.5f, 0.5f);
            verts[bottomCenterIdx] = Vertex(0, mqH, 0, botNData, 0.5f, 0.5f);

            for (uint8_t i = 0; i <= segs; ++i)
            {
                const uint16_t angleBin = (i == segs) ? 0 : i * angleBinStep;
                float s, c;
                fastSinCosBin(angleBin, s, c);
                const int16_t qRx = static_cast<int16_t>(detail::quantRoundF(c * scaleR));
                const int16_t qRz = static_cast<int16_t>(detail::quantRoundF(s * scaleR));
                const float u = static_cast<float>(i) * scaleU;

                PackedNormal sideN;
                sideN = PackedNormal(c, 0.0f, s);
                const uint16_t sideNData = sideN.data;

                verts[sideTopStart + i] = Vertex(qRx, qH, qRz, sideNData, u, 0.0f);
                verts[sideBottomStart + i] = Vertex(qRx, mqH, qRz, sideNData, u, uvScaleV);

                if (i < segs)
                {
                    const float cu = 0.5f + 0.5f * c;
                    const float cv = 0.5f + 0.5f * s;
                    verts[topCapStart + i] = Vertex(qRx, qH, qRz, topNData, cu, cv);
                    verts[bottomCapStart + i] = Vertex(qRx, mqH, qRz, botNData, cu, cv);
                }
            }

            buildStream([&](MeshStream &s) {
                for (uint8_t i = 0; i < segs; ++i)
                {
                    const uint16_t next = i + 1;
                    const uint16_t t1 = sideTopStart + i;
                    const uint16_t t2 = sideTopStart + next;
                    const uint16_t b1 = sideBottomStart + i;
                    const uint16_t b2 = sideBottomStart + next;

                    s.tri(verts[t1], verts[t2], verts[b1]);
                    s.tri(verts[t2], verts[b2], verts[b1]);

                    const uint16_t capNext = (i + 1 == segs) ? 0 : i + 1;
                    s.tri(verts[topCenterIdx], verts[topCapStart + capNext], verts[topCapStart + i]);
                    s.tri(verts[bottomCenterIdx], verts[bottomCapStart + i], verts[bottomCapStart + capNext]);
                }
            });

            const float diagSq = radius * radius + h * h;
            const float diag = diagSq * fastInvSqrt(diagSq);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), diag);
        }
    };

    class Cone : public Mesh
    {
    public:
        Cone(float radius = 1.0f, float height = 2.0f, uint8_t segments = 16,
             float uvScaleU = 1.0f, float uvScaleV = 1.0f)
            : Mesh(true, true)
        {
            bindDeleter<Cone>();
            const float size = (height > radius * 2.0f) ? height : radius * 2.0f;
            autoScale(size);

            const uint8_t segs = (segments < 3) ? 3 : (segments > 64 ? 64 : segments);
            const float h = height * 0.5f;
            const float halfSize = size * 0.5f;
            const float invHalfSize = fastReciprocal(halfSize);
            const float scaleR = (radius * invHalfSize) * 32767.0f;
            const float scaleH = (h * invHalfSize) * 32767.0f;
            const int16_t qH = static_cast<int16_t>(detail::quantRoundF(scaleH));
            const int16_t mqH = static_cast<int16_t>(-qH);

            const uint16_t angleBinStep = 65536 / segs;
            const float invSegs = fastReciprocal(static_cast<float>(segs));
            const float scaleU = invSegs * uvScaleU;

            constexpr uint16_t botNData = detail::packNormal(0.0f, -1.0f, 0.0f);

            const uint32_t vertCount = 3u + 3u * segs;
            detail::VertexRows buf(vertCount);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Cone: alloc failed");
                return;
            }
            Vertex *verts = buf.rows;

            const uint16_t sideApexStart = 0;
            const uint16_t sideBaseStart = segs + 1;
            const uint16_t baseCenterIdx = 2 * segs + 2;
            const uint16_t bottomCapStart = 2 * segs + 3;

            verts[baseCenterIdx] = Vertex(0, mqH, 0, botNData, 0.5f, 0.5f);

            for (uint8_t i = 0; i <= segs; ++i)
            {
                const uint16_t angleBin = (i == segs) ? 0 : i * angleBinStep;
                float s, c;
                fastSinCosBin(angleBin, s, c);
                const int16_t qRx = static_cast<int16_t>(detail::quantRoundF(c * scaleR));
                const int16_t qRz = static_cast<int16_t>(detail::quantRoundF(s * scaleR));
                const float u = static_cast<float>(i) * scaleU;
                PackedNormal sideN;
                sideN = PackedNormal(height * c, radius, height * s);
                const uint16_t sideNData = sideN.data;

                verts[sideApexStart + i] = Vertex(0, qH, 0, sideNData, u, 0.0f);
                verts[sideBaseStart + i] = Vertex(qRx, mqH, qRz, sideNData, u, uvScaleV);

                if (i < segs)
                {
                    verts[bottomCapStart + i] = Vertex(qRx, mqH, qRz, botNData,
                                                       0.5f + 0.5f * c, 0.5f + 0.5f * s);
                }
            }

            buildStream([&](MeshStream &s) {
                for (uint8_t i = 0; i < segs; ++i)
                {
                    const uint16_t next = i + 1;
                    const uint16_t apex = sideApexStart + i;
                    const uint16_t b1 = sideBaseStart + i;
                    const uint16_t b2 = sideBaseStart + next;

                    s.tri(verts[apex], verts[b2], verts[b1]);

                    const uint16_t capNext = (i + 1 == segs) ? 0 : i + 1;
                    s.tri(verts[baseCenterIdx], verts[bottomCapStart + i], verts[bottomCapStart + capNext]);
                }
            });

            float yc, r_bound;
            if (radius > height)
            {
                yc = -h;
                r_bound = radius;
            }
            else
            {
                yc = -(radius * radius) / (2.0f * height);
                r_bound = h - yc;
            }

            finalizeBounds(Vector3(0.0f, yc, 0.0f), r_bound);
        }
    };
}
