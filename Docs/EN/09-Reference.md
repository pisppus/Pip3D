# Reference

This chapter collects small utilities used in almost every game: colour, maths, time, PC communication, memory, hit tests, and debugging. Unless stated otherwise, they do not allocate from the heap and are safe to call every frame.

## Colour

A colour in Pip3D is a single 16-bit RGB565 value - exactly what is stored in the frame buffer. It has 5 bits for red, 6 for green, and 5 for blue, so colours are slightly more “grainy” than the familiar 8 bits per channel.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

Color sky   = Color(60, 140, 255);               // from 0..255 components
Color fire  = kelvin(1900.0f);            // candle colour
Color dusk  = lerp(sky, ORANGE, 0.5f);  // halfway between two colours
Color dim   = dusk.darken(60);                   // slightly darker
Color rainbow = hsv(0.33f, 1.0f, 1.0f);   // hue 0..1 (0.33 is green)
```

### Creating a Colour

| Method | Result |
| --- | --- |
| `Color(r, g, b)` or `rgb(r, g, b)` | From three 0..255 components |
| `rgbF(r, g, b)` | From three floating-point values 0..1; values outside the range are clamped |
| `hsv(h, s, v)` | From hue, saturation, and value, all from 0 to 1. Hue wraps around the colour wheel |
| `kelvin(k)` | Black-body colour: candle ≈ 1900 K, lamp ≈ 2700 K, daylight ≈ 6500 K |
| `Color(0xF800)` | A ready-made RGB565 value (from a file or your own table) |

Built-in colours: `WHITE`, `BLACK`, `RED`, `GREEN`, `BLUE`, `CYAN`, `MAGENTA`, `YELLOW`, `GRAY`, `DARK_GRAY`, `LIGHT_GRAY`, `ORANGE`, `PINK`, `PURPLE`, `BROWN`.

`Color` converts to `uint16_t` automatically, so you can pass it anywhere a raw pixel value is expected.

### Working with Colours

| Call | Description |
| --- | --- |
| `r5()`, `g6()`, `b5()` | Channels in their stored form: red and blue 0..31, green 0..63 |
| `brightness()` | Brightness 0..255, accounting for the eye's greater sensitivity to green |
| `toFloat(r, g, b)` | Split into three floating-point values 0..1 |
| `blend(c, alpha)` | Blend with colour `c`: at `alpha` 0 the current colour remains; at 255 it becomes entirely `c` |
| `lerp(a, b, t)` | Blend two colours using a floating-point `t` from 0 to 1 |
| `darken(amount)`, `lighten(amount)` | Darken towards black or lighten towards white by 0..255 |

### A Gradient from a Colour Array

```cpp
static const Color fire[] = {BLACK, rgb(170, 10, 0), rgb(255, 195, 30), WHITE};
Color c = samplePalette(fire, 4, heat);   // heat from 0 to 1
```

`Palette` stores nothing; it reads your array and calculates the colour at position `t`.

### One Colour for Many Pixels - `SpanBlend`

When a whole row of pixels is filled with one translucent colour (fog, a flash, or dimming), it is better to prepare a `SpanBlend` in advance. It uses 8-bit transparency, so smooth changes between rows do not produce banding.

```cpp
SpanBlend flash(rgb(255, 220, 150), 90);   // colour and transparency 0..255
flash.blendSpan(r.getFrameBuffer(), SCREEN_WIDTH * SCREEN_BAND_HEIGHT);   // fill the whole band
Color one = flash.blend(pixel);                      // or blend one pixel
```

Keep the blender in a local variable or on the heap, not in constant memory, because the fast path reads its fields using a vector load.

## Maths

These are vectors, matrices, rotations, and fast trigonometry. They are inlined at the call site and do not retain state.

The angle constants are named `kPi`, `kTwoPi`, `kHalfPi`, `kDegToRad`, and `kRadToDeg` (for example, `angle * kDegToRad`). The `clamp(x, lo, hi)` function is available everywhere.

### Vector3

It consists of three `float` values (12 bytes). The vector supports `+ - * /`, unary minus, and compound operators `+= -= *= /=`.

| Call | Description |
| --- | --- |
| `dot(v)`, `cross(v)` | Dot and cross products |
| `length()`, `lengthSquared()` | Length and squared length. Use the squared value to compare distances - it avoids a square root |
| `normalize()` | Make the length one. A zero vector remains zero |
| `distance(v)`, `distanceSquared(v)` | Distance to another point |
| `lerp(a, b, t)` | A point between `a` and `b`, with `t` from 0 to 1 |

### Quaternion

A quaternion represents a rotation without “gimbal lock”; `Quaternion()` means no rotation.

| Call | Description |
| --- | --- |
| `fromAxisAngle(axis, rad)` | Rotation around an axis |
| `fromEuler(pitch, yaw, roll)` | From angles in radians. The Y axis points up: pitch rotates around X, yaw around Y, and roll around Z |
| `nlerp(a, b, t)` | Smooth transition from `a` to `b`, with `t` from 0 to 1; follows the short arc and returns a unit quaternion |
| `toMatrix(pos)` | An `AffineMatrix` containing this rotation and translation `pos` (zero by default) |
| `fromMatrix(m)` | Rotation from a matrix |
| `rotate(v)` | Rotate a vector |
| `conjugate()` | Inverse rotation |
| `normalize()` | Remove accumulated error (once per frame is enough) |
| `q1 * q2` | `q2` is applied first, then `q1` |

### AffineMatrix

This is a 48-byte “rotation/scale + translation” transform. You rarely need it because `MeshInstance` and `Node` build it themselves. It is useful when a transform comes from outside, for example through `instance.setWorldMatrix(m)`.

| Call | Description |
| --- | --- |
| `reset()` | Identity transform |
| `a * b` | `b` is applied first, then `a` |
| `transformPoint(v)` | Transform a point |
| `transformDir(v)` | Transform a direction (translation is ignored) |

`NormalMatrix(m)` is a normal matrix derived from `AffineMatrix` (the inverse-transpose of its 3×3 part, which remains correct with non-uniform scale). Its `transform(n)` method rotates and normalizes a normal, while `transformRaw(n)` does the same without normalization when the length does not matter or normalization will happen later.

### Fast Trigonometry - `FastMath`

| Call | Description |
| --- | --- |
| `fastSin(rad)`, `fastCos(rad)`, `fastSinCos(rad, &s, &c)` | Sine and cosine with about 0.0001 accuracy - sufficient for graphics and audio |
| `fastRadToBin(rad)`, `fastSinCosBin(bin, &s, &c)` | An angle represented as `uint16_t`, where 65536 is one full turn (the value wraps around) |
| `fastReciprocal(x)`, `fastInvSqrt(x)` | `1/x` and `1/√x`; zero would produce an invalid result, so check it first |
| `fastReciprocal2(a, b, &ra, &rb)`, `fastReciprocal3(...)`, `fastReciprocal4(...)` | The same operation for two, three, or four values at once; faster than processing them individually |
| `fastSqrt(x)` | `√x` through `fastInvSqrt`; returns 0 for `x ≤ 0` |
| `fastPow2(e)` | Exact `2^e` for integer `e` (can be used in `constexpr`) |
| `fastCeil(x)` | Round up to `int` |
| `fastFmod(x, y)` | Remainder after division |
| `fastWrapCentered(x, range)` | Wrap a value into `[-range/2, +range/2)` |

### A Smooth Curve Through Points

```cpp
// point on the segment between p1 and p2, t from 0 to 1
Vector3 pos = catmullRom(p0, p1, p2, p3, t);

