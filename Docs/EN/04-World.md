# World

Sky, clouds, time of day, fog, weather, water, and reflections, as well as elements rendered directly in the scene: sprites, decals, and particles. All of these are configured through renderer calls and cost almost nothing while disabled.

## Sky

The frame background is a gradient that follows the camera's pitch, optionally with a sun disc and clouds. Inside `drawFrame`, the sky is rendered automatically. In a manual band loop, call `r.drawSky()` at the beginning of every band. Particles, sprites that do not write depth, and the HUD are rendered after the geometry.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

r.setSky(SUNSET);                                             // built-in preset
r.sky().setColors(rgb(24, 30, 70),                            // or custom sunset: top, horizon, ground
                  rgb(255, 140, 70),
                  rgb(40, 24, 36));

const Vector3 toSun(0.4f, 0.55f, 0.7f);                       // direction TOWARDS the sun
r.setSun(toSun, rgb(255, 225, 170));                          // visible disc
r.setMainDirectionalLight(-toSun, rgb(255, 225, 170), 1.1f);  // light from the same direction
```

The `SkyType` presets are listed below. After `setSky`, the main light colour is adjusted to match the sky.

| Preset | Appearance |
| --- | --- |
| `DAY`, `MIDDAY` | Clear day, pale midday |
| `DAWN`, `SUNSET` | Dawn, sunset |
| `NIGHT` | Night |
| `OVERCAST`, `STORM` | Overcast, thunderstorm |
| `SANDSTORM`, `SPACE`, `ALIEN` | Sandstorm, space, alien planet |
| `CUSTOM` | Your own colours (after `setColors`) |

| `Renderer` call | Description |
| --- | --- |
| `drawSky()` | Render the band's background: sky, sun, clouds |
| `setSky(type)` | Select a preset |
| `setSky(bool)` | Enable or disable the sky |
| `sky()` | Get the `Sky` object for custom colours |
| `setClearColor(color)` | Background colour when the sky is disabled |
| `setSun(toSun, color, intensity = 1)` | Sun disc. `toSun` is the direction towards the sun; `intensity` 0..1 is brightness (`0` means no disc) |
| `setSun(bool)`, `isSun()` | Sun disc (and lens flare, which is attached to the sun) |
| `getSunDir()` | Sun direction |

The `Sky` object controls sky colours. Retrieve it with `r.sky()`.

| `Sky` method | Description |
| --- | --- |
| `setPreset(type)` | Built-in sky for the selected `SkyType` |
| `setColors(top, horizon, ground)` | Custom colours: top, horizon line, and ground |
| `getType()`, `getTop()`, `getHorizon()`, `getGround()` | Read the current values |
| `isEnabled()` | Whether the sky is enabled |
| `getLightTemp()` | Light temperature in kelvin, appropriate for this sky |
| `colorAt(y)` | Gradient colour at screen row `y`, taking weather haze into account |

**Performance.** The gradient takes 0.26 ms per frame, or 0.37 ms with the sun. Sky covered by geometry is not rendered.

## Clouds

This is a cloud layer rendered over the sky and sun by `drawSky`. It drifts with the wind automatically (like water and weather, based on frame time, so there is no need to call `update`). Clouds are disabled by default.

```cpp
r.clouds().setEnabled(true);
r.clouds().setColor(rgb(252, 252, 255));
r.clouds().setAlpha(0.92f);
r.clouds().setHeight(900.0f);
r.clouds().setScale(1200.0f);
r.clouds().setWind(25.0f, 4.5f);   // wind direction (degrees) and speed, m/s
```

| `r.clouds()` call | Description |
| --- | --- |
| `setEnabled(bool)`, `isEnabled()` | Enable or disable clouds |
| `setColor(color)`, `getColor()` | Colour of the lit side (the shadow side is calculated from it) |
| `setShadowColor(color)`, `setShadowColorAuto()` | Custom colour for the shadow side; by default, it is calculated from the cloud and sky colours |
| `setAlpha(0..1)`, `getAlpha()` | Maximum opacity |
| `setHeight(m)`, `getHeight()` | Layer height (world-space Y; 800 by default). The higher the camera rises, the closer the clouds appear |
| `setScale(m)`, `getScale()` | Size of one pattern repeat (1000 by default) |
| `setWind(degrees, m/s)` | Wind direction and speed |
| `reset()` | Restore the default colour and opacity |

The cost depends on visible sky pixels, so looking straight up takes about 7 ms per frame. Areas covered by geometry are not calculated.

## Time of Day

`TimeOfDay` is a daily cycle managed by one object. The sky, sun, clouds, and scene lighting follow its clock. The sun travels along an arc from east to west, light is weaker at night, and the colours become warmer at sunset and dawn.

```cpp
r.clouds().setEnabled(true);
TimeOfDay tod;
tod.begin(r, 17.0f, 90.0f);       // 17:00; a full day lasts 90 seconds

