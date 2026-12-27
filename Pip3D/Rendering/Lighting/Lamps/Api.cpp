#include "Rendering/Lighting/Lamps/Lamps.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace detail
    {
        LampsDraw g_lampsDraw = nullptr;
    }

    int Renderer::addLamp(const Vector3 &pos, const Color &color, float range, float intensity)
    {
        if (range <= 0.0f)
            return -1;
        Lamp l;
        l.position = pos;
        l.color = color;
        l.range = range;
        l.intensity = intensity;
        lamps_.push_back(l);
        return static_cast<int>(lamps_.size() - 1);
    }

    int Renderer::addSpot(const Vector3 &pos, const Vector3 &dir, const Color &color, float range,
                          float angleDeg, float intensity, float beam)
    {
        const int id = addLamp(pos, color, range, intensity);
        if (id >= 0)
        {
            Lamp &l = lamps_[id];
            l.direction = dir;
            l.angle = angleDeg;
            l.beam = beam;
        }
        return id;
    }

    int Renderer::addWindow(const Vector3 &corner, const Vector3 &sideA, const Vector3 &sideB, const Vector3 &dir,
                            const Color &color, float range, float intensity, float beam)
    {
        const int id = addLamp(corner, color, range, intensity);
        if (id >= 0)
        {
            Lamp &l = lamps_[id];
            l.sideA = sideA;
            l.sideB = sideB;
            l.direction = dir;
            l.beam = beam;
        }
        return id;
    }

    Lamp *Renderer::getLamp(int id)
    {
        if (id < 0 || id >= static_cast<int>(lamps_.size()))
            return nullptr;
        return &lamps_[id];
    }

    void Renderer::removeLamp(int id)
    {
        if (id < 0 || id >= static_cast<int>(lamps_.size()))
            return;
        lamps_.erase(static_cast<size_t>(id));
    }

    void Renderer::clearLamps()
    {
        lamps_.clear();
        detail::releaseLamps();
    }

    void Renderer::setLamps(bool on)
    {
        lampsEnabled_ = on;
        if (on)
            detail::g_lampsDraw = &detail::drawLamps;
        else
            detail::releaseLamps();
    }

    void Renderer::applyLamps()
    {
        if (!lampsEnabled_ || !detail::g_lampsDraw)
            return;
        glow_.collectLamps(*this);
        const int own = static_cast<int>(lamps_.size());
        const int fromGlow = glow_.lampCount();
        if (own + fromGlow == 0)
            return;

        clearPendingBandBackground();
        const Camera &cam = camera_;
        if (own)
            detail::g_lampsDraw(frameBuffer_.getBuffer(), zBuffer_.data(), projector_,
                                cam.zNear, cam.zFar, lamps_.data(), own, lampAlbedo_, lampClock_);
        if (fromGlow)
            detail::g_lampsDraw(frameBuffer_.getBuffer(), zBuffer_.data(), projector_,
                                cam.zNear, cam.zFar, glow_.lamps(), fromGlow, lampAlbedo_, lampClock_);
    }
}
