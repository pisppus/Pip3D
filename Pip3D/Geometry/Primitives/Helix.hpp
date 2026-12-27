#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Primitives/Tube.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class Helix : public Mesh
    {
    public:
        Helix(float radius = 0.5f, float height = 2.0f, float turns = 3.0f,
              uint8_t segments = 48, uint8_t tubeSegments = 8,
              float uvScaleU = 1.0f, float uvScaleV = 1.0f,
              float tubeRadius = -1.0f)
            : Mesh(true, true)
        {
            bindDeleter<Helix>();
            const uint8_t segs = (segments == 0) ? 3 : (segments > 128 ? 128 : segments);
            const uint8_t tubeSegs = (tubeSegments == 0) ? 3 : (tubeSegments > 32 ? 32 : tubeSegments);
            const float safeTurns = (turns > 0.01f) ? turns : 0.01f;

            const float tubeR = (tubeRadius > 0.0f) ? tubeRadius : (0.3f * radius);

            const float halfHeight = height * 0.5f;
            const float boundSq = radius * radius + halfHeight * halfHeight;
            const float boundR = boundSq * fastInvSqrt(boundSq) + tubeR;
            const float size = boundR * 2.0f;
            autoScale(size);

            const uint16_t pitch = tubeSegs + 1;
            detail::VertexRows buf(2u * pitch);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Helix: base alloc failed");
                return;
            }

            float cosC[32], sinC[32];
            const uint16_t tubeBinStep = 65536 / tubeSegs;
            for (uint8_t j = 0; j < tubeSegs; ++j)
                fastSinCosBin(static_cast<uint16_t>(j) * tubeBinStep,
                              sinC[j], cosC[j]);

            const size_t pathBytes = static_cast<size_t>(segs + 1) * sizeof(Vector3);
            const size_t frameBytes = static_cast<size_t>(segs + 1) * sizeof(detail::TubeFrame);
            uint8_t *block = static_cast<uint8_t *>(
                memAlloc(pathBytes + frameBytes, 16));
            if (unlikely(!block))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Helix: path/frame alloc failed");
                return;
            }
            Vector3 *PIP3D_RESTRICT path = reinterpret_cast<Vector3 *>(block);
            detail::TubeFrame *PIP3D_RESTRICT frames = reinterpret_cast<detail::TubeFrame *>(block + pathBytes);

            const float invS = fastReciprocal(static_cast<float>(segs));
            const float totalAngle = kTwoPi * safeTurns;
            const float yStep = height * invS;
            for (uint8_t i = 0; i <= segs; ++i)
            {
                const float t = totalAngle * static_cast<float>(i) * invS;
                float st, ct;
                fastSinCos(t, st, ct);
                path[i].x = radius * ct;
                path[i].y = -halfHeight + static_cast<float>(i) * yStep;
                path[i].z = radius * st;
            }

            detail::startFrame(frames[0], path[1] - path[0]);
            for (uint8_t i = 1; i <= segs; ++i)
                detail::nextFrame(frames, path, i, i < segs ? path[i + 1] - path[i] : path[i] - path[i - 1]);

            const float invQ = (qScale_ > 1e-6f)
                                   ? fastReciprocal(qScale_)
                                   : 1.0f;
            const float invTS = fastReciprocal(static_cast<float>(tubeSegs));

            const auto makeRow = [&](uint8_t i, Vertex *row) {
                const float u = static_cast<float>(i) * invS * uvScaleU;
                for (uint8_t j = 0; j <= tubeSegs; ++j)
                {
                    const uint8_t jj = (j == tubeSegs) ? 0 : j;
                    const float v = (j == tubeSegs) ? uvScaleV : static_cast<float>(j) * invTS * uvScaleV;
                    row[j] = detail::tubeVertex(path[i], frames[i], cosC[jj], sinC[jj], tubeR, invQ, u, v);
                }
            };

            const auto makeCap = [&](uint8_t i, float sign, Vertex &centre, Vertex *rim) {
                const Vector3 &c = path[i];
                PackedNormal capN;
                capN = PackedNormal(sign * frames[i].T.x, sign * frames[i].T.y, sign * frames[i].T.z);
                centre = detail::quantVertex(c.x, c.y, c.z, invQ, capN.data, 0.5f, 0.5f);
                for (uint8_t j = 0; j < tubeSegs; ++j)
                {
                    const Vector3 d = detail::tubeDir(frames[i], cosC[j], sinC[j]);
                    rim[j] = detail::quantVertex(c.x + tubeR * d.x, c.y + tubeR * d.y, c.z + tubeR * d.z, invQ, capN.data,
                                                 0.5f + 0.5f * cosC[j], 0.5f + 0.5f * sinC[j]);
                }
            };

            buildStream([&](MeshStream &s) {
                detail::sweepRows(s, buf.rows, pitch, segs, tubeSegs, makeRow);

                Vertex centre;
                makeCap(0, -1.0f, centre, buf.rows);
                for (uint8_t j = 0; j < tubeSegs; ++j)
                    s.tri(centre, buf.rows[(j + 1 == tubeSegs) ? 0 : j + 1], buf.rows[j]);

                makeCap(segs, 1.0f, centre, buf.rows);
                for (uint8_t j = 0; j < tubeSegs; ++j)
                    s.tri(centre, buf.rows[j], buf.rows[(j + 1 == tubeSegs) ? 0 : j + 1]);
            });
            memFree(block);

            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), boundR);
        }
    };
}