// every frame, before drawFrame
tod.update(dt);

if (buttonPressed)
    tod.setTime(0.0f);            // jump to midnight
```

| Call | Description |
| --- | --- |
| `begin(r, hour = 12, dayLengthSeconds = 120)` | Attach to a renderer and set the starting hour and length of the day |
| `update(dt)` | Advance the clock and update the sky, clouds, and lighting. Once per frame |
| `setTime(hours)`, `getTime()` | Set and read the hour (0..24) |
| `setDayLength(seconds)` | Length of a day; `0` stops the clock |
| `getDaylight()` | Daylight level from 0 to 1: 0 at night, 1 from 07:00 to 19:00 |

`TimeOfDay` changes the sky colours (the sky becomes `CUSTOM`), clouds, sun, and main light itself, so you do not need to set those parameters separately. With `reflectSky()`, the sky reflection map is also redrawn one cube face per frame while the sky changes.

**Performance.** `update` takes about 4 μs. Redrawing the sky map for reflections (`reflectSky`, 32×32) takes 0.35 ms per face, one face per frame.

## Fog

Depth fog blends distant objects into the fog colour to create a soft haze. Density is measured in inverse metres. Use `4 / distance` as a starting point to hide nearly everything at that distance (`0.04` for about 100 m or `0.02` for about 200 m). Fog uses no resources when disabled.

```cpp
r.setSky(OVERCAST);
r.setFog(0.03f);                              // colour follows the sky horizon

if (night)
    r.setFog(0.08f, rgb(10, 12, 20));         // denser fog and a custom colour
if (inCave)
    r.setFog(false);                          // settings are retained
```

| `Renderer` call | Description |
| --- | --- |
| `setFog(density)` | Enable fog with the specified `density` (0.01 is light, 0.05 is dense); the current colour is retained (sky horizon by default) |
| `setFog(density, color)` | Same, but set a custom colour immediately |
| `setFog(bool)` | Disable or enable without changing settings (disabled by default) |
| `setFogColor(color)` | Set a custom colour; fog no longer follows the sky |
| `setFogColorAuto()` | Restore the sky-horizon colour |
| `getFogColor()`, `getFogDensity()` | Read the current settings |

### Fog in Custom Rendering

The engine's rasterizers account for fog automatically. If you write pixels directly, pass them through `Fog`.

```cpp
// in the overlay callback for band: an emissive point in world space
const Vector3 p = r.project(sparkPos);                               // screen x, y, and depth z
const int x = (int)p.x, row = (int)p.y - band * SCREEN_BAND_HEIGHT;
if (x >= 0 && x < SCREEN_WIDTH && row >= 0 && row < SCREEN_BAND_HEIGHT && !r.getZBuffer().hidden(x, row, p.z))
{
    const Fog fog = fogNow();                                        // fog settings for this frame
    r.getFrameBuffer()[row * SURFACE_WIDTH + x] = fog.fade(YELLOW.rgb565, p.z, x, (int)p.y);
}
```

| `Fog` | Description |
| --- | --- |
| `fogNow()` | Fog settings as they apply in the current frame |
| `on()` | Whether fog is enabled |
| `blend(color565, z, x, y)` | Colour seen through fog at depth `z` and screen pixel `x, y` |
| `fade(color565, z, x, y)` | For colours added to the image, fog attenuates them instead of tinting them |

**Performance.** The fog table is recalculated only when settings change (0.1 ms). Flat triangles with fog are about 20% slower, and textured triangles about 35% slower.

## Weather

Weather includes rain, snow, and lightning. It is rendered by `r.applyPost()` together with the other effects and automatically changes the sky, clouds, and fog.

```cpp
r.setFog(0.04f);                         // weather will reduce this fog's visibility range
r.weather().setRain(0.8f);                // the sky, clouds, and fog will darken automatically
r.weather().setWind(0.25f);
r.weather().setLightning(4.0f);           // an average of four flashes per minute

