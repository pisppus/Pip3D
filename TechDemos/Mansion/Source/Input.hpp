// Input - what the visitor does, read from the serial port,
// the same lines come from a PC script and the simulator.

#pragma once

#include <cstdio>
#include <cstring>

#include "Pip3D.hpp"

namespace mansion
{
    using namespace pip3D;
    struct Input
    {
        float forward = 0.0f, right = 0.0f;
        float turn = 0.0f, tilt = 0.0f;
        bool run = false, jump = false, crouch = false;
        bool use = false, fire = false, reload = false;
        bool any = false;

        void next()
        {
            turn = tilt = 0.0f;
            use = fire = reload = jump = false;
            any = false;
        }
    };

    class Serial
    {
    public:
        using Command = void (*)(const char *line);

        void poll(float dt, Input &in, Command other)
        {
            hold_ -= dt;
            if (hold_ <= 0.0f)
            {
                in.forward = in.right = 0.0f;
                in.run = in.crouch = false;
                up_ = false;
            }
            uint8_t c;
            while (linkRead(c))
            {
                quiet_ = 0;
                if (c == '\r')
                    continue;
                if (n_ == 1 && c != ':' && c != '\n')
                    finish(in, other);
                if (c == '\n')
                    finish(in, other);
                else if (n_ < sizeof(line_) - 1)
                    line_[n_++] = static_cast<char>(c);
            }
            if (n_ == 1 && ++quiet_ > 3)
                finish(in, other);
#if PIP3D_TARGET_PC
            const bool press = pipcore::desktop::Runtime::instance().screenPressed();
            in.fire |= press && !pressed_;
            in.any |= press;
            pressed_ = press;
#endif
        }

    private:
        void finish(Input &in, Command other)
        {
            line_[n_] = 0;
            const size_t n = n_;
            n_ = 0;
            if (!n)
                return;
            if (line_[0] == 'M' && line_[1] == ':')
            {
                float f[5] = {};
                int flags = 0;
                if (std::sscanf(line_ + 2, "%f,%f,%f,%f,%f,%d", &f[0], &f[1], &f[2], &f[3], &f[4], &flags) >= 5)
                {
                    const auto sign = [](float v) { return v > 1e-4f ? 1.0f : (v < -1e-4f ? -1.0f : 0.0f); };
                    in.forward = sign(f[0]);
                    in.right = sign(f[1]);
                    in.turn += f[3];
                    in.tilt += f[4];
                    in.jump |= (flags & 1) != 0;
                    in.run = (flags & 2) != 0;
                    in.crouch = (flags & 4) != 0;
                    const bool up = f[2] > 1e-4f && !(flags & 1);
                    in.use |= up && !up_;
                    up_ = up;
                    in.any = true;
                    hold_ = 0.18f;
                }
                return;
            }
            if (n == 1)
                switch (line_[0])
                {
                case 'F':
                case 'f':
                    in.fire = in.any = true;
                    return;
                case 'E':
                case 'e':
                    in.use = in.any = true;
                    return;
                case 'R':
                case 'r':
                    in.reload = in.any = true;
                    return;
                }
            if (n == 1)
                other(line_);
        }

        char line_[96];
        size_t n_ = 0;
        int quiet_ = 0;
        float hold_ = 0.0f;
        bool up_ = false, pressed_ = false;
    };
}
