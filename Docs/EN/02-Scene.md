# Scene

## Meshes and Primitives

A **mesh** is a shape made of vertices and faces, while an **instance** (`MeshInstance`, see below) is an object in the world: a reference to a mesh together with its position, rotation, and colour. Since one mesh can be displayed many times, a thousand boxes made from one `Box` are significantly cheaper than a thousand separate meshes.

### Built-in Shapes

Every primitive inherits from `Mesh`, so it can be used anywhere a mesh is expected. Dimensions are specified in metres, and the shape is centred around the origin.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

Mesh *ground = new Plane(30.0f, 30.0f);
Mesh *crate  = new Box(1.0f, 1.0f, 1.0f);
Mesh *ball   = new Sphere(0.5f, 16);

MeshInstance *floor = new MeshInstance(ground);
MeshInstance *box1  = new MeshInstance(crate);   // two boxes - one mesh
MeshInstance *box2  = new MeshInstance(crate);
box1->setPosition(-2.0f, 0.5f, 0.0f);
box2->setPosition(2.0f, 0.5f, 1.0f);
box2->setEuler(0.0f, 45.0f, 0.0f);
```

| Shape | Constructor | Notes |
| --- | --- | --- |
| `Cube` | `Cube(size = 1)` | Uses no heap memory; data is stored in flash |
| `Box` | `Box(w = 1, h = 1, d = 1)` | Flat faces |
| `Pyramid` | `Pyramid(size = 1)` | Uses no heap memory |
| `Octahedron` | `Octahedron(size = 1)` | Uses no heap memory |
| `Plane` | `Plane(w = 2, d = 2, subdiv = 1, uvScale = 1)` | `subdiv` (1..64) is the number of subdivisions: more subdivisions give more accurate lighting and water. A 16×16 grid uses about 14 KB, 32×32 uses 55 KB, and 64×64 uses 220 KB. `uvScale` is the number of times the texture repeats |
| `Circle` | `Circle(radius = 1, segments = 16)` | Two-sided disc, 3..64 segments |
| `Cylinder` | `Cylinder(r = 1, h = 2, segments = 16, uvU = 1, uvV = 1)` | Y axis, smooth sides, flat caps |
| `Cone` | `Cone(r = 1, h = 2, segments = 16, uvU = 1, uvV = 1)` | Pointing upward |
| `Capsule` | `Capsule(radius, height, segments = 12, rings = 6)` | Cylinder with hemispheres; `height` is the total height. If `height <= 2 * radius`, the result is a sphere |
| `Sphere` | `Sphere(radius, quality = 8)` | Icosphere. Detail increases in steps: `1..8` gives about 80 faces, `9..16` gives 320, and `17+` gives 1280 |
| `Torus` | `Torus(major, minor, segments = 16, tubeSegments = 8, uvU, uvV)` | Donut around the Y axis |
| `Helix` | `Helix(radius, height, turns, segments = 48, tubeSegments = 8, uvU, uvV, tubeRadius = -1)` | Spring around the Y axis; `tubeRadius = -1` means 0.3 times the coil radius |
| `TrefoilKnot` | `TrefoilKnot(scale, segments = 64, tubeSegments = 12, uvU, uvV)` | Trefoil knot. With fewer than 24 segments, the surface starts intersecting itself |

The built-in `Suzanne`, `Teapot`, and `Bunny` models are included with `#include "Geometry/Models/<Name>.hpp"` and take a single parameter - their size (`new Suzanne(1.5f)`).

Destroy a mesh with `Mesh::destroy(mesh)`, not with `delete`.

### Models from OBJ

Place your own `.obj` files together with their `.mtl` files and textures in `Tools/Source/Models/` (subdirectories are supported). During the build, `Tools/Utils/Prebuild.py` converts each model into a `main/Models/<Name>.hpp` header, so the data resides in flash and the mesh requires no heap memory.

```cpp
#include "Models/house.hpp"           // from Tools/Source/Models/house.obj

Mesh *mesh = new House(12.0f);        // 12 m across; without a parameter, use the original size
MeshInstance *house = new MeshInstance(mesh);
```

What the converter does:

- splits the mesh into compact chunks, which the renderer uses to cull invisible geometry ([What the Renderer Culls Automatically](01-Frame.md#what-the-renderer-culls-automatically));
- compresses each vertex and face to 3-6 bytes and discards redundant normals and UVs;
- chooses coordinate precision automatically and removes zero-area triangles;
- merges vertices at identical positions (exporters often duplicate them along UV and material seams);
- uses material colours (`Kd` from `.mtl`) as mesh-chunk colours, grouping faces by material within each chunk;
- turns identical repeated parts into props. In that case, the header contains the remaining mesh and a prop table, while the `<name>_tile(size)` function returns a `PlacementSet`.

```cpp
#include "Models/castle.hpp"

MeshInstance *hall = new MeshInstance(new Castle(80.0f));
static const PlacementSet columns = castle_tile(80.0f);   // same size as the mesh

// in the band loop:
r.drawPlacements(columns);
```

Fine-tuning is controlled by the file name and keys in `<name>.args`, stored next to the model:

| Name / key | What it controls |
| --- | --- |
| `<name>_notile.obj` | Do not search for repeated parts; keep the mesh whole (the class name does not include `_notile`) |
| `--chunk-size N` | Number of triangles per chunk, 1..255. Smaller values give more accurate culling but increase the work per chunk |
| `--split-textures` | Do not mix textures within one chunk; useful when a model has dozens of textures |
| `--quads` | Combine pairs of triangles into quads, which can be filled in one pass for unlit meshes (`setEmissive`) |
| `--pos-snap N` | Largest position-grid step in quantisation units, a power of two; `1` gives full 16-bit precision (the step is selected automatically by default; see above) |
| `--lod`, `--lod-budget P` | Levels of detail (see below) and the percentage of triangles they are allowed to add |

**T-junctions.** If a vertex on one surface lies in the middle of an edge on another - for example, when the floor is subdivided more finely than a wall, or a window corner meets the middle of an edge - tiny gaps may show through at that point on screen. The converter therefore splits those triangles at the vertex automatically (the shape and texture stay the same, but the triangle count increases slightly) and reports how many junctions it found. Disable this with `--keep-tjunctions`. This does not fix actual gaps in the source model or junctions between separate models.

**Multiple textures in one mesh.** If OBJ materials refer to different `map_Kd` files, the converter automatically includes their headers (`Textures/<name>.hpp`; images are stored in `Tools/Source/Textures`) and calls `setTextures`. Each material is therefore rendered with its own texture, so no manual assignment is needed. Changing textures has no cost because faces using the same texture are stored consecutively.

### Levels of Detail (LOD)

Distant geometry is simplified until its difference from the original is less than one pixel. In detailed scenes, this reduces frame time by 10-30%, while the model's flash usage grows by no more than a factor of two.

Enable it with the `--lod` option in the `<name>.args` file next to the model. No code changes are required.

```cpp
#include "Models/castle.hpp"          // castle.args next to castle.obj contains: --lod

MeshInstance *hall = new MeshInstance(new Castle(80.0f));
r.setLod(1.0f);                       // default: simplification error of no more than one pixel
```

| Call / parameter | Description |
| --- | --- |
| `r.setLod(pixels)`, `r.getLod()` | Allowed screen-space error in pixels (default `1`: not visible to the eye). `2-3` is noticeably faster, with slightly simpler distant silhouettes; `0` always uses the original |
| `--lod-budget PERCENT` | How many triangles simplified levels may add, as a percentage of the model (default 100: the model's flash usage can at most double). Over budget, the converter discards nodes that save the fewest triangles per triangle retained |
| `--lod-leaf N` | Number of triangles in the smallest group (default 256): smaller values give more accurate selection but create more nodes |

Custom, manually created levels can be placed next to the model as `<name>_lod1.obj`, `<name>_lod2.obj`, and so on (each is coarser than the previous one). The converter picks them up automatically without building separate models from them. It measures each level's deviation from the original in both directions across all vertices, so a level switch occurs where the difference is less than the pixel threshold set by `setLod`. Repeated parts in such a model are not extracted as props.

To the rest of the engine, an LOD model looks like a regular model: `numFaces()`, `forEachFace`, physics, and light baking see only the original. An object with a lightmap is always rendered at full detail. LOD conversion itself takes longer.

### Building a Mesh in Code - `MeshBuilder`

```cpp
MeshBuilder b(/*hasUV=*/false, /*hasNormals=*/true);

uint16_t a = b.vertex(-1.0f, 0.0f, -1.0f);
uint16_t c = b.vertex( 1.0f, 0.0f, -1.0f);
uint16_t d = b.vertex( 1.0f, 0.6f,  1.0f);
uint16_t e = b.vertex(-1.0f, 0.6f,  1.0f);
b.quad(a, c, d, e);                 // sloped plane

Mesh *ramp = b.finish();            // normals are calculated automatically
MeshInstance *inst = new MeshInstance(ramp);
```

| Call | Description |
| --- | --- |
| `MeshBuilder(hasUV = false, hasNormals = true)` | Whether UVs and normals are needed |
| `reserve(vertices, faces)` | Preallocate space for the specified number of vertices and faces: this reduces heap fragmentation and avoids a temporary second memory block when arrays grow. Returns `false` if there is not enough memory |
| `vertex(x, y, z, u = 0, v = 0)` | Add a vertex and return its index (`0xFFFF` means out of memory) |
| `normal(x, y, z)` | Set the normal for the next vertex, for hard edges. Other normals are smoothed automatically |
| `triangle(a, b, c)`, `quad(a, b, c, d)` | Add a face by vertex indices (a quad consists of two triangles) |
| `vertexCount()`, `faceCount()` | Number of elements added |
| `finish(worldSize = 0)` | Build the mesh. `worldSize > 0` scales it to that size. After the call, the builder is empty and ready to build another mesh |

The builder stores 16 bytes per vertex (8 more when UVs are used) and 6 bytes per face. During construction, vertices are packed in place, so peak memory usage is noticeably lower than the sum of the "before" and "after" allocations. After `finish`, the builder releases all its memory. Without `reserve`, arrays double in size and both the old and new blocks are needed during growth.

If there is not enough memory to build a mesh, the result is an empty mesh (`numFaces() == 0`), an error is written to the log, and nothing is rendered. For large meshes built in code, check `numFaces()` and inspect `memLargestInternal()`, because construction needs one free block large enough for the entire mesh.

### Mesh Information and Settings

| Call | Description |
| --- | --- |
| `numFaces()`, `numVertices()` | Mesh size |
| `hasUV()`, `hasNormals()` | Whether the mesh stores UVs and vertex normals |
| `autoScale(size)` | Scale the mesh to `size` across (once, after creation) |
| `center()`, `radius()` | Bounding sphere in mesh coordinates |
| `box()` | Bounding box (`AABB`: `min`, `max`) in mesh coordinates |
| `setTexture(tex)`, `getTexture()` | Mesh texture (see [Textures](#textures)) |
| `setTextures(list, n)` | Mesh texture table for multiple materials: a material with texture number `k` is rendered using `list[k - 1]`. Usually set by the converter; call it yourself to replace the set (for example, with night textures) |
| `setCastShadows(bool)`, `getCastShadows()` | Whether the mesh casts shadows (yes by default) |
| `setSingleColorLighting(true)` | Light the entire mesh with one colour: inexpensive and suitable for simple objects |
| `setQuads(true)` | Render pairs of triangles combined by the converter with `--quads` as quads. For unlit meshes, this takes one pass instead of two. The generated header sets this flag automatically |
| `forEachPosition(fn)` | Call `fn(const Vector3 &p)` for every vertex, in mesh units |
| `forEachFace(fn)` | Call `fn(face, p0, p1, p2, a0, a1, a2)` for each face: vertex indices in `forEachPosition` order and attribute indices (UV, normal). Useful for physics, baking, and custom generators |
| `Mesh::destroy(mesh)` | Free a mesh of any type; `delete` is not suitable |

Bounds are calculated on first access (converter-generated models already have their sphere), and subsequent reads are free.

**Performance.** A built-in shape takes a few milliseconds to create once (about 7 μs per triangle). An OBJ converted into a header is not built at runtime at all; it is read directly from flash.

## Textures

A texture is a small `Texture` structure describing an image, while the pixel data itself can live anywhere (in flash, RAM, or PSRAM). The engine does not copy it. Apply a texture with `mesh->setTexture(&tex)`, then render as usual with `r.draw(inst)`.

| `Texture` field | Description |
| --- | --- |
| `data` | RGB565 pixels stored row by row |
| `shiftU`, `shiftV` | Dimensions expressed as powers of two |
| `mipData`, `mipCount` | Reduced copies (each half the previous size). Without them, distant textures shimmer |
| `cutout` | `true` makes texels with the `kHole` colour (`0xF81F`, pink) transparent |
| `width()`, `height()` | Dimensions in pixels |

**Cutout textures on meshes.** With `cutout = true`, the scene behind pink texels remains visible because those texels write neither colour nor depth. This is not translucency: a texel is either present or absent. The converter creates this kind of texture automatically from an image with transparency, so no code configuration is needed.

```cpp
#include "Textures/fence.hpp"          // generated from fence.png with a transparent background
mesh->setTexture(&g_fenceTexture);
```

For images generated in code, the fifth `BakedTexture` parameter enables cutout (for example, `BakedTexture<pickets, 6, 6, 5, true>`), where the `pickets` function returns `kHole` for empty areas.

For separate images in the world (tree canopies, signs, smoke), [sprites](04-World.md#billboards-and-sprites) are still more convenient.

If a mesh expects a texture but none is available (`setTexture` was not called, an entry in the `setTextures` list is empty, or `data == nullptr`), the engine renders the `g_missingTexture` placeholder (`Resources/Missing.hpp`). A material without a texture is simply rendered in its own colour.

The converter creates a texture file from an image as follows:

```bash
python Tools/Utils/Textures/Convert.py Brick_128.png          # creates a ready-to-use header
python Tools/Utils/Textures/Convert.py in.png out.hpp --nomip # without reduced copies
```

Options can be specified as a filename suffix or as flags. `_64` and `_512x128` set the target dimensions (powers of two), `_nomip` disables the mip chain, `_soft` reduces sharpness when downscaling significantly, `_opaque` tells the converter to ignore transparency, and `_tiled` arranges texels in 8×4 tiles.

A texture that requires more than 512 KB of flash stores its texels alongside the header in `<Name>.bin` and includes them with `#embed`, so the compiler does not have to parse megabytes of text. Its `g_<name>Texture` is declared `const`, not `constexpr`.

Tiling (`Texture::tiled`) speeds up sampling of large unlit textures by keeping neighbouring texels close together in memory. For lit meshes, tiled textures are 2-4 times slower than regular textures. Sprites, decals and the interface do not support them. Use `tiledTexel(u, v, shiftU)` to find a texel in tiled storage.

An image with transparent pixels (alpha below 50%) becomes `cutout`. Transparency is taken from the image's own alpha channel. A separate mask (`map_d` in `.mtl`) must first be combined with the image in an editor.

| `Renderer` call | Description |
| --- | --- |
| `setMipmaps(bool)` | Use reduced copies (enabled by default); distant images look more stable |
| `setMipmapBias(-2..4)` | Level bias: higher is softer and faster; lower is sharper |
| `setTextureFlatSize(px)` | Faces smaller than `px` pixels are rendered in one colour. This is inexpensive, and the pattern would not be visible anyway (0 disables it; maximum 32) |

The engine chooses how to texture each triangle automatically. Distant triangles and those facing the camera directly are rendered quickly without perspective distortion, while nearby triangles at sharp angles use accurate perspective correction.

**Performance.** Textures up to 128×128 render at roughly the same speed (~270,000 triangles per second), while 256×256 textures are more than twice as slow because they do not fit in the flash cache.

| Full screen, ESP32-S3, unlit | Regular | Tiled |
| --- | --- | --- |
| Floor, screen rows aligned with texture rows | 9.0 ms | 9.4 ms |
| Wall at close range, texture viewed sideways | 162 ms | 11.6 ms |
| Wall at close range, texture viewed straight on | 7.6 ms | 11.7 ms |
| Small faces | 4.8 ms | 5.5 ms |

## Objects in the Scene

A `MeshInstance` is one visible object: a mesh with a position, rotation, scale, and colour. It is created with `new` and remains alive for as long as you need it. While it is not moving, the engine does not recalculate anything for it. Calling any setter again with the same value (`setPosition`, `setRotation`, `setEuler`, `setScale`, `setColor`, `setReflect`) costs nothing and does not invalidate caches.

```cpp
MeshInstance *crate = new MeshInstance(new Box(1.0f, 1.0f, 1.0f));
crate->setPosition(2.0f, 0.5f, -1.0f);
crate->setEuler(0.0f, 30.0f, 0.0f);       // rotation in degrees: X, Y, Z
crate->setScale(0.8f);
crate->setColor(rgb(180, 120, 60));
crate->setBlobShadow(true);               // inexpensive round shadow beneath the crate

r.draw(crate);                            // add to the frame queue
```

### Position

| Call | Description |
| --- | --- |
| `setPosition(Vector3)`, `setPosition(x, y, z)` | Set the position |
| `setRotation(Quaternion)`, `setEuler(pitch, yaw, roll)` | Rotate with a quaternion or angles in degrees (pitch around X, yaw around Y, roll around Z) |
| `setScale(x, y, z)`, `setScale(Vector3)`, `setScale(uniform)` | Set the scale |
| `setTransform(pos, rot, scale)` | Set everything at once |
| `setWorldMatrix(AffineMatrix)` | Set a ready-made matrix |
| `position()`, `rotation()`, `scale()`, `transform()` | Read the values |
| `markDeformed()` | Mesh vertices have been modified in place (skinning): invalidate caches |
| `center()`, `radius()` | Bounding sphere in world space; updated automatically |

### Appearance

| Call | Description |
| --- | --- |
| `setMesh(Mesh *)`, `mesh()` | Replace the object's mesh (setting the same mesh is free) |
| `setColor(Color)`, `color()` | Object colour (multiplied by the texture). Setting the same colour again is free |
| `setVisible(bool)`, `isVisible()` | Hide the object without deleting it |
| `setShadingOverride(mode)`, `clearShadingOverride()` | Use a custom shading mode instead of the global one (see [Shading and Material](03-Lighting-and-Shadows.md#shading-and-material)); the second call restores the global mode |
| `setEmissive(enabled, glowColor = WHITE, intensity = 1, lights = true)` | Emissive object: rendered without shading, with a halo around it (see [Glow](05-Post-processing.md#glow)). `intensity` is the strength, like an HDR colour (use `2..4` for thin details); `lights` controls whether it illuminates neighbours with a lamp |
| `isEmissive()`, `emissiveColor()`, `emissiveIntensity()` | Read emissive settings |
| `setReflect(amount, map = nullptr)`, `reflect()`, `reflectMap()` | Reflectivity from 0 to 1 and, optionally, a custom environment map - six cube faces reflected by the object (see [Environment Reflections](04-World.md#environment-reflections)); `reflectMap()` returns the map assigned to the object |
| `setBlobShadow(enabled, radius = 0)` | Use a round blob shadow instead of a silhouette shadow; `radius = 0` uses the object's size |
| `setProbes(bool)` | `false` prevents this object from receiving lighting from baked probes |

Lightmaps are assigned to objects by the baker (`setLightmap`, `hasLightmap`); you usually do not need to assign them manually.

### Rooms and Portals

A building made of rooms does not need to be rendered all at once: a neighbouring room is visible only through a doorway. A portal tells the engine about this. The room beyond the door receives a screen-space rectangle for the opening, and anything outside it is culled in whole chunks before it is read from flash.

```cpp
const Vector3 door[4] = {{-7, 0, 0.4f}, {-7, 0, 1.6f}, {-7, 2.4f, 1.6f}, {-7, 2.4f, 0.4f}};

r.drawFrame([&](Renderer &r)
{
    r.draw(hall);
    const ScreenRect view = r.portal(door, 4);   // doorway on screen
    if (doorOpen && !view.empty())
    {
        library->setPortal(view);
        r.draw(library);
    }
});
```

| Call | Description |
| --- | --- |
| `r.portal(corners, count)` | Screen rectangle around a convex opening; `empty()` if the opening is not visible. Call it inside the function that calls `r.draw` |
| `inst->setPortal(rect)`, `clearPortal()`, `portal()` | Render only what falls inside the rectangle (to chunk-level precision) |
| `a & b` | Intersection of rectangles: a room visible through two consecutive doors |

There is no need to load the neighbouring room in advance because meshes and textures are read directly from flash. Everything is already available in the first frame in which the door opens.

### Many Identical Props - `PlacementSet`

When a scene contains hundreds of small objects (trees, rocks, furniture), keeping a separate `MeshInstance` for each is expensive: each takes more than 300 bytes. A `PlacementSet` is a compact table using 12 bytes per object and is rendered with one call.

```cpp
static Mesh *props[] = {tree, rock};                 // mesh "dictionary"

static const Placement table[] = {
    // mesh index, x, y, z (in hundredths of a metre), rotation 0..255 = 0..360°, flags, colour
    {0,  500, 0,  300, 0,   kPlacementVisible, rgb(60, 140, 60)},
    {1, -200, 0,  800, 64,  kPlacementVisible, GRAY},
};

PlacementSet set;
set.placements = table;
set.placementCount = 2;
set.props = props;
set.propCount = 2;
set.unitScale = 0.01f;            // 1 table unit = 1 cm

r.drawFrame([&](Renderer &r) { r.drawPlacements(set); });   // in submit, alongside r.draw(...)
// in a manual band loop, call r.drawPlacements(set) in every band; see "Manual Band Loop"
```

`scaleProps = true` is required for meshes stored in the same units as the table (the model converter creates them this way); their scale is then selected automatically.

When called from `drawFrame`'s `submit`, the table is rendered in every band automatically (up to 4 tables per frame; each table must remain alive until the frame is complete). In a manual band loop and in `overlay`, call `drawPlacements(set)` in every band.

**Performance.** A static object with a static camera requires almost no computation because visible chunks and lighting come from caches. A table of 1,000 props (`drawPlacements`) takes about 29 ms per frame including rendering; copies of one mesh (`CopySource`) take about 17 ms for 400 objects. For large numbers of small details, this is much cheaper than separate `MeshInstance` objects in both RAM and processing time.

## Object Hierarchy

This is a tree of nodes, each with a position, rotation, and scale relative to its parent. A lamp attached to a crate therefore moves with it, and an arm moves with the body. World matrices are calculated lazily, only when the node itself or one of its ancestors has moved.

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

SceneGraph scene(&r);

LightNode *sun = scene.addLight(LIGHT_DIRECTIONAL, "Sun");
sun->setEuler(-38, 35, 0);                           // the sun shines along the local -Y axis

MeshNode *crate = scene.addMesh(&boxMesh, "Crate");
crate->setPosition(2, 0.5f, 0);
crate->instance()->setColor(rgb(200, 120, 80));

LampNode *lamp = new LampNode(rgb(255, 170, 80), 5.0f);
lamp->setPosition(0, 1.2f, 0);
crate->add(lamp);                                    // the lamp follows the crate

// every frame
crate->setEuler(0, angle, 0);
scene.update(dt);
scene.render([&](Renderer &r, int band) { r.applyPost(); });   // overlay is optional
```

### Node - `Node`

| Call | Description |
| --- | --- |
| `add(child)`, `remove(child)` | Attach a child (ownership transfers to the parent) and detach it without deleting it |
| `find(name)`, `child(i)`, `count()`, `parent()`, `name()` | Search and traverse the tree. The name is not copied: the string must remain alive while the node exists |
| `setPosition(Vector3)`, `setPosition(x, y, z)` | Position relative to the parent |
| `setRotation(Quaternion)`, `setEuler(pitch, yaw, roll)` | Rotation; angles are in degrees: pitch around X, yaw around Y, roll around Z |
| `setScale(Vector3)`, `setScale(float)` | Scale |
| `move(Vector3)` | Move by a vector |
| `lookAt(target)` | Point the +Z axis towards a target (in parent space), without roll |
| `position()`, `rotation()`, `scale()` | Read the values |
| `world()`, `worldPos()` | World matrix and position |
| `setVisible(bool)`, `setEnabled(bool)`, `isVisible()`, `isEnabled()` | Hide (the node still updates but is not rendered) or disable completely; query the current state |
| `update(dt)`, `render(Renderer *)` | Override these in your own node; by default, they traverse the children |

A custom node derives from `Node`. It can use `updateChildren(dt)` and `renderChildren(r)` to traverse its children, as well as the `visible_` and `enabled_` fields.

```cpp
class Spinner : public Node
{
public:
    Spinner() : Node("Spinner") {}
    void update(float dt) override
    {
        angle_ += 90.0f * dt;
        setEuler(0, angle_, 0);
        Node::update(dt);                   // children are updated too
    }

private:
    float angle_ = 0.0f;
};
```

The world matrix is calculated only when requested and after the node (or an ancestor) has moved, so static branches of the tree cost nothing.

### Built-in Nodes

| Node | What it does |
| --- | --- |
| `MeshNode(Mesh *, name)` | Renders a mesh. `instance()` returns its `MeshInstance` for colour, shading, and reflections; `mesh()` and `setMesh(mesh)` access the shape itself. The node alone controls position: its matrix is passed to the object when the node moves |
| `CameraNode(name)` | Camera looking along the node's +Z axis; fields `fovY`, `zNear`, `zFar` |
| `LightNode(LightType, name)` | Light source; fields `type`, `color`, `intensity`, `range` |
| `LampNode(color, range, intensity = 1, coneDeg = 0, name)` | Lamp (see [Lamps](03-Lighting-and-Shadows.md#lamps)); `coneDeg > 0` creates a spotlight; fields `color`, `range`, `intensity`, `cone`, `flicker` |
| `EmitterNode(Particles &, config, name)` | Particle source that follows the node and emits along +Y; `emitter()` returns the `Emitter` itself |
| `GlowNode(color, radius, intensity = 1, name)` | Emissive point |
| `ShaftNode(color, range, angleDeg, intensity = 1, name)` | Light shaft along the node's -Y axis |
| `SpriteNode(name)` | Sprite at the node's position; the `sprite` field (see [Billboards and Sprites](04-World.md#billboards-and-sprites)) gets its position from the node |
| `WaterNode(Mesh *, name)` | Water surface; the `detail` field (0..2, default 2) controls detail |
| `SoundNode(SpatialAudio &, name)` | Positional sound (see [Sound](08-Sound.md#sound)) that follows the node: `play(sound)`, `stop(fade = 0)`, `playing()`, and the `opts` field |
| `TriggerNode(name)` | Region that detects entry and exit (see [Triggers - `TriggerNode`](#triggers---triggernode)) |
| `BodyNode(PhysicsWorld &, Body *, name)` | Connects a physics body and a node, and adds the body to the world. A dynamic body moves the node; a kinematic body follows the node (`moveTo`). `body()` returns the body itself |

### Triggers - `TriggerNode`

This is an invisible region (sphere or box) that tracks a point and calls your functions when the point enters, leaves, or stays inside. For example, it can turn on a light and change music when the player enters a hall, or play a sound when the player picks up a coin. The region itself moves, rotates, and scales with its parent, so a trigger can be attached to a moving node.

```cpp
static void inHall(TriggerNode &, void *user)
{
    spatialAudio.music(theme);                  // switch music smoothly
    spatialAudio.room(Hall);
}

TriggerNode *hall = scene->add(new TriggerNode("Hall"));
hall->setPosition(24, 1.5f, 0);
hall->box(16, 4, 16);                                  // or sphere(radius)
hall->watch(&r.getCamera().eye);                       // point to track
hall->onEnter(inHall);
hall->onExit(outHall, &state);                         // the second argument is passed to the function as user
```

| Call | Description |
| --- | --- |
| `sphere(radius)`, `box(w, h, d)` | Region shape (sphere with radius 1 by default) |
| `watch(const Vector3 *)` | Point to track (camera, character, or any `Vector3`); the pointer must remain valid |
| `onEnter(fn, user = nullptr)`, `onExit(fn, user)`, `onStay(fn, user)` | Functions of type `void fn(TriggerNode &, void *user)`: enter, exit, and every frame while inside |
| `inside()` | Whether the point is currently inside |
| `contains(point)` | Whether an arbitrary point is inside (for custom checks, without invoking callbacks) |
| `once` field | `true` triggers only on the first entry, then stays silent; `reset()` arms it again |

The test runs in the node's `update(dt)`, so you do not need to call it manually. `setEnabled(false)` disables the trigger.

### Root - `SceneGraph`

| Call | Description |
| --- | --- |
| `SceneGraph(Renderer *)` | Create a graph for a renderer |
| `add(node)`, `addMesh(mesh, name)`, `addCamera(name)`, `addLight(type, name)` | Add a node to the root. The first camera becomes active |
| `setCamera(CameraNode *)`, `getCamera()` | Active camera (without one, you control the camera yourself) |
| `root()`, `find(name)` | Root node and name lookup |
| `update(dt)` | Update all nodes |
| `render(overlay)`, `render()` | Render a frame: traverse nodes, queue meshes, and start `drawFrame`; `overlay(r, band)` is your HUD callback for every band |

While the graph contains `LightNode` objects, their lights (up to 16) replace the renderer's light sources. When the last such node is removed, the slots are cleared once, after which the graph leaves them alone. The graph registers node lamps, glow, and shafts with the renderer itself and removes them when their nodes are deleted. Deleting the graph deletes all its nodes.

**Performance.** With 200 nodes, moving all nodes and recalculating matrices takes 0.1 ms, an unchanged `update` traversal takes 20 μs, a name lookup takes 30 μs, and a trigger test takes 1.4 μs.

## Skeleton and Animation

Bones control parts of the model. A skeleton is a table of `Bone` entries, each with a name, parent, and rest-pose position and rotation. A parent always appears in the table before its children.

```cpp
static const Bone bones[] = {
    {"root",  -1, 0.0f, 0.0f, 0.0f},
    {"upper",  0, 0.0f, 0.5f, 0.0f},
};
Skeleton skel(bones, 2);          // the table must remain alive
skel.setEuler(1, 20, 0, 0);       // tilt the second bone by 20°
Vector3 tip = skel.bonePos(1);    // current position of the second bone (model space)
```

| `Skeleton` call | Description |
| --- | --- |
| `Skeleton(bones, count)` | Create a skeleton from a bone table |
| `count()`, `find(name)`, `bone(i)` | Bone information (`find` returns -1 if the bone does not exist) |
| `setRotation(i, q)`, `setEuler(i, pitch, yaw, roll)`, `setPosition(i, p)` | Rotate or move a bone relative to its parent |
| `rotation(i)`, `position(i)`, `pose()` | Read values; `pose()` returns the entire pose at once (written by `Animator`) |
| `turn(bone, delta)` | Apply an additional rotation in model space (body lean, head look) |
| `reset()` | Restore the rest pose |
| `bindRotation(i)`, `bindPosition(i)` | Rest-pose bone rotation and position in model space |
| `subtree(bone)` | Mask for a bone and all descendants (for an animation layer) |
| `bonePos(i)`, `boneRot(i)`, `world(i)` | Bone in model space: position, rotation, and matrix |

The skeleton updates itself: after a pose change, bones are recalculated on first access. The maximum number of bones is set by `PIP3D_MAX_BONES` (24 by default, no more than 32).

### Clips and Player

A clip (`Clip`) is a recorded animation containing bone-rotation frames, optionally with positions and events (steps, shots). Clips are extracted from `.glb` files by `Tools/Utils/Characters/Convert.py` and played by the `Animator` in a `RigNode` model.

```cpp
RigNode *npc = scene.add(asset.make());                     // model with a skeleton and an idle clip
npc->animator().play(asset.walk, 0.2f);                     // transition to walking over 0.2 s
npc->animator().blend(asset.run, 0.5f);                     // halfway between walking and running
npc->animator().setSpeed(speed / asset.walk->groundSpeed);  // prevent foot sliding
npc->animator().onEvent([](int id, void *) { if (id == StepL) playStep(); }, nullptr);
npc->bind(&torch, HandR, Vector3(0, -0.1f, 0.05f));         // torch in the right hand

// firing while running: the upper body plays its own clip over the legs
npc->overlay().play(&aimClip, 0.1f);                        // custom aiming clip
npc->setOverlay(npc->skeleton().subtree(Spine1), 1.0f);
```

| `Animator` call | Description |
| --- | --- |
| `play(clip, fade = 0.15, keepPhase = false)` | Start a clip with a smooth transition; `keepPhase` starts it at the same step phase as the previous clip |
| `blend(otherClip, weight)` | Blend in a second clip: 0 means only the first, 1 means only the second |
| `setSpeed(k)`, `speed()` | Playback speed (1 is the recorded speed) |
| `onEvent(fn, user)` | Call `fn` for clip events (steps, shots) |
| `phase()`, `clip()`, `done()` | Cycle phase 0..1, current clip, and whether a non-looping clip has finished |

A custom layer without `Animator` uses `clip->sample(t, pose, weight, mask)`. It applies the clip at time `t` to the pose with the given `weight` (1 replaces it), and only affects bones in the mask. The `Pose` stores each bone's rotation in `q[]` and position in `pos[]` (the bone count cannot exceed `PIP3D_MAX_BONES`). Clip events are stored as a `ClipEvent` list (frame and ID), and the ID is passed to `onEvent`.

| `RigNode` call | Description |
| --- | --- |
| `RigNode(bones, count, name)` | Create an empty model |
| `setSkin(SkinMesh *)`, `skin()` | Smooth skin (from `SkinBuilder` or glTF import); the model owns it and deletes it with itself |
| `attach(bone, mesh, tint = WHITE, offset)` | Rigid part attached to a bone. It is rendered as a lightweight copy (without a separate `MeshInstance` for the part); `tint` is multiplied by the mesh colours. The mesh is not copied and must remain alive as long as the model; one mesh can be attached to any number of models |
| `showBone(bone, on)` | Show or hide a bone (for example, hide the head in first-person view) |
| `skeleton()`, `animator()` | Skeleton and animation player |
| `overlay()`, `setOverlay(mask, weight = 1)` | Second player layered over the first for bones in the mask (upper body, arms) |
| `setPoseHook(fn, user)` | Adjust the pose after clips: head look, aiming |
| `bonePos(bone)` | World-space bone position (for a weapon or effect) |
| `bind(node, bone, offset, turn)` | Attach a node to a bone; it becomes a child of the model |

### Building a Skin in Code - `SkinBuilder`

| Call | Description |
| --- | --- |
| `group(color)` | The following triangles use this colour |
| `vertex(x, y, z, bone)` | Rest-pose vertex attached to a bone (weights are found automatically) |
| `vertexW(x, y, z, bone0, bone1, weight1)` | Vertex with explicit weights |
| `triangle(a, b, c)` | Triangle (counter-clockwise when viewed from outside) |
| `finish(bones, count)` | Build a `SkinMesh` (`nullptr` if memory is insufficient); the builder is emptied and releases its memory afterwards |

| `SkinMesh` call | Description |
| --- | --- |
| `clone()` | A second skin using the same tables; only its vertex positions are unique (8 bytes per vertex) |
| `deform(skeleton, normals = true, hide = 0)` | Position vertices according to the skeleton; `hide` is a mask of bones whose vertices are collapsed to one point. `RigNode` calls this automatically |

**Performance.** The player for 22 bones takes 12 μs; blending two clips or transitioning takes 30 μs; recalculating the skeleton after a change takes 8 μs. A soft skin with 800 vertices costs 0.45 ms (positions only: 0.22 ms), is split across both cores, and is calculated only while the model is visible and its pose has changed.

## Character

A controllable character can walk, run, sprint, crouch, jump, turn its body, play animations, switch between first- and third-person views, and collide with walls with a single line of code. All characters use the same 22-bone skeleton, so every movement works with every model. Footstep events are named `StepL` and `StepR`.

The built-in human is the "Low-poly test dummy" model (HipDaMaster, CC BY 4.0; credit the author wherever it is shown). The animations come from the Universal Animation Library.

```cpp
#include <Pip3D.hpp>
#include "Scene/Character/Human.hpp"                     // built-in human
using namespace pip3D;

Character *hero = scene.add(new Character(human));
hero->setWorld(&boxes);                                  // PhysicsWorld or StaticBoxes
hero->teleport(Vector3(0, 0, -4));

// every frame
hero->input.moveX = stick.x;     hero->input.moveY = stick.y;
hero->input.jump  = buttonA;     hero->input.sprint = buttonB;     hero->input.crouch = buttonC;
hero->look(mouse.dx * 0.15f, -mouse.dy * 0.15f);         // degrees: right and up are positive
if (buttonV) hero->toggleView();                         // first person ↔ third person
scene.update(dt);
hero->applyCamera(r.getCamera());
scene.render();
```

| Call | Description |
| --- | --- |
| `Character(asset, name)`, `Character(asset, bodyColor, name)` | Create from a `CharacterAsset` (provided by the converter; the built-in asset is `human`); the second form also colours the "body" |
| `asset` | Animation clips: `idle`, `walk`, `run`, `sprint`, `jumpStart`, `air`, `land`, `crouchIdle`, `crouchWalk` (use `animator()` for custom transitions) |
| `input` | Controls (`CharacterInput`): `moveX` (right), `moveY` (forward), `jump`, `sprint`, `walk`, `crouch` |
| `look(dyaw, dpitch)`, `setLook(yaw, pitch)` | Turn the view (pitch is limited to ±80°) |
| `yaw()`, `pitch()`, `lookDir()` | Player's look direction (for aiming and rays) |
| `setView(First / Third)`, `toggleView()`, `view()` | View mode |
| `setWorld(world)` | Collision world. With `PhysicsWorld`, the connection is bidirectional: the player is an invisible capsule on `kCharacterLayer`, bodies collide with it, it rides moving platforms and lifts, and it pushes dynamic bodies. |
| `setGround(y)`, `teleport(feet)` | Ground plane (without it, the floor is only the geometry in the world; without a world, `y = 0`); place the character and reset velocity |
| `ragdoll(push, at)`, `revive()`, `ragdolled()` | Collapse and fall: 11 jointed bodies drive the skeleton; `push` is an impulse in N·s applied at `at` (shot, impact). `revive()` gets the character back up where the body lies. Requires `setWorld(PhysicsWorld *)`; |
| `update(dt)`, `applyCamera(cam)` | Update the character; apply its view to the camera |
| `grounded()`, `speed()`, `velocity()`, `position()` | Character state |
| `floorY()` | Ground height beneath the character: the `setGround` plane or the highest surface in the world below its feet. Without a world, this is `0`; over a drop, it is a very large negative number |
| `body()` | The internal `RigNode` model |
| Fields `walk`, `run`, `sprint`, `crouchSpeed`, `jump`, `gravity`, `radius`, `stepHeight`, `eye`, `distance`, and others | Speeds (m/s), jump height, dimensions, and third-person camera distance |

**Performance.** `update` with `StaticBoxes` takes 0.13 ms (including movement, collisions, animation, and camera); with `PhysicsWorld`, it takes 0.45 ms. Ragdoll costs the same. The built-in human uses about 2.3 KB of internal RAM per copy because body parts are shared.

## Collisions with the Static World

For levels where the player walks among static walls and floors, a full physics world is unnecessary. A set of boxes is enough. `StaticBoxes` organises them into a grid and handles ray queries, which is sufficient for a `Character` to walk around the level.

```cpp
StaticBoxes boxes;
boxes.reserve(500);
boxes.add(wallBoxes, wallCount, Vector3(10, 0, 4), /*turns=*/1);   // level part rotated by 90°
boxes.build();                                                      // organise into a grid

RaycastHit hit;
if (boxes.raycast(Ray(eye, dir), hit, 30.0f))
    printf("wall at %.1f m\n", hit.distance);
```

| Call | Description |
| --- | --- |
| `reserve(n)` | Preallocate space |
| `add(boxes, count, origin, turns = 0)` | Add a level part (an array of `StaticBox`, generated by `Collide.py`): its boxes are moved to `origin` and rotated by `turns` × 90° |
| `build()` | Organise the boxes into a grid (otherwise the first ray does it) |
| `world.add(&boxes)` | Make the boxes solid for physics bodies too: crates and ropes rest on them, and `world.raycast` detects them |
| `raycast(ray, hit, maxDist = 200)` | Find the nearest box along a ray |
| `query(box, fn)` | Call `fn(i)` for every box intersecting `AABB box`; `box(i)` returns its bounds |
| `size()`, `bytes()` | Number of boxes and the amount of RAM they use |

Ready-made boxes for modular levels are generated by `python Tools/Utils/Models/Collide.py`, which "voxelises" each part into a set of boxes.

**Performance.** A ray query takes about 3 μs because the grid avoids iterating over every box; in `PhysicsWorld`, it takes about 6 μs.

---