// inside drawFrame's overlay (or in a manual loop), after flushQueue:
r.applyPost();
```

| `r.weather()` call | Description |
| --- | --- |
| `setRain(0..1)`, `getRain()` | Rain intensity. `0` means dry weather and has no cost |
| `setSnow(0..1)`, `getSnow()` | Snow intensity; rain and snow can be enabled together |
| `setWind(-1..1)`, `getWind()` | Wind: tilts raindrops and moves snowflakes to the right or left |
| `setRainColor(color)`, `getRainColor()` | Raindrop colour |
| `setLightning(per minute)`, `getLightning()` | Average number of lightning flashes per minute (0..60) |
| `flash(strength = 1)` | Trigger one flash immediately |
| `setSplashes(bool)`, `hasSplashes()` | Splashes on the floor (enabled by default) |
| `setSkyAuto(bool)`, `isSkyAuto()` | Automatically turn the sky and clouds grey to match the weather (enabled). Disable to set sky colours yourself |
| `setFogAuto(bool)`, `isFogAuto()` | Automatically reduce fog visibility according to the weather (enabled). Weather does not enable fog by itself |

**Performance.** Across the whole frame, heavy rain `setRain(1)` costs about 0.9 ms, snow `setSnow(1)` costs 0.7 ms, and together they use 0.9 ms. Memory for raindrops (≈ 6 KB) and snowflakes (≈ 4 KB) is allocated at the first rain or snowfall and released when they stop.

## Water

Water is an ordinary flat mesh (`Plane`), and its level comes from the height of its instance. Every pixel is calculated separately across both cores. Water uses no heap memory. There are no object reflections because water only blends in the sky colour.

```cpp
MeshInstance *lake = new MeshInstance(new Plane(70.0f, 70.0f, 1));
lake->setPosition(0.0f, 0.0f, 0.0f);          // water level
r.water().setWaves(0.6f);

// render water AFTER flushQueue; with drawFrame, do this in overlay:
r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int band) { r.drawWater(lake); });
```

There can be no more than two bodies of water in a frame, and their settings are shared. The water mesh is a regular `Plane(w, h, 1)` (2 triangles), because a grid of dozens of faces adds nothing and makes water twice as expensive.

Built-in styles set all parameters at once; you can then adjust any of them.

```cpp
r.water().setStyle(Swamp);            // muddy green water with almost no waves
r.water().setColor(rgb(40, 46, 20));  // and a custom tint
```

| `WaterStyle` | Appearance |
| --- | --- |
| `Lake` | Lake: muddy grey-green water, soft ripples (default) |
| `Sea` | Sea: dark blue, transparent water, large waves, foam |
| `River` | River: cloudy greenish water, fast current (direction set with `setFlow`) |
| `Pool` | Swimming pool: light blue, very transparent, almost still |
| `Swamp` | Swamp: dark green-brown, opaque, still water |

| `r.water()` call | Description |
| --- | --- |
| `setStyle(style)` | Built-in water style (see table above) |
| `setColor(c)`, `setShallow(c)` | Water-body colour and shallow-water tint (used to colour the visible bottom) |
| `setClarity(metres)` | How far down the bottom is visible (0..60, 2.5 by default). `0` means opaque water, the fastest mode |
| `setSky(0..1)` | How much sky is visible in the water (0.72 by default). It increases towards the horizon according to Fresnel; objects are not reflected |
| `setGlint(0..1)` | Sun path and highlights on waves |
| `setFoam(0..1)` | Foam near the shore and around anything standing in the water |
| `setWaves(0..1)` | Wave intensity: 0 is calm, 1 is a storm |
| `setWaveLength(m)` | Longest wavelength (0.3..40, 3 by default); shorter waves are generated from it automatically |
| `setSpeed(k)`, `setFlow(degrees)` | Wave speed (0..8) and travel direction |
| `setSight(metres)` | Underwater visibility (14 by default) |
| `setUnderwater(bool)` | Underwater view when the camera is below the surface (enabled) |
| `splash(point, strength = 1)` | Splash: expanding rings and irregular foam (strength 0.05..3). Up to 8 splashes at once; the oldest is replaced by a new one |
| `setDrops(&particles)` | Connect particles: each `splash` automatically emits drops (their number and height increase with strength). `nullptr` disables drops |
| `cast(from, direction, range, &point)` | Cast a ray to the water: returns `true` and the surface point, taking waves into account (within the water mesh by default). For shots and footsteps |
| `submerged()` | Whether the camera is currently underwater - useful for sound and bubbles |
| `onSurface()` | Whether the camera is at the surface: part of the frame is still above water while the lower part is underwater |
| `getColor()`, `getShallow()`, `getClarity()`, `getSky()`, `getGlint()`, `getFoam()`, `getWaves()`, `getWaveLength()`, `getSpeed()`, `getFlow()`, `getSight()`, `hasUnderwater()` | Current settings |

### Cost and Detail

`r.drawWater(lake, detail)` (the `detail` field in `WaterNode`) selects the amount of work. For water, `detail` ranges from 0 to 2.

| `detail` | What is calculated | Water cost per frame |
| --- | --- | --- |
| `2` (default) | 8 wave octaves, bottom and shallow-water foam, highlights, rings | 10.6 ms |
| `1` | 3 octaves, bottom and foam, rings, no highlights | 8.1 ms |
| `0` | 1 octave, no bottom or rings, no highlights | 6.3 ms |

The measurement was taken on a lake against a low sun, with water covering two thirds of the screen. Looking straight down (water covering the entire screen), `detail = 2` costs about 13 ms.

### Splashes

When an object falls into water, a bullet hits the water, or someone steps into shallow water, `splash` draws rings and foam on the surface. If particles are connected (`setDrops`), it emits drops automatically.

```cpp
r.water().setDrops(&fx);                        // once at startup; fx is your Particles object

