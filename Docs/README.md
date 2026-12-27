![Pip3D documentation](Banner.webp)

<p align="center">
  <strong>English</strong> &nbsp;&nbsp; <a href="README.ua.md">Українська</a> &nbsp;&nbsp; <a href="README.ru.md">Русский</a><br>
  <sup>▔▔▔▔&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;</sup>
</p>

# Pip3D 1.0.0 - API Reference

**Pip3D is a 3D engine for the ESP32-S3.** The chip has no graphics accelerator. Its two CPU cores render the entire image and send it to an SPI display. Models and textures, light and shadows, water and weather, particles, physics, sound and characters are all built in and come with a single header. [PipCore](https://github.com/pisppus/PipCore) handles the display and sound. PSRAM is not required, but if it is present, the engine moves textures, reflection data and lighting for large meshes into it for better performance.

All the figures in this reference were measured on an ESP32-S3 (240 MHz, no PSRAM, both cores) on a 480×320 screen.

| What is drawn | Triangles per second | Per frame at 30 FPS |
| --- | ---: | ---: |
| Flat lighting (`SHADING_FLAT`) | ~400,000 | ~13,333 |
| Gouraud (`SHADING_GOURAUD`) | ~240,000 | ~8,000 |
| Phong without highlights | ~165,000 | ~5,500 |
| Phong with highlights | ~85,000 | ~2,833 |
| Textures up to 128×128 | ~280,000 | ~9,333 |
| Textures 256×256 | ~125,000 | ~4,167 |
| Environment reflections | ~250,000 | ~8,333 |

## Contents


- [Getting Started](EN/00-Getting-Started.md#getting-started)
  - [Installation](EN/00-Getting-Started.md#installation)
  - [Configuration (Kconfig)](EN/00-Getting-Started.md#configuration-kconfig)
  - [Tools](EN/00-Getting-Started.md#tools)
  - [Simulator](EN/00-Getting-Started.md#simulator)
- [Frame](EN/01-Frame.md#frame)
  - [Renderer](EN/01-Frame.md#renderer)
  - [Camera](EN/01-Frame.md#camera)
  - [Camera Animation](EN/01-Frame.md#camera-animation)
  - [What the Camera Sees](EN/01-Frame.md#what-the-camera-sees)
- [Scene](EN/02-Scene.md#scene)
  - [Meshes and Primitives](EN/02-Scene.md#meshes-and-primitives)
  - [Textures](EN/02-Scene.md#textures)
  - [Objects in the Scene](EN/02-Scene.md#objects-in-the-scene)
  - [Object Hierarchy](EN/02-Scene.md#object-hierarchy)
  - [Skeleton and Animation](EN/02-Scene.md#skeleton-and-animation)
  - [Character](EN/02-Scene.md#character)
  - [Collisions with the Static World](EN/02-Scene.md#collisions-with-the-static-world)
- [Lighting and Shadows](EN/03-Lighting-and-Shadows.md#lighting-and-shadows)
  - [Light Sources](EN/03-Lighting-and-Shadows.md#light-sources)
  - [Shading and Material](EN/03-Lighting-and-Shadows.md#shading-and-material)
  - [Lamps](EN/03-Lighting-and-Shadows.md#lamps)
  - [Shadows](EN/03-Lighting-and-Shadows.md#shadows)
  - [Light Shafts](EN/03-Lighting-and-Shadows.md#light-shafts)
  - [Baked Light](EN/03-Lighting-and-Shadows.md#baked-light)
- [World](EN/04-World.md#world)
  - [Sky](EN/04-World.md#sky)
  - [Clouds](EN/04-World.md#clouds)
  - [Time of Day](EN/04-World.md#time-of-day)
  - [Fog](EN/04-World.md#fog)
  - [Weather](EN/04-World.md#weather)
  - [Water](EN/04-World.md#water)
  - [Environment Reflections](EN/04-World.md#environment-reflections)
  - [Billboards and Sprites](EN/04-World.md#billboards-and-sprites)
  - [Decals](EN/04-World.md#decals)
  - [Particles](EN/04-World.md#particles)
- [Post-processing](EN/05-Post-processing.md#post-processing)
  - [Effects After the Scene](EN/05-Post-processing.md#effects-after-the-scene)
  - [Anti-aliasing](EN/05-Post-processing.md#antialiasing)
  - [Exposure](EN/05-Post-processing.md#exposure)
  - [Bloom](EN/05-Post-processing.md#bloom)
  - [Glow](EN/05-Post-processing.md#glow)
  - [Lens Flare](EN/05-Post-processing.md#lens-flare)
- [Interface and Drawing](EN/06-Interface-and-Drawing.md#interface-and-drawing)
  - [Text and HUD](EN/06-Interface-and-Drawing.md#text-and-hud)
  - [Direct Drawing](EN/06-Interface-and-Drawing.md#direct-rendering)
- [Physics](EN/07-Physics.md#physics)
  - [World and Bodies](EN/07-Physics.md#world-and-bodies)
  - [Shapes and Bodies](EN/07-Physics.md#shapes-and-bodies)
  - [Joints](EN/07-Physics.md#joints)
  - [Ropes and Chains](EN/07-Physics.md#ropes-and-chains)
  - [Destructible Objects](EN/07-Physics.md#destructible-objects)
  - [Performance and Memory](EN/07-Physics.md#performance-and-memory)
- [Sound](EN/08-Sound.md#sound)
  - [First Sound](EN/08-Sound.md#first-sound)
  - [Positional Sounds](EN/08-Sound.md#positional-sounds)
  - [Music](EN/08-Sound.md#music)
  - [Reverb](EN/08-Sound.md#reverb)
  - [Custom Sounds](EN/08-Sound.md#custom-sounds)
  - [Volume and Buses](EN/08-Sound.md#volume-and-buses)
- [Reference](EN/09-Reference.md#reference)
  - [Colour](EN/09-Reference.md#colour)
  - [Maths](EN/09-Reference.md#maths)
  - [Time and FPS](EN/09-Reference.md#time-and-fps)
  - [PC Link](EN/09-Reference.md#pc-communication)
  - [Memory](EN/09-Reference.md#memory)
  - [Collisions and Rays](EN/09-Reference.md#collisions-and-rays)
  - [Dithering](EN/09-Reference.md#dithering)
  - [Normal Packing](EN/09-Reference.md#normal-packing)
  - [Debugging: Shapes and Log](EN/09-Reference.md#debugging-shapes-and-log)

---
