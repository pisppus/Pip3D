# Frame

## Renderer

The renderer is the engine's main object. It is created by `Renderer &r = begin3D()`, which also starts the display using the pins and SPI frequency from `menuconfig` and immediately enables the `DAY` sky. All subsequent work goes through `r`, because it owns the frame buffers, Z-buffer, camera, lighting, sky, and all effects. There is only one renderer in a program, and `renderer()` returns that same object wherever it is called.

### How a Frame Is Rendered

A frame is divided into `SCREEN_BAND_COUNT` bands, and every band goes through the same stages (sky, meshes, shadows, lamps, shafts, effects, interface, and transfer to the panel). While a completed band is being sent to the display, the processor is already rendering the next one, so a full frame does not need to be kept in memory. Work on a band is split between the two cores, the boundary between them automatically adapts to the workload, and the second core is disabled in light scenes.

### Frame Calls

| Call | Description |
| --- | --- |
| `begin3D()` | Creates the renderer and starts the display using the pins from `menuconfig` |
| `renderer()` | Returns the same single renderer, for example from another function |
| `isInitialized()` | Indicates whether the display and buffers have been initialized |
| `drawFrame(submit)` / `(submit, overlay)` | Renders a complete frame. `submit(r)` is called once to queue objects through `r.draw(...)`, while `overlay(r, band)` is called for every band after everything else |
| `draw(inst)` | Queues an object for the frame, skipping invisible objects and objects without a mesh |
| `draw(const CopySource &)` | Renders many lightweight mesh copies without `MeshInstance`, such as physics-body skins, `RigNode` parts, and `Debris` fragments. Poses remain with the owner, while the renderer stores only a pointer and 8 bytes per copy. As a result, copies have no shadows or lighting caches, and their projection is calculated for every band. A custom source derives from `CopySource` and implements `copies()` and `copy(i, Copy &)` |
| `captureBands(fn)` | Installs the `fn(band, pixels)` hook, called for every completed band after all effects but before it is sent to the display. Useful for screenshots and recording; pass `nullptr` to disable it |
| `stats()` | Returns counters from the previous frame: `triangles` (triangles submitted for rasterization, each counted once per frame), `backfaceCulled`, `instances` (objects in the frame, including copies and props visible for at least one pixel), `frustumCulled` (objects outside the frame), and `occluded` (mesh chunks skipped because they were hidden) |
| `getFPS()`, `getAverageFPS()`, `getFrameTime()` | Return frame time and frame rate. For your own measurements, `getAverageFPS()` is preferable: it averages the last second, including your code between frames. `getFPS()` and `getFrameTime()` (in microseconds) report only the rendering time of the last frame |
| `getCoreLoad(core)` | Shows the load of core 0 or 1 as a percentage; it is more accurate when `CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS` is enabled |
| `setOpaqueSort(bool)` | Sorts the queue from near objects to far objects (enabled by default), so near objects cover far ones earlier and entire chunks can be culled. Sorting is performed once per frame |
| `setTimeStep(seconds)` | Sets a fixed time step for everything that moves automatically (clouds, weather, water, flashes, lamps). A value of `0` (the default) uses real time, capped at 0.25 s per frame |
| `cullBackfaces(bool)`, `cullFrustum(bool)`, `cullOcclusion(bool)` | Enable or disable back-face culling, culling of objects outside the frame, and occlusion culling. All are enabled by default |

Usually, two functions in `drawFrame` are enough. The first queues objects once per frame; the second runs for every band, making it suitable for post-effects and for drawing `stats()` counters directly on the screen.

```cpp
r.drawFrame(
    [&](Renderer &r) { r.draw(ball); },
    [&](Renderer &r, int band)
    {
        r.applyPost();
        const FrameStats &s = r.stats();
        r.drawTextf(8, 8, WHITE, "%u tris, %u objects", s.triangles, s.instances);
    });
```

### Manual Band Loop

When you need to do something between stages, such as an additional pass or a measurement, you can iterate over the bands yourself. The call order in the loop then mirrors what `drawFrame` does internally.