// shot: cast a ray to the water, then create a splash
Vector3 hit;
if (r.water().cast(muzzle, aim, 80.0f, hit))
    r.water().splash(hit, 0.5f);

// an object falls into water: strength depends on its entry speed
if (before.y > r.water().level() && now.y <= r.water().level())
    r.water().splash(now, speed * 0.25f);
```

For a bullet, `0.3..0.5` is enough. For a fallen crate, use `splash(p, 2.0f)`. For physics bodies, it is convenient to place a trigger (`Body::setTrigger`) in the water and call `splash` for the `enter` event in `PhysicsWorld::onTrigger`.

### Floating Objects

| Call | Description |
| --- | --- |
| `level()` | Water level (height of the calm surface) |
| `height(x, z)` | Water height above a point, including large waves (ripples do not move objects, so they do not jitter) |
| `normal(x, z)` | Surface normal at a point: the slope of the large wave |
| `bob(object, heading = 0, draft = 0)` | Place an object on the water according to wave height and slope. `heading` is rotation around the vertical axis in degrees; `draft` is how far the object sits in the water (negative values raise it) |

```cpp
r.water().bob(boat, boatYaw, 0.3f);      // the boat bobs with the waves, with a 30 cm draft
```

## Environment Reflections

**Environment reflections** are surface highlights whose colour depends on the surroundings. A mirror, chrome, or a glossy floor gets this colour not from nearby objects, but from a pre-rendered image called an **environment map**: six cube faces containing the sky or a room. The engine selects the appropriate area based on the reflection direction, so real-time objects are not visible in the reflection.

```cpp
r.setSky(SUNSET);
r.reflectSky();                                   // map from the sky; updates automatically

MeshInstance *knot = new MeshInstance(new TrefoilKnot(0.28f, 96, 12));
knot->setReflect(1.0f);                           // chrome