// or an entire route from an array of points
static const Vector3 patrol[] = {{0, 1, 0}, {6, 1, -4}, {10, 1, 0}, {6, 1, 6}};
CatmullRomPath path;
path.setPoints(patrol, 4, /*looped=*/true);   // the array must remain alive while moving
Vector3 where = path.pos(t);                    // t from 0 to 1 along the whole path
Vector3 ahead = path.dir(t);                    // direction of the path at this point
```

`path.pointCount()` and `path.isLooped()` report the number of points in the path and whether it is closed.

The small helpers from `Core/Platform.hpp` (`clamp(v, lo, hi)`, `minf(a, b)`, `maxf(a, b)`, and `absf(v)`) are inlined into the code. By contrast, `std::fmin` and `fminf` on the ESP32-S3 are real function calls, while `smooth01(t)` provides a smooth transition from 0 to 1.

**Speed.** `fastSinCos` takes 40 cycles (`sinf` together with `cosf` takes about 5000), while `fastInvSqrt` takes 20 cycles (`1.0f / sqrtf` takes 115).

## Time and FPS

| What | How to use it |
| --- | --- |
| `getSystemMicros()` | Microseconds since boot; the value never goes backwards |
| `sleepMs(ms)` | Yield the CPU for `ms` milliseconds (`vTaskDelay` on the board, a pause in the simulator) |
| `Stopwatch` | `reset()`, `micros()`, `seconds()` - measure how long a section of code takes |
| `FrameClock` | Once per frame, `tick()` returns seconds since the previous frame (capped at 0.1 s so physics does not jump after a pause); `dt()` reads the most recent value again |
| `PerfCounter` | FPS and duration of a measured section: `beginFrame()`, `endFrame()`, `getFPS()`, `getAverageFPS()`, `getFrameTime()` in microseconds |

The renderer calculates whole-frame FPS itself and exposes it through `r.getFPS()`, `r.getAverageFPS()`, and `r.getFrameTime()`.

```cpp
FrameClock clock;
Stopwatch load;                          // how long the level took to load
// ... loading ...
printf("level: %.2f s\n", load.seconds());

