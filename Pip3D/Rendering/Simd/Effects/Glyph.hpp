#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

#if PIP3D_SIMD

extern "C" void pip3d_glyph(uint16_t *at, const uint16_t *entries, uint32_t count, const void *ink, uint32_t stride,
                            uint32_t color);

#endif
