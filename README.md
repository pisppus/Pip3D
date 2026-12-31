<p align="center">
  <img src="Media/Banner.webp" width="100%">
</p>

<p align="center">
  <strong>English</strong> &nbsp;&nbsp; <a href="README.ua.md">Українська</a> &nbsp;&nbsp; <a href="README.ru.md">Русский</a><br>
  <sup>▔▔▔▔&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;</sup>
</p>

**Pip3D** is a 3D engine for the ESP32 family of microcontrollers. Its main target is the ESP32-S3, with experimental support for other ESP32 chips. The chip has no graphics accelerator. Its two CPU cores do all the rendering, with vector instructions and hand-written assembly in the engine’s graphics routines. There is enough internal memory to render the frame without external PSRAM.

Speed depends mostly on how surfaces are shaded. The figures below were measured on an ESP32-S3 at 240 MHz without PSRAM, at a resolution of 480×320.

- **Flat shading** delivers about 400,000 triangles per second, or roughly 13,000 per frame at 30 FPS.
- **[Gouraud](https://en.wikipedia.org/wiki/Gouraud_shading)** shading smooths out changes in lighting and reaches about 240,000 triangles per second.
- **[Phong](https://en.wikipedia.org/wiki/Phong_shading)** shading calculates lighting per pixel, reaching about 165,000 triangles per second without specular highlights and 85,000 with them.
- With **textures** up to 128×128, the engine draws about 280,000 triangles per second. With textures up to 256×256, it draws about 125,000.

<p align="center">
  <img src="Media/Lake%20Sunset.webp" width="90%">
</p>

## Tech demos

**Mansion** is an interactive Pip3D tech demo. From the stained-glass hall, you can walk into a library with a fireplace, a dining room and a wine cellar. The rooms use baked lighting, and dust drifts through shafts of light from the windows. Break the chain and the chandelier crashes to the floor. The source code and instructions are in [TechDemos/Mansion](TechDemos/Mansion/README.md).

<p align="center">
  <img src="TechDemos/Mansion/Media/Mansion%20Tour.webp" width="90%">
</p>

## Installation

To get started you need an ESP32-S3 board and ESP-IDF 6.0 or newer. A single command adds the engine to your project, and [PipCore](https://github.com/pisppus/PipCore), which handles the display and sound, comes along as a dependency.

```bash
idf.py add-dependency "pisppus/pip3d^1.0.1"
```

You can also run scenes without a board using the Windows and Linux simulator in `Tools/Simulator`.

## Rendering

The engine renders each frame in horizontal bands. While one band travels to the display, the processor draws the next. This keeps memory use low and lets the processor keep working during transfers.

Surfaces can use flat, [Gouraud](https://en.wikipedia.org/wiki/Gouraud_shading) or [Phong](https://en.wikipedia.org/wiki/Phong_shading) shading and can be matte or glossy. The engine maps textures with perspective correction. Mipmapping reduces shimmer on distant objects. Transparent areas in textures let you model details such as leaves, wire mesh and grates. You can import OBJ models or use the built-in shapes. For complex models, the converter can generate simpler versions in advance. The engine switches to them in the distance, where the change is hard to spot.

The engine tries not to draw anything you cannot see. It skips whatever is off screen, facing away from the camera or hidden behind other objects. And if you mark the doorways, only the part of the next room visible through the door gets drawn.

<p align="center">
  <img src="Media/Shading%20Modes.webp" width="45%">&emsp;&ensp;<img src="Media/Primitives.webp" width="45%">
</p>

## Lighting

**Baked light.** Lighting for the static part of a scene can be calculated in advance on a computer. This is the job of the included path tracer, which needs a graphics card with Vulkan support.

The path tracer accounts for the sun, sky, lamps and glowing objects. Light bounces off surfaces up to sixteen times, picking up their colour and creating soft shadows and warm reflections. The board only needs to read the baked result. Moving objects sample the lighting at points placed around the room, so they blend in with their surroundings.

<p align="center">
  <img src="Media/Baked%20Lighting.webp" width="90%">
</p>

**Deferred lighting.** The engine draws the geometry for each band, then adds light from local sources using that band’s depth buffer. Moving lights can illuminate the same surfaces at the same time. Emissive objects can also light up their surroundings. A separate pass draws volumetric light shafts in dusty air.

<p align="center">
  <img src="Media/Light%20Shafts.webp" width="45%">&emsp;&ensp;<img src="Media/Dynamic%20Lights.webp" width="45%">
</p>

Objects cast soft shadows that are sharp at the base and blurred further away. To keep large scenes running smoothly, the engine automatically swaps the shadows of small and distant objects for a simple round blob.

> [!NOTE]
> Dynamic shadows are not accurate enough yet. We plan to switch to a different technique that will improve their quality without sacrificing performance.

## World

Ready-made presets take care of the sky, and if you need day and night you can turn on the full cycle. The sun then travels along its arc, clouds drift by, the light grows warmer at sunset and dims at night. Rain, snow, lightning and fog are each switched on with their own call, and they make the same place feel completely different.

<p align="center">
  <img src="Media/Day-Night%20Cycle.webp" width="90%">
</p>

<p align="center">
  <img src="Media/Lake%20Rain.webp" width="45%">&emsp;&ensp;<img src="Media/Lake%20Snow.webp" width="45%">
</p>

The water is alive. Waves roll across it, a path of sunlight glitters, foam gathers along the shore and the bottom shows through the surface. You can set a boat bobbing on the waves, raise a splash with a gunshot or dive with the camera and see it all from below.

<p align="center">
  <img src="Media/Underwater.webp" width="90%">
</p>

## Reflections and surfaces

Metal and lacquer shine and reflect their surroundings, while marble, parquet and wet asphalt gain a gloss without losing their pattern. Reflections come from a pre-rendered image of the sky or the room, so they are cheap, but moving objects do not appear in them.

<p align="center">
  <img src="Media/Reflections.webp" width="90%">
</p>

<p align="center">
  <img src="Media/Gold%20Bunny.webp" width="90%">
</p>

The world can change while the game is running. Decals leave bullet holes, scorch marks, paint and cracks on walls, floors and even moving bodies. For tree crowns, glass and glows there are sprites, which are flat images placed right into the 3D world.

## Effects and interface

Ready-made particle sets cover fire, smoke, sparks, steam and explosions, and you can tune them or create your own.

The finished frame can be refined with post-processing. Bloom and glow put a halo around bright objects, the camera catches lens flares, and exposure adapts to light like your eyes after a dark room. There is also colour grading, vignette and chromatic aberration. An interface with text and panels is drawn on top of everything, with both Latin and Cyrillic supported.

<p align="center">
  <img src="Media/Lake%20Campfire.webp" width="45%">&emsp;&ensp;<img src="Media/Color%20Grading.webp" width="45%">
</p>

**Morphological antialiasing ([MLAA](https://en.wikipedia.org/wiki/Morphological_antialiasing))** smooths stair steps along high-contrast edges in the rendered frame. The camera passes a still life of apples, a wicker basket and a linen runner. MLAA is off to the left of the line and set to full strength on the right.

<p align="center">
  <img src="Media/MLAA%20Comparison.webp" width="90%">
</p>

## Physics and characters

Objects fall, collide, roll and bounce. You can build a hinged door, a lift or a chain or rope with a weight attached. Glass can shatter and crates can break apart. One CPU core runs the physics simulation while the other draws the frame, so the impact on frame rate is minimal.

<p align="center">
  <img src="Media/Physics.webp" width="90%">
</p>

The built-in character can walk, run, crouch, jump and go limp like a ragdoll. You can switch between first-person and third-person views. You can also import your own animated character from a glTF file.

## Sound

Sounds are attached to places in the scene. A campfire gets quieter as you walk away and shifts from one channel to the other as the camera turns. Indoors, the engine can estimate the size of the room by itself and add a matching echo. Up to sixteen voices play at once, including music that fades smoothly from one track to the next. Sound requires an I2S amplifier, and support for it is enabled in the project settings.

<p align="center">
  <strong>Resources</strong>&emsp;&emsp;&emsp;<strong>Module</strong><br>
  &ensp;&ensp;<a href="https://pisppus.is-a.dev/docs/pip3d">Docs</a>&emsp;&emsp;&emsp;&emsp;&ensp;<a href="https://github.com/pisppus/PipCore">PipCore</a><br>
  <a href="https://components.espressif.com/components/pisppus/pip3d">Registry</a>&emsp;&emsp;&emsp;&emsp;&emsp;&emsp;
</p>

<p align="center">
  Distributed under the MIT License.
</p>
