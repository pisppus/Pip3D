#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"

namespace pip3D
{
    class BandOrder
    {
    public:
        static constexpr int kBands = SCREEN_BAND_COUNT;
        static constexpr int kSlots = BAND_BUFFERS;

        static constexpr float kSeamCost = 0.04f;

        BandOrder() noexcept
        {
            for (int i = 0; i < kBands; ++i)
            {
                order_[i] = prev_[i] = static_cast<uint8_t>(i);
                rank_[i] = static_cast<uint8_t>(i);
                costUs_[i] = 0.0f;
            }
        }

        [[nodiscard]] int bandAt(int i) const noexcept { return order_[i]; }
        [[nodiscard]] unsigned rankOf(int band) const noexcept { return rank_[band]; }
        [[nodiscard]] const uint8_t *ranks() const noexcept { return rank_; }

        void observeBand(int band, uint32_t us) noexcept
        {
            float &c = costUs_[band];
            const float v = static_cast<float>(us);
            c = (c == 0.0f) ? v : c + (v - c) * 0.5f;
        }

        void observeFlush(uint32_t us) noexcept
        {
            flushUs_ = (flushUs_ == 0.0f) ? static_cast<float>(us) : flushUs_ + (static_cast<float>(us) - flushUs_) * 0.25f;
        }

        void choose(bool reorder, int slots) noexcept
        {
            uint8_t best[kBands];
            for (int i = 0; i < kBands; ++i)
                best[i] = static_cast<uint8_t>(i);

            if (reorder && slots > 2 && kBands > 2 && flushUs_ > 0.0f && haveCosts())
            {
                slots_ = slots;
                if ((age_++ & 3u) != 0u)
                    copy(best, prev_);
                else
                    search(best);
            }

            copy(order_, best);
            copy(prev_, best);
            for (int i = 0; i < kBands; ++i)
                rank_[order_[i]] = static_cast<uint8_t>(i);
        }

        [[nodiscard]] float slotGain(bool reorder, int slots) noexcept
        {
            if (slots <= 2 || !(flushUs_ > 0.0f) || !haveCosts())
                return 1.0f;
            uint8_t o[kBands];
            float work = 0.0f;
            for (int i = 0; i < kBands; ++i)
            {
                o[i] = static_cast<uint8_t>(i);
                work += costUs_[i];
            }
            const int keep = slots_;
            slots_ = 2;
            const float two = frameTime(o);
            const float panel = static_cast<float>(kBands) * flushUs_;
            if (work > 0.6f * panel && two < 1.1f * panel)
            {
                slots_ = keep;
                return 0.9f;
            }
            slots_ = slots;
            if (reorder)
                search(o);
            const float more = frameTime(o);
            slots_ = keep;
            return two > 0.0f ? more / two : 1.0f;
        }

        void endFrame() noexcept
        {
            for (int i = 0; i < kBands; ++i)
            {
                order_[i] = static_cast<uint8_t>(i);
                rank_[i] = static_cast<uint8_t>(i);
            }
        }

    private:
        void search(uint8_t *best) noexcept
        {
            const float natural = score(best);
            float bestTime = natural;

            uint8_t cand[kBands];
            sortedByCost(cand);
            float t = score(cand);
            if (t < bestTime)
            {
                copy(best, cand);
                bestTime = t;
            }

            uint8_t cur[kBands], trial[kBands];
            copy(cur, best);
            float curTime = bestTime;
            for (int it = 0; it < kBands * 12; ++it)
            {
                const int a = static_cast<int>(next() % kBands);
                const int b = static_cast<int>(next() % kBands);
                if (a == b)
                    continue;
                copy(trial, cur);
                if (it & 1)
                    swap(trial[a], trial[b]);
                else
                    move(trial, a, b);
                t = score(trial);
                if (t <= curTime)
                {
                    curTime = t;
                    copy(cur, trial);
                }
            }
            if (curTime < bestTime)
            {
                copy(best, cur);
                bestTime = curTime;
            }

            if (!(bestTime < natural * 0.97f))
            {
                for (int i = 0; i < kBands; ++i)
                    best[i] = static_cast<uint8_t>(i);
            }
            else if (!(bestTime < score(prev_) * 0.99f))
            {
                copy(best, prev_);
            }
        }

        static void copy(uint8_t *dst, const uint8_t *src) noexcept
        {
            for (int i = 0; i < kBands; ++i)
                dst[i] = src[i];
        }

