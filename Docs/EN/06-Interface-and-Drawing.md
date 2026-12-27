# Interface and Drawing

## Text and HUD

The interface is rendered over the frame, and you do not need to think about bands: calls can be made **once per frame, anywhere** (alongside `r.draw(...)`), and the engine distributes them across the bands automatically.

```cpp
r.drawFrame([&](Renderer &r)
{
    for (MeshInstance *m : scene)
        r.draw(m);

    r.drawStats(Fps | Cores, SCREEN_WIDTH - 8, 8, Right);   // built-in panel

    r.beginPanel();                                          // text on a dark background
    r.drawText(8, 8, "Score", WHITE);
    r.drawTextf(8, 22, YELLOW, "%d", score);
    r.endPanel();

    r.drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 - 4, "+", WHITE, Center);
});
```

```cpp
r.drawRect(8, 300, 104, 10, BLACK, 160);                       // bar background
r.drawRect(10, 302, hp, 6, rgb(220, 60, 60));                  // hp 0..100
```

Images, rectangles, and text are rendered in call order on top of the whole frame. A texture must remain alive until the frame is complete. Up to 40 HUD calls can be made per frame in total (text, rectangles, panels, images; `drawStats` uses two calls per line and one for its panel).

```cpp
r.drawImage(8, 280, heartIcon, Cutout);                        // icon with a transparent background
r.drawImage(SCREEN_WIDTH / 2 - 16, SCREEN_HEIGHT / 2 - 16, crosshair,
            Alpha, 0, 160);                                    // translucent 32×32 crosshair
```

The built-in Wix Madefor Display SemiBold font is proportional and antialiased, with 7 px capitals and an 11 px line height.

Put custom `.ttf`, `.otf` and `.ttc` fonts in `Tools/Source/Fonts/` and set the size with `--size` in the accompanying `.args` file. The build generates `main/Fonts/<Name>.hpp`. Call `r.setFont(&<Name>)` to select it and `r.setFont()` to restore the built-in font. `drawStats` always uses the built-in font.

```cpp
#include "Fonts/Title.hpp"            // from Tools/Source/Fonts/Title.ttf + Title.args: --size 14

r.setFont(&Title);
r.drawText(SCREEN_WIDTH / 2, 20, "PAUSED", WHITE, Center);
r.setFont();
```

| Call | Description |
| --- | --- |
| `drawText(x, y, text, color = WHITE, align = Left, alpha = 255)` | Text. `Left`, `Center`, or `Right` aligns it relative to `x`; `alpha` below 255 makes it translucent, for example for a smoothly appearing and fading label |
| `drawTextf(x, y, color, fmt, ...)` | Same, using `printf` formatting (up to 127 characters) |
| `drawTextAuto(x, y, text, align = Left)` | Uses white or black text, whichever is more readable against the background |
| `drawImage(x, y, texture, blend = Opaque, key = 0xF81F, alpha = 255)` | Draw an image on screen at its native size: icons, crosshairs, bars. `Cutout` skips colour `key`; `Alpha` blends using `alpha`. Dimensions are the texture dimensions (powers of two) |
| `drawRect(x, y, w, h, color, alpha = 255)` | Filled rectangle: health and progress bars, frames, screen dimming (`alpha` 0..255) |
| `beginPanel(alpha = 160)`, `endPanel()` | Dark translucent panel behind everything drawn between these calls (`alpha` controls darkness) |
| `drawStats(items = Basic, x = 8, y = 8, align = Left, panel = 160)` | Built-in statistics panel (`panel = 0` means no background) |
| `setFont(&font)`, `setFont()` | Font for subsequent text calls / restore built-in font |
| `getTextWidth(text)`, `getTextHeight()` | Text dimensions in the current font for custom layout |
| `flushHud()` | Immediately render the HUD in the current band; only needed if the band is read before `endFrameBand` |

`drawStats` values are updated four times per second for readability, and the measurements themselves cost almost nothing. `drawTextf` does not format text outside the first band of a frame, so calling it from the overlay callback is inexpensive.

Combine `Stat` flags with `|`.

| Flag | Display |
| --- | --- |
| `Fps` | Frame rate |
| `Frame` | Frame time (ms) |
| `Cores` | CPU core load |
| `Heap` | Free internal RAM |
| `Block` | Largest free block |
| `Low` | Lowest free RAM since startup |
| `Psram` | PSRAM usage |
| `Tris` | Triangles on screen |

`Basic` includes `Fps | Frame | Cores | Heap | Block | Psram`. `All` displays every metric. Values turn yellow or red as performance worsens.

**Performance.** A HUD with `drawStats(All)`, several lines, and a panel takes about 1.5 ms per frame. A character costs about 3 μs, a panel about 4 cycles per pixel, and a 32×32 image 60 μs.

## Direct Rendering

The buffers and rasterizers are available for custom passes over the scene (overlays and experiments), although a regular game does not need them.

### Buffers

- `r.getFrameBuffer()` - pixels of the **current band**: RGB565, `SURFACE_WIDTH × SCREEN_BAND_HEIGHT` (the first `SCREEN_WIDTH` pixels of each row are visible), with coordinates relative to the top of the band.
- `r.getZBuffer()` - band depth. Each cell is a `uint16_t`: a larger code means a closer surface; `0` means empty. The code is nonlinear (steps are smaller far away than nearby), so compare it only with another code or use `hidden()`; distance in metres is returned by `distanceAt()`.

