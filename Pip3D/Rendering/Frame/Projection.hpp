#pragma once

#include "Camera/Camera.hpp"
#include "Camera/Frustum.hpp"
#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Geometry/Format.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Math/Matrix.hpp"

namespace pip3D
{
    struct ScreenProjector
    {
        float ax = 0, ay = 0, az = 0, atx = 0;
        float bx = 0, by = 0, bz = 0, bty = 0;
        float wx = 0, wy = 0, wz = 0, wtx = 0;
        float centerX = 0, centerY = 0;
        float wScale = 1;

        PIP3D_FORCE_INLINE Vector3 project(float x, float y, float z) const
        {
            const float w = wx * x + wy * y + wz * z + wtx;
            const float invW = fastReciprocal(w);
            return Vector3((ax * x + ay * y + az * z + atx) * invW + centerX,
                           (bx * x + by * y + bz * z + bty) * invW + centerY,
                           wScale * invW);
        }

        PIP3D_FORCE_INLINE Vector3 project(const Vector3 &v) const { return project(v.x, v.y, v.z); }
        static void compose(const ScreenProjector &fp, const AffineMatrix &w, ScreenProjector &out)
        {
            const float *m = w.m;
            out.ax = fp.ax * m[0] + fp.ay * m[1] + fp.az * m[2];
            out.ay = fp.ax * m[3] + fp.ay * m[4] + fp.az * m[5];
            out.az = fp.ax * m[6] + fp.ay * m[7] + fp.az * m[8];
            out.atx = fp.ax * w.pos.x + fp.ay * w.pos.y + fp.az * w.pos.z + fp.atx;

            out.bx = fp.bx * m[0] + fp.by * m[1] + fp.bz * m[2];
            out.by = fp.bx * m[3] + fp.by * m[4] + fp.bz * m[5];
            out.bz = fp.bx * m[6] + fp.by * m[7] + fp.bz * m[8];
            out.bty = fp.bx * w.pos.x + fp.by * w.pos.y + fp.bz * w.pos.z + fp.bty;

            out.wx = fp.wx * m[0] + fp.wy * m[1] + fp.wz * m[2];
            out.wy = fp.wx * m[3] + fp.wy * m[4] + fp.wz * m[5];
            out.wz = fp.wx * m[6] + fp.wy * m[7] + fp.wz * m[8];
            out.wtx = fp.wx * w.pos.x + fp.wy * w.pos.y + fp.wz * w.pos.z + fp.wtx;

            out.centerX = fp.centerX;
            out.centerY = fp.centerY;
            out.wScale = fp.wScale;
        }
    };

    struct ChunkProjector : ScreenProjector
    {
        static void composeChunk(const ScreenProjector &p, float baseX, float baseY, float baseZ, float k, ChunkProjector &out)
        {
            out.ax = p.ax * k;
            out.ay = p.ay * k;
            out.az = p.az * k;
            out.atx = p.ax * baseX + p.ay * baseY + p.az * baseZ + p.atx;

            out.bx = p.bx * k;
            out.by = p.by * k;
            out.bz = p.bz * k;
            out.bty = p.bx * baseX + p.by * baseY + p.bz * baseZ + p.bty;

            out.wx = p.wx * k;
            out.wy = p.wy * k;
            out.wz = p.wz * k;
            out.wtx = p.wx * baseX + p.wy * baseY + p.wz * baseZ + p.wtx;

            out.centerX = p.centerX;
            out.centerY = p.centerY;
            out.wScale = p.wScale;
        }

        using ScreenProjector::project;
        PIP3D_FORCE_INLINE Vector3 project(const uint8_t *rec, uint32_t recSize) const
        {
            float qx, qy, qz;
            detail::chunkRecord(rec, recSize, qx, qy, qz);
            return project(qx, qy, qz);
        }
    };

