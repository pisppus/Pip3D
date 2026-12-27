#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Primitives/Tube.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class TrefoilKnot : public Mesh
    {
    public:
        TrefoilKnot(float scale = 1.0f,
                    uint8_t segments = 64,
                    uint8_t tubeSegments = 12,
                    float uvScaleU = 1.0f,
                    float uvScaleV = 1.0f)
            : Mesh(true, true)
        {
            bindDeleter<TrefoilKnot>();
            autoScale(scale * 7.5f);

            const uint8_t segs = (segments == 0) ? 3 : (segments > 128 ? 128 : segments);
            const uint8_t tubeSegs = tubeSegments ? (tubeSegments > 64 ? 64 : tubeSegments) : 3;

            const uint16_t pitch = tubeSegs + 1;
            detail::VertexRows buf(2u * pitch);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "TrefoilKnot: base alloc failed");
                return;
            }

            constexpr float tubeScale = 0.55f;
            const float tubeRadius = tubeScale * scale;

            float cosC[65];
            float sinC[65];
            const uint16_t tubeBinStep = 65536 / tubeSegs;
            for (uint8_t j = 0; j < tubeSegs; ++j)
                fastSinCosBin(static_cast<uint16_t>(j) * tubeBinStep,
                              sinC[j], cosC[j]);
            cosC[tubeSegs] = cosC[0];
            sinC[tubeSegs] = sinC[0];

            const size_t pathBytes = static_cast<size_t>(segs + 1) * sizeof(Vector3);
            const size_t frameBytes = static_cast<size_t>(segs + 1) * sizeof(detail::TubeFrame);
            uint8_t *block = static_cast<uint8_t *>(
                memAlloc(pathBytes + frameBytes, 16));
            if (unlikely(!block))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "TrefoilKnot: path/frame alloc failed");
                return;
            }
            Vector3 *PIP3D_RESTRICT path = reinterpret_cast<Vector3 *>(block);
            detail::TubeFrame *PIP3D_RESTRICT frames = reinterpret_cast<detail::TubeFrame *>(block + pathBytes);

            const float invS = fastReciprocal(static_cast<float>(segs));
            for (uint8_t i = 0; i < segs; ++i)
            {
                const float t = kTwoPi * static_cast<float>(i) * invS;
                float s2, c2, s3, c3;
                fastSinCos(2.0f * t, s2, c2);
                fastSinCos(3.0f * t, s3, c3);

                const float r = scale * (2.0f + c3);
                path[i].x = r * c2;
                path[i].y = r * s2;
                path[i].z = scale * (-s3 * 1.4f);
            }
            path[segs] = path[0];

            detail::startFrame(frames[0], path[1] - path[0]);
            for (uint8_t i = 1; i < segs; ++i)
                detail::nextFrame(frames, path, i, path[i + 1] - path[i]);

            {
                const Vector3 delta_last = path[0] - path[segs - 1];
                Vector3 N_transported = detail::transportN(frames[segs - 1].N,
                                                           frames[segs - 1].T,
                                                           frames[0].T, delta_last);
                N_transported.normalize();

                float cosA = clamp(N_transported.dot(frames[0].N), -1.0f, 1.0f);
                float angle_diff = acosf(cosA);

                const Vector3 cr = N_transported.cross(frames[0].N);
                if (cr.dot(frames[0].T) < 0.0f)
                    angle_diff = -angle_diff;

                const float angle_step = angle_diff * invS;
                float c_step, s_step;
                fastSinCos(angle_step, s_step, c_step);
                float c_total = 1.0f, s_total = 0.0f;

                for (uint8_t i = 1; i < segs; ++i)
                {
                    const float new_c = c_total * c_step - s_total * s_step;
                    const float new_s = s_total * c_step + c_total * s_step;
                    c_total = new_c;
                    s_total = new_s;

                    const Vector3 oN = frames[i].N;
                    const Vector3 oB = frames[i].B;
                    frames[i].N = oN * c_total + oB * s_total;
                    frames[i].B = oB * c_total - oN * s_total;
                }
            }

            frames[segs] = frames[0];

            const float invQ = (qScale_ > 1e-6f)
                                   ? fastReciprocal(qScale_)
                                   : 1.0f;
            const float invTS = fastReciprocal(static_cast<float>(tubeSegs));

            const auto makeRow = [&](uint8_t i, Vertex *row) {
                const float u = static_cast<float>(i) * invS * uvScaleU;
                for (uint8_t j = 0; j <= tubeSegs; ++j)
                    row[j] = detail::tubeVertex(path[i], frames[i], cosC[j], sinC[j], tubeRadius, invQ, u,
                                                static_cast<float>(j) * invTS * uvScaleV);
            };

            buildStream([&](MeshStream &s) { detail::sweepRows(s, buf.rows, pitch, segs, tubeSegs, makeRow); });
            memFree(block);

            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), 3.55f * scale);
        }
    };
}