while (true)
{
    const float dt = clock.tick();       // seconds since the previous frame
    player.update(dt);
    // ... r.drawFrame(...)
}
```

## PC Communication

PC commands, screenshots, and custom protocols use the board's console port. For UART, all transfers use the ESP-IDF console baud rate (`menuconfig → Component config → ESP System Settings → UART console baud rate`). The log and bootloader use the same port, so no extra configuration is needed. In the simulator, the same calls work through its port.

| Call | Description |
| --- | --- |
| `linkOpen(txBuffer = 1024, rxBuffer = 512)` | Enable receiving and transmitting (`printf` continues to work). Repeat with larger buffers to reinstall the UART driver. |
| `linkRead(c)` | Put the next received byte into `c`; returns `false` if nothing has arrived (does not wait) |
| `linkWrite(data, bytes)` | Send bytes |
| `linkFlush()` | Wait until all data has been sent (before restarting or changing the baud rate) |
| `linkBaud(baud)` | Change the UART baud rate while running |
| `restart()` | Restart the board (exit in the simulator) |
| `stackFree()` | Free stack space of the current task, in bytes (0 in the simulator) |

With native USB Serial/JTAG as the console, `linkWrite()` stops sending the remaining bytes if the host disconnects or the TX buffer stays full. `linkBaud()` only changes the UART rate.

```cpp
linkOpen();
// in the frame loop:
char c;
while (linkRead(c))
    if (c == 'R') restart();
```

## Memory

All engine data blocks go through the `mem*` functions. The ESP32-S3 provides **internal** RAM (fast; rendering runs there) and optional **external** RAM (PSRAM). Without PSRAM, external-memory functions return `nullptr` or 0.

Use ordinary `new` and `delete` for game objects. Use `memAlloc` for raw data such as vertices, buffers and tables, where its 16-byte alignment helps SIMD.

| Call | Description |
| --- | --- |
| `memAlloc(bytes, align = 16)` | Allocates a block in internal RAM and falls back to external RAM if needed; returns `nullptr` only when neither has space |
| `memAllocInternal(...)`, `memAllocExternal(...)` | Allocate a block only in internal or only in external memory |
| `memAllocHot(bytes, align = 16)` | Places tables read for every pixel in fast DRAM. If there is not enough room, it takes memory from lighting caches and retries; returns `nullptr` if that still does not help |
| `memAllocBulk(...)` | Allocates a large, slower buffer in external RAM, if available |
| `memFree(ptr)` | Frees any block; `nullptr` is accepted |
| `memHasExternal()`, `memIsExternal(ptr)`, `memIsFlash(ptr)` | Report whether PSRAM is present and whether a pointer is in PSRAM or flash |
| `memFitsWithReserve(bytes)` | Checks whether a block fits in DRAM while preserving `PIP3D_HEAP_RESERVE_KB` as a reserve |

Heap state can be queried separately for internal RAM, external RAM, or both together.

| | Internal | External | Both |
| --- | --- | --- | --- |
| Free | `memFreeInternal()` | `memFreeExternal()` | `memFreeHeap()` |
| Largest block | `memLargestInternal()` | `memLargestExternal()` | `memLargestBlock()` |
| All-time minimum | `memMinFreeInternal()` | `memMinFreeExternal()` | `memMinFreeHeap()` |
| Total | `memTotalInternal()` | `memTotalExternal()` | - |

To determine whether another mesh will fit, check `memLargestInternal()`: if it is much smaller than `memFreeInternal()`, the heap is fragmented. `r.drawStats()` reports the same figures.

### PSRAM

If the board has PSRAM and it is enabled in `sdkconfig`, the engine copies each texture (as well as reflection maps, clouds, and lightmaps) there on first access and reads it from PSRAM afterwards, which is faster than reading from flash. No extra setup is required. `psramCopyEnable(false)` disables copying (call it before creating models), while `psramCopy(&tex)` immediately copies one texture and returns a pointer to the copy (without PSRAM, it returns a pointer to `tex` itself).

Meshes themselves remain in flash because reading them from PSRAM is slower.

In addition, when PSRAM is available, the engine caches lighting for large meshes (more than 1024 faces) using flat shading until either the light or the object changes. This makes the frame 3-12% shorter and costs 2 bytes per face.

## Collisions and Rays

These are simple shapes for “hit / miss” tests (boxes, spheres, and rays), and they are also the foundation of the engine's physics.

```cpp
Ray ray(cam.eye, aimDir);               // aiming ray
CollisionSphere enemy(enemyPos, 0.8f);

