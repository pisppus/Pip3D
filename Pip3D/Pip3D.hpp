#pragma once

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Core/Mem.hpp"
#include "Core/Timing.hpp"
#include "Core/Logging.hpp"
#include "Core/Link.hpp"
#include "Core/System.hpp"

#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Math/Quaternion.hpp"
#include "Math/Matrix.hpp"
#include "Math/Spline.hpp"
#include "Math/Shapes.hpp"
#include "Math/Color.hpp"
#include "Math/Dither.hpp"

#include "Resources/Texture.hpp"
#include "Resources/CubeMap.hpp"
#include "Resources/Lightmap.hpp"
#include "Resources/Psram.hpp"

#include "Geometry/Mesh.hpp"
#include "Geometry/Builder.hpp"
#include "Geometry/Primitives/Polyhedra.hpp"
#include "Geometry/Primitives/Plane.hpp"
#include "Geometry/Primitives/Revolved.hpp"
#include "Geometry/Primitives/Capsule.hpp"
#include "Geometry/Primitives/Sphere.hpp"
#include "Geometry/Primitives/Torus.hpp"
#include "Geometry/Primitives/Helix.hpp"
#include "Geometry/Primitives/TrefoilKnot.hpp"

#include "Camera/Camera.hpp"
#include "Camera/Frustum.hpp"
#include "Camera/Culling.hpp"
#include "Camera/Motion/Controllers.hpp"
#include "Camera/Motion/Timeline.hpp"

#include "Rendering/Renderer.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Buffers/FrameBuffer.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Buffers/SpanBlend.hpp"

#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Mesh/Copies.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#include "Rendering/Sprites/Sprites.hpp"
#include "Rendering/Decals/Decals.hpp"
#include "Rendering/UI/Text.hpp"

#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Lighting/Shading/Shading.hpp"
#include "Rendering/Lighting/Gloss/Gloss.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"
#include "Rendering/Lighting/Shafts/Shafts.hpp"

#include "Rendering/Environment/Sky.hpp"
#include "Rendering/Environment/Clouds/Layer.hpp"
#include "Rendering/Environment/TimeOfDay.hpp"
#include "Rendering/Environment/Weather.hpp"
#include "Rendering/Environment/EnvMap.hpp"
#include "Rendering/Environment/Water/Water.hpp"

#include "Rendering/Effects/FX/Glow/Glow.hpp"
#include "Rendering/Effects/FX/LensFlare.hpp"
#include "Rendering/Effects/FX/Particles/Particles.hpp"

#include "Rendering/Effects/Post/MLAA/MLAA.hpp"
#include "Rendering/Effects/Post/Exposure.hpp"
#include "Rendering/Effects/Post/Bloom/Bloom.hpp"
#include "Rendering/Effects/Post/ColorGrade.hpp"
#include "Rendering/Effects/Post/Vignette.hpp"
#include "Rendering/Effects/Post/Aberration.hpp"

#include "Physics/World.hpp"
#include "Physics/Body/Body.hpp"
#include "Physics/Solver/Joint.hpp"
#include "Physics/Rope/Rope.hpp"
#include "Physics/Collision/StaticBoxes.hpp"
#include "Physics/Debris/Debris.hpp"

#include "Scene/Graph/Node.hpp"
#include "Scene/Graph/Nodes.hpp"
#include "Scene/Graph/SceneGraph.hpp"
#include "Scene/Skeleton/Skeleton.hpp"
#include "Scene/Skeleton/Skin.hpp"
#include "Scene/Skeleton/Rig.hpp"
#include "Scene/Character/Asset.hpp"
#include "Scene/Character/Character.hpp"

#include "Audio/SpatialAudio.hpp"

#include "Debug/Gizmos.hpp"

namespace pip3D
{
    inline constexpr uint8_t VERSION_MAJOR = 1;
    inline constexpr uint8_t VERSION_MINOR = 0;
    inline constexpr uint8_t VERSION_PATCH = 0;
    inline constexpr const char *VERSION = "1.0.1";

    inline Renderer &renderer()
    {
        static Renderer instance;
        return instance;
    }

    inline Renderer &begin3D()
    {
        Renderer &r = renderer();
        DisplayConfig cfg(SCREEN_WIDTH, SCREEN_HEIGHT, PIP3D_DISPLAY_CS, PIP3D_DISPLAY_DC, PIP3D_DISPLAY_RST);
        cfg.bl = PIP3D_DISPLAY_BL;
        cfg.mosi = PIP3D_DISPLAY_MOSI;
        cfg.sclk = PIP3D_DISPLAY_SCLK;
        cfg.spi_freq = PIP3D_DISPLAY_SPI_HZ;
        if (r.init(cfg))
            r.setSky(DAY);

#if PIPCORE_ENABLE_AUDIO
        if (pipcore::Audio *a = pipcore::GetPlatform()->audio())
        {
            a->configure({});
            a->begin();
        }
#endif
        return r;
    }
}
