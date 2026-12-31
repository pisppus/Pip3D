# Getting Started

## Installation

The engine requires ESP-IDF 6.0 or later, an ESP32-S3 chip, and a compiler with C++23 support (included with ESP-IDF 6).

**Option 1 - from the component registry.** In the application directory:

```bash
idf.py add-dependency "pisppus/pip3d^1.0.1"
```

The component manager automatically downloads Pip3D and its PipCore dependency (display and I/O) during the first build.

**Option 2 - as a local component.** Place the `Pip3D/` directory in your project and add it to the root `CMakeLists.txt`:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/Pip3D")
```

Then, in the application component (`main/CMakeLists.txt`):

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES Pip3D)
```

A single header includes the entire engine:

```cpp
#include <Pip3D.hpp>
using namespace pip3D;
```

## Configuration (Kconfig)

Engine settings are located in the `Pip3D` menu:

```bash
idf.py menuconfig → Pip3D
```

Build parameters are set once and do not change at runtime. Each one is available in code as a `PIP3D_...` macro, so it can be used in `#if`. Any parameter can also be set without `menuconfig`, using a regular build flag, for example `-DPIP3D_MAX_SHADOWS=8`.

### Screen and Bands

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_SCREEN_WIDTH`, `PIP3D_SCREEN_HEIGHT` | 480 × 320 | Image dimensions in pixels (16-2048); no particular multiple is required. These are the panel dimensions and HUD coordinates, also exposed in code as `SCREEN_WIDTH` / `SCREEN_HEIGHT` |
| `PIP3D_SCREEN_BAND_COUNT` | 0 (automatic) | Number of horizontal bands into which a frame is divided. The engine rounds your value so that each band height is a multiple of 8 rows. |
| `PIP3D_BAND_BUFFERS` | 3 | Number of band buffers (38 KB with the default settings). While the display receives a completed band, the next one is rendered. The engine uses the third buffer only when heap memory is available; if memory is low, it automatically gives that buffer to lighting caches when doing so makes the frame faster. Query the current number of buffers with `r.bandBuffers()` |
| `PIP3D_BAND_REORDER` | enabled (when there are more than 2 buffers) | Render bands in an order that keeps the display busy (when most of the workload is concentrated at the top or bottom of the frame, this is 10-20% faster). Fast camera turns may produce several frame-tearing lines instead of one. In code: `r.bandReorder(bool)` |

**Any dimensions are supported in full.** The engine does not render directly to the screen. It renders to a slightly larger surface: the width is rounded up to a multiple of 32 pixels (`SURFACE_WIDTH`), and the height to a whole number of bands in 8-row increments (`SURFACE_HEIGHT`). This gives every effect memory aligned to its tiles; a non-standard resolution only requires rendering a few extra columns or rows.

### Display

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_DISPLAY_MOSI`, `_SCLK`, `_CS` | 6, 5, 7 | Panel SPI lines; -1 selects the chip's default SPI pin |
| `PIP3D_DISPLAY_DC` | 8 | Data/command line |
| `PIP3D_DISPLAY_RST`, `_BL` | -1, -1 | Reset and backlight; -1 means not connected |
| `PIP3D_DISPLAY_SPI_HZ` | 80000000 | SPI bus frequency |

Panel-specific settings (rotation, colour order, inversion, byte swapping) belong to the PipCore core. They are the same for every application based on PipCore and are automatically supplied to the core's `DisplayConfig`. The engine overrides only pixel byte swapping (for ST7789 and ST7796) for better speed, so the panel is configured through `Renderer`.

### Memory

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_HEAP_RESERVE_KB` | 2 | Amount of internal RAM that renderer caches leave free for your tasks, drivers, and `new`/`malloc`. An object without a cache renders slightly more slowly but looks identical |
| `PIP3D_MESH_POOL_KB` | 4 | Projected-vertex pool, in KB per core (4-32). Smaller values save memory; larger values reduce repeated work in demanding scenes |
| `PIP3D_PSRAM` | same as `CONFIG_SPIRAM` | Enables all engine code for PSRAM, texture copies, cube maps and clouds, and lighting for large meshes. Without PSRAM, this code is not compiled and uses neither RAM nor flash. You can manually set this to `0` to prevent the engine from touching PSRAM even when it is enabled |

### Limits

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_MAX_SHADOWS` | 32 | Upper limit for `setShadowLimit` (1-64): the number of objects that can receive a soft silhouette shadow per frame. Memory is allocated according to the number of shadows actually rendered (about 1 KB per shadow) and released when shadows are no longer needed |
| `PIP3D_MAX_BONES` | 24 | Number of bones in one skeleton (8-32). Each pose stores the rotation of every bone, so a larger value increases the memory used by each animated character |

