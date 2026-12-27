#pragma once

#include "Camera/Camera.hpp"

namespace pip3D
{
    struct CameraKeyframe
    {
        Vector3 position;
        Vector3 target;
        float fov;
        float duration;
        CameraAnimationType type;
        Vector3 up;

        CameraKeyframe(const Vector3 &pos = Vector3(),
                       const Vector3 &tgt = Vector3(),
                       float fovDegrees = 60.0f,
                       float dur = 1.0f,
                       CameraAnimationType t = SMOOTH,
                       const Vector3 &upVec = Vector3(0.0f, 1.0f, 0.0f))
            : position(pos), target(tgt), fov(fovDegrees), duration(dur), type(t), up(upVec)
        {
        }
    };

    class CameraTimeline
    {
        const CameraKeyframe *keys;
        int16_t count;
        int16_t currentSegment;
        bool repeat;
        bool playing;

    public:
        CameraTimeline()
            : keys(nullptr), count(0), currentSegment(-1), repeat(false), playing(false)
        {
        }

        void setTrack(const CameraKeyframe *k, int n, bool looped = false)
        {
            keys = k;
            count = static_cast<int16_t>(n);
            repeat = looped;
            currentSegment = -1;
            playing = false;
        }

        void start(Camera &cam)
        {
            if (!keys || count < 2)
            {
                if (keys && count == 1)
                    applyKey(cam, keys[0]);
                playing = false;
                return;
            }
            currentSegment = 0;
            applyKey(cam, keys[0]);
            setupAnim(cam, keys[0], keys[1]);
            playing = true;

            int budget = count;
            while (playing && !cam.isAnimating() && budget-- > 0)
                next(cam);
        }

        PIP3D_FORCE_INLINE bool update(Camera &cam, float dt)
        {
            if (!playing)
                return false;

            cam.updateAnim(dt);

            int budget = count;
            while (playing && !cam.isAnimating() && budget-- > 0)
                next(cam);
            const bool finished = !playing;
            return finished;
        }

        PIP3D_FORCE_INLINE bool isPlaying() const { return playing; }

        void stop() { playing = false; }

    private:
        PIP3D_FORCE_INLINE static void applyKey(Camera &cam, const CameraKeyframe &k)
        {
            cam.eye = k.position;
            cam.target = k.target;
            cam.up = k.up;
            cam.fovY = k.fov;
            cam.markDirty();
        }

        PIP3D_FORCE_INLINE static void setupAnim(Camera &cam, const CameraKeyframe &from, const CameraKeyframe &to)
        {
            if (from.duration > 0.0f)
            {
                cam.anim.begin(from.position, from.target, from.up, from.fov,
                               to.position, to.target, to.up, to.fov,
                               from.duration, from.type);
            }
            else
            {
                cam.anim.stop();
            }
        }

        PIP3D_FORCE_INLINE void next(Camera &cam)
        {
            ++currentSegment;
            if (currentSegment >= count - 1)
            {
                if (!repeat)
                {
                    applyKey(cam, keys[count - 1]);
                    playing = false;
                    return;
                }
                currentSegment = 0;
                applyKey(cam, keys[0]);
            }
            else
            {
                applyKey(cam, keys[currentSegment]);
            }
            setupAnim(cam, keys[currentSegment], keys[currentSegment + 1]);
        }
    };
}
