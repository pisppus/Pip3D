#pragma once

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"

namespace pip3D::detail::reverb
{
    class Reverb
    {
    public:
        Reverb() = default;
        ~Reverb() { release(); }
        Reverb(const Reverb &) = delete;
        Reverb &operator=(const Reverb &) = delete;

        bool set(float t60, float damp, float wet, float size) noexcept
        {
            if (wet <= 0.0f)
            {
                off();
                return true;
            }
            if (!_mem && !alloc())
                return false;

            t60 = clamp(t60, 0.1f, 8.0f);
            const float decay = t60 * 1.5f;
            damp = clamp(damp, 0.0f, 1.0f);
            wet = clamp(wet, 0.0f, 1.0f);
            size = clamp(size, 0.0f, 1.0f);

            Params &p = _p[_cur.load(std::memory_order_relaxed) ^ 1];
            for (int i = 0; i < 4; ++i)
                p.fb[i] = q15(std::exp(-6.9078f * kFdn[i] / (decay * kRate)));
            p.damp = q15(1.0f - 0.85f * damp);
            p.wetLate = q15(wet * 0.9f);
            p.wetEarly = q15(wet * (0.7f - 0.3f * damp));
            const float spread = 0.35f + 0.65f * size;
            for (int i = 0; i < kTaps; ++i)
            {
                int d = static_cast<int>(kTapMs[i] * spread * kRate * 0.001f);
                p.tapDelay[i] = static_cast<uint16_t>(d < 1 ? 1 : (d >= kHist ? kHist - 1 : d));
                p.tapGain[i] = q15(kTapGain[i]);
            }
            p.on = true;
            _tail = static_cast<int32_t>((t60 + 0.5f) * kRate);
            _cur.store(_cur.load(std::memory_order_relaxed) ^ 1, std::memory_order_release);
            return true;
        }

        void off() noexcept
        {
            Params &p = _p[_cur.load(std::memory_order_relaxed) ^ 1];
            p = _p[_cur.load(std::memory_order_relaxed)];
            p.on = false;
            _cur.store(_cur.load(std::memory_order_relaxed) ^ 1, std::memory_order_release);
        }

        [[nodiscard]] bool idle() const noexcept { return !_p[_cur.load(std::memory_order_relaxed)].on && _tail <= 0; }

        void release() noexcept
        {
            lock();
            if (_mem)
            {
                int16_t *m = _mem;
                _mem = nullptr;
                memFree(m);
            }
            _busy.store(false, std::memory_order_release);
        }

