# Lighting and Shadows

Lighting in Pip3D consists of several layers, each serving a different purpose.

| Layer | Purpose | Section |
| --- | --- | --- |
| Light sources | Sun and point lights that illuminate each face | [Light Sources](#light-sources) |
| Mode and material | How light becomes colour: flat, smooth, or per-pixel | [Shading and Material](#shading-and-material) |
| Lamps | Flashlight, fireplace, muzzle flash: light that moves and flickers | [Lamps](#lamps) |
| Shadows | Soft shadows cast by objects | [Shadows](#shadows) |
| Light shafts | Visible beams in the air | [Light Shafts](#light-shafts) |
| Baked light | Precomputed lighting for a static scene | [Baked Light](#baked-light) |

## Light Sources

A light source is a `Light` structure. It can be a sun (`LIGHT_DIRECTIONAL`, parallel rays) or a point light (`LIGHT_POINT`, emits light from a position and fades with distance). Each object is illuminated by no more than **four** sources (all directional sources and the most noticeable point sources), so dozens of point lights in a scene cost about the same as four lights per object.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

// sun - in one line
r.setMainDirectionalLight(Vector3(0.4f, -1.0f, 0.3f), rgb(255, 244, 214), 1.1f);

// coloured point light in slot 1: position, colour, radius, strength
r.setLight(1, pointLight(Vector3(-4, 2.5f, 3), rgb(80, 160, 255), 14.0f, 0.9f));

// sunset: adjust the light that is already set
if (Light *sun = r.getLight(0))
    sun->color = rgb(255, 120, 60);
```

Built-in sources are created with `directionalLight(direction, color = WHITE, intensity = 1)` and `pointLight(position, color, range, intensity)`. The `Light` fields are listed below.

| Field | Description |
| --- | --- |
| `type` | `LIGHT_DIRECTIONAL` (default) or `LIGHT_POINT` |
| `color` | Colour; white by default |
| `intensity` | Strength: `1` is full strength, larger values are allowed; `0` disables the source |
| `direction` | For the sun: ray direction |
| `position`, `range` | For a point light: its position and the distance at which it fades completely (`0` means no falloff) |

| `Renderer` call | Description |
| --- | --- |
| `setMainDirectionalLight(dir, color, intensity = 1)` | Main light (slot 0), the scene's sun. It also casts shadows |
| `setLight(index, light)`, `getLight(index)` | Any source in a slot; `getLight` returns a pointer so fields can be modified in place |
| `clearLights()` | Remove all sources, including the main one |
| `getLights()`, `getLightCount()` | Read the list (for custom shading) |
| `setAmbientScale(0..2)` | Overall ambient-light level |
| `setExposureScale(0.05..2)` | Overall brightness of illuminated surfaces |
| `getShadingMode()`, `getAmbientScale()`, `getExposureScale()` | Current values |

The engine prepares the light slots itself every frame, so you can change their fields at any time. However, if you pass a `Light` to lighting functions (`lightPoint`, `lightTriangle`, `lightLambert`) yourself and modify its fields, call `light.prepare()` first.

[Lamps](#lamps) and the `setLight` slots are two separate lists: a lamp colours the already-rendered image (including meshes) and is not part of the light-source slots, so slots `1..` remain available to you.

**Performance.** Lighting is calculated per vertex (Gouraud) or per face (flat). One sun costs about 1 μs, while a specular highlight or a point light costs about 2 μs. As long as neither the object nor the light moves, the result comes from the cache and costs nothing.

## Shading and Material

### Mode

The global mode is selected with `r.setShadingMode(mode)`. An individual object can override it using `inst->setShadingOverride(mode)` and restore the global mode with `inst->clearShadingOverride()`.

| Mode | How lighting is calculated | Use |
| --- | --- | --- |
| `SHADING_FLAT` | Default mode. One colour per face; only the sun and ambient light are calculated, and point sources have no effect | Fastest low-poly look |
| `SHADING_GOURAUD` | Calculated at vertices and smoothly interpolated between them | Good balance |
| `SHADING_PHONG` | Calculated for every pixel | Most vivid highlights; most expensive mode |

Phong is not used for textured objects: texture pixels are lit per vertex, as in `SHADING_GOURAUD`, because calculating lighting for every pixel on top of texture sampling would cost twice as much and look almost the same.

Phong is fastest in a scene with only directional lighting and a material without specular highlights (`matte()`). Specular highlights, rim lighting, and point lamps make it more expensive.

### Material - `ShadingParams`

A material is a set of numeric parameters that define a surface's "character". It is best to start with a preset and adjust individual fields if needed.

```cpp
setShading(glossy());            // once at startup

ShadingParams dusk = soft();     // sunset: softer and darker

dusk.exposureCoeff = 0.9f;
setShading(dusk);
```

| Preset | Character |
| --- | --- |
| `balanced()` | Engine's regular appearance (default) |
| `matte()` | No highlights: ceramic, plaster, fabric. Cheapest option |
| `soft()` | Subtle highlight: plastic, skin |
| `glossy()` | Noticeable highlight and rim: metal, varnish |
| `punchy()` | High-contrast "game" look |

| Field | What it does |
| --- | --- |
| `diffuseStrength` | Diffuse-light strength (`0` means the surface does not react to light) |
| `diffuseWrap` | 0..1: how far light wraps around to the shadow side (softer shadows) |
| `specularStrength`, `shininess` | Highlight strength (`0` is matte) and size (higher values make it narrower and sharper) |
| `rimStrength` | Edge lighting |
| `hemiScale` | How strongly the sky and ground tint the top and bottom of an object |
| `ambientBase` | Minimum light level, even in shadow |
| `exposureCoeff`, `toneKnee` | Brightness and softness of overexposed areas |
| `saturation` | Saturation after lighting (`1` means unchanged) |

`setShading(p)` changes the material between frames; `getShading()` reads it.

### Lighting Calculations for Custom Effects

To light something of your own (a sprite or marker) in the same way as the engine, call the lighting functions directly.

| Call | What it calculates |
| --- | --- |
| `lightPoint(pos, normal, camPos, lights, n, base, out)` | Full lighting at a point, including highlights |
| `lightTriangle(v0, v1, v2, lights, n, base, out)` | Face lighting based on its triangle, using directional sources only and no highlights |
| `lightLambert(normal, lights, n, base, out)` | Diffuse lighting from directional sources only; the least expensive option |

The surface colour `base` and result `out` are each passed as three floating-point values from 0 to 1 (red, green, blue). Convert the result back with `rgbF`. Before calling a function, call `prepare()` on every `Light`.

```cpp
float lr, lg, lb;
lightLambert(normal, r.getLights(), r.getLightCount(), baseR, baseG, baseB, lr, lg, lb);
Color lit = rgbF(lr, lg, lb);
```

**Performance.** Calculating one point takes 1.5 μs for a matte surface lit by the sun and about 3 μs with a highlight and four suns. Flat shading calculates one point per face, Gouraud per vertex, and Phong per pixel.

## Lamps

A lamp is dynamic light applied to the **already-rendered image** of a band. Each pixel receives the lamp's colour according to its distance from the lamp in world space. This is how you create a flashlight, fireplace, candle, or muzzle flash - anything that moves or flickers. The cost depends on how many pixels the lamp covers, not on the number of faces in the scene. Lamps that cover the same pixels are blended in one pass (up to three at a time).

There are three kinds of lamps. A **point light** shines in all directions and fades at the edge of its range. A **spotlight** casts a soft-edged cone and makes a round or oval pool of light, like a torch, headlight or ceiling lamp. A **window** sends a rectangular beam in one direction, producing the rectangular or parallelogram-shaped patch you see from a window, doorway, hatch or ceiling panel. Emissive objects (`setEmissive`) create lamps of their own.

```cpp
r.setMainDirectionalLight(Vector3(0, -1, 0), BLACK, 0.0f);          // dark room
r.setLamps(true);                                                   // lamps are disabled by default

const int fire  = r.addLamp(Vector3(0, 1.2f, 0), rgb(255, 160, 80), 6.0f, 1.4f);
const int torch = r.addSpot(cam.eye, cam.forward(), rgb(255, 240, 200), 10.0f, 22.0f, 1.4f);
r.getLamp(fire)->flicker = 0.3f;                                    // the fire flickers automatically

// every frame
r.getLamp(torch)->position  = player.hand;
r.getLamp(torch)->direction = player.aim;
```

| `Renderer` call | Description |
| --- | --- |
| `addLamp(pos, color, range, intensity = 1)` | Point lamp; returns its ID (`-1` if `range <= 0`) |
| `addSpot(pos, dir, color, range, angleDeg, intensity = 1, beam = 0)` | Spotlight; `beam > 0` adds a visible shaft (see [Light Shafts](#light-shafts)) |
| `addWindow(corner, sideA, sideB, dir, color, range, intensity = 1, beam = 0)` | Window: opening corner, its two sides, light direction, and range; `beam > 0` adds a shaft of the same shape |
| `getLamp(id)` | Pointer to a lamp for in-place changes (`nullptr` if the ID does not exist) |
| `removeLamp(id)`, `clearLamps()`, `getLampCount()` | Remove a lamp (later IDs shift), remove all lamps, or get the lamp count |
| `setLamps(bool)`, `isLamps()` | Enable or disable all lamps (disabled by default); disabling them releases memory |
| `setLampAlbedo(0..1)` | How much the surface colour affects lamp light (0.85 by default): `0` makes every surface receive the same light, while `1` lets the surface colour and texture fully determine how much light it receives |
| `applyLamps()` | Apply lamps to the current band - only in a manual loop (`drawFrame` does this automatically) |

The `Lamp` fields are listed below.

| Field | Description |
| --- | --- |
| `position`, `color`, `range`, `intensity` | Position, colour, radius, and strength (`0` disables it; values above `1` create a wider, brighter core) |
| `direction`, `angle`, `soft` | For a spotlight: direction, half-angle up to 89°, and edge softness `0.02..1` (0.3 by default). A window uses `direction` and `soft`, but does not read `angle` |
| `sideA`, `sideB` | Sides of the window opening, starting at `position`. If both are non-zero, the lamp is a window; zero them to turn it back into a point light or spotlight |
| `beam` | For a spotlight or window: brightness of the visible shaft in the air (`0` means none). See [Light Shafts](#light-shafts) |
| `flicker` | `0..1`: how much the strength "breathes" like a flame (`0` is steady light, `0.3` is a campfire or candle); each lamp has its own phase, and its shaft flickers with it |

A window is a prism - a volume with flat sides, like `windowShaft` - so the footprint on the floor is an exact continuation of the beam.

```cpp
const Vector3 sun(0.85f, -0.7f, 0.25f);                    // light direction; no normalisation required
r.addWindow(Vector3(-10, 2.8f, -1.5f),                     // lower corner of the opening
            Vector3(0, 0, 3), Vector3(0, 3.6f, 0),         // width and height
            sun, rgb(255, 232, 185), 13.0f, 0.9f, 2.4f);   // range, strength, shaft
```

`dir` does not have to be perpendicular to the opening (oblique light creates a skewed footprint), but it cannot lie in the opening's plane. `range` is the length of the beam along `dir`, and the light fades near its end, so allow some extra distance beyond the floor. A window does not calculate shadows from objects, however, so a crate in the beam does not block the floor behind it.

Lamp light fades smoothly, is multiplied by the surface colour, and does not wash out bright areas. The lamp takes the surface colour from the already-rendered image, so it preserves that image's shading. `setLampAlbedo` values closer to 0 reduce this dependency.

Lamps only see the frame's depth buffer; they do not have surface normals. Therefore, a lamp illuminates floors and walls according to distance, not the angle of incidence.

**Performance.** The cost is determined by the number of screen pixels reached by the light: one point lamp covering the whole screen costs 10 ms, three cost 17 ms, six cost 30 ms, twelve cost 48 ms, and eight small lamps cost 9 ms. A window costs 5-11 ms, while a lamp behind the camera costs 0.1 ms.

## Shadows

A shadow is a soft, darkened "decal" on the already-rendered image. The engine builds a projection of each shadow-casting object from the light's point of view. Shadows are produced by the main light (slot 0); their edges are sharp near an object and blurred farther away.

```cpp
r.setMainDirectionalLight(Vector3(-0.5f, -0.8f, 0.4f), WHITE, 1.0f);
r.setShadowOpacity(0.65f);
r.setShadowSoftness(0.5f);

ground->mesh()->setCastShadows(false);   // floors and walls only receive shadows
crowd->setBlobShadow(true);              // inexpensive round spots for a crowd
```

No more than `setShadowLimit(n)` objects receive soft silhouette shadows per frame (10 by default, capped at `PIP3D_MAX_SHADOWS`): the nearest and largest objects are selected. All other objects automatically receive a round blob shadow, which is dozens of times cheaper. An object that casts a shadow does not receive its own shadow, so large surfaces (ground, walls, rooms) must have `setCastShadows(false)`. Objects with baked lighting neither receive nor cast shadows because their shadows are already baked.

| `Renderer` call | Description |
| --- | --- |
| `setShadows(bool)` | All shadows (enabled). Disabling them releases memory |
| `setShadowOpacity(0..1)` | How strongly shadows darken the surface (0.7 by default) |
| `setShadowSoftness(0..1)` | Penumbra softness (0.4 by default) |
| `setShadowLimit(n)`, `getShadowLimit()` | Number of silhouette shadows per frame (10 by default); other objects get blob shadows |
| `setShadowColor(color)`, `setShadowColorAuto()` | Custom shadow colour or a sky-derived colour (default) |

### Round Blob Shadows

`inst->setBlobShadow(true, radius = 0)` replaces a silhouette shadow with a round spot on the ground beneath the object. The light and the object's shape are ignored, but this shadow costs almost nothing and is suitable for crowds, props, and distant objects. The spot fades with height and does not paint over steps or objects in front of it.

The renderer needs to know where the ground is. Set it with one of these calls:

| `Renderer` call | Description |
| --- | --- |
| `setShadowPlaneY(y)` | Flat ground at height `y` (0 by default) |
| `setShadowGround(fn)` | `float fn(float x, float z)` - height of uneven ground at a point |
| `setPhysicsWorld(&world)` | Find the ground beneath an object using a physics ray; if nothing is found, the two methods above are used |

**Performance.** A silhouette shadow for one large nearby object costs 3 ms, three cost 8 ms, six cost 16 ms, and 24 small spheres cost 18 ms. Round blob shadows cost 2.6 ms for 6 objects and 3.4 ms for 24.

## Light Shafts

A visible beam in dusty air, such as sunlight through a window, a flashlight cone, or a searchlight beam. Shafts are disabled by default.

```cpp
r.shafts().setEnabled(true);

// sunlight through a window: opening corner, two sides, direction, colour, length, strength
r.shafts().add(windowShaft(Vector3(-10, 2.8f, -1.5f), Vector3(0, 0, 3.0f), Vector3(0, 3.6f, 0),
                             Vector3(0.85f, -0.7f, 0.25f), rgb(255, 232, 185), 8.0f, 2.2f));

// cone from a point: origin, direction, colour, length, angle, strength
r.shafts().add(spotShaft(Vector3(0, 6, 0), Vector3(0, -1, 0), rgb(255, 240, 205), 6.0f, 20.0f));

// for a lamp (spotlight or window), enable the shaft with the beam value
r.addSpot(Vector3(4, 7.7f, 0), Vector3(0, -1, 0), rgb(255, 240, 205), 8.5f, 20.0f, 1.0f, 1.1f);
```

A shaft is a volume, not an image, so you can walk around it and enter it. Walls and objects in front of it occlude it down to the pixel level. There are no shadows inside the shaft itself, so an object standing in the beam does not cut a dark stripe behind it.

| Call | Description |
| --- | --- |
| `windowShaft(corner, sideA, sideB, dir, color, range, intensity = 1)` | Beam through a rectangular opening: `corner` is the opening corner, `sideA` and `sideB` are its sides, and `dir` is the light direction |
| `spotShaft(pos, dir, color, range, angleDeg, intensity = 1)` | Cone from a point; `angleDeg` is the angle from the axis to the edge, 1…85° |
| `r.shafts().setEnabled(bool)`, `isEnabled()` | Enable all shafts; disabling them releases memory |
| `add(shaft)`, `get(id)`, `remove(id)`, `clear()`, `count()` | Manage shafts. There can be no more than 8 at once, including lamps with `beam` set; `add` returns `-1` if no slot is available. `remove` shifts the IDs of later shafts |
| `setDensity(0..4)`, `getDensity()` | Haze density and overall shaft brightness (1 by default) |
| `setGlare(0..1)`, `getGlare()` | How much brighter a shaft becomes when looking towards the light (0.5 by default) |
| `r.applyShafts()` | Apply shafts to a band - only in a manual loop, after geometry |

The `Shaft` fields that are convenient to change at runtime are listed below.

| Field | Description |
| --- | --- |
| `position`, `direction`, `color` | For a window, `position` is the opening corner |
| `range` | Shaft length in metres; shorter is cheaper |
| `intensity` | Strength; `0` disables the shaft at no cost |
| `soft` | Edge softness, 0.05…1: the fraction of the shaft's half-width over which it fades out. 0.7 for a cone, 0.35 for a window |
| `angle`, `sideA`, `sideB` | Cone angle; opening sides (for a window, `angle = 0`) |

Place the window rectangle along the inside edge of the frame in the wall. The shaft fills the opening itself, and the midpoint of its soft edge falls on the frame. This makes the light appear to come through the window, although a thin wall may show a faint halo around the window from outside the building.

**Performance.** Cost grows with the shaft's screen area. Across the whole frame, one cone costs 1.3 ms, three cones 3.5 ms, one window 2.3 ms, and four windows 5 ms. Eight different shafts cost 9 ms, eight small ones 1.2 ms, and shafts behind the camera 0.3 ms. When enabled, shafts use less than 2 KB of heap memory, and about 6 KB of fast code is included in the firmware only if the application calls `setEnabled` at all.

## Baked Light

Lighting and shadows for a static scene can be calculated in advance on a PC. The board then only reads the finished data from flash. The static world looks as though it had been ray-traced, while costing less than regular lighting.

Baking produces three kinds of data.

- A **lightmap** stores light and shadow for each texel on a surface.
- A **baked texture** stores the lighting multiplied by the surface colour in the object’s own texture.
- **Light probes** form a grid of points that store lighting. Moving objects sample nearby probes.

Lighting is baked on the GPU through Vulkan. The baker accounts for the sun, lamps, spotlights, windows and emissive objects, with soft shadows and up to 16 light bounces that pick up surface colours and textures. The sky lights the scene from all sides. Smooth surfaces keep their continuous shading, and seams between UV islands are smoothed automatically. The bake accounts for texture transparency and relief. Denoising removes grain while preserving sharp shadow edges.

Baking is a separate step on the computer. The baker builds the engine together with your application, waits for `app_main` to construct the scene, and calculates the lighting. For this, the application must call `Bake::runBake` under `#if defined(PIP3D_BAKE)`.

```cpp
#include <vector>
#include <Pip3D.hpp>
using namespace pip3D;

#if defined(PIP3D_BAKE)
#include "Core/BakeConfig.hpp"                  // baker settings (available only during baking)
#elif __has_include("Lighting/BakedMain.hpp")
#include "Lighting/BakedMain.hpp"               // this file is generated by the baker
#define HAS_BAKED
#endif

static std::vector<MeshInstance *> scene;       // all static objects

// in app_main, after the scene has been built and lighting configured:
#if defined(PIP3D_BAKE)
    r.setLightmaps(true);
    Bake::BakeConfig cfg;
    cfg.texelsPerMeter = 6.0f;                  // higher means sharper shadows but more flash usage
    Bake::configureFromEnv(cfg);
    Bake::runBake(r, scene, cfg);
    return;                                     // no need to continue on the PC
#elif defined(HAS_BAKED)
    r.setLightmaps(true);
    BakedMain::apply(r, scene);                 // place lightmaps (or textures) and probes
#endif
```

```bash
python Tools/Utils/Bake/Bake.py light main/main.cpp                # UV2 lightmaps
python Tools/Utils/Bake/Bake.py light main/main.cpp --textures     # light directly in object textures
python Tools/Utils/Bake/Bake.py light main/main.cpp --clean        # from scratch
```

The result is saved to `main/Lighting/Baked<Filename>.hpp`, with previews in `Tools/Output/Bake/Light/<name>/Preview/`. Set `PIP3D_BAKE_SCENE` to bake variants such as day and night. Bake again after changing the scene or lighting. `BakedMain::apply` expects the same objects in the same order. Baking requires CMake, a C++23 compiler and Vulkan. A mid-range GPU takes about a minute and a half to bake a room with 600,000 texels.

**Two modes.** A lightmap stores only the light colour for each texel and is multiplied by the object's texture at render time. It uses tens of kilobytes per object, while the texture itself remains shared by all copies.

Texture mode (`--textures` or `cfg.textures`) combines lighting with the surface texture in advance and creates one RGB565 texture per object. This speeds up rendering at the cost of several times more flash. `cfg.textureTexels` and `cfg.textureMax` set the resolution. The baker uses 8×4 tiles and generates up to three mip levels.

Both modes are applied through the same `BakedMain::apply` call.

The baker supports point lights (`addLamp`), spotlights (`addSpot`), windows (`addWindow`), directional lights (`setMainDirectionalLight`, `setLight`) and emissive meshes (`setEmissive`). Source size determines shadow softness. Lighting parameters use the same units as the renderer.

Small, highly detailed models whose map would take more space than the surface itself are skipped by the baker, which reports them; probes illuminate them instead. Areas hidden by other objects receive no light, so the baker detects them and fills them using neighbouring areas to prevent black borders at seams.

At runtime, lighting for baked objects comes from their lightmap or baked texture. Moving objects can sample the probe grid through `r.setProbes(grid)`. To assign baked data manually, use `inst->setLightmap(&map, uv)` or `inst->setBakedTexture(&tex, uv)`.

Every object has its own lightmap in flash (it does not use RAM). The baker compresses it several times over with no noticeable difference. Precision is controlled by `cfg.lightmapTolerance` (1 RGB565 level by default; `0` disables compression). The probe grid is also packed, but losslessly.

| Call | Description |
| --- | --- |
| `r.setLightmaps(bool)` | Enable or disable baked lighting |
| `r.setProbes(grid)`, `clearProbes()`, `getProbes()` | Probe grid from which dynamic objects receive lighting and shading |
| `inst->setLightmap(...)`, `hasLightmap()` | Assign a lightmap to an object / check whether it has one |
| `inst->setBakedTexture(&texture, uv)`, `bakedTexture()` | Assign a baked texture (colour combined with lighting) and its UV mapping; `nullptr` removes it |
| `inst->setProbes(false)` | Do not receive probe lighting (for example, when an object is emissive) |

Baker settings are stored in `Bake::BakeConfig` and read from environment variables (`Bake::configureFromEnv`):

| Field (`PIP3D_BAKE_*` variable) | Default | Description |
| --- | --- | --- |
| `texelsPerMeter` (`TEXELS`) | 6 | Lightmap density in texels per metre. A single map can hold up to 65,536 texels. For a large mesh, the baker reduces the density and issues a warning, so long walls and floors are best split into chunks |
| `detail[mesh]` | 1 | Density multiplier for an individual mesh: `cfg.detail[tree] = 0.3f` saves space for a distant forest; `2.0f` sharpens shadows on nearby objects |
| `textures` (`TEXTURES`), `textureTexels` (`TEXTURE_TEXELS`), `textureMax` (`TEXTURE_MAX`) | off, 16, 512 | Texture mode and its density |
| `directSamples` (`DIRECT`) | 64 | Direct-light samples per texel |
| `bounceSamples` (`SAMPLES`) | 512 | Bounced-light paths per texel; denoising removes the noise |
| `bounces` (`BOUNCES`) | 16 | Maximum number of light bounces; a path ends earlier when almost no light remains |
| `clampIndirect` (`CLAMP`) | 6 | Upper brightness limit for one bounced-light sample; removes fireflies |
| `lampRadius` (`LAMP_RADIUS`) | 0.1 | Lamp radius, which controls the softness of its shadows |
| `sunAngularRadius` (`SUN_RADIUS`) | 0.04 | Sun-disc angular radius in radians; larger values produce softer shadows farther from objects |
| `probes` (`PROBES`), `probeCell` (`PROBE_CELL`), `probeSamples` (`PROBE_SAMPLES`) | on, 2, 512 | Probe grid, cell spacing in metres, and samples per probe |
| `probeArea` | entire scene | Box in which probes are placed. On a large map, cover the areas where characters and vehicles move; the rest receives lighting from the edge of the box |
| `denoisePasses` (`DENOISE`) | 4 | Number of denoising passes; `0` disables denoising |
| `lightmapTolerance` (`LM_TOL`) | 1 | Lightmap compression precision; `2` saves about one fifth of flash at the cost of barely visible banding on flat walls |

The baker writes the `ProbeGrid`, but you can fill your own grid in the same way. `r.setProbes(grid)` prepares it automatically.

| `ProbeGrid` field | Description |
| --- | --- |
| `origin`, `cellSize`, `cellSizeY` | Grid corner and spacing between probes in metres (`cellSizeY = 0` means the same as `cellSize`) |
| `dimX`, `dimY`, `dimZ` | Number of probes along each axis |
| `bricks`, `cells`, `palette` | 4×4×4 bricks: `0x8000 \| index` means the entire brick uses one palette probe; otherwise, it is the index of its 64 entries in `cells`. A probe is 16 bits: sun visibility (5 bits), sky light (5), baked light (4), tint index (2) |
| `tint[4]` | Baked-light colours |
| `probeAt(x, y, z)`, `sample(pos, ...)` | One probe / lighting at a position |

Probe lighting is calculated once and stored with the object until its lighting or pose changes. Therefore, an object using probes costs almost the same as one without them. Objects with lightmaps do not receive or cast dynamic shadows.

**Performance.** A lightmap adds one more texture lookup per pixel: a room where the lightmap covers the entire screen runs at 16.7 frames per second, compared with 22 without lighting. In texture mode, the same room reaches 22.4.

---
