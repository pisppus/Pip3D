#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

#include <Audio.hpp>
#include <Platform.hpp>

#include "Audio/Reverb.hpp"
#include "Camera/Camera.hpp"
#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Shapes.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct Sound
    {
        const uint8_t *data;
        size_t size;
    };

    [[nodiscard]] inline pipcore::Audio *audio() noexcept
    {
#if PIPCORE_ENABLE_AUDIO
        pipcore::Platform *p = pipcore::GetPlatform();
        return p ? p->audio() : nullptr;
#else
        return nullptr;
#endif
    }

    namespace detail::mixer
    {
        inline pipcore::SoundHandle play(pipcore::Audio *a, const Sound &c, uint16_t gl, uint16_t gr, pipcore::Bus bus, uint8_t priority) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            return a->play(c.data, c.size, 1.0f, gl, gr, bus, priority);
#else
            (void)a, (void)c, (void)gl, (void)gr, (void)bus, (void)priority;
            return {};
#endif
        }
        inline void stop(pipcore::Audio *a, pipcore::SoundHandle h) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            a->stop(h);
#else
            (void)a, (void)h;
#endif
        }
        inline void pause(pipcore::Audio *a, pipcore::SoundHandle h) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            a->pause(h);
#else
            (void)a, (void)h;
#endif
        }
        inline void resume(pipcore::Audio *a, pipcore::SoundHandle h) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            a->resume(h);
#else
            (void)a, (void)h;
#endif
        }
        inline void gains(pipcore::Audio *a, pipcore::SoundHandle h, uint16_t gl, uint16_t gr) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            a->setVoiceGains(h, gl, gr);
#else
            (void)a, (void)h, (void)gl, (void)gr;
