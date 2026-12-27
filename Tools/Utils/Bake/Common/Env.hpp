#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace pip3D
{
    namespace Bake
    {
        class EnvReader
        {
        public:
            explicit EnvReader(const char *prefix) : prefix_(prefix) {}

            const char *get(const char *name) const
            {
                const std::string key = prefix_ + name;
                const char *v = std::getenv(key.c_str());
                return v && *v ? v : nullptr;
            }

            bool read(const char *name, float &to, float least, float most) const
            {
                const char *v = get(name);
                if (v)
                    to = std::clamp(std::strtof(v, nullptr), least, most);
                return v != nullptr;
            }

            bool read(const char *name, uint32_t &to, uint32_t least, uint32_t most) const
            {
                const char *v = get(name);
                if (v)
                    to = std::clamp(static_cast<uint32_t>(std::strtoul(v, nullptr, 10)), least, most);
                return v != nullptr;
            }

            bool read(const char *name, bool &to) const
            {
                const char *v = get(name);
                if (v)
                    to = std::string(v) != "0";
                return v != nullptr;
            }

            bool read(const char *name, std::string &to) const
            {
                const char *v = get(name);
                if (v)
                    to = v;
                return v != nullptr;
            }

        private:
            std::string prefix_;
        };
    }
}
