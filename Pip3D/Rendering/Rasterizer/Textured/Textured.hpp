#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Resources/Lightmap.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Resources/Texture.hpp"

namespace pip3D
{
    struct CubeMap;
    namespace Rasterizer
    {
        struct TexVertex
        {
            float x, y;
            float z;
            float u, v;
        };

        struct LitTexVertex
        {
            float x, y, z;
            float u, v;
            float r, g, b;
        };

        namespace detail
        {
            inline bool g_mipmapsEnabled = true;
            inline float g_mipmapBias = 0.0f;
            inline float g_texFlatSize = 0.0f;

            struct LmVertex
            {
                float x, y, z;
                float u, v;
                float mu, mv;
            };

            struct LmFill
            {
                const Lightmap *atlas;
                float r, g, b;
            };

            inline const Texture &whiteTexture() noexcept
            {
                alignas(16) static constexpr uint16_t kTexels[8] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
                static constexpr Texture kTexture = {.data = kTexels, .shiftU = 1, .shiftV = 1};
                return kTexture;
            }

            struct EnvVertex
            {
                float x, y;
                float z;
                float rx, ry, rz;
                float px, py, pz;
            };

            struct EnvShade
            {
                float wr = 1.0f, wg = 1.0f, wb = 1.0f;
                uint16_t add = 0;
                const CubeMap *map = nullptr;
            };

            struct Surface
            {
                uint16_t *frame;
                uint16_t *zb;
                int32_t minX;
                int32_t width;
                int32_t stride;
                FogMix fog;
            };

            struct TexState;
            TexState *newTexState() noexcept;
            void freeTexState(TexState *state) noexcept;
            bool texStateInUse() noexcept;
            void trimTexStates(TexState *&other) noexcept;

            struct TexCore;
            template <typename V>
            struct TexDraw;
            struct EnvDraw;
            struct TexAccess;
        }

        class TexBrush
        {
        public:
            TexBrush(const Texture &tex, uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg, float bandTop) noexcept
                : TexBrush(tex, frame, zbuf, cfg, bandTop, static_cast<detail::TexState **>(nullptr))
            {
            }

            bool fill(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint = 0xFFFF) const noexcept
            {
                return fillDepth(a, b, c, tint, false);
            }

            bool fillSmooth(const LitTexVertex &a, const LitTexVertex &b, const LitTexVertex &c) const noexcept
            {
                return fillSmoothDepth(a, b, c, false);
            }

        private:
            TexBrush(const Texture &tex, uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg, float bandTop,
                     detail::TexState **slot) noexcept;

            bool fillDepth(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint,
                           bool behindKnee) const noexcept;
            bool fillSmoothDepth(const LitTexVertex &a, const LitTexVertex &b, const LitTexVertex &c,
                                 bool behindKnee) const noexcept;
            bool fillInline(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint,
                            bool behindKnee) const noexcept;
            bool fillEnv(const detail::EnvVertex &a, const detail::EnvVertex &b, const detail::EnvVertex &c,
                         const detail::EnvShade &shade) const noexcept;
            bool fillLit(const detail::LmVertex &a, const detail::LmVertex &b, const detail::LmVertex &c,
                         const detail::LmFill &lit, bool behindKnee) const noexcept;
            int fillFront(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint,
                          const ZMap &zm) const noexcept;
            bool fillGeneral(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint) const noexcept;
            bool fillQuad(const TexVertex *v, uint16_t tint, bool behindKnee) const noexcept;
            bool fillSplit(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint) const noexcept;

            friend struct detail::TexCore;
            template <typename V>
            friend struct detail::TexDraw;
            friend struct detail::EnvDraw;
            friend struct detail::TexAccess;

            static constexpr int kLevels = 9;

            detail::Surface surf_;
            detail::TexState *st_;
            ZBuffer *zbuf_;
            const DisplayConfig *cfg_;
            float bandTop_;
            float texW_, texH_;
            int16_t height_;
            uint8_t su_, sv_, maxLevel_;
            bool simd_, plain_, scalar_, cut_, tiled_;
            uint8_t okWhite_, okTint_;
            uint32_t serial_;
            const uint16_t *lvlData_[kLevels];
            uint8_t lvlSu_[kLevels], lvlSv_[kLevels];
        };

        namespace detail
        {
            struct TexAccess
            {
                static PIP3D_FORCE_INLINE TexBrush brush(const Texture &tex, uint16_t *frame, ZBuffer *zbuf,
                                                         const DisplayConfig &cfg, float bandTop, TexState **slot) noexcept
                {
                    return TexBrush(tex, frame, zbuf, cfg, bandTop, slot);
                }
                static PIP3D_FORCE_INLINE bool fill(const TexBrush &brush, const TexVertex &a, const TexVertex &b,
                                                    const TexVertex &c, uint16_t tint, bool behindKnee) noexcept
                {
                    return brush.fillDepth(a, b, c, tint, behindKnee);
                }
                static PIP3D_FORCE_INLINE bool fillQuad(const TexBrush &brush, const TexVertex *v, uint16_t tint, bool behindKnee) noexcept
                {
                    return brush.fillQuad(v, tint, behindKnee);
                }
                static PIP3D_FORCE_INLINE bool fillSmooth(const TexBrush &brush, const LitTexVertex &a, const LitTexVertex &b,
                                                          const LitTexVertex &c, bool behindKnee) noexcept
                {
                    return brush.fillSmoothDepth(a, b, c, behindKnee);
                }
                static PIP3D_FORCE_INLINE bool fillInline(const TexBrush &brush, const TexVertex &a, const TexVertex &b,
                                                          const TexVertex &c, uint16_t tint, bool behindKnee) noexcept;
                static PIP3D_FORCE_INLINE bool fillEnv(const TexBrush &brush, const EnvVertex &a, const EnvVertex &b,
                                                       const EnvVertex &c, const EnvShade &shade) noexcept
                {
                    return brush.fillEnv(a, b, c, shade);
                }
                static PIP3D_FORCE_INLINE bool fillLit(const TexBrush &brush, const LmVertex &a, const LmVertex &b,
                                                       const LmVertex &c, const LmFill &lit, bool behindKnee) noexcept
                {
                    return brush.fillLit(a, b, c, lit, behindKnee);
                }
            };
        }
    }

    using Rasterizer::LitTexVertex;
    using Rasterizer::TexBrush;
    using Rasterizer::TexVertex;
}
