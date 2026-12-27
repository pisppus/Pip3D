#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class Torus : public Mesh
    {
    public:
        Torus(float majorRadius = 1.0f, float minorRadius = 0.3f,
              uint8_t segments = 16, uint8_t tubeSegments = 8,
              float uvScaleU = 1.0f, float uvScaleV = 1.0f)
            : Mesh(true, true)
        {
            bindDeleter<Torus>();
            const uint8_t segs = (segments == 0) ? 3 : (segments > 64 ? 64 : segments);
            const uint8_t tubeSegs = (tubeSegments == 0) ? 3 : (tubeSegments > 64 ? 64 : tubeSegments);

            const float size = (majorRadius + minorRadius) * 2.0f;
            autoScale(size);

            const uint16_t pitch = tubeSegs + 1;
            detail::VertexRows buf(2u * pitch);
            if (unlikely(!buf.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Torus: alloc failed");
                return;
            }

            const float invHalfSize = fastReciprocal(majorRadius + minorRadius);
            const float scaleMajor = (majorRadius * invHalfSize) * 32767.0f;
            const float scaleMinor = (minorRadius * invHalfSize) * 32767.0f;

            const uint16_t majorBinStep = 65536 / segs;
            const uint16_t minorBinStep = 65536 / tubeSegs;

            float sinU[64], cosU[64];
            float sinV[64], cosV[64];
            for (uint8_t i = 0; i < segs; ++i)
                fastSinCosBin(static_cast<uint16_t>(i) * majorBinStep,
                              sinU[i], cosU[i]);
            for (uint8_t j = 0; j < tubeSegs; ++j)
                fastSinCosBin(static_cast<uint16_t>(j) * minorBinStep,
                              sinV[j], cosV[j]);

            const float invSegs = fastReciprocal(static_cast<float>(segs));
            const float invTubeSegs = fastReciprocal(static_cast<float>(tubeSegs));

            const auto makeRow = [&](uint8_t i, Vertex *row) {
                const uint8_t ii = (i == segs) ? 0 : i;
                const float cu = cosU[ii];
                const float su = sinU[ii];
                const float u = (i == segs)
                                    ? uvScaleU
                                    : static_cast<float>(i) * invSegs * uvScaleU;

                const float ringCenterX = scaleMajor * cu;
                const float ringCenterZ = scaleMajor * su;

                for (uint8_t j = 0; j <= tubeSegs; ++j)
                {
                    const uint8_t jj = (j == tubeSegs) ? 0 : j;
                    const float cv = cosV[jj];
                    const float sv = sinV[jj];
                    const float v = (j == tubeSegs)
                                        ? uvScaleV
                                        : static_cast<float>(j) * invTubeSegs * uvScaleV;

                    const float nx = cv * cu;
                    const float ny = sv;
                    const float nz = cv * su;

                    PackedNormal n;
                    n = PackedNormal(nx, ny, nz);

                    row[j] = Vertex(
                        static_cast<int16_t>(detail::quantRoundF(ringCenterX + scaleMinor * nx)),
                        static_cast<int16_t>(detail::quantRoundF(scaleMinor * ny)),
                        static_cast<int16_t>(detail::quantRoundF(ringCenterZ + scaleMinor * nz)),
                        n.data, u, v);
                }
            };

            buildStream([&](MeshStream &s) {
                detail::sweepRows(s, buf.rows, pitch, segs, tubeSegs, makeRow);
            });

            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), majorRadius + minorRadius);
        }
    };
}