```cpp
r.orderBands();
for (int i = 0; i < SCREEN_BAND_COUNT; ++i)
{
    const int band = r.bandAt(i);
    r.beginFrameBand(band, true);       // true - replay the draw queue from the first band
    r.drawSky();
    if (r.bandIsFirst(band))
        for (MeshInstance *m : scene)
            r.draw(m);
    r.flushQueue();
    r.drawPlacements(props);
    r.applyDecals();
    r.applyLamps();
    r.applyShafts();
    r.applyPost();
    r.endFrameBand(band);
}
```

| Call | Description |
| --- | --- |
| `beginFrameBand(band, reuseQueuedDraws = false)` | Begins a band and waits for a free buffer. `true` reuses the `draw` queue collected for the first band |
| `endFrameBand(band)` | Ends a band by drawing the HUD and sending it to the display |
| `orderBands()`, `bandAt(i)`, `bandIsFirst(band)` | Select the order of bands in a frame. Without `orderBands()`, the order remains top to bottom |
| `bandReorder(bool)`, `bandReorder()` | Allow or prevent the engine from reordering bands for performance |
| `bandBuffers()` | Shows how many band buffers are currently in use: 2 plus the buffers from `PIP3D_BAND_BUFFERS` that have not been lent to caches |
| `bandBuffers(most)` | Limits their number; for example, `2` leaves 38 KB of heap memory for a scene that is short on memory |
| `flushQueue()` | Renders the queue into the current band |

