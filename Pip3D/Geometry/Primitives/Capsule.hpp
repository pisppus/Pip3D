#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    namespace detail
    {
        static constexpr uint16_t capsuleRingRows(uint8_t rings, bool hasCylinder)
        {
            return static_cast<uint16_t>(2 * (rings - 1) + 1 + (hasCylinder ? 1 : 0));
        }
    }

    class Capsule : public Mesh
    {
    public:
        Capsule(float radius = 1.0f, float height = 2.0f,
                uint8_t segments = 12, uint8_t rings = 6)
            : Mesh(true, true)
        {
            bindDeleter<Capsule>();
            const uint8_t segs = (segments == 0) ? 3 : (segments > 64 ? 64 : segments);
            const uint8_t hemiRings = (rings == 0) ? 1 : (rings > 16 ? 16 : rings);

            const float cylinderHeight = maxf(0.0f, height - 2.0f * radius);
            const float halfCyl = cylinderHeight * 0.5f;
            const bool hasCylinder = cylinderHeight > 0.0001f;

            const float size = (height > radius * 2.0f) ? height : radius * 2.0f;
            autoScale(size);

            const uint16_t ringRows = detail::capsuleRingRows(hemiRings, hasCylinder);
            const uint16_t ringStride = segs + 1;
            detail::VertexRows buf(2u * ringStride);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Capsule: alloc failed");
                return;
            }

            const float halfSize = size * 0.5f;
            const float invHalfSize = fastReciprocal(halfSize);
            const float scaleR = (radius * invHalfSize) * 32767.0f;
            const float scaleCyl = (halfCyl * invHalfSize) * 32767.0f;

            const float invSegs = fastReciprocal(static_cast<float>(segs));
            const float total_L = kPi * scaleR + (hasCylinder ? 2.0f * scaleCyl : 0.0f);
            const float invTotal_L = fastReciprocal(total_L);
            const float phi_step = (kPi * 0.5f) * fastReciprocal(static_cast<float>(hemiRings));
            const float halfPiScaleR_invTotal = (kPi * 0.5f) * scaleR * invTotal_L;

            float sinThetaCache[64];
            float cosThetaCache[64];
            const uint16_t angleBinStep = 65536 / segs;
            for (uint8_t j = 0; j < segs; ++j)
                fastSinCosBin(j * angleBinStep, sinThetaCache[j], cosThetaCache[j]);

            float sinPhiCache[16];
            float cosPhiCache[16];
            for (uint8_t ring = 1; ring < hemiRings; ++ring)
            {
                const float phi = static_cast<float>(ring) * phi_step;
                fastSinCos(phi, sinPhiCache[ring - 1], cosPhiCache[ring - 1]);
            }

            constexpr uint16_t poleTopNData = detail::packNormal(0.0f, 1.0f, 0.0f);
            constexpr uint16_t poleBotNData = detail::packNormal(0.0f, -1.0f, 0.0f);

            const int16_t topPoleY = static_cast<int16_t>(detail::quantRoundF(scaleCyl + scaleR));
            const int16_t botPoleY = static_cast<int16_t>(detail::quantRoundF(-scaleCyl - scaleR));

            const auto makeRow = [&](uint16_t k, Vertex *row) {
                const uint16_t equator = hemiRings - 1;
                const uint16_t southFirst = equator + (hasCylinder ? 2 : 1);
                float sinPhi = 1.0f, ny = 0.0f, qYf, v;
                if (k < equator)
                {
                    const uint8_t ring = static_cast<uint8_t>(k + 1);
                    const float phi = static_cast<float>(ring) * phi_step;
                    sinPhi = sinPhiCache[ring - 1];
                    ny = cosPhiCache[ring - 1];
                    qYf = scaleCyl + scaleR * ny;
                    v = phi * scaleR * invTotal_L;
                }
                else if (k == equator)
                {
                    qYf = scaleCyl;
                    v = halfPiScaleR_invTotal;
                }
                else if (k < southFirst)
                {
                    qYf = -scaleCyl;
                    v = 1.0f - halfPiScaleR_invTotal;
                }
                else
                {
                    const uint8_t ring = static_cast<uint8_t>(hemiRings - 1 - (k - southFirst));
                    const float phi = static_cast<float>(ring) * phi_step;
                    sinPhi = sinPhiCache[ring - 1];
                    ny = -cosPhiCache[ring - 1];
                    qYf = -scaleCyl + scaleR * ny;
                    v = 1.0f - phi * scaleR * invTotal_L;
                }

                const int16_t qY = static_cast<int16_t>(detail::quantRoundF(qYf));
                const float r_scale = scaleR * sinPhi;
                for (uint8_t seg = 0; seg < segs; ++seg)
                {
                    const float cosT = cosThetaCache[seg];
                    const float sinT = sinThetaCache[seg];

                    PackedNormal n;
                    n = PackedNormal(sinPhi * cosT, ny, sinPhi * sinT);

                    row[seg] = Vertex(static_cast<int16_t>(detail::quantRoundF(r_scale * cosT)),
                                      qY,
                                      static_cast<int16_t>(detail::quantRoundF(r_scale * sinT)),
                                      n.data,
                                      static_cast<float>(seg) * invSegs, v);
                }

                PackedNormal n0;
                n0 = PackedNormal(sinPhi, ny, 0.0f);
                row[segs] = Vertex(static_cast<int16_t>(detail::quantRoundF(r_scale)),
                                   qY,
                                   0,
                                   n0.data, 1.0f, v);
            };

            buildStream([&](MeshStream &s) {
                Vertex *cur = buf.rows;
                Vertex *next = buf.rows + ringStride;
                makeRow(0, cur);

                for (uint8_t seg = 0; seg < segs; ++seg)
                {
                    const Vertex pole(0, topPoleY, 0, poleTopNData, (static_cast<float>(seg) + 0.5f) * invSegs, 0.0f);
                    s.tri(pole, cur[seg + 1], cur[seg]);
                }

                for (uint16_t k = 0; k + 1 < ringRows; ++k)
                {
                    makeRow(k + 1, next);
                    for (uint8_t seg = 0; seg < segs; ++seg)
                    {
                        s.tri(cur[seg], cur[seg + 1], next[seg]);
                        s.tri(cur[seg + 1], next[seg + 1], next[seg]);
                    }
                    Vertex *t = cur;
                    cur = next;
                    next = t;
                }

                for (uint8_t seg = 0; seg < segs; ++seg)
                {
                    const Vertex pole(0, botPoleY, 0, poleBotNData, (static_cast<float>(seg) + 0.5f) * invSegs, 1.0f);
                    s.tri(pole, cur[seg], cur[seg + 1]);
                }
            });

            const float boundRadius = hasCylinder ? (halfCyl + radius) : radius;
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), boundRadius);
        }
    };
}
