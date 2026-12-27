#pragma once

#define PIP3D_SHAFT_VECTORS 21
#define PIP3D_SHAFT_ZSHIFT (PIP3D_SHAFT_VECTORS * 16)
#define PIP3D_SHAFT_LSHIFT (PIP3D_SHAFT_ZSHIFT + 4)

#define PIP3D_SR_DST 0
#define PIP3D_SR_DEPTH 4
#define PIP3D_SR_TOP 8
#define PIP3D_SR_BOTTOM 12
#define PIP3D_SR_LINE 16
#define PIP3D_SR_WEIGHTS 20
#define PIP3D_SR_DITHER 24
#define PIP3D_SR_ROW 28
#define PIP3D_SR_ROWS 32
#define PIP3D_SR_BLOCKS 36
#define PIP3D_SR_WSTEP 40
#define PIP3D_SR_CONSTS 44

#ifndef __ASSEMBLER__

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct ShaftRows
    {
        uint16_t *dst;
        const uint16_t *depth;
        const int16_t *top;
        const int16_t *bottom;
        int16_t *line;
        const int16_t *weights;
        const uint16_t *dither;
        uint32_t row;
        uint32_t rows;
        uint32_t blocks;
        uint32_t weightStep;
        const void *consts;
    };
    static_assert(sizeof(void *) != 4 || (offsetof(ShaftRows, dst) == PIP3D_SR_DST && offsetof(ShaftRows, depth) == PIP3D_SR_DEPTH &&
                                          offsetof(ShaftRows, top) == PIP3D_SR_TOP && offsetof(ShaftRows, bottom) == PIP3D_SR_BOTTOM &&
                                          offsetof(ShaftRows, line) == PIP3D_SR_LINE && offsetof(ShaftRows, weights) == PIP3D_SR_WEIGHTS &&
                                          offsetof(ShaftRows, dither) == PIP3D_SR_DITHER && offsetof(ShaftRows, row) == PIP3D_SR_ROW &&
                                          offsetof(ShaftRows, rows) == PIP3D_SR_ROWS && offsetof(ShaftRows, blocks) == PIP3D_SR_BLOCKS &&
                                          offsetof(ShaftRows, weightStep) == PIP3D_SR_WSTEP && offsetof(ShaftRows, consts) == PIP3D_SR_CONSTS));
}

#if PIP3D_SIMD

extern "C" void pip3d_shaft_rows(const pip3D::Simd::ShaftRows *job);

#endif

#endif