    namespace detail
    {
        inline void buildScreenProjector(ScreenProjector &out, const CameraBasis &basis, const Vector3 &eye, float fovDegrees, float aspect,
                                         const Viewport &viewport, float wBufferScale)
        {
            float sinHalf, cosHalf;
            fastSinCos(fovDegrees * 0.5f * kDegToRad, sinHalf, cosHalf);
            const float f = cosHalf * fastReciprocal(sinHalf);

            const float tx = -basis.rowX.dot(eye);
            const float ty = -basis.rowY.dot(eye);
            const float tz = -basis.rowZ.dot(eye);

            const float halfW = static_cast<float>(viewport.width) * 0.5f;
            const float halfH = static_cast<float>(viewport.height) * 0.5f;

            const float axK = f * fastReciprocal(aspect) * halfW;
            out.ax = axK * basis.rowX.x;
            out.ay = axK * basis.rowX.y;
            out.az = axK * basis.rowX.z;
            out.atx = axK * tx;

            const float bxK = -f * halfH;
            out.bx = bxK * basis.rowY.x;
            out.by = bxK * basis.rowY.y;
            out.bz = bxK * basis.rowY.z;
            out.bty = bxK * ty;

            out.wx = -basis.rowZ.x;
            out.wy = -basis.rowZ.y;
            out.wz = -basis.rowZ.z;
            out.wtx = -tz;

            out.centerX = halfW + static_cast<float>(viewport.x);
            out.centerY = halfH + static_cast<float>(viewport.y);
            out.wScale = wBufferScale;
        }

        inline void extractFrustum(Frustum &out, const CameraBasis &basis, const Vector3 &eye, float fovDegrees, float aspect, float zNear,
                                   float zFar)
        {
            float sinHalf, cosHalf;
            fastSinCos(fovDegrees * 0.5f * kDegToRad, sinHalf, cosHalf);
            const float f = cosHalf * fastReciprocal(sinHalf);
            const float kx = f * fastReciprocal(aspect);

            const float tx = -basis.rowX.dot(eye);
            const float ty = -basis.rowY.dot(eye);
            const float tz = -basis.rowZ.dot(eye);

            const float fwdX = -basis.rowZ.x;
            const float fwdY = -basis.rowZ.y;
            const float fwdZ = -basis.rowZ.z;
            const float dFwd = -tz;

            const float invSideH = fastInvSqrt(1.0f + kx * kx);
            const float invSideV = fastInvSqrt(1.0f + f * f);

            {
                FrustumPlane &pl = out.plane(Frustum::PLANE_LEFT);
                pl.n = Vector3((fwdX + kx * basis.rowX.x) * invSideH, (fwdY + kx * basis.rowX.y) * invSideH, (fwdZ + kx * basis.rowX.z) * invSideH);
                pl.d = (dFwd + kx * tx) * invSideH;
            }
            {
                FrustumPlane &pl = out.plane(Frustum::PLANE_RIGHT);
                pl.n = Vector3((fwdX - kx * basis.rowX.x) * invSideH, (fwdY - kx * basis.rowX.y) * invSideH, (fwdZ - kx * basis.rowX.z) * invSideH);
                pl.d = (dFwd - kx * tx) * invSideH;
            }
            {
                FrustumPlane &pl = out.plane(Frustum::PLANE_TOP);
                pl.n = Vector3((fwdX - f * basis.rowY.x) * invSideV, (fwdY - f * basis.rowY.y) * invSideV, (fwdZ - f * basis.rowY.z) * invSideV);
                pl.d = (dFwd - f * ty) * invSideV;
            }
            {
                FrustumPlane &pl = out.plane(Frustum::PLANE_BOTTOM);
                pl.n = Vector3((fwdX + f * basis.rowY.x) * invSideV, (fwdY + f * basis.rowY.y) * invSideV, (fwdZ + f * basis.rowY.z) * invSideV);
                pl.d = (dFwd + f * ty) * invSideV;
            }

            out.plane(Frustum::PLANE_NEAR).n = Vector3(fwdX, fwdY, fwdZ);
            out.plane(Frustum::PLANE_NEAR).d = dFwd - zNear;
            out.plane(Frustum::PLANE_FAR).n = Vector3(-fwdX, -fwdY, -fwdZ);
            out.plane(Frustum::PLANE_FAR).d = -dFwd + zFar;
        }

        inline bool updateProjection(Camera &camera, const Viewport &viewport, ScreenProjector &projector, Frustum &frustum,
                                     bool &projectionDirty, float wBufferScale)
        {
            if (!projectionDirty && !CameraAccess::viewDirty(camera) && !CameraAccess::projDirty(camera))
                return false;

            const float aspect = static_cast<float>(viewport.width) * fastReciprocal(static_cast<float>(viewport.height));
            const CameraBasis &basis = CameraAccess::axes(camera);
            const Vector3 &eye = CameraAccess::eye(camera);
            buildScreenProjector(projector, basis, eye, camera.fovY, aspect, viewport, wBufferScale);
            extractFrustum(frustum, basis, eye, camera.fovY, aspect, camera.zNear, camera.zFar);
            projectionDirty = false;
            CameraAccess::clearStale(camera);
            return true;
        }
    }
}