MeshInstance *ball = new MeshInstance(new Sphere(0.55f, 24));
ball->setColor(rgb(90, 120, 255));
ball->setReflect(1.0f);                           // object colour tints the reflection: blue metal
```

`setReflect()` replaces texturing and baked lighting with the reflection. Use [gloss](#glossy-floor) for a textured floor.

| Call | Description |
| --- | --- |
| `inst->setReflect(amount, map = nullptr)` | Reflection amount from 0 to 1 and, optionally, a custom map for this object |
| `r.reflectSky(on = true, shift = 0)` | Sky-based map: the engine renders the sky into a cube and updates it when the sky changes. `shift` is the face size as a power of two; 64 by default when PSRAM is available, otherwise 32. `reflectSky(false)` releases memory |
| `r.setEnvMap(map)` | Set a shared, ready-made map (`const CubeMap *`) |

**`CubeMap`** is a cube-shaped environment map: six square faces stored consecutively in one buffer in the order `+X, -X, +Y, -Y, +Z, -Z`. Face size `size` is `1 << shift`, from 4 to 256 pixels. A reflection map can represent either infinitely distant sky or a room. For a room, set `box`; the reflection then accounts for its walls instead of looking like distant sky.

| Call | Description |
| --- | --- |
| `size()`, `face(i)`, `valid()` | Face size, pixels of face `i`, and whether the map is valid |
| `cubeLookup(x, y, z)` | Converts a direction to a face index and coordinates `s, t` within that face, from 0 to 1 |
| `cubeDirection(face, s, t)` | Reverse operation: obtains a direction from a face and its coordinates |
| `cubeProject(box, px, py, pz, rx, ry, rz)` | Corrects the reflection direction against the room's walls |

The `box` array contains nine numbers: `box[0..2]` is the room centre, `box[3..5]` is half its dimensions, and `box[6..8]` is the point from which the map was captured (as used for baked room maps).

Map sources:

- **Sky** - `r.reflectSky()`.
- **Ready-made panorama** - `Tools/Utils/Textures/Cube.py` converts an image into a header containing a `CubeMap` in flash:

```bash
python Tools/Utils/Textures/Cube.py panorama.jpg main/Cubes/Room.hpp --size 128
python Tools/Utils/Textures/Cube.py --faces px.png nx.png py.png ny.png pz.png nz.png main/Cubes/Room.hpp --size 64
```

- **Scene capture** - `Tools/Utils/Bake/Bake.py reflect` builds the application, captures cube maps from points near reflective objects (`inst->setReflect(amount)`), and saves them to `main/Reflections/Reflect<Name>.hpp`. The room box is used for parallax correction, and `Reflect<Name>::apply(instances)` assigns the maps to objects. The engine performs the capture itself; with `--traced`, a GPU path tracer adds soft shadows, bounced light, and illumination from emissive meshes.

```bash
python Tools/Utils/Bake/Bake.py reflect main/main.cpp
python Tools/Utils/Bake/Bake.py reflect main/main.cpp --traced --size 128
```

**Performance.** Reflections render about 240,000 triangles per second (around 8,000 per frame at 30 FPS); moving objects are more expensive (~180,000).

### Glossy Floor

`r.gloss()` mixes the rendered colour of a horizontal floor with a cube map. The floor texture and baked lighting contribute in proportion to `1 - reflection`. `MeshInstance::setReflect()` follows the normals of an arbitrary mesh and replaces its texture.

```cpp
auto &gloss = r.gloss();
int floor = gloss.add(glossFloor(Vector3(-7, 0, -8), 14, 16, &hallCube, 0.2f, 0.75f));
gloss.cut(Vector3(-1, 0, -8), 2, 3); // matte area at the same height
gloss.setEnabled(true);
```

| Call | Description |
| --- | --- |
| `glossFloor(corner, sizeX, sizeZ, map, amount = 0.25, edge = 0.8)` | Rectangle from `corner` along +X and +Z at `corner.y`. `amount` is the reflection strength looking down, and `edge` is the strength at grazing angles. Both range from 0 to 1. |
| `add(floor)`, `get(id)` | Register a floor and get its ID, or edit its fields between frames. `add` returns `-1` on failure. `get` returns `nullptr` for an invalid ID. |
| `cut(corner, sizeX, sizeZ)`, `clear()` | Leave a matte rectangle at the floor height, or clear all entries. `cut` returns `false` for invalid dimensions or a full list. |
| `setEnabled(bool)`, `isEnabled()` | Enable or check the pass. It starts disabled. |
| `r.applyGloss()` | Call right after `flushQueue()` in a manual band loop. `drawFrame()` calls it automatically. |

A map with `box` accounts for room parallax. Set the room centre, half extents, and cube capture point. Walls on the box boundaries reflect accurately. Objects inside the box are approximated. A map without a box represents distant surroundings. Keep the map alive while the floor uses it.

For a matte floor, use a blurred map (for example, `Cube.py --blur 6`) and set `floor.soft = true` before calling `add(floor)`. `soft` interpolates the reflection colour between screen samples. The floor texture and depth stay at full resolution. Leave `soft` off for sharp reflections.

If furniture is close to the floor, bake a grid of probes. Enable `soft` and set `probesX` and `probesZ` (at least 2 each, with 0 by default for a single map). Place the probes near the surface at the centres of equal floor cells. Gloss blends neighbouring probes based on the point's position on the floor. Each texel in `CubeMap::data` stores values for all probes, first along +X within each row and then along +Z between rows. Face and texel order match an ordinary cube map.

Leave `box` empty for standard directional maps. For a shared projection, enclose the floor with `box`. When baking a texel, find where its ray from the common capture point hits the box. Aim each probe's ray for that texel at the same point. This reduces drift in wall reflections as the camera moves. The box gives an approximate projection for objects inside the room.

Gloss checks the depth of the rendered geometry. Objects in front of the floor occlude the reflection, and `cut` leaves coplanar areas matte. Use non-overlapping rectangles for different materials on the same plane.

## Billboards and Sprites

These are flat images placed in the world, such as tree canopies, glass, glow, and spots on the floor. You describe only a `Sprite`; the `Sprites` batch projects, culls, sorts, and renders it in every band automatically.

```cpp
Sprites batch(32);                              // room for 32 sprites

batch.begin(r);                                 // once per frame, after setting the camera
Sprite s;
s.pos = Vector3(2, 3, 6);
s.w = s.h = 2.3f;                               // dimensions in metres
s.tex = &treeTex;
s.blend = Cutout;                               // texels matching s.key are transparent
batch.add(s);                                   // false: behind camera, outside frame, or batch full

