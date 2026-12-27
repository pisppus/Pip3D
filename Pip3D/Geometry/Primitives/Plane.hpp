#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class Plane : public Mesh
    {
    public:
        Plane(float width = 2.0f, float depth = 2.0f, uint8_t subdivisions = 1,
              float uvScale = 1.0f)
            : Mesh(true, true)
        {
            bindDeleter<Plane>();
            const float maxDim = (width > depth) ? width : depth;
            autoScale(maxDim);

            const uint8_t divs = (subdivisions > 64) ? 64 : (subdivisions ? subdivisions : 1);
            const float ratioX = width / maxDim;
            const float ratioZ = depth / maxDim;
            const float qStartX = -ratioX * 32767.0f;
            const float qEndX = ratioX * 32767.0f;
            const float qStartZ = -ratioZ * 32767.0f;
            const float qEndZ = ratioZ * 32767.0f;
            const float stepX = (qEndX - qStartX) / divs;
            const float stepZ = (qEndZ - qStartZ) / divs;
            const float invDivs = fastReciprocal(static_cast<float>(divs));
            const float scaleUV = invDivs * uvScale;

            constexpr uint16_t normalUpData = detail::packNormal(0.0f, 1.0f, 0.0f);
            constexpr uint16_t normalDownData = detail::packNormal(0.0f, -1.0f, 0.0f);

            int16_t qXs[65], qZs[65];
            for (uint8_t i = 0; i <= divs; ++i)
            {
                qXs[i] = static_cast<int16_t>(detail::quantRoundF((i == divs) ? qEndX : qStartX + static_cast<float>(i) * stepX));
                qZs[i] = static_cast<int16_t>(detail::quantRoundF((i == divs) ? qEndZ : qStartZ + static_cast<float>(i) * stepZ));
            }

            const auto top = [&](uint8_t x, uint8_t z) {
                return Vertex(qXs[x], 0, qZs[z], normalUpData, static_cast<float>(x) * scaleUV, static_cast<float>(z) * scaleUV);
            };
            const auto bottom = [&](uint8_t x, uint8_t z) {
                return Vertex(qXs[x], 0, qZs[z], normalDownData, static_cast<float>(x) * scaleUV, static_cast<float>(z) * scaleUV);
            };

            setSingleColorLighting(true);
            buildStream([&](MeshStream &s) {
                for (uint8_t tz = 0; tz < divs; tz += 4)
                {
                    const uint8_t zEnd = static_cast<uint8_t>(tz + 4 < divs ? tz + 4 : divs);
                    for (uint8_t tx = 0; tx < divs; tx += 4)
                    {
                        const uint8_t xEnd = static_cast<uint8_t>(tx + 4 < divs ? tx + 4 : divs);
                        for (uint8_t z = tz; z < zEnd; ++z)
                        {
                            for (uint8_t x = tx; x < xEnd; ++x)
                            {
                                const Vertex t00 = top(x, z), t10 = top(x + 1, z), t01 = top(x, z + 1), t11 = top(x + 1, z + 1);
                                s.tri(t00, t01, t10);
                                s.tri(t10, t01, t11);
                                const Vertex b00 = bottom(x, z), b10 = bottom(x + 1, z), b01 = bottom(x, z + 1), b11 = bottom(x + 1, z + 1);
                                s.tri(b00, b10, b01);
                                s.tri(b10, b11, b01);
                            }
                        }
                    }
                }
            });

            const float diagSq = width * width + depth * depth;
            const float diag = diagSq * fastInvSqrt(diagSq);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), 0.5f * diag);
        }
    };

    class Circle : public Mesh
    {
    public:
        Circle(float radius = 1.0f, uint8_t segments = 16)
            : Mesh(true, true)
        {
            bindDeleter<Circle>();
            autoScale(radius * 2.0f);

            const uint8_t segs = (segments < 3) ? 3 : (segments > 64 ? 64 : segments);

            const float invHalfSize = fastReciprocal(radius);
            const float scaleR = (radius * invHalfSize) * 32767.0f;

            const uint16_t angleBinStep = 65536 / segs;
            float sinT[64], cosT[64];
            for (uint8_t j = 0; j < segs; ++j)
                fastSinCosBin(static_cast<uint16_t>(j) * angleBinStep,
                              sinT[j], cosT[j]);

            constexpr uint16_t normalUpData = detail::packNormal(0.0f, 1.0f, 0.0f);
            constexpr uint16_t normalDownData = detail::packNormal(0.0f, -1.0f, 0.0f);

            const uint16_t topCount = 1 + segs;

            detail::VertexRows buf(2u * topCount);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Circle: alloc failed");
                return;
            }
            Vertex *verts = buf.rows;

            verts[0] = Vertex(0, 0, 0, normalUpData, 0.5f, 0.5f);
            verts[topCount] = Vertex(0, 0, 0, normalDownData, 0.5f, 0.5f);
            for (uint8_t j = 0; j < segs; ++j)
            {
                const int16_t qx = static_cast<int16_t>(detail::quantRoundF(cosT[j] * scaleR));
                const int16_t qz = static_cast<int16_t>(detail::quantRoundF(sinT[j] * scaleR));
                const float u = 0.5f + 0.5f * cosT[j];
                const float v = 0.5f + 0.5f * sinT[j];
                verts[1 + j] = Vertex(qx, 0, qz, normalUpData, u, v);
                verts[topCount + 1 + j] = Vertex(qx, 0, qz, normalDownData, u, v);
            }

            setSingleColorLighting(true);
            buildStream([&](MeshStream &s) {
                for (uint8_t j = 0; j < segs; ++j)
                {
                    const uint16_t curr = 1 + j;
                    const uint16_t next = 1 + ((j + 1) % segs);
                    s.tri(verts[0], verts[next], verts[curr]);
                    s.tri(verts[topCount], verts[curr + topCount], verts[next + topCount]);
                }
            });

            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), radius);
        }
    };
}
