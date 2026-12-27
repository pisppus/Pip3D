#include "Light/Core/BakeConfig.hpp"

#include <cctype>

#include "Common/Env.hpp"

namespace pip3D
{
    namespace Bake
    {
        void configureFromEnv(BakeConfig &cfg)
        {
            const EnvReader env("PIP3D_BAKE_");
            env.read("TEXELS", cfg.texelsPerMeter, 0.5f, 64.0f);
            env.read("LM_TOL", cfg.lightmapTolerance, 0.0f, 16.0f);
            env.read("TEXTURES", cfg.textures);
            env.read("TEXTURE_TEXELS", cfg.textureTexels, 0.5f, 256.0f);
            env.read("TEXTURE_MAX", cfg.textureMax, 16u, 1024u);
            env.read("DIRECT", cfg.directSamples, 1u, 65536u);
            env.read("SAMPLES", cfg.bounceSamples, 1u, 65536u);
            env.read("BOUNCES", cfg.bounces, 0u, 32u);
            env.read("DENOISE", cfg.denoisePasses, 0u, 8u);
            env.read("CLAMP", cfg.clampIndirect, 0.0f, 1000.0f);
            env.read("LAMP_RADIUS", cfg.lampRadius, 0.001f, 10.0f);
            env.read("SUN_RADIUS", cfg.sunAngularRadius, 0.0005f, 0.5f);
            env.read("PROBES", cfg.probes);
            env.read("PROBE_CELL", cfg.probeCell, 0.25f, 64.0f);
            env.read("PROBE_SAMPLES", cfg.probeSamples, 1u, 65536u);

            cfg.sceneName = PIP3D_BAKE_APP_NAME;
            cfg.sceneName[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(cfg.sceneName[0])));
            env.read("SCENE", cfg.sceneName);
            env.read("OUT", cfg.outDir);
        }
    }
}