r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int) { batch.draw(r); });  // in every band
```

The `Blend` modes are listed below.

| Value | What it does |
| --- | --- |
| `Opaque` | Regular opaque sprite |
| `Cutout` | Pixels matching `key` are skipped (trees, grilles) |
| `Alpha` | Translucent; strength is set by `alpha` 0..255 |
| `Additive` | Brightness is added to the background (glow, fire); black pixels are invisible |

Choose the `Facing` orientation from the following values.

| Value | Orientation |
| --- | --- |
| `Billboard` | Always faces the camera (fastest: it is a rectangle on screen) |
| `Upright` | Stays vertical and rotates around Y towards the camera (grass, trees) |
| `Yaw` | Vertical, rotated by `yaw` degrees (signs, fences) |
| `Floor` | Lies on the floor, rotated by `yaw` (spots, decals) |

| `Sprite` field | Default | Description |
| --- | --- | --- |
| `pos` | 0 | Centre |
| `w`, `h` | 1 | Size; with `pixels = true`, in screen pixels |
| `tex` | `nullptr` | Texture (required; dimensions must be powers of two) |
| `blend`, `facing` | `Opaque`, `Billboard` | Blending and orientation |
| `tint`, `alpha` | white, 255 | Colour multiplier and strength for `Alpha`/`Additive` |
| `key`, `yaw` | 0, 0 | Transparent colour for `Cutout`, angle for `Yaw`/`Floor` |
| `lit`, `pixels` | `false` | Whether to use scene lighting; size in pixels |
| `u0, v0, u1, v1` | 0, 0, 1, 1 | Part of a texture: atlases, frame animation, repetition |

| `Sprites` call | Description |
| --- | --- |
| `Sprites(capacity = 64)` | Allocate room for `capacity` sprites |
| `begin(r)` | Begin a frame |
| `add(sprite)` | Accept a sprite; returns `false` if it is outside the frame or the batch is full |
| `draw(r)` | Render in the current band |
| `getCount()` | Number accepted in the current frame |

**Performance.** Rectangular sprites (`Billboard`, `Upright`, `Yaw`) render fastest. Rotated sprites with perspective cost 3-6 times more. Their fog also needs per-pixel calculations. Calling `add` takes about 6 μs, and the remaining cost depends on the sprite’s screen area.

## Decals

Decals leave marks on surfaces: bullet holes, blood, scorch marks, paint, and cracks. Each decal is a box in the world (`size` × `size` × `depth`) that projects an image **onto everything inside it** - walls, floors, curved surfaces, steps, or moving bodies. Decals are rendered in a deferred pass using the Z-buffer, after the scene (before lamps), so they do not depend on meshes or geometric resolution. Their cost depends only on the screen pixels they cover.

```cpp
Decals marks(32);                          // room for 32 decals; the oldest is replaced when full
r.setDecals(&marks);                       // drawFrame renders them automatically (manual loop: r.applyDecals())

// shot: a ray finds a point and surface normal - leave a mark
RaycastHit hit;
if (world.raycast(Ray(cam.eye, cam.forward()), hit))
    marks.add(hit, bullet());                 // or marks.add(hit.point, hit.normal, blood());

