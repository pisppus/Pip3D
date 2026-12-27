#pragma once

#include "Geometry/Mesh.hpp"
#include "Geometry/Primitives/Shared.hpp"
#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"

namespace pip3D
{
    class Sphere : public Mesh
    {
    private:
        static constexpr uint16_t icoFaces(uint8_t subdivisions)
        {
            return 20u << (2 * subdivisions);
        }

        static constexpr uint16_t icoVerts(uint8_t subdivisions)
        {
            return (10u << (2 * subdivisions)) + 2u;
        }

        static PIP3D_FORCE_INLINE float atan2Approx(float y, float x)
        {
            const float ax = absf(x);
            const float ay = absf(y);
            const float mx = (ax > ay) ? ax : ay;
            const float mn = (ax > ay) ? ay : ax;
            if (mx <= 0.0f)
                return 0.0f;

            float a = mn * fastReciprocal(mx);
            const float s = a * a;
            float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;

            if (ay > ax)
                r = 1.5707963267948966f - r;
            if (x < 0.0f)
                r = 3.1415926535897932f - r;
            if (y < 0.0f)
                r = -r;
            return r;
        }

        static PIP3D_FORCE_INLINE float asinApprox(float y)
        {
            const float yy = clamp(y, -1.0f, 1.0f);
            const float c = 1.0f - yy * yy;
            const float z = c > 1e-12f ? c * fastInvSqrt(c) : 0.0f;
            return atan2Approx(yy, z);
        }

        static PIP3D_FORCE_INLINE void computeUV(const Vertex &v, float &u, float &vv)
        {
            constexpr float invMaxVal = 1.0f / 32767.0f;
            const float x = static_cast<float>(v.px) * invMaxVal;
            const float y = static_cast<float>(v.py) * invMaxVal;
            const float z = static_cast<float>(v.pz) * invMaxVal;
            u = 0.5f - atan2Approx(z, x) * (1.0f / kTwoPi);
            vv = 0.5f - asinApprox(y) * (1.0f / kPi);
        }

    public:
        Sphere(float radius = 1.0f, uint8_t quality = 8)
            : Mesh(true, true)
        {
            bindDeleter<Sphere>();
            autoScale(radius * 2.0f);

            const uint8_t subdivisions = quality <= 8 ? 1 : (quality <= 16 ? 2 : 3);
            const uint16_t vertCap = icoVerts(subdivisions) + 64;

            detail::MeshTemp temp(vertCap, icoFaces(subdivisions));
            if (unlikely(!temp.ok()))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Sphere: alloc failed");
                return;
            }
            Vertex *verts = temp.verts;
            Face16 *faces = temp.faces;

            const uint16_t tableSlots = static_cast<uint16_t>(64u << (2 * (subdivisions - 1)));
            const uint32_t stageFaces = icoFaces(subdivisions - 1);
            const size_t keysBytes = static_cast<size_t>(tableSlots) * sizeof(uint32_t);
            const size_t valsBytes = static_cast<size_t>(tableSlots) * sizeof(uint16_t);
            const size_t stageBytes = static_cast<size_t>(stageFaces) * sizeof(Face16);
            uint32_t *edgeKeys = nullptr;
            uint16_t *edgeVals = nullptr;
            Face16 *stagedFaces = nullptr;
            uint8_t *scratch = static_cast<uint8_t *>(memAlloc(keysBytes + valsBytes + stageBytes, 4));
            if (unlikely(!scratch))
            {
                LOGE(::pip3D::LOG_MODULE_RESOURCES, "Sphere: scratch alloc failed");
                return;
            }
            edgeKeys = reinterpret_cast<uint32_t *>(scratch);
            edgeVals = reinterpret_cast<uint16_t *>(scratch + keysBytes);
            stagedFaces = reinterpret_cast<Face16 *>(scratch + keysBytes + valsBytes);

            constexpr float A = 0.525731112119f * 32767.0f;
            constexpr float B = 0.850650808352f * 32767.0f;