        void process(int32_t *mixL, int32_t *mixR, size_t frames) noexcept
        {
            if (!_mem || _busy.exchange(true, std::memory_order_acquire))
                return;
            if (!_mem)
            {
                _busy.store(false, std::memory_order_release);
                return;
            }
            const Params p = _p[_cur.load(std::memory_order_acquire)];
            if (!p.on)
            {
                if (_tail <= 0)
                {
                    _busy.store(false, std::memory_order_release);
                    return;
                }
                _tail -= static_cast<int32_t>(frames >> 1);
            }

            int32_t wetE = _wetE, wetL = _wetL;
            const int32_t tgtE = p.on ? p.wetEarly : 0;
            const int32_t tgtL = p.on ? p.wetLate : 0;
            int16_t *const f0 = _mem;
            int16_t *const f1 = f0 + kFdn[0];
            int16_t *const f2 = f1 + kFdn[1];
            int16_t *const f3 = f2 + kFdn[2];
            int16_t *const ap0 = f3 + kFdn[3];
            int16_t *const ap1 = ap0 + kAp[0];
            int16_t *const hist = ap1 + kAp[1];
            uint32_t q0 = _fp[0], q1 = _fp[1], q2 = _fp[2], q3 = _fp[3];
            uint32_t a0 = _ap[0], a1 = _ap[1], hp = _hp;
            int32_t l0 = _lp[0], l1 = _lp[1], l2 = _lp[2], l3 = _lp[3];
            int32_t dc = _dc, prevL = _prevL, prevR = _prevR;
            const int32_t damp = p.damp;

            const size_t pairs = frames >> 1;
            for (size_t base = 0; base < pairs; base += kSlice)
            {
                const size_t n = pairs - base < kSlice ? pairs - base : kSlice;
                const int32_t *inL = mixL + base * 2;
                const int32_t *inR = mixR + base * 2;
                int32_t early[kSlice][2];
                int32_t feed[kSlice];

                for (size_t k = 0; k < n; ++k)
                {
                    int32_t in = (inL[2 * k] + inL[2 * k + 1] + inR[2 * k] + inR[2 * k + 1]) >> 2;
                    dc += (in - dc) >> 7;
                    in = sat(in - dc);
                    hist[hp] = static_cast<int16_t>(in);
                    int32_t eL = 0, eR = 0;
                    for (int t = 0; t < kTaps; t += 2)
                    {
                        eL += (hist[(hp - p.tapDelay[t]) & (kHist - 1)] * p.tapGain[t]) >> 15;
                        eR += (hist[(hp - p.tapDelay[t + 1]) & (kHist - 1)] * p.tapGain[t + 1]) >> 15;
                    }
                    early[k][0] = eL;
                    early[k][1] = eR;
                    hp = (hp + 1) & (kHist - 1);
                    feed[k] = in;
                }

                for (size_t k = 0; k < n; ++k)
                {
                    int32_t x = feed[k];
                    const int32_t d0 = ap0[a0];
                    const int32_t v0 = sat(x + (d0 >> 1));
                    ap0[a0] = static_cast<int16_t>(v0);
                    x = d0 - (v0 >> 1);
                    a0 = a0 + 1 == kAp[0] ? 0 : a0 + 1;
                    const int32_t d1 = ap1[a1];
                    const int32_t v1 = sat(x + (d1 >> 1));
                    ap1[a1] = static_cast<int16_t>(v1);
                    feed[k] = d1 - (v1 >> 1);
                    a1 = a1 + 1 == kAp[1] ? 0 : a1 + 1;
                }

                int32_t *outL = mixL + base * 2;
                int32_t *outR = mixR + base * 2;
                for (size_t k = 0; k < n; ++k)
                {
                    wetE += (tgtE - wetE) >> 8;
                    wetL += (tgtL - wetL) >> 8;
                    const int32_t x = feed[k];
                    const int32_t d0 = f0[q0], d1 = f1[q1], d2 = f2[q2], d3 = f3[q3];
                    const int32_t s02 = d0 + d2, s13 = d1 + d3, t02 = d0 - d2, t13 = d1 - d3;
                    const int32_t h0 = (s02 + s13) >> 1, h1 = (s02 - s13) >> 1;
                    const int32_t h2 = (t02 + t13) >> 1, h3 = (t02 - t13) >> 1;
                    l0 += ((h0 - l0) * damp) >> 15;
                    l1 += ((h1 - l1) * damp) >> 15;
                    l2 += ((h2 - l2) * damp) >> 15;
                    l3 += ((h3 - l3) * damp) >> 15;
                    f0[q0] = static_cast<int16_t>(sat(x + ((l0 * p.fb[0]) >> 15)));
                    f1[q1] = static_cast<int16_t>(sat(x + ((l1 * p.fb[1]) >> 15)));
                    f2[q2] = static_cast<int16_t>(sat(x + ((l2 * p.fb[2]) >> 15)));
                    f3[q3] = static_cast<int16_t>(sat(x + ((l3 * p.fb[3]) >> 15)));
                    q0 = q0 + 1 == kFdn[0] ? 0 : q0 + 1;
                    q1 = q1 + 1 == kFdn[1] ? 0 : q1 + 1;
                    q2 = q2 + 1 == kFdn[2] ? 0 : q2 + 1;
                    q3 = q3 + 1 == kFdn[3] ? 0 : q3 + 1;

                    const int32_t oL = ((early[k][0] * wetE) >> 15) + ((h1 * wetL) >> 15);
                    const int32_t oR = ((early[k][1] * wetE) >> 15) + ((h2 * wetL) >> 15);
                    outL[2 * k] += (prevL + oL) >> 1;
                    outR[2 * k] += (prevR + oR) >> 1;
                    outL[2 * k + 1] += oL;
                    outR[2 * k + 1] += oR;
                    prevL = oL;
                    prevR = oR;
                }
            }

            _fp[0] = static_cast<uint16_t>(q0);
            _fp[1] = static_cast<uint16_t>(q1);
            _fp[2] = static_cast<uint16_t>(q2);
            _fp[3] = static_cast<uint16_t>(q3);
            _ap[0] = static_cast<uint16_t>(a0);
            _ap[1] = static_cast<uint16_t>(a1);
            _hp = static_cast<uint16_t>(hp);
            _lp[0] = l0, _lp[1] = l1, _lp[2] = l2, _lp[3] = l3;
            _dc = dc, _prevL = prevL, _prevR = prevR;
            _wetE = wetE;
            _wetL = wetL;
            _busy.store(false, std::memory_order_release);
        }