marks.update(dt);                          // once per frame: age decals (only needed for decals with life)
```

Built-in styles are listed below.

| Call | What it creates | Mode |
| --- | --- | --- |
| `bullet(size = 0.2)` | Hole with a chipped edge, cracks, and soot | `Paint` |
| `blood(size = 0.5)` | Splashes with droplets and streaks, 4 atlas variants | `Paint`, dark red |
| `scorch(size = 0.8)` | Soft scorch mark | `Shade` |
| `splat(color, size = 0.5)` | Paint spot of any colour | `Paint` |

A custom style is a `Decal` structure whose fields can be changed as needed.

| Field | Default | Description |
| --- | --- | --- |
| `map` | `nullptr` | `DecalMap` image (required; built-ins: `bulletMap`, `bloodMap`, `scorchMap`, `splatMap`) |
| `size` | 0.3 | Square side length in metres |
| `depth` | 0 | Box depth in metres; `0` means `0.7 × size`. Larger values let the decal follow curved surfaces but may make it show through onto nearby objects behind the surface |
| `roll` | -1 | Rotation around the normal in degrees; negative means random. A zero rotation points the top of the image up in world space (streaks run downwards) |
| `tint` | white | Colour: multiplier for a greyscale image (`Paint`) or darkening colour (`Shade`) |
| `alpha` | 255 | Overall strength, 0..255 |
| `mode` | `Paint` | `Paint` applies the `tint` colour over the surface; `Shade` multiplies the surface by a tint (scorch, dirt, soot) |
| `lit` | `true` | For `Paint`, the colour receives scene lighting (blood is dark in a dark room). `Shade` already inherits the surface lighting |
| `cells`, `cell` | 1, 255 | Image atlas with `cells × cells` variants; `cell` is the index, while 255 means random |
| `life` | 0 | Time in seconds before it disappears (the last quarter of its life, up to one second, fades smoothly); `0` means it never disappears |
| `anchor` | `nullptr` | Attach to a moving body (see below) |

All sizes and rotations are specified in world space. `add` returns `false` if memory or an image is unavailable, or if the normal is zero.

### Attach to a Moving Body

A decal with an `anchor` stores its position **relative** to that matrix and then moves with it. If a dummy leans, its marks lean with it. The point and normal passed to `add` are still ordinary world-space values.

```cpp
Decal d = blood();
d.anchor = &dummy.node->world();           // any AffineMatrix that remains alive: scene node, body pose, etc.
marks.add(hit, d);
```

The matrix may include scale (uniform or per axis), but not shear. The decal then scales with the body (`size` is specified in body units). For a skeletal mesh, attach a decal to the matrix of the bone closest to the hit.

A decal stores a pointer to the matrix, so before deleting the body (an enemy disappears, a crate is destroyed), remove its marks using the same matrix that was assigned to `anchor`: call `marks.clear(&dummy.node->world())`.

### Custom Images

`DecalMap` is a square with side length `1 << shift` (`side()`, a power of two from 16 to 256), stored in flash.

| Format | `color` | Texel |
| --- | --- | --- |
| Greyscale + transparency (default) | `false` | `uint16_t`: high byte is opacity 0..255, low byte is greyscale 0..255. `Paint` applies `tint × grey`; in `Shade`, 128 means unchanged, lower is darker, higher is lighter |
| Colour | `true` | RGB565; `key` (0xF81F by default, pink) is transparent, everything else is opaque |

The image border (the edge of each cell) must be transparent because the decal is not rendered beyond it.

The optional `bounds` field (generated by `Decal.py`) stores the bounds of opaque texels in each cell, in the form `{cells, then per cell min/max for x, y, x + y, and x - y + cell side - 1}`. With it, a large decal renders only the octagon around the opaque area instead of the whole square. An image generated in code can leave it as `nullptr`, in which case the whole square is rendered. `bounds` is used only when the decal's `cells` matches the first number.

```bash
python Tools/Utils/Textures/Decal.py crack.png                                 # greyscale + alpha from transparent PNG -> main/Decals/crack.hpp
```

```cpp
#include "Decals/crack.hpp"                // provides g_crackDecal
Decal d;
d.map = &g_crackDecal;
d.size = 0.6f;
marks.add(hit, d);
```

### Calls

| Call | Description |
| --- | --- |
| `Decals(capacity = 32)` | Allocate room for `capacity` decals (up to 128), 224 bytes of internal RAM each |
| `add(pos, normal, style)` | Place a decal; the default `style` is `bullet()` |
| `add(hit, style)` | Same using `RaycastHit` (`hit.hit == false` does nothing) |
| `update(dt)` | Age decals with `life` and remove expired ones |
| `clear()` | Remove everything |
| `clear(anchor)` | Remove decals attached to this matrix (required before the matrix is destroyed) |
| `count()`, `capacity()` | Current number and capacity |
| `visible()` | Number of decals that appeared in the frame (after the frame) |
| `r.setDecals(&marks)`, `r.getDecals()` | Attach the batch to a renderer (you can keep several and switch between them) |
| `r.applyDecals()` | Render decals in the current band; only needed in a manual band loop, after `flushQueue()` and before `applyLamps()` |

The `DecalMode` determines how a decal is blended: `Paint` draws its colour on top, while `Shade` darkens what is underneath.

**Performance.** 16 bloodstains measuring 0.5 m each on a wall 4 m away cost about 3 ms per frame, 48 bullet holes about 2 ms, and six stains each covering a third of the screen 11-15 ms. In close-ups, use smaller or fewer decals.

## Particles

Fire, smoke, sparks, explosions, steam, dust, and magical glows are built from one set of parameters. `Particles` stores and updates emitters, an `Emitter` is one source, and `EmitterConfig` contains its settings.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

Particles fx;
fx.add(fire(),  Vector3(0, 0.2f, 0));
fx.add(smoke(), Vector3(0, 1.2f, 0));

// every frame
fx.update(dt);                                   // dt is the time since the previous frame, in seconds
r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int) { fx.draw(r); });      // particles render after the scene, in every band

// one-shot effects
fx.explode(hitPoint, 1.5f);                      // built-in explosion: fire, sparks, smoke
fx.burst(sparks(), hitPoint, normal, 40);   // 40 sparks in the normal direction
```