            const Vector3 baseVerts[12] = {
                {-A, B, 0},
                {A, B, 0},
                {-A, -B, 0},
                {A, -B, 0},
                {0, -A, B},
                {0, A, B},
                {0, -A, -B},
                {0, A, -B},
                {B, 0, -A},
                {B, 0, A},
                {-B, 0, -A},
                {-B, 0, A},
            };

            uint16_t vCount = 0;
            for (int i = 0; i < 12; ++i)
            {
                Vertex &v = verts[vCount++];
                v.px = static_cast<int16_t>(baseVerts[i].x);
                v.py = static_cast<int16_t>(baseVerts[i].y);
                v.pz = static_cast<int16_t>(baseVerts[i].z);
                v.normal = PackedNormal(baseVerts[i].x, baseVerts[i].y, baseVerts[i].z);
            }

            static constexpr Face16 baseFaces[20] = {
                {0, 11, 5},
                {0, 5, 1},
                {0, 1, 7},
                {0, 7, 10},
                {0, 10, 11},
                {1, 5, 9},
                {5, 11, 4},
                {11, 10, 2},
                {10, 7, 6},
                {7, 1, 8},
                {3, 9, 4},
                {3, 4, 2},
                {3, 2, 6},
                {3, 6, 8},
                {3, 8, 9},
                {4, 9, 5},
                {2, 4, 11},
                {6, 2, 10},
                {8, 6, 7},
                {9, 8, 1},
            };

            uint16_t fCount = 20;
            memcpy(faces, baseFaces, 20 * sizeof(Face16));

            constexpr float kInv32767 = 1.0f / 32767.0f;
            constexpr uint32_t kEmptyKey = 0xFFFFFFFFu;

            for (uint8_t s = 1; s <= subdivisions; ++s)
            {
                const uint16_t oldFCount = fCount;
                memcpy(stagedFaces, faces, static_cast<size_t>(oldFCount) * sizeof(Face16));

                memset(edgeKeys, 0xFF, keysBytes);
                const uint16_t mask = tableSlots - 1;

                fCount = 0;
                for (uint16_t i = 0; i < oldFCount; ++i)
                {
                    const uint16_t corner[3] = {stagedFaces[i].v0, stagedFaces[i].v1, stagedFaces[i].v2};
                    uint16_t mid[3];

                    for (int k = 0; k < 3; ++k)
                    {
                        uint16_t v0 = corner[k];
                        uint16_t v1 = corner[(k + 1) % 3];
                        if (v0 > v1)
                        {
                            const uint16_t tmp = v0;
                            v0 = v1;
                            v1 = tmp;
                        }

                        const uint32_t key = (static_cast<uint32_t>(v0) << 16) | v1;
                        uint16_t slot = static_cast<uint16_t>(
                            (key * 0x9E3779B1u >> 16) & mask);

                        uint16_t newIdx = 0xFFFF;
                        while (edgeKeys[slot] != kEmptyKey)
                        {
                            if (edgeKeys[slot] == key)
                            {
                                newIdx = edgeVals[slot];
                                break;
                            }
                            slot = (slot + 1) & mask;
                        }

                        if (newIdx == 0xFFFF)
                        {
                            const float x = static_cast<float>(verts[v0].px + verts[v1].px);
                            const float y = static_cast<float>(verts[v0].py + verts[v1].py);
                            const float z = static_cast<float>(verts[v0].pz + verts[v1].pz);
                            const float lenSq = x * x + y * y + z * z;
                            const float invLenScaled = 32767.0f * fastInvSqrt(lenSq);

                            newIdx = vCount++;
                            const int16_t px = static_cast<int16_t>(x * invLenScaled);
                            const int16_t py = static_cast<int16_t>(y * invLenScaled);
                            const int16_t pz = static_cast<int16_t>(z * invLenScaled);

                            verts[newIdx].px = px;
                            verts[newIdx].py = py;
                            verts[newIdx].pz = pz;
                            verts[newIdx].normal = PackedNormal(static_cast<float>(px) * kInv32767,
                                                                static_cast<float>(py) * kInv32767,
                                                                static_cast<float>(pz) * kInv32767);

                            edgeKeys[slot] = key;
                            edgeVals[slot] = newIdx;
                        }

                        mid[k] = newIdx;
                    }

                    faces[fCount++] = Face16(corner[0], mid[0], mid[2]);
                    faces[fCount++] = Face16(corner[1], mid[1], mid[0]);
                    faces[fCount++] = Face16(corner[2], mid[2], mid[1]);
                    faces[fCount++] = Face16(mid[0], mid[1], mid[2]);
                }
            }