    private:
        static constexpr float kRate = 22050.0f;
        static constexpr int kTaps = 6;
        static constexpr size_t kSlice = 16;
        static constexpr uint16_t kFdn[4] = {509, 617, 727, 859};
        static constexpr uint16_t kAp[2] = {131, 197};
        static constexpr uint16_t kHist = 1024;
        static constexpr uint16_t kMemSamples = 509 + 617 + 727 + 859 + 131 + 197 + kHist;
        static constexpr float kTapMs[kTaps] = {9.0f, 14.0f, 20.0f, 27.0f, 35.0f, 43.0f};
        static constexpr float kTapGain[kTaps] = {0.70f, 0.62f, 0.50f, 0.42f, 0.33f, 0.27f};

        struct Params
        {
            uint16_t tapDelay[kTaps] = {};
            int16_t tapGain[kTaps] = {};
            int16_t fb[4] = {};
            int16_t damp = 32767;
            int16_t wetEarly = 0;
            int16_t wetLate = 0;
            bool on = false;
        };

        Params _p[2];
        std::atomic<uint8_t> _cur{0};
        std::atomic<bool> _busy{false};
        int16_t *_mem = nullptr;
        int32_t _tail = 0;
        int32_t _wetE = 0, _wetL = 0;
        int32_t _lp[4] = {};
        int32_t _dc = 0, _prevL = 0, _prevR = 0;
        uint16_t _fp[4] = {};
        uint16_t _ap[2] = {};
        uint16_t _hp = 0;

        static int16_t q15(float v) noexcept { return static_cast<int16_t>(clamp(v, 0.0f, 0.99997f) * 32768.0f); }
        static int32_t sat(int32_t v) noexcept { return v > 32767 ? 32767 : (v < -32768 ? -32768 : v); }

        static int32_t mulq(int32_t a, int32_t b) noexcept
        {
            const int32_t m = a * b;
            return (m + ((m >> 31) & 32767)) >> 15;
        }

        static int32_t allpass(int16_t *buf, uint16_t len, uint16_t &pos, int32_t x) noexcept
        {
            const int32_t d = buf[pos];
            const int32_t v = sat(x + d / 2);
            buf[pos] = static_cast<int16_t>(v);
            if (++pos >= len)
                pos = 0;
            return d - v / 2;
        }

        void lock() noexcept
        {
            while (_busy.exchange(true, std::memory_order_acquire))
            {
            }
        }

        bool alloc() noexcept
        {
            int16_t *m = static_cast<int16_t *>(memAllocHot(kMemSamples * sizeof(int16_t), 4));
            if (!m)
                return false;
            std::memset(m, 0, kMemSamples * sizeof(int16_t));
            lock();
            std::memset(_lp, 0, sizeof(_lp));
            std::memset(_fp, 0, sizeof(_fp));
            std::memset(_ap, 0, sizeof(_ap));
            _hp = 0;
            _wetE = _wetL = _prevL = _prevR = _dc = 0;
            _mem = m;
            _busy.store(false, std::memory_order_release);
            return true;
        }
    };
}