Sources with `oneShot` (explosions, `burst`, `explode`) are removed automatically when the last particle goes out. Particle randomness comes from `pip3D::random`, whose initial state is set by `pip3D::randomSeed(n)`. The same `n` and `update` time steps produce the same effects, which is useful for replays and tests.

### Particles

| Call | Description |
| --- | --- |
| `add(config, position = (0,0,0))` | Create an emitter (`nullptr` if memory is insufficient) |
| `burst(config, position, direction, count)` | One-shot burst: "fire and forget" |
| `explode(position, size = 1)` | Built-in explosion |
| `remove(emitter)`, `clear()` | Remove one emitter or all of them |
| `getCount()`, `getEmitterCount()` | Number of live particles and emitters |
| `update(dt, world = nullptr)` | Advance particles. `world` (`PhysicsWorld`) is only needed for bouncing off bodies |
| `draw(r)` | Render in the current band (must be called for every band) |

### Emitter

| Call | Description |
| --- | --- |
| `setPosition(p)`, `teleport(p)` | Move the emitter (particles spawn along the path) or relocate it without leaving a trail |
| `setVelocity(v)` | Emitter's own velocity; particles inherit it (a rocket or a flying torch) |
| `setDirection(dir)` | Particle direction (up by default) |
| `setEnabled(bool)` | Enable or disable particle spawning (existing particles live out their lifetimes) |
| `burst(count)`, `prewarm(seconds)` | Spawn particles immediately; advance time so a fire is already burning in the first frame |
| `clear()`, `getCount()`, `isDone()` | Remove particles, get the live count, and check whether the emitter has finished |
| `config()` | Settings that can be changed at runtime (`max` cannot be changed after creation) |
| `getPosition()`, `getVelocity()`, `getDirection()` | Emitter position, movement, and emission direction |

### Built-in Presets

Built-in presets are `fire()`, `smoke()`, `sparks()`, `explosion()`, `steam()`, `mist()`, `trail()`, and `spray()` (water spray, for `burst`). Any preset can be scaled up or down.

### Custom Effect

Any effect can be built from the same fields. Change only the parameters you need.

```cpp
EmitterConfig dust;                               // dust kicked up by wheels
dust.shape = Solid;
dust.from = rgb(190, 165, 125);
dust.to   = rgb(150, 130, 100);
dust.alpha = 0.7f;
dust.sizeFrom = 0.3f;  dust.sizeTo = 0.9f;
dust.lifeMin = 0.5f;   dust.lifeMax = 1.1f;
dust.speed = 1.2f;     dust.spread = 1.2f;
dust.drag = 1.5f;
Emitter *e = fx.add(dust, wheelPos);
```

**Particle appearance**

| Field | Description |
| --- | --- |
| `shape` | Disc shape: `Puff` is a soft circle, `Bright` has a bright centre, `Solid` is a solid circle, and `Spark` is a line along velocity for sparks |
| `from`, `to` | Colour at the start and end of its lifetime |
| `mid`, `midAt` | Third colour and the fraction of its lifetime at which it appears (`0` disables it) |
| `alpha`, `fadeIn` | Opacity and fade-in time |
| `sizeFrom`, `sizeTo`, `sizeVar` | Diameter in metres at the start and end of life, and size variation |
| `stretch` | Vertical stretching of the disc, useful for flames and steam |
| `noise` | Cloud-like pattern inside the disc |
| `tail` | Tail length for `Spark` |
| `additive` | Particles glow by adding their brightness together |

**Particle spawning**

| Field | Description |
| --- | --- |
| `max` | Maximum number of particles alive at once |
| `rate` | Particles spawned per second (`0` means bursts only) |
| `burst`, `oneShot` | Burst size and flag for an emitter that stops after one burst |
| `lifeMin`, `lifeMax` | Minimum and maximum lifetime in seconds |
| `speed`, `speedVar` | Initial speed and relative variation (±) |
| `spread` | Variation in the emission direction |
| `radius` | Radius of the disc from which particles spawn |

**Particle movement**

| Field | Description |
| --- | --- |
| `accel` | Acceleration; for example, `(0, -11, 0)` makes particles fall |
| `drag` | Drag |
| `wobble` | Swaying |
| `bounce` | Bouncing off physics bodies (`0` disables the test) |

**Performance.** Cost depends on the screen area covered by the discs: a large close-up fire costs 7 ms, smoke 10 ms, steam 5 ms, mist 2 ms, sparks (120 particles) 1.7 ms, an explosion 12 ms, and fire with smoke and sparks 18 ms. Five hundred large clouds covering the whole screen already cost 160 ms, so smoke is better made of large, sparse particles rather than thousands of small ones.

---