        static void move(uint8_t *o, int from, int to) noexcept
        {
            const uint8_t v = o[from];
            if (from < to)
            {
                for (int i = from; i < to; ++i)
                    o[i] = o[i + 1];
            }
            else
            {
                for (int i = from; i > to; --i)
                    o[i] = o[i - 1];
            }
            o[to] = v;
        }
        static void swap(uint8_t &a, uint8_t &b) noexcept
        {
            const uint8_t t = a;
            a = b;
            b = t;
        }
        uint32_t next() noexcept
        {
            seed_ = seed_ * 1664525u + 1013904223u;
            return seed_ >> 8;
        }

        [[nodiscard]] bool haveCosts() const noexcept
        {
            for (int i = 0; i < kBands; ++i)
            {
                if (costUs_[i] == 0.0f)
                    return false;
            }
            return true;
        }

        void sortedByCost(uint8_t *out) const noexcept
        {
            for (int i = 0; i < kBands; ++i)
                out[i] = static_cast<uint8_t>(i);
            for (int i = 1; i < kBands; ++i)
            {
                const uint8_t v = out[i];
                int j = i;
                while (j > 0 && costUs_[out[j - 1]] > costUs_[v])
                {
                    out[j] = out[j - 1];
                    --j;
                }
                out[j] = v;
            }
        }

        [[nodiscard]] float score(const uint8_t *order) const noexcept
        {
            uint8_t rank[kBands];
            for (int i = 0; i < kBands; ++i)
                rank[order[i]] = static_cast<uint8_t>(i);
            int apart = 0;
            for (int b = 0; b + 1 < kBands; ++b)
            {
                const int d = static_cast<int>(rank[b + 1]) - static_cast<int>(rank[b]);
                apart += d < 0 ? -d : d;
            }
            return frameTime(order) + static_cast<float>(apart) * (kSeamCost * flushUs_);
        }

        [[nodiscard]] float frameTime(const uint8_t *order) const noexcept
        {
            float slotFree[kSlots];
            for (int s = 0; s < slots_; ++s)
                slotFree[s] = 0.0f;
            float t = 0.0f, panelFree = 0.0f, firstEnd = 0.0f;
            int k = 0;
            for (int frame = 0; frame < 3; ++frame)
            {
                for (int i = 0; i < kBands; ++i, ++k)
                {
                    float &slot = slotFree[k % slots_];
                    if (slot > t)
                        t = slot;
                    t += costUs_[order[i]];
                    const float start = t > panelFree ? t : panelFree;
                    panelFree = start + flushUs_;
                    slot = panelFree;
                }
                if (frame == 0)
                    firstEnd = panelFree;
                else if (frame == 1)
                    return panelFree - firstEnd;
            }
            return panelFree;
        }

        uint8_t order_[kBands];
        uint8_t rank_[kBands];
        uint8_t prev_[kBands];
        float costUs_[kBands];
        float flushUs_ = 0.0f;
        uint32_t seed_ = 0x2545F491u;
        uint32_t age_ = 0;
        int slots_ = kSlots;
    };

    struct SplitBalance
    {
        float prevImbalance = 0.0f;
        int lastSteps = 0;
        float perStep = 0.05f;

        int16_t update(int16_t split, uint32_t left, uint32_t right, uint32_t minTotal, int16_t minSplit,
                       int16_t maxSplit) noexcept
        {
            const float total = static_cast<float>(left) + static_cast<float>(right);
            if (total < static_cast<float>(minTotal))
            {
                lastSteps = 0;
                return split;
            }
            const float raw = (static_cast<float>(right) - static_cast<float>(left)) / total;
            float imbalance = raw;
            if (lastSteps != 0)
            {
                float measured = absf(raw - prevImbalance) / static_cast<float>(lastSteps < 0 ? -lastSteps : lastSteps);
                measured = measured < 0.01f ? 0.01f : (measured > 0.2f ? 0.2f : measured);
                perStep = 0.5f * perStep + 0.5f * measured;
            }
            else
            {
                imbalance = 0.5f * (prevImbalance + raw);
            }
            prevImbalance = imbalance;

            int steps = 0;
            const float dead = maxf(0.02f, 0.6f * perStep);
            if (absf(imbalance) > dead)
            {
                steps = static_cast<int>(imbalance / perStep + (imbalance > 0.0f ? 0.5f : -0.5f));
                if (steps == 0)
                    steps = imbalance > 0.0f ? 1 : -1;
                steps = steps > 3 ? 3 : (steps < -3 ? -3 : steps);
            }
            int next = split + steps * 8;
            next = next < minSplit ? minSplit : (next > maxSplit ? maxSplit : next);
            lastSteps = (next - split) / 8;
            return static_cast<int16_t>(next);
        }
    };
}