#endif
        }
        inline void hook(pipcore::Audio *a, pipcore::Audio::MixHook fn, void *user) noexcept
        {
#if PIPCORE_ENABLE_AUDIO
            a->setMixHook(fn, user);
#else
            (void)a, (void)fn, (void)user;
#endif
        }
    }

    struct SoundOpts
    {
        float volume = 1.0f;
        float refDistance = 4.0f;
        float maxDistance = 40.0f;
        float rolloff = 1.0f;
        pipcore::Bus bus = pipcore::Bus::SFX;
        uint8_t priority = 5;
    };

    enum Room : uint8_t
    {
        Off,
        Small,
        Medium,
        Hall,
        Cave,
        Auto
    };
    using pipcore::Bus;
    using enum pipcore::Bus;

    class SpatialAudio
    {
    public:
        void bindPhysics(const RayCaster *w) noexcept { _physics = w; }
        pipcore::SoundHandle play(const Sound &c, const Vector3 &pos, const SoundOpts &o = {}) noexcept
        {
            return start(c, true, pos, o, o.volume);
        }

        pipcore::SoundHandle play(const Sound &c, float volume = 1.0f, pipcore::Bus bus = pipcore::Bus::UI) noexcept
        {
            SoundOpts o;
            o.bus = bus;
            return start(c, false, Vector3(0.0f, 0.0f, 0.0f), o, volume);
        }

        pipcore::SoundHandle music(const Sound &c, float fade = 1.5f, float volume = 1.0f) noexcept
        {
            if (c.data == _musicData && playing(_music))
                return _music;
            if (!ready())
                return {};
            const pipcore::SoundHandle old = _music;
            stop(old, fade);
            SoundOpts o;
            o.bus = pipcore::Bus::MUSIC;
            o.priority = 9;
            const float v0 = fade > 0.0f ? 0.0f : volume;
            pipcore::SoundHandle h = start(c, false, Vector3(0.0f, 0.0f, 0.0f), o, v0);
            if (h.id == 0 && old.id != 0)
            {
                stop(old);
                h = start(c, false, Vector3(0.0f, 0.0f, 0.0f), o, v0);
            }
            if (h.id != 0 && fade > 0.0f)
                this->fade(h, volume, fade);
            _music = h;
            _musicData = h.id != 0 ? c.data : nullptr;
            return h;
        }

        void stopMusic(float fade = 1.5f) noexcept
        {
            stop(_music, fade);
            _music = {};
            _musicData = nullptr;
        }

        void stop(pipcore::SoundHandle h, float fade = 0.0f) noexcept
        {
            if (h.id == 0)
                return;
            Source *s = find(h);
            if (s && fade > 0.0f && !s->paused)
            {
                this->fade(h, 0.0f, fade);
                s->stopAtEnd = true;
                return;
            }
            if (pipcore::Audio *a = ready())
                detail::mixer::stop(a, h);
            if (s)
                s->used = false;
        }

        void pause(pipcore::SoundHandle h) noexcept
        {
            Source *s = find(h);
            pipcore::Audio *a = ready();
            if (!s || !a || s->paused)
                return;
            detail::mixer::pause(a, h);
            s->paused = true;
            if (s->endMs != 0)
                s->endMs = remaining(s->endMs);
        }

        void resume(pipcore::SoundHandle h) noexcept
        {
            Source *s = find(h);
            pipcore::Audio *a = ready();
            if (!s || !a || !s->paused)
                return;
            detail::mixer::resume(a, h);
            s->paused = false;
            if (s->endMs != 0)
                s->endMs += nowMs();
        }

        void move(pipcore::SoundHandle h, const Vector3 &pos) noexcept
        {
            if (Source *s = find(h))
                s->pos = pos;
        }

        void volume(pipcore::SoundHandle h, float v) noexcept
        {
            Source *s = find(h);
            if (!s)
                return;
            s->vol = v;
            s->rate = 0.0f;
            if (pipcore::Audio *a = ready())
                apply(*s, *a);
        }

        void fade(pipcore::SoundHandle h, float to, float seconds) noexcept
        {
            Source *s = find(h);
            if (!s)
                return;
            if (seconds <= 0.0f)
            {
                volume(h, to);
                return;
            }
            s->to = to;
            s->rate = (to - s->vol) / (seconds * 1000.0f);
            s->stopAtEnd = false;
        }

        [[nodiscard]] bool playing(pipcore::SoundHandle h) noexcept
        {
            const Source *s = find(h);
            return s && (s->paused || s->endMs == 0 || static_cast<int32_t>(nowMs() - s->endMs) <= 0);
        }

        void update(const Camera &cam) noexcept
        {
            _pos = cam.eye;
            _fwd = cam.forward();
            _right = cam.right();
            pipcore::Audio *a = ready();
            if (!a)
                return;

            const uint32_t now = nowMs();
            const float dt = _last == 0 ? 0.0f : static_cast<float>(now - _last);
            _last = now;
            if (_src)
                for (size_t i = 0; i < kSources; ++i)
                {
                    Source &s = _src[i];
                    if (!s.used)
                        continue;
                    if (!s.paused && s.endMs != 0 && static_cast<int32_t>(now - s.endMs) > 0)
                    {
                        s.used = false;
                        continue;
                    }
                    bool moved = s.at;
                    if (s.rate != 0.0f)
                    {
                        s.vol += s.rate * dt;
                        if (s.rate > 0.0f ? s.vol >= s.to : s.vol <= s.to)
                        {
                            s.vol = s.to;
                            s.rate = 0.0f;
                            if (s.stopAtEnd)
                            {
                                detail::mixer::stop(a, s.h);
                                s.used = false;
                                continue;
                            }
                        }
                        moved = true;
                    }
                    if (moved)
                        apply(s, *a);
                }
            if (_auto)
                probe();
            else if (_release && _reverb.idle())
            {
                _reverb.release();
                _release = false;
            }
        }

        void room(Room r) noexcept
        {
            if (!ready())
                return;
            _auto = (r == Room::Auto);
            _probeIdx = 0;
            _open = 0;
            _closed = false;
            _release = (r == Room::Off);
            switch (r)
            {
            case Room::Small:
                _reverb.set(0.45f, 0.5f, 0.20f, 0.3f);
                break;
            case Room::Medium:
                _reverb.set(0.9f, 0.45f, 0.22f, 0.5f);
                break;
            case Room::Hall:
                _reverb.set(2.0f, 0.35f, 0.25f, 0.8f);
                break;
            case Room::Cave:
                _reverb.set(3.8f, 0.25f, 0.30f, 1.0f);
                break;
            default:
                _reverb.off();
                break;
            }
        }

        void reverb(float t60, float wet = 0.25f, float damp = 0.4f, float size = 0.5f) noexcept
        {
            if (!ready())
                return;
            _auto = false;
            _release = wet <= 0.0f;
            _reverb.set(t60, damp, wet, size);
        }

        void absorption(float alpha) noexcept { _alpha = clamp(alpha, 0.01f, 1.0f); }

    private:
        static constexpr size_t kSources = 16;
        static constexpr uint8_t kRays = 10;
        static constexpr uint8_t kRaysPerUpdate = 2;
        static constexpr float kRayMax = 60.0f;
        static constexpr float kBleed = 0.10f;
        static constexpr float kBackCut = 0.15f;
        static constexpr Vector3 kDirs[kRays] = {
            Vector3(1.0f, 0.0f, 0.0f), Vector3(-1.0f, 0.0f, 0.0f),
            Vector3(0.0f, 1.0f, 0.0f), Vector3(0.0f, -1.0f, 0.0f),
            Vector3(0.0f, 0.0f, 1.0f), Vector3(0.0f, 0.0f, -1.0f),
            Vector3(0.70710678f, 0.0f, 0.70710678f), Vector3(-0.70710678f, 0.0f, 0.70710678f),
            Vector3(0.70710678f, 0.0f, -0.70710678f), Vector3(-0.70710678f, 0.0f, -0.70710678f)};

        struct Source
        {
            pipcore::SoundHandle h;
            uint16_t lastL = 0xFFFF, lastR = 0xFFFF;
            Vector3 pos;
            float vol = 1.0f, ref = 4.0f, max = 40.0f, roll = 1.0f;
            float to = 0.0f, rate = 0.0f;
            uint32_t endMs = 0;
            bool used = false, at = false, paused = false, stopAtEnd = false;
        };

        Source *_src = nullptr;
        const RayCaster *_physics = nullptr;
        const uint8_t *_musicData = nullptr;
        detail::reverb::Reverb _reverb;
        pipcore::SoundHandle _music;
        Vector3 _pos{0.0f, 0.0f, 0.0f}, _fwd{0.0f, 0.0f, 1.0f}, _right{1.0f, 0.0f, 0.0f};
        float _dist[kRays] = {};
        float _alpha = 0.2f;
        float _t60 = 0.0f;
        uint32_t _last = 0;
        uint8_t _probeIdx = 0;
        uint8_t _open = 0;
        bool _closed = false;
        bool _auto = false;
        bool _release = false;
        bool _hooked = false;

        pipcore::Audio *ready() noexcept
        {
            pipcore::Audio *a = audio();
            if (!a || !a->ready())
                return nullptr;
            if (!_hooked)
            {
                detail::mixer::hook(a, &SpatialAudio::mix, &_reverb);
                _hooked = true;
            }
            return a;
        }

        pipcore::SoundHandle start(const Sound &c, bool at, const Vector3 &pos, const SoundOpts &o, float vol) noexcept
        {
            pipcore::Audio *a = ready();
            if (!a)
                return {};
            Source t;
            t.at = at;
            t.pos = pos;
            t.vol = vol;
            t.ref = o.refDistance;
            t.max = o.maxDistance;
            t.roll = o.rolloff;
            uint16_t gl, gr;
            gains(t, gl, gr);
            const pipcore::SoundHandle h = detail::mixer::play(a, c, gl, gr, o.bus, o.priority);
            if (h.id == 0)
                return h;
            if (Source *s = slot())
            {
                t.h = h;
                t.lastL = gl;
                t.lastR = gr;
                t.endMs = endTime(c);
                t.used = true;
                *s = t;
            }
            return h;
        }

        Source *slot() noexcept
        {
            if (!_src)
            {
                void *m = memAllocHot(sizeof(Source) * kSources, 4);
                if (!m)
                    return nullptr;
                _src = new (m) Source[kSources];
            }
            const uint32_t now = nowMs();
            for (size_t i = 0; i < kSources; ++i)
            {
                Source &s = _src[i];
                if (s.used && !s.paused && s.endMs != 0 && static_cast<int32_t>(now - s.endMs) > 0)
                    s.used = false;
                if (!s.used)
                    return &s;
            }
            return nullptr;
        }

        Source *find(pipcore::SoundHandle h) noexcept
        {
            if (h.id != 0 && _src)
                for (size_t i = 0; i < kSources; ++i)
                    if (_src[i].used && _src[i].h.id == h.id)
                        return &_src[i];
            return nullptr;
        }

        void apply(Source &s, pipcore::Audio &a) noexcept
        {
            uint16_t gl, gr;
            gains(s, gl, gr);
            if (gl == s.lastL && gr == s.lastR)
                return;
            s.lastL = gl;
            s.lastR = gr;
            detail::mixer::gains(&a, s.h, gl, gr);
        }

        void gains(const Source &s, uint16_t &gl, uint16_t &gr) const noexcept
        {
            const float vol = s.vol < 0.0f ? 0.0f : s.vol;
            if (!s.at)
            {
                gl = gr = q15(vol);
                return;
            }
            const Vector3 d = s.pos - _pos;
            const float d2 = d.lengthSquared();
            if (d2 <= 1e-8f)
            {
                gl = gr = q15(vol);
                return;
            }
            const float inv = fastInvSqrt(d2);
            const float dist = d2 * inv;
            if (dist > s.max)
            {
                gl = gr = 0;
                return;
            }
            const Vector3 dir = d * inv;
            float att = s.ref / (s.ref + s.roll * maxf(0.0f, dist - s.ref));
            att *= 1.0f - kBackCut * (1.0f - dir.dot(_fwd));
            att *= clamp((s.max - dist) * (4.0f / s.max), 0.0f, 1.0f);
            const float pan = clamp(dir.dot(_right), -1.0f, 1.0f);
            float sn, cs;
            fastSinCos((pan * 0.5f + 0.5f) * kHalfPi, sn, cs);
            gl = q15((cs * (1.0f - kBleed) + kBleed) * att * vol);
            gr = q15((sn * (1.0f - kBleed) + kBleed) * att * vol);
        }

        static uint32_t endTime(const Sound &c) noexcept
        {
            uint16_t flags;
            uint32_t rate, frames;
            std::memcpy(&flags, c.data + 6, 2);
            std::memcpy(&rate, c.data + 8, 4);
            std::memcpy(&frames, c.data + 16, 4);
            if ((flags & 1u) || rate == 0)
                return 0;
            return nowMs() + 100 + static_cast<uint32_t>(static_cast<uint64_t>(frames) * 1000 / rate);
        }

        static uint32_t remaining(uint32_t endMs) noexcept
        {
            const int32_t left = static_cast<int32_t>(endMs - nowMs());
            return left > 1 ? static_cast<uint32_t>(left) : 1u;
        }

        static uint32_t nowMs() noexcept { return pipcore::GetPlatform()->nowMs(); }
        static uint16_t q15(float v) noexcept { return static_cast<uint16_t>(clamp(v, 0.0f, 1.0f) * 32767.0f); }

        void probe() noexcept
        {
            if (!_physics)
                return;
            for (uint8_t n = 0; n < kRaysPerUpdate; ++n)
            {
                RaycastHit hit;
                hit.hit = false;
                const bool ok = _physics->raycast(Ray(_pos, kDirs[_probeIdx]), hit, kRayMax) && hit.hit;
                _dist[_probeIdx] = ok ? hit.distance : 0.0f;
                if (++_probeIdx == kRays)
                {
                    _probeIdx = 0;
                    solve();
                }
            }
        }

        void solve() noexcept
        {
            for (uint8_t i = 0; i < 6; ++i)
                if (_dist[i] <= 0.0f)
                {
                    if (++_open >= 2 && _closed)
                    {
                        _closed = false;
                        _reverb.off();
                    }
                    return;
                }
            _open = 0;
            const float w = _dist[0] + _dist[1], h = _dist[2] + _dist[3], l = _dist[4] + _dist[5];
            const float vol = w * h * l;
            const float area = 2.0f * (w * h + h * l + w * l);
            float t60 = 0.161f * vol / (area * _alpha);
            t60 = clamp(t60, 0.15f, 5.0f);
            _t60 = _closed ? _t60 + (t60 - _t60) * 0.4f : t60;
            _closed = true;
            const float mean = (w + h + l) * (1.0f / 3.0f);
            const float k = clamp((_t60 - 0.15f) / 4.85f, 0.0f, 1.0f);
            _reverb.set(_t60, clamp(_alpha * 2.5f, 0.0f, 0.9f), 0.22f + 0.1f * k, clamp(mean * (1.0f / 14.0f), 0.0f, 1.0f));
        }

        static void mix(int32_t *l, int32_t *r, size_t frames, void *user) noexcept
        {
            static_cast<detail::reverb::Reverb *>(user)->process(l, r, frames);
        }
    };

    inline SpatialAudio spatialAudio;
}
