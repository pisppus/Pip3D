#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pip3D
{
    namespace Bake
    {
        namespace Gpu
        {
            struct Data
            {
                const void *bytes = nullptr;
                size_t size = 0;
            };

            class Device
            {
            public:
                Device();
                ~Device();
                Device(const Device &) = delete;
                Device &operator=(const Device &) = delete;

                const std::string &name() const;
                void load(const uint32_t *code, size_t codeBytes, uint32_t pushBytes, const std::vector<Data> &buffers);
                void write(uint32_t buffer, const void *from, size_t size);
                void clear(uint32_t buffer);
                void dispatch(uint32_t groups, const void *push);
                void read(uint32_t buffer, void *to, size_t size);
                void unload();

            private:
                struct Impl;
                std::unique_ptr<Impl> impl_;
            };
        }
    }
}
