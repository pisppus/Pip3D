#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Reflect/Plan.hpp"
namespace pip3D
{
    namespace Reflect
    {
        struct ProbeResult
        {
            ProbePlan plan;
            std::vector<uint16_t> data;
        };

        bool writeCrossPng(const char *path, uint32_t size, const std::vector<uint16_t> &faces);

        bool writeHeader(const char *path, const char *sceneName, const std::vector<ProbeResult> &probes,
                         const std::vector<Receiver> &receivers, size_t instanceCount);
    }
}