### Performance Settings

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_SIMD` | enabled | ESP32-S3 assembly paths for fills, gradients, and effects. They use part of IRAM; when disabled, everything is computed by regular code (the image is identical, but rendering is slower) |
| `PIP3D_FAST_TEXTURES` | disabled | Selects whose code is kept in the limited fast memory (IRAM). Lit meshes, shadows, and lamps usually live there; this option gives that space to texture code. It speeds up worlds with lighting baked directly into textures, but lit meshes become slower |

### Debugging

| Parameter | Default | Description |
| --- | --- | --- |
| `PIP3D_ENABLE_LOGGING` | disabled | Engine messages sent to the serial port |
| `PIP3D_LOG_DEFAULT_LEVEL` | 1 | Message level: 0 - off … 5 - verbose |
| `PIP3D_ENABLE_GIZMOS` | disabled | Debug shapes drawn over the scene. When disabled, all calls are removed from the code |

The `SCREEN_WIDTH`, `SCREEN_HEIGHT`, `SCREEN_BAND_COUNT`, and `SCREEN_BAND_HEIGHT` values are available in code as constants.

## Tools

Assets (models, textures, sounds, baked lighting) are converted into C++ headers on the PC. During the build, `Tools/Utils/Prebuild.py` does this automatically and only for files that have changed. Each step is a regular script that can also be run manually with the same parameters. Python 3 is required; the script installs any missing packages by itself.

All asset source files are stored in `Tools/Source/`. Application assets are placed in `main/`, and header files without corresponding source files are deleted. Engine assets are stored in the same directories, but `Prebuild.py` recognises them by name: the `Bunny`, `Suzanne`, and `Teapot` models, the `Human` character, the `Missing` placeholder texture, and the `WixMadeforDisplay-SemiBold` HUD font. They are placed in `Pip3D/` and are never deleted, even if their source files are missing, so the engine always remains functional.

These names are reserved - do not use them for your own assets.

| Source directory | Script | What it does | Output |
| --- | --- | --- | --- |
| `Models/.obj` | `Tools/Utils/Models/Convert.py` | OBJ → mesh: chunks, levels of detail, repeated parts | `main/Models/<Name>.hpp` |
| `Characters/.glb` | `Tools/Utils/Characters/Convert.py` | glTF → skeleton, skin or rigid parts, clips | `main/Models/<Name>.hpp` |
| `Textures/.png`, `.jpg` | `Tools/Utils/Textures/Convert.py` | image → RGB565 texture with mip levels; transparent areas → holes | `main/Textures/<Name>.hpp` |
| `Audio/.wav`, `.mp3`, `.ogg`, `.flac` | `Tools/Utils/Audio.py` | audio for the PAC codec (adaptive ADPCM) | `main/Sounds/<name>.hpp` |
| `Fonts/.ttf`, `.otf`, `.ttc` | `Tools/Utils/Font.py` | font for HUD text (`r.setFont`) | `main/Fonts/<Name>.hpp` |
| - | `Tools/Utils/Textures/Clouds.py` | sky cloud mask (generated) | `Pip3D/Rendering/Environment/Clouds/Data.hpp` |
| - | `Tools/Utils/Textures/Cube.py`, `Decal.py` | panorama → `CubeMap`, image → `DecalMap` | manually |
| - | `Tools/Utils/Models/Collide.py`, `Fbx.py` | OBJ parts → `StaticBoxes`; FBX → OBJ | manually |
| - | `Tools/Utils/Bake/Bake.py` | bake application lighting and reflections on the PC | see [Baked Light](03-Lighting-and-Shadows.md#baked-light) |
| - | `Tools/Simulator/Sim.py` | run the application in a PC window | see [Simulator](#simulator) |

Converter options for an individual asset are stored next to it in an `<name>.args` file. This is plain text, with the options on a single line, for example:

```text
Tools/Source/Models/castle.obj              model
Tools/Source/Models/castle.args             --lod --lod-budget 40

Tools/Source/Characters/CesiumMan.glb       character
Tools/Source/Characters/CesiumMan.args      --max-tris 900 --clip walk

Tools/Source/Audio/theme.wav                sound
Tools/Source/Audio/theme.args               --loop --peak 22000

Tools/Source/Fonts/Title.ttf                font
Tools/Source/Fonts/Title.args               --size 14
```

The `python Tools/Utils/Prebuild.py --help` command shows where each file belongs and lists all tools. If a converter fails, `Prebuild.py` returns an error and the build stops.

The `Use` line in a generated file's header explains how to include the result (for example, for a texture, the `#include` and `setTexture` calls). For a model with a texture, it also specifies which texture file the model needs.

## Simulator

The same `.cpp` file that runs on the board can be launched in a window on Windows, Linux, and macOS. The easiest way is to use the library:

```bash
python Tools/Simulator/Sim.py
```

The library displays applications from the directories you have added to it (`main` by default). Recently launched applications appear first; the rest are sorted by name. Right-clicking a directory opens it in the file manager or removes it from the library (the list is stored in `Tools/Output/Simulator/Library.txt`). Launch an application by double-clicking it or pressing Enter. A build then runs with a progress indicator. While the application is open, the library is hidden; after the application closes, the library returns with a new cover image.

To launch a single application immediately, without the library:

```bash
python Tools/Simulator/Sim.py main/main.cpp
```

The script converts assets (`Prebuild.py`), builds the engine together with the application, and opens a window. The running application watches its own source files, the engine, and `Tools/Source/`. When you save a file, it rebuilds in the background and restarts automatically. If the build fails, errors are shown in the console and the application keeps running. Build files are stored in `Tools/Output/Simulator/<application>/<system>`; subsequent builds recompile only changed files. Python 3, CMake, and a C++23 compiler are required (on Windows, Visual Studio is detected automatically). The build uses the SDL3 window library from the system or, if it is not installed, downloads and builds it once.

Window settings are saved in `Tools/Output/Simulator/Simulator.ini`.

| Controls | Action |
| --- | --- |
| F1 / F2 | Statistics / console |
| F5 | Restart the application |
| F6 | Pause |
| F7 / F8 | Step one frame backward / forward |
| F9 | Rebuild and restart |
| F11, Alt+Enter | Full screen (the panel appears when the mouse is moved to the top; press Esc to exit) |
| F10 | Record video (mp4, 30 FPS); press again or use the panel button to stop recording |
| F12 | Capture the displayed frame to `Tools/Output/Simulator/<application>/Shots` |

---