Decals, lamps, shafts, and post-effects are applied to a band with `applyDecals()`, `applyLamps()`, `applyShafts()`, and `applyPost()`. They are described in [Decals](04-World.md#decals), [Lamps](03-Lighting-and-Shadows.md#lamps), [Light Shafts](03-Lighting-and-Shadows.md#light-shafts), and [Effects After the Scene](05-Post-processing.md#effects-after-the-scene).

### Parallel Work on Two Cores

`r.forEachWindow(fn)` runs `fn(DisplayConfig &win)` on both cores. Each core receives its own vertical half of the band, so a custom pixel pass keeps up with the other effects. If the second core is disabled, `fn` is called once for the full width.

### Other Settings

| Call | Description |
| --- | --- |
| `getCamera()`, `updateCameraView()`, `project(p)` | Return the camera, recalculate the view immediately, and convert a world-space point to pixel coordinates `(x, y)` with depth `z` |
| `getViewport()`, `getFrustum()`, `getProjector()`, `getCullView()` | Return view snapshots for custom checks |
| `surfaceAt(x, y, point, normal)` | Returns the world-space point and normal of what is drawn at screen pixel `(x, y)`. Call it in the overlay function of the band containing that pixel (it returns `false` in other bands). This is useful for placing a bullet mark or an item where the crosshair points, even if that location has no collision geometry |
| `getFrameBuffer()`, `getZBuffer()` | Return the raw pixel buffer and Z-buffer of the current band |
| `setAutoDepth(on)`, `setDepthKnee(distance)` | Control depth precision, which by default tracks the nearest visible surface. `setDepthKnee` fixes the distance at which depth is most accurate (enabling manual mode); `setAutoDepth(true)` restores automatic tracking |

`DisplayConfig` describes the drawing area through `width`, `height`, `minX` (the window's left edge), and `stride`. It is passed to `fn` in `forEachWindow` and also to rasterizers. `DisplayConfig(SCREEN_WIDTH, SCREEN_BAND_HEIGHT)` represents the entire band.

### What the Renderer Culls Automatically

A mesh is stored in chunks of several dozen triangles. The model converter creates these chunks and tries to keep each one as compact as possible. Large floor and wall faces are placed in their own chunks, so they do not inflate chunks containing small details. The renderer checks every chunk separately before it starts calculating its vertices.

| Test | What it culls |
| --- | --- |
| Frustum | A chunk entirely beyond the screen edge, near plane, or far plane |
| Normal cone | A chunk whose faces all point away from the camera (only with `cullBackfaces(true)`) |
| Occlusion | A chunk or an entire object fully hidden in this band by something already rendered. The renderer draws objects and chunks from near to far, so a wall hides everything behind it. The test is exact: visible geometry is never removed |
| Back faces | Individual triangles facing away from the camera |
| Empty faces | Triangles containing no pixel centre (small and distant triangles); lighting is not calculated for them. In a deep view of a detailed map, this can account for up to a quarter of all faces |
| Level of detail | A simplified model level is rendered instead of the original at a distance, if the model was converted with LOD ([Levels of Detail](02-Scene.md#levels-of-detail-lod), `r.setLod(pixels)`) |

Culling tests can be disabled with `r.cullFrustum(bool)`, `r.cullBackfaces(bool)`, and `r.cullOcclusion(bool)`. The number of chunks removed by occlusion is available through `r.stats().occluded`.

**Performance.** The renderer itself is almost unnoticeable compared with drawing: an object outside the frame costs about 0.5 μs per frame (as long as neither the camera nor the object moves), and the queue is planned once per frame rather than once per band. This allows the scene to be much larger than the part visible in the frame.

## Camera

Pip3D has one camera, owned by the renderer (`Camera &cam = r.getCamera();`). Its position is stored in ordinary fields: `eye` (where it is), `target` (where it looks), `up`, `fovY` (vertical field of view), `zNear`, and `zFar`. These fields can be changed directly, but you must then call `cam.markDirty()`. Camera methods notify the renderer about view changes themselves; while the camera is stationary, nothing is recalculated.

All angles in the camera API are specified **in degrees**.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

Camera &cam = r.getCamera();
cam.setFrustum(60.0f, 0.1f, 200.0f);                  // field of view, near and far planes
cam.setPose(Vector3(0, 2, -8), Vector3(0, 1, 0));     // position and aim

if (btnLeft)    cam.rotate(-90.0f * dt, 0);           // turn - yaw, pitch
if (btnForward) cam.moveFlat(4.0f * dt, 0);           // walk forward without rising
cam.updateAnim(dt);                                  // flights and shake (once per frame)
```

If you already have the position and angles (a character, `yaw`, `pitch`), you can place the camera with a single line: `cam.place(heroPos, yaw, pitch)`.

### Positioning and Rotation

| Call | Description |
| --- | --- |
| `setPose(eye, target, up = {0,1,0})` | Position the camera and point it at a target |
| `place(eye, yaw, pitch)` | Position the camera and set its angles (for example, for a first-person character view) |
| `setFrustum(fovY = 60, zNear = 0.1, zFar = 100)` | Field of view and clipping planes |
| `setFov(fovY)` | Field of view only (1..179) |
| `lookAt(target)`, `lookAt(target, up)` | Turn the view towards a point |
| `rotate(yaw, pitch)` | Rotate by the specified angles; pitch is limited to ±89° |
| `setOrientation(yaw, pitch)` | Set both angles directly |
| `orbit(pivot, distance, azimuth, elevation)` | Place the camera on a sphere around a point and look at its centre |
| `forward()`, `right()`, `yaw()`, `pitch()` | Get the view direction (`up` stores the upward direction) |

### Movement

| Call | Description |
| --- | --- |
| `move(forward, right, up)` | Move along camera axes, including its pitch |
| `moveFlat(forward, right, up = 0)` | Move horizontally: pitch does not raise or lower the camera (walking) |
| `moveWorld(dx, dy, dz)` | Move along world axes without changing the view direction |

### Built-in Controllers

Joystick and button controls are already implemented. A controller does not own a camera; it operates on the camera you pass to it, so it needs the renderer's camera.

```cpp
FreeCam fly(r.getCamera());                                  // fly through the scene, like in a first-person game
fly.fpsMode = true;                                          // walking; pitch does not raise or lower the camera

// every frame
fly.handleJoystick(stickX, stickY, dt);                       // right stick, rotate
fly.handleButtons(btnW, btnS, btnA, btnD, btnUp, btnDown, dt);

OrbitCam orbit(r.getCamera(), Vector3(0, 1, 0), 8.0f);        // orbit around a point
orbit.handleJoystick(stickX, stickY, dt);                     // rotate around the point
orbit.handleButtons(btnPlus, btnMinus, dt);                   // zoom in, zoom out
```

**`FreeCam(Camera &)`** is a first-person camera controlled by a joystick and buttons.

| Call | Description |
| --- | --- |
| `handleJoystick(x, y, dt)` | Rotates the camera with the joystick, ignoring deflections smaller than `stickDeadzone` |
| `handleButtons(fwd, back, left, right, up, down, dt)` | Moves the camera forward, backward, left, right, up, and down using buttons |
| `handleDPad(x, y, dt)` | Moves the camera with a D-pad |
| `handleRotateButtons(left, right, up, down, dt)` | Rotates the camera with buttons |

| Field | Default | Description |
| --- | --- | --- |
| `rotSpeed` | 90 | Rotation speed in degrees per second |
| `moveSpeed` | 5 | Movement speed in metres per second |
| `stickDeadzone` | 0.1 | Joystick dead zone as a fraction from 0 to 1 |
| `fpsMode` | `false` | Walking mode, in which pitch does not raise or lower the camera |

**`OrbitCam(Camera &, pivot, distance)`** orbits a point: the camera moves on a sphere around the centre while looking at it.

| Call | Description |
| --- | --- |
| `handleJoystick(x, y, dt)` | Orbits around the centre using the joystick |
| `handleButtons(zoomIn, zoomOut, dt)` | Moves the camera closer to or farther from the centre |
| `zoom(amount)` | Changes the radius by `amount × zoomSpeed` |
| `setPivot(p)` | Moves the orbit centre |

| Field | Default | Description |
| --- | --- | --- |
| `pivot` | 0, 0, 0 | Centre around which the camera moves |
| `radius` | 10 | Distance from the centre |
| `azimuth`, `elevation` | 0 | Angle around the centre and angle above the horizon, in degrees |
| `zoomSpeed` | 1 | Multiplier for `zoom` and `handleButtons` |
| `rotSpeed` | 90 | Rotation speed in degrees per second |
| `stickDeadzone` | 0.1 | Joystick dead zone as a fraction from 0 to 1 |

**`CameraBuilder`** configures a camera through a chain of calls, for example `CameraBuilder().at(pos).lookAt(target).withUp(up).frustum(60).applyTo(r.getCamera())`; `build()` returns a separate `Camera` object.

### Shake

Each impact adds an amount of "trauma" from 0 to 1. The more trauma accumulates, the stronger the image shakes; the effect then settles automatically. `eye` and `target` do not change - only the image shakes.

| Call | Description |
| --- | --- |
| `shake(amount)` | Custom impact with strength 0..1 (impacts accumulate) |
| `shakeExplosion()`, `shakeDamage()`, `shakeLanding()`, `shakeStep()` | Preset impacts: strong (1.0), medium (0.55), medium (0.35), light (0.12) |
| `clearShake()`, `isShaking()` | Stop the shake immediately / check whether it is active |

Shake and camera flights are updated by `cam.updateAnim(dt)`, which must be called once per frame.

### Ray from the Screen

`pickRay(screenX, screenY, viewport, origin, dir)` converts a screen point (touch or cursor) into a world-space ray and returns `false` if the viewport is empty.

```cpp
Vector3 origin, dir;
if (cam.pickRay(touchX, touchY, r.getViewport(), origin, dir))
{
    Ray ray(origin, dir);   // perform hit tests next
}
```

**Performance.** Positioning the camera and calculating its axes take about 1 μs; all camera work per frame takes only a few microseconds.

## Camera Animation

A smooth flight from the current pose to a target pose starts with a single call that cancels any previous flight. When no flight is active, it has no cost.

```cpp
cam.animateShot(Vector3(8, 3, 8), Vector3(0, 1, 0), 50.0f, 2.0f, EASE);   // over 2 seconds

while (true)
{
    cam.updateAnim(dt);       // advances the flight and shake
    if (!cam.isAnimating())
        startGameplay();      // the camera has arrived
}
```

The motion curve (`CameraAnimationType`) is selected with `LINEAR` (constant speed), `SMOOTH` (smooth acceleration and deceleration, the default), or `EASE` (even smoother).

| Call | Description |
| --- | --- |
| `animateTo(eye, target, dur = 1, type = SMOOTH)` | Fly to a position and look-at point |
| `animateShot(eye, target, fovY, dur = 1, type = SMOOTH)` | Do the same while also animating the field of view |
| `animatePos(eye, dur = 1)` | Fly to a position while the view direction moves with the camera |
| `animateTarget(target, dur = 1)` | Stay in place and smoothly turn towards a point |
| `animateFov(fovY, dur = 1, type = SMOOTH)` | Smoothly change the field of view |
| `stopAnim()`, `isAnimating()`, `animProgress()` | Stop the animation, check whether it is active, and get progress from 0 to 1 |
| `updateAnim(dt)` | Advance the flight and shake by `dt` seconds |

### Keyframe Sequences - `CameraTimeline`

For an intro fly-around or a level overview, use a sequence of poses that the camera visits one after another.

```cpp
static CameraKeyframe intro[] = {
    // position, target, field of view, seconds to the next key, curve
    {Vector3(0, 2, -14), Vector3(0, 1, 0), 60.0f, 2.0f, EASE},
    {Vector3(9, 4, -6),  Vector3(0, 1, 0), 55.0f, 1.5f, SMOOTH},
    {Vector3(0, 12, 0),  Vector3(0, 0, 0), 70.0f, 2.5f, EASE},
};

CameraTimeline tl;
tl.setTrack(intro, 3, /*looped=*/false);
tl.start(cam);

// in the loop (instead of cam.updateAnim):
if (tl.update(cam, dt))
    startGameplay();       // the sequence ended on this exact frame
```

| Call | Description |
| --- | --- |
| `setTrack(keys, count, looped = false)` | Set the keyframes; the array must remain alive while the sequence is playing |
| `start(cam)`, `stop()`, `isPlaying()` | Start, stop, and check playback state |
| `update(cam, dt)` | Advance the sequence; `true` means it has just finished. It calls `updateAnim` itself, so you must not call it a second time |

A keyframe's `duration` is the time to transition **to the next** keyframe. A value of `0` means an instant cut.

**Performance.** `CameraTimeline::update` takes 0.6 μs; shake takes 3 μs per frame.

## What the Camera Sees

The renderer automatically skips anything outside the frame. For your own checks (enemies, sounds, zones), two ready-to-use tools are available.

### View Frustum - `Frustum`

This consists of six planes around the visible volume. The renderer rebuilds them whenever the camera moves, so obtain the current frustum through `r.getFrustum()` and do not keep it between frames.

```cpp
const Frustum &fr = r.getFrustum();
for (Enemy &e : enemies)
{
    if (!fr.testSphere(e.pos, e.radius))
        continue;                // outside the frame - skip AI and rendering
    e.update(dt);
}
```

| Call | Description |
| --- | --- |
| `testSphere(center, radius)` | `false` means the sphere is completely outside |
| `testAABB(min, max)` | Same test for a box; more accurate for elongated objects |
| `plane(i)` | Plane `PLANE_LEFT/RIGHT/TOP/BOTTOM/NEAR/FAR`; read it to build your own frustum |
| `FrustumPlane::distanceToPoint(p)` | Signed distance to a plane (≥ 0 means inside) |

### Fast Camera Snapshot - `CullView`

`r.getCullView()` answers both "is the object visible?" and "how large is it on screen?" in one pass.

```cpp
const CullView &view = r.getCullView();
const auto hit = view.testSphere(inst->center(), inst->radius());
if (hit.visible)
{
    const float pixels = view.screenRadius(inst->radius(), hit.eyeZ);
    if (pixels >= 1.0f)
        r.draw(inst);          // at least one pixel
}
```

| Call | Description |
| --- | --- |
| `testSphere(center, radius)` | Returns `{visible, inside, eyeZ}`: whether it is visible, whether it is fully inside, and the depth of its centre |
| `eyeZ(p)` | Depth of a point along the view direction |
| `screenRadius(radius, z)` | Sphere radius on screen in pixels at depth `z` |

**Performance.** `Frustum::testSphere` takes 0.15 μs inside the frame and 0.5 μs outside it; `CullView::testSphere` takes 0.06 μs, and `pickRay` takes 0.6 μs. This makes it safe to test thousands of objects in game code.

---
