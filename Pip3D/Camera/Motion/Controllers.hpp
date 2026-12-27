#pragma once

#include "Camera/Camera.hpp"
#include "Core/Platform.hpp"

namespace pip3D
{
    class FreeCam
    {
    public:
        float rotSpeed = 90.0f;
        float moveSpeed = 5.0f;
        float stickDeadzone = 0.1f;
        bool fpsMode = false;

        explicit FreeCam(Camera &cam) : cam_(&cam) {}

        Camera &camera() const { return *cam_; }

        PIP3D_FORCE_INLINE void handleJoystick(float joyX, float joyY, float dt)
        {
            if (absf(joyX) > stickDeadzone || absf(joyY) > stickDeadzone)
                cam_->rotate(joyX * rotSpeed * dt, joyY * rotSpeed * dt);
        }

        PIP3D_FORCE_INLINE void handleButtons(bool fwd, bool back, bool left, bool right,
                                              bool up, bool down, float dt)
        {
            const float step = moveSpeed * dt;
            const float f = fwd ? step : (back ? -step : 0.0f);
            const float r = right ? step : (left ? -step : 0.0f);
            const float u = up ? step : (down ? -step : 0.0f);
            if (fpsMode)
                cam_->moveFlat(f, r, u);
            else
                cam_->move(f, r, u);
        }

        PIP3D_FORCE_INLINE void handleDPad(int8_t padX, int8_t padY, float dt)
        {
            if (padX == 0 && padY == 0)
                return;
            const float step = moveSpeed * dt;
            if (fpsMode)
                cam_->moveFlat(padY * step, padX * step);
            else
                cam_->move(padY * step, padX * step, 0.0f);
        }

        PIP3D_FORCE_INLINE void handleRotateButtons(bool rotLeft, bool rotRight,
                                                    bool rotUp, bool rotDown, float dt)
        {
            const float step = rotSpeed * dt;
            if (rotLeft || rotRight)
                cam_->rotate((rotRight ? 1.0f : -1.0f) * step, 0.0f);
            if (rotUp || rotDown)
                cam_->rotate(0.0f, (rotDown ? 1.0f : -1.0f) * step);
        }

    private:
        Camera *cam_;
    };

    class OrbitCam
    {
    public:
        Vector3 pivot = Vector3(0, 0, 0);
        float radius = 10.0f;
        float azimuth = 0.0f;
        float elevation = 0.0f;
        float zoomSpeed = 1.0f;
        float rotSpeed = 90.0f;
        float stickDeadzone = 0.1f;

        explicit OrbitCam(Camera &cam, const Vector3 &center = Vector3(0, 0, 0), float dist = 10.0f)
            : pivot(center), radius(dist), cam_(&cam)
        {
            apply();
        }

        Camera &camera() const { return *cam_; }

        PIP3D_FORCE_INLINE void setPivot(const Vector3 &p)
        {
            pivot = p;
            apply();
        }

        PIP3D_FORCE_INLINE void zoom(float amount)
        {
            radius = maxf(0.1f, radius + amount * zoomSpeed);
            apply();
        }

        PIP3D_FORCE_INLINE void handleJoystick(float joyX, float joyY, float dt)
        {
            if (absf(joyX) > stickDeadzone || absf(joyY) > stickDeadzone)
            {
                azimuth += joyX * rotSpeed * dt;
                elevation = clamp(elevation + joyY * rotSpeed * dt, -89.0f, 89.0f);
                apply();
            }
        }

        PIP3D_FORCE_INLINE void handleButtons(bool zoomIn, bool zoomOut, float dt)
        {
            if (zoomIn)
                zoom(dt);
            if (zoomOut)
                zoom(-dt);
        }

        PIP3D_FORCE_INLINE void apply() { cam_->orbit(pivot, radius, azimuth, elevation); }

    private:
        Camera *cam_;
    };

    class CameraBuilder
    {
    public:
        PIP3D_FORCE_INLINE CameraBuilder &at(const Vector3 &pos)
        {
            eye_ = pos;
            return *this;
        }
        PIP3D_FORCE_INLINE CameraBuilder &lookAt(const Vector3 &point)
        {
            target_ = point;
            return *this;
        }
        PIP3D_FORCE_INLINE CameraBuilder &withUp(const Vector3 &upVec)
        {
            up_ = upVec;
            return *this;
        }
        PIP3D_FORCE_INLINE CameraBuilder &frustum(float fovDeg = 60.0f, float n = 0.1f, float f = 100.0f)
        {
            fov_ = fovDeg;
            near_ = n;
            far_ = f;
            return *this;
        }

        PIP3D_FORCE_INLINE Camera build() const
        {
            Camera cam(eye_, target_, up_);
            cam.setFrustum(fov_, near_, far_);
            return cam;
        }

        PIP3D_FORCE_INLINE void applyTo(Camera &cam) const
        {
            cam.setPose(eye_, target_, up_);
            cam.setFrustum(fov_, near_, far_);
        }

    private:
        Vector3 eye_ = Vector3(0, 0, -5);
        Vector3 target_ = Vector3(0, 0, 0);
        Vector3 up_ = Vector3(0, 1, 0);
        float fov_ = 60.0f, near_ = 0.1f, far_ = 100.0f;
    };
}
