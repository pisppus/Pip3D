# Post-processing

Effects applied to the finished image: a post-process pass, antialiasing, exposure, bloom, object glow, and lens flare.

## Effects After the Scene

Almost all visual effects (glow, flare, bloom, exposure, weather, and colour grading) are applied to a completed band image with **one call**: `r.applyPost()`. Place it after rendering the scene and before the interface so the HUD remains clean.

```cpp
// with drawFrame: post-effects and HUD go in the second argument
r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int band)
    {
        r.applyPost();                         // effects
        if (band == 0)
            r.drawStats();                     // interface on top
    });
```

Inside the call, effects run in this order: antialiasing, lens flare, bloom and glow (one shared pass), exposure, weather, aberration, colour grading, and vignette. **All effects are disabled by default**. Each is enabled only by its own `setEnabled(true)` and does not enable the others. Setters only change settings, which are retained while an effect is disabled, so `applyPost()` runs only enabled effects.

| Effect | Object | Enable |
| --- | --- | --- |
| Edge antialiasing | `r.antialias()` | `setEnabled(true)` uses about 5.8 KB for buffers; `setEnabled(false)` releases them |
| Glow around emissive objects | `r.glow()` | `setEnabled(true)`; works when emissive objects are present |
| Lens flare | `r.lensFlare()` | `setEnabled(true)`; visible when the sun or flare sources are present |
| Bloom | `r.bloom()` | `setEnabled(true)` |
| Exposure | `r.exposure()` | `setEnabled(true)` |
| Aberration | `r.aberration()` | `setEnabled(true)` and `setStrength(pixels)` |
| Colour grading | `r.colorGrade()` | `setEnabled(true)` and setters |
| Vignette | `r.vignette()` | `setEnabled(true)` and `setStrength(0..1)` |
| Weather | `r.weather()` | Not a frame effect, but an environment system: `setRain`, `setSnow`, `flash` (see [Weather](04-World.md#weather)) |

Several simple effects together cost less than the sum of their individual costs because they share a pixel pass.

Effect objects (`Vignette`, `ColorGrade`, `Aberration`, `Antialias`, `Exposure`, `Bloom`, `Glow`, `LensFlare`, `Weather`, `Water`, `Sky`, `CloudLayer`, `Fog`) can be stored by reference because they are returned by calls such as `r.vignette()`, `r.water()`, and `r.clouds()`.

```cpp
Bloom &bloom = r.bloom();
bloom.setEnabled(true);
```

### Vignette

A vignette darkens or tints the edges of the frame.

| Call | Description |
| --- | --- |
| `setStrength(0..1)` | Strength; `0` means no vignette (default) |
| `setColor(color)` | Edge colour (black by default). Red can indicate damage |
| `setRadius(r)` | How far from the edges the effect begins |
| `setEnabled(bool)` | Enable or disable without changing settings |
| `isEnabled()`, `getStrength()`, `getRadius()`, `getColor()` | Current settings |

### Colour Grading

| Call | Description |
| --- | --- |
| `setSaturation(0..2)` | Saturation (1 by default; `0` is black and white) |
| `setContrast(0..2)` | Contrast around grey (1 by default) |
| `setBrightness(-1..1)` | Brightness offset (0 by default) |
| `setTint(color, amount)` | Overall tint: colour and strength |
| `setLook(look)` | Built-in look: `Warm` (warm film, slightly richer), `Cold` (grey-blue overcast), `Night` (darker and bluer), `Sepia` (old photo), `Neutral` (same as `reset()`). You can fine-tune it with setters afterwards |
| `reset()`, `setEnabled(bool)` | Restore neutral settings; enable or disable |
| `getSaturation()`, `getContrast()`, `getBrightness()`, `getTint()`, `getTintAmount()`, `isEnabled()` | Current settings |

```cpp
r.colorGrade().setLook(Sepia);    // saturation 0, contrast 1.15, warm tint
r.colorGrade().setEnabled(true);
```

### Aberration

Aberration slightly separates the red and blue channels towards the edges of the frame, like an inexpensive lens. `setStrength(pixels)` sets the displacement (up to 8 pixels), `setEnabled(bool)` enables the effect, and `getStrength()` and `isEnabled()` read the settings.

```cpp
r.vignette().setStrength(0.45f);                           // soft vignette
r.colorGrade().setSaturation(1.2f);                        // slightly richer colours
r.colorGrade().setTint(rgb(255, 232, 200), 0.8f);   // warm tint
r.aberration().setStrength(1.5f);                          // subtle lens aberration

// damage flash: red edges
r.vignette().setColor(rgb(200, 0, 0));
r.vignette().setStrength(0.8f);
```

**Performance.** Across the whole frame, a vignette costs 2 ms, colour grading 2.4 ms, aberration 0.9-1.1 ms, and exposure 1.2 ms (2.6 ms together with colour grading). Vignette, colour grading, and aberration together cost 5 ms, while all effects combined with bloom and antialiasing take about 14 ms.

## Antialiasing

Morphological antialiasing (MLAA) smooths jagged edges on objects and shadows. It processes the finished image while leaving the geometry intact. It is off by default. MLAA runs first within `r.applyPost()`, and the interface is drawn afterwards to keep it sharp.

| Call | Description |
| --- | --- |
| `setEnabled(bool)` | Enable or disable (disabled by default). Uses about 5.8 KB of internal RAM; disabling it releases the memory |
| `setStrength(0..1)` | Sensitivity: higher values smooth weaker edges (the threshold changes exponentially: `0` detects only sharp boundaries, `1` detects almost everything, including noisy gradients). Default: `0.6`; lower values are faster in dense scenes |
| `isEnabled()`, `getStrength()` | Whether it is enabled and its current sensitivity |

```cpp
r.antialias().setEnabled(true);        // once at startup
r.antialias().setStrength(0.7f);       // smooth soft edges too

r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int band)
    {
        r.applyPost();                 // antialiasing runs here too
        if (band == 0)
            r.drawStats();
    });
```

If memory is insufficient, `isEnabled()` returns `false` and the image stays unchanged. MLAA detects edges from changes in brightness and colour above a threshold. It skips sky-only rows, so clouds and the sun are unaffected. Fine, high-contrast textures can also register as edges and slow the pass down. Lower `setStrength` to reduce this work.

**Performance.** Edge detection takes about 3 ms plus blending, so in a regular scene the total is 3.2-3.4 ms per frame, or a few percent. More edges increase the cost; in a scene with thousands of small triangles or noisy textures, it can reach 30% of a frame.

## Exposure

Exposure reproduces the way eyes adapt to light and darkness. After leaving a dark room for sunlight, the frame is initially white and then normalises. In ordinary conditions, the image does not change because the effect acts only when average brightness moves away from its target.

```cpp
r.exposure().setEnabled(true);
r.exposure().setTarget(0.45f);       // average brightness at which the image remains unchanged
r.exposure().setSpeed(1.5f, 0.7f);   // adaptation speed to light and darkness, stops per second

r.exposure().snap();                 // teleport or new scene: adapt immediately
```

| Call | Description |
| --- | --- |
| `setEnabled(bool)` | Enable or disable |
| `setTarget(0.05..0.95)` | Target average brightness (0.5 by default). A higher target makes the frame brighter |
| `setStrength(0..1)` | Fraction of the deviation from the target to correct (0.6 by default): `1` always brings the image to the target; lower values preserve some of the frame's original brightness or darkness |
| `setRange(minGain, maxGain)` | Multiplier limits (0.6..1.8 by default; allowed range 0.25..3.5) |
| `setSpeed(toBright, toDark)` | Adaptation speed in stops per second (one stop doubles or halves brightness) |
| `snap()` | Adapt immediately, without smoothing |
| `getGain()` | Current multiplier (`1` means the image is unchanged) |
| `getBrightness()` | Measured average brightness, 0..1 (convenient for the HUD) |
| `getTarget()`, `getStrength()`, `isEnabled()` | Configured target and strength, and whether exposure is enabled |

**Performance.** About 1.2 ms per frame.

## Bloom

Bloom spreads light from bright areas to neighbouring pixels, so a window in a dark room appears to glow and illuminate its surroundings. Unlike glow, which is tied to specific emissive objects, bloom works with any bright part of the image.

```cpp
r.bloom().setEnabled(true);          // threshold 0.6, intensity 0.8, radius 0.5 - already a good look

// fantasy dungeon: warm and moderate
r.bloom().setThreshold(0.55f);
r.bloom().setIntensity(0.9f);
r.bloom().setRadius(0.45f);
r.bloom().setTint(rgb(255, 240, 220));

// neon: narrow and bright
r.bloom().setThreshold(0.5f);
r.bloom().setIntensity(1.1f);
r.bloom().setRadius(0.3f);
```

| Call | Description |
| --- | --- |
| `setEnabled(bool)` | Enable or disable. While either bloom or glow is enabled (they share a pass), about 17 KB of heap memory is occupied |
| `setThreshold(0..0.95)` | Brightness above which a pixel starts to glow (0.6 by default) |
| `setIntensity(k)` | Glow intensity |
| `setRadius(0..1)` | From a tight halo (0) to a broad haze (1), 0.5 by default |
| `setKnee(0..1)` | Soft knee: the halo ramps up smoothly near the threshold instead of switching on abruptly (`0` is a hard threshold; default is 0.4) |
| `setWhite(k)` | How much light tends towards white |
| `setTint(color)` | Light colour (white by default, matching the brightest area) |
| `reset()` | Restore default values |
| `getThreshold()`, `getIntensity()`, `getRadius()`, `getKnee()`, `getWhite()`, `getTint()`, `isEnabled()` | Current settings |

**Performance.** Bloom takes about 5.3 ms per frame (4.7 ms for a narrow halo) and occupies about 17 KB of heap memory while enabled.

## Glow

Glow creates a halo around emissive objects, such as a sign, neon tube, lamp, or screen. An object with `setEmissive` is rendered without shading, and the halo is built only from the parts actually visible in the frame. Each visible pixel of the emissive mesh, in its rendered colour (including texture and fog), goes through the same blur as bloom. As a result, the halo follows the mesh's screen-space shape; it is absent around occluded parts, and a thin sign viewed from the side emits less simply because it covers fewer pixels.

```cpp
r.setSky(NIGHT);
r.setLamps(true);                          // required for emissive objects to illuminate neighbours
r.glow().setEnabled(true);                        // halo; like other frame effects, it is not enabled automatically

// advertising board: glows with the colours of its image and lights the ground
Box *board = new Box(4.0f, 2.0f, 0.14f);
board->setTexture(&adTexture);
MeshInstance *ad = new MeshInstance(board);
ad->setPosition(-6.8f, 3.0f, 4.0f);
ad->setEmissive(true);

// neon tube: it is thin, so use more intensity; it does not need to light neighbours
MeshInstance *tube = new MeshInstance(new Box(5.4f, 0.08f, 0.08f));
tube->setColor(rgb(255, 130, 40));
tube->setEmissive(true, rgb(255, 130, 40), 3.0f, false);

// campfire without a mesh: an emissive point
const int fire = r.glow().add(Vector3(-6, 0.6f, 1), 0.18f, rgb(255, 130, 40));
r.glow().get(fire)->intensity = 0.85f + 0.15f * flicker;   // flicker
```

Add the objects to the queue (`r.draw(...)`) and call `r.applyPost()`, because the halo is rendered there. Glow and bloom share one pass, so when both are enabled, emissive-object halos are added to bloom, and bloom controls their width and whiteness (`r.bloom().setRadius`, `setWhite`). To illuminate neighbours, emissive objects create their own lamps (a point light at the centre for spheres, a wide spotlight from the plane for flat signs), so a sign colours the ground in front of it.

| `r.glow()` call | Description |
| --- | --- |
| `setEnabled(bool)` | Enable the halo (disabled by default). Neighbour lighting is independent of this setting |
| `setIntensity(0..2)` | Overall halo strength (1 by default) |
| `setSize(0..1)` | From a tight halo around the shape (0) to a broad haze (1), 0.2 by default. If bloom is enabled, it controls the width |
| `setLamps(bool)`, `setLampStrength(0..4)`, `setLampRange(0.25..4)`, `setMaxLamps(0..8)` | Light from emissive objects to their neighbours: enable, strength, range, and number of lamps per frame (4 by default) |
| `add(pos, radius, color, intensity = 1)`, `get(id)`, `remove(id)`, `clear()`, `count()` | Emissive points without a mesh (up to 32); `add` returns `-1` if there is no room. A point is visible while nothing blocks its centre and fades smoothly behind an obstacle |
| `visibleCount()`, `lampCount()` | Number of emissive objects and points that produced a halo in the previous frame, and number of lamps (for a debug HUD) |
| `isEnabled()`, `getIntensity()`, `getSize()`, `isLamps()`, `getLampStrength()`, `getLampRange()`, `getMaxLamps()` | Current settings. Limits: 32 points, 8 lamps |

**Performance.** Cost increases with the number of emissive faces on screen: several emissive objects cost 2.7 ms, with emissive points 3.5 ms, and with bloom 5 ms. A sign with a dozen light bulbs costs about 3 ms, while a street with two dozen large emissive meshes costs about 8 ms.

## Lens Flare

Lens flare is a chain of warm glow near a source, bokeh discs, rings, soft spots, and an anamorphic streak, like a camera lens when a bright source is in frame. Several built-in styles are available through `setStyle`. Enable it with `r.lensFlare().setEnabled(true)` (disabled by default). After that, it appears automatically for the sun configured with `r.setSun(...)` and disappears when the source is behind the camera, occluded by geometry, or outside the frame.

A flare can also be attached to other things, such as a lamp, fire, or neon sign.

```cpp
// built-in style
r.lensFlare().setStyle(Cinematic);

// street without a sun: flares only from a sign and a fire
r.lensFlare().setSunFlare(false);
r.lensFlare().addSource(sign, 1.0f);                                  // behind the sign mesh
r.lensFlare().addSource(Vector3(4.8f, 1.15f, 6.0f), 0.16f, rgb(255, 130, 40), 0.8f);

// custom chain: position on the "sun → centre" line, size, brightness, shape, colour
static const FlareElement chain[] = {
    {0.0f, 0.12f, 0.40f, Orb,  Color(255, 220, 160)},
    {1.2f, 0.06f, 0.30f, Ring, Color(120, 255, 160)},
    {2.0f, 0.10f, 0.20f, Halo, Color(200, 220, 255)},
};
r.lensFlare().setElements(chain, 3);
r.lensFlare().setIntensity(0.8f);
```

| `r.lensFlare()` call | Description |
| --- | --- |
| `setEnabled(bool)` | Enable or disable flare (disabled by default) |
| `setIntensity(0..2)` | Overall brightness |
| `setStyle(FlareStyle)`, `getStyle()` | Built-in chain: `Natural` (default: warm glow and coloured bokeh discs), `Cinematic` (blue anamorphic streak and blue discs), `Pastel` (large pastel spots), `Prism` (rainbow rings), `Minimal` (glow and two discs) |
| `setSunFlare(bool)` | Enable flare for the sun (enabled by default) |
| `setElements(list, count)`, `reset()` | Set a custom chain (up to 12 elements) or restore the default |
| `addSource(pos, radius, color = WHITE, intensity = 1)` | Add a flare from a world-space point; returns an ID. A mesh overload is also available |
| `getSource(id)`, `removeSource(id)`, `clearSources()`, `sourceCount()` | Manage sources |
| `getSunVisibility()`, `getSource(id)->visibility()` | Flare visibility from 0 to 1: it increases smoothly when a source becomes visible and fades behind obstacles or near the frame edge |
| `isEnabled()`, `getIntensity()`, `hasSunFlare()`, `getElements()`, `getElementCount()` | Current settings and flare chain. Limits: 8 sources, 12 chain elements |

A `FlareElement` defines a flare element: `pos` is its position on the line from the sun to the centre of the screen (0-1), `size` is relative to the screen's shorter side, `alpha` is brightness (0-1), `color` is the colour, and `shape` is the shape (Orb, Halo, Ring, Disc, Gauss, Tail, Streak). Flare is added to the image, so light colours work best.

**Performance.** A sun flare costs 0.2 ms, while four sources cost 3.3 ms. Style has almost no effect on the cost because the area of the elements is what matters.

---