```cpp
uint16_t *fb = r.getFrameBuffer();
fb[10 * SURFACE_WIDTH + 10] = YELLOW.rgb565;       // pixel (10, 10) in the band

// draw the crosshair marker only when the scene does not occlude it (band is the current band index)
const Vector3 p = r.project(targetPos);
const int x = (int)p.x, row = (int)p.y - band * SCREEN_BAND_HEIGHT;   // y within the band
if (x >= 0 && x < SCREEN_WIDTH && row >= 0 && row < SCREEN_BAND_HEIGHT && !r.getZBuffer().hidden(x, row, p.z))
    fb[row * SURFACE_WIDTH + x] = WHITE.rgb565;
```

| `ZBuffer` | Description |
| --- | --- |
| `depthAt(x, y)` | Depth code for a pixel in the band; `0` means background |
| `distanceAt(x, y)` | Distance to the surface along the view direction, in world units; `0` means background |
| `hidden(x, y, z)` | `true` if something closer than the point at depth `z` (from `r.project`) is already drawn at this pixel |
| `data()` | Raw cells |
| `clear()` | Clear the buffer (the engine does this itself before each band) |

The `z` value from `r.project` increases as a point gets closer (`0` means infinitely far away). Buffer codes are nonlinear, so read them through `depthAt`, `distanceAt`, and `hidden`. A larger `near` value improves depth precision for nearby surfaces. If two close planes shimmer, increase `near`.

### Custom Triangle

A screen-space triangle with depth testing is useful for a custom ray, arrow, marker, or face that is not part of a mesh. Its vertices are `Vector3` values whose `x` and `y` are screen pixels and whose `z` is depth. Convert a world-space point with `r.project(...)`. Render it in the `overlay` callback of `drawFrame` (called for every band); the renderer supplies the band, buffers, and fog automatically.

```cpp
r.drawFrame(submit, [&](Renderer &r, int)
{
    const Vector3 a = r.project(Vector3(0, 2, 0));
    const Vector3 b = r.project(Vector3(-1, 0, 0));
    const Vector3 c = r.project(Vector3(1, 0, 0));
    r.fillTriangle(a, b, c, rgb(255, 60, 60));
});
```

If all three vertices are in front of the camera, this is sufficient. For a triangle that crosses behind the camera, use `r.drawTriangle3D`, which accepts world coordinates and clips against the near plane itself.

Texturing uses a `r.texBrush(texture)` brush, one per texture and band, which can render any number of faces.

```cpp
const TexBrush brush = r.texBrush(brickTexture);
//                          x       y       z      u     v
const TexVertex a{100.0f,  60.0f, 4000.0f, 0.0f, 0.0f};
const TexVertex b{100.0f, 200.0f, 4000.0f, 0.0f, 1.0f};
const TexVertex c{240.0f, 200.0f, 4000.0f, 1.0f, 1.0f};
brush.fill(a, b, c);                                     // as is
brush.fill(a, b, c, rgb(160, 160, 200).rgb565);   // with a lighting tint across the whole face
```

| Call | Description |
| --- | --- |
| `r.fillTriangle(a, b, c, color)` | Solid-colour triangle in the current band. `false` means degenerate |
| `r.drawTriangle3D(v0, v1, v2, color)` | Triangle in world coordinates; clips against the near plane automatically. For debugging, rays, and markers. Call from `overlay` (every band): a triangle outside the band is rejected at almost no cost |
| `r.texBrush(texture)` | Brush for the current band |
| `brush.fill(a, b, c, tint)` | Face with one lighting tint (`0xFFFF` means unchanged). Vertices are `TexVertex {x, y, z, u, v}` |
| `brush.fillSmooth(a, b, c)` | Smooth lighting across vertices. Vertices are `LitTexVertex {x, y, z, u, v, r, g, b}`, with lighting from 0 to 1 |

`u, v` are specified in texture repeats (`0..1` is one repeat; the pattern repeats beyond that). The brush corrects perspective using vertex depths. The Z-test culls faces hidden by closer geometry, scene fog is applied, and faces are rendered on both sides. For sprites, use `SpriteBrush` (`rect(...)`, `fill(a, b, c)`).

Without a `Renderer` (with your own buffer), the same calls take the buffer explicitly.

```cpp
fillTriangle(a, b, c, bandTop, color565, frame, &zbuf, cfg);
const TexBrush brush(texture, frame, &zbuf, cfg, bandTop);
```

Here, `frame` and `zbuf` are the band buffers, `cfg` is its size (`DisplayConfig(SURFACE_WIDTH, SCREEN_BAND_HEIGHT)`), and `bandTop` is the screen-space `y` of its first row (`band * SCREEN_BAND_HEIGHT`).

The brush's working memory (≈2.4 KB per core) is allocated on the first textured draw and remains unused until textures are drawn. If memory is insufficient, `fill` returns `false`.

**Performance.** A flat triangle covering 3-4 pixels takes about 2.5 μs, while one covering 20 pixels takes 4 μs, because for small shapes the main cost is preparing the triangle, not processing its pixels.

---