if (ray.intersects(enemy))                   // hit the enemy
    hit();

AABB zone = aabbFromCenterSize(Vector3(0, 1, 0), Vector3(4, 2, 4));
if (zone.contains(player.position))          // player is inside the zone
    trigger();
```

| Type | Call | Description |
| --- | --- | --- |
| `AABB` | `aabbFromCenterSize(center, size)`, `contains(p)`, `intersects(other)` | Axis-aligned box: `min` and `max` |
| `CollisionSphere` | `intersects(other)` | Sphere: `center` and `radius` |
| `Ray` | `Ray(origin, direction)`, `at(t)` | A ray. Its inverse direction is calculated once on creation, so one ray can be tested against many targets cheaply. You can read `origin` and `direction`, but do not change them after creation; create a new ray instead |
| `Ray` | `intersects(box, &tMin, &tMax)`, `intersects(sphere, &t)`, `intersects(box)`, `intersects(sphere)` | Intersection with a box or sphere; `t` is the distance along the ray |

Ray tests against meshes and physics bodies are provided by `PhysicsWorld::raycast`.

## Dithering

RGB565 has few brightness levels, so a smooth gradient (sky, fog, light) can appear as bands without additional processing. Dithering adds a small pattern to the value before rounding, turning the bands into fine “grain” that the eye averages out.

The engine has one shared 4×4 Bayer matrix in two scales. When writing your own pixel pass (for example, an overlay on top of the frame), use its threshold so your effect matches the rest of the engine and does not create seams between frame bands.

| Call | Description |
| --- | --- |
| `ditherAt10(x, y)`, `ditherRow10(y)` | Threshold in 1/1024 steps (0..1023), for calculations with 10 fractional bits. `ditherRow10` returns a whole row of 8 values; the index is `x & 3` |
| `ditherAt8(x, y)`, `ditherRow8(y)` | The same thresholds in 1/256 steps (0..255), for 8-bit blends `(a * (256 - w) + b * w + threshold) >> 8` |
| `kDitherBits` | `10` - number of threshold bits in `ditherAt10`. Shift right to get fewer bits: `ditherAt10(x, y) >> 5` gives 0..31 |
| `kDitherMatrix10`, `kDitherMatrix8`, `kDitherWidth` | The matrices themselves (4×4) and the row width (for assembly kernels and tables) |

The `y` coordinate is always specified in **screen coordinates**, not relative to a band.

### Dark Greys

In RGB565, the red and blue steps are twice as coarse as the green step, so dark greys could take on a green tint. `rgb` and the asset converters round dark grey values to keep them neutral, and the darkest pixels are placed on a neutral grid when the frame is output. If you prefer finer, slightly coloured noise in dark areas, disable this step with `r.setDarkNeutral(false)` (`r.darkNeutral()`); the same `darkFix(c)` function is available for your own code.

## Normal Packing

A vertex normal is stored in 2 bytes. You only need to know this when building meshes manually.

| Call | Description |
| --- | --- |
| `packNormal(x, y, z)` | Compress a direction into `uint16_t` (also usable in `constexpr` tables); the input vector does not need to be normalized |
| `PackedNormal(x, y, z)`, `PackedNormal(v)`, `set(...)` | Packed-normal storage |
| `unpack()` | Return a unit vector |
| `unpack(const NormalMatrix &world)` | Return the normal already transformed into world coordinates |

## Debugging: Shapes and Log

### Shapes over the Scene - `Gizmos`

Lines, rays, boxes, spheres, and axes are drawn over the frame. This is useful for showing where a ray points, where a physics body is located, and how large a zone is. Gizmos work only when `PIP3D_ENABLE_GIZMOS` is enabled; otherwise, the calls are removed from the code and have no cost.

```cpp
Gizmos::setProfileAll();                                   // show all categories