            memFree(scratch);

            for (uint16_t i = 0; i < vCount; ++i)
                computeUV(verts[i], verts[i].tu, verts[i].tv);

            const uint16_t originalVCount = vCount;
            uint16_t *seamMap = static_cast<uint16_t *>(memAlloc(vertCap * sizeof(uint16_t), 4));
            if (seamMap)
                memset(seamMap, 0, vertCap * sizeof(uint16_t));

            constexpr int16_t poleThreshold = static_cast<int16_t>(32767.0f * 0.998f);

            for (uint16_t i = 0; i < fCount; ++i)
            {
                Face16 &f = faces[i];

                const float u0 = verts[f.v0].tu;
                const float u1 = verts[f.v1].tu;
                const float u2 = verts[f.v2].tu;

                if (absf(u0 - u1) > 0.5f || absf(u1 - u2) > 0.5f || absf(u2 - u0) > 0.5f)
                {
                    uint16_t *const idxPtrs[3] = {&f.v0, &f.v1, &f.v2};
                    for (int c = 0; c < 3; ++c)
                    {
                        uint16_t idx = *idxPtrs[c];
                        if (idx >= originalVCount)
                            continue;
                        if (seamMap && seamMap[idx] != 0)
                        {
                            *idxPtrs[c] = seamMap[idx];
                            continue;
                        }
                        if (verts[idx].tu >= 0.25f)
                            continue;
                        if (vCount >= vertCap)
                            continue;

                        const uint16_t newIdx = vCount++;
                        verts[newIdx] = verts[idx];
                        verts[newIdx].tu = verts[idx].tu + 1.0f;
                        if (seamMap)
                            seamMap[idx] = newIdx;
                        *idxPtrs[c] = newIdx;
                    }
                }

                const float cu0 = verts[f.v0].tu;
                const float cu1 = verts[f.v1].tu;
                const float cu2 = verts[f.v2].tu;

                int poleCorner = -1;
                if (verts[f.v0].py >= poleThreshold || verts[f.v0].py <= -poleThreshold)
                    poleCorner = 0;
                else if (verts[f.v1].py >= poleThreshold || verts[f.v1].py <= -poleThreshold)
                    poleCorner = 1;
                else if (verts[f.v2].py >= poleThreshold || verts[f.v2].py <= -poleThreshold)
                    poleCorner = 2;

                if (poleCorner >= 0 && vCount < vertCap)
                {
                    uint16_t poleIdx;
                    float avgU;
                    if (poleCorner == 0)
                    {
                        poleIdx = f.v0;
                        avgU = (cu1 + cu2) * 0.5f;
                    }
                    else if (poleCorner == 1)
                    {
                        poleIdx = f.v1;
                        avgU = (cu0 + cu2) * 0.5f;
                    }
                    else
                    {
                        poleIdx = f.v2;
                        avgU = (cu0 + cu1) * 0.5f;
                    }

                    const uint16_t newIdx = vCount++;
                    verts[newIdx] = verts[poleIdx];
                    verts[newIdx].tu = avgU;
                    if (poleCorner == 0)
                        f.v0 = newIdx;
                    else if (poleCorner == 1)
                        f.v1 = newIdx;
                    else
                        f.v2 = newIdx;
                }
            }

            memFree(seamMap);
            build(verts, vCount, faces, fCount);
            finalizeBounds(Vector3(0.0f, 0.0f, 0.0f), radius);
        }
    };
}