// every frame: add shapes (they live for the specified number of frames; 1 by default)
Gizmos::addRay(cam.eye, aimDir, 20.0f, 0xF800);       // red aiming ray
Gizmos::addSphere(hitPoint, 0.2f, 0x07E0, DEBUG_CATEGORY_USER);

r.drawFrame(
    [&](Renderer &r) { for (MeshInstance *m : scene) r.draw(m); },
    [&](Renderer &r, int) { Gizmos::render(r); });         // draw them in the band
```

The colour is specified as an RGB565 value (`RED.rgb565` or a number such as `0xF800`), and each shape belongs to a category (type `DebugCategory`: `DEBUG_CATEGORY_PHYSICS`, `..._CAMERA`, `..._USER`). Categories can be enabled or disabled as a whole.

| Call | Description |
| --- | --- |
| `addLine(a, b, color)`, `addRay(origin, dir, length, color)`, `addArrow(origin, dir, length, headSize, color)` | Line, ray, arrow |
| `addAABB(box, color)`, `addOBB(center, half, orientation, color)` | Axis-aligned box and oriented box |
| `addSphere(center, radius, color)`, `addCircle(center, normal, radius, color)`, `addCapsule(p0, p1, radius, color)` | Sphere, circle, capsule |
| `addTriangle(a, b, c, color)`, `addAxes(origin, size)`, `addFrustum(corners, color)`, `addGrid(originY, sizeX, sizeZ, ...)` | Triangle, coordinate axes, view frustum, grid |
| `setCategories(mask)`, `enableCategories(mask)`, `disableCategories(mask)` | Select which categories to show |
| `setProfileOff()`, `setProfilePhysics()`, `setProfileAll()` | Preset category sets |
| `getCategories()`, `hasPrimitives()` | Enabled categories and whether there are shapes to draw |
| `render(r)` | Draw accumulated shapes in the current band |

### Log - `LOGI`, `LOGE`

The logger writes messages to the serial port with a level and module. It is active when `PIP3D_ENABLE_LOGGING` is enabled.

```cpp
Logger::init(LOG_LEVEL_INFO);               // level and modules (all by default)
LOGI(LOG_MODULE_USER, "level loaded: %d meshes", count);
LOGW(LOG_MODULE_USER, "low memory: %u", (unsigned)memFreeInternal());
```

Use `LOGE` for errors, `LOGW` for warnings, `LOGI` for information, `LOGD` for debugging and `LOGT` for trace messages. Disabling `PIP3D_ENABLE_LOGGING` removes logging from the firmware.

Configure logging with `LOG_SET_ERROR/WARN/INFO/DEBUG/TRACE()` and `LOG_PROFILE_SILENT/PERF/VERBOSE()`.

- Levels: `LOG_LEVEL_OFF`, `LOG_LEVEL_ERROR`, `LOG_LEVEL_WARNING`, `LOG_LEVEL_INFO`, `LOG_LEVEL_DEBUG`, `LOG_LEVEL_TRACE`.
- Modules: `CORE`, `RENDER`, `PHYSICS`, `CAMERA`, `SCENE`, `RESOURCES`, `PERFORMANCE`, `USER`.

| `Logger` call | Description |
| --- | --- |
| `init(level = LOG_LEVEL_INFO, modulesMask = LOG_MODULE_ALL, timestamps = true)` | Set the level, module set, and timestamps |
| `setLevel(level)`, `getLevel()` | Global level |
| `enableModule(m)`, `disableModule(m)`, `setModules(mask)` | Select which modules write messages |
| `getModules()` | Mask of modules that write messages |
| `setModuleLevel(module, level)`, `getModuleLevel(module)`, `clearModuleLevels()` | Set and read a module-specific level, or restore the global level for all modules |
| `log(module, level, fmt, ...)` | The operation behind `LOGI` and the other macros; useful for custom wrappers |
| `setProfileSilent()`, `setProfilePerformance()`, `setProfileVerboseAll()` | Preset configurations |
| `setTimestamps(bool)`, `getTimestamps()` | Timestamps in log lines |
