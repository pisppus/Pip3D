# Physics

Pip3D physics handles falling, collisions, friction, bouncing, joints, and ropes. A body is a shape (box, sphere, capsule, cylinder, or convex hull) with a mass. A mesh on screen can be attached to a body with one line of code and will then move smoothly on its own, even when FPS does not match the physics rate, because simulation uses a fixed time step (60 times per second, 4 substeps) and is independent of FPS.

On the ESP32-S3, physics steps are calculated on the second core while the first core renders the frame. `world.update(dt)` only starts the calculation and returns immediately. There is no need for manual synchronisation: any access to a body or world (`position()`, `applyImpulse()`, `add()`, and so on) waits for the step to finish automatically. Raycasts do not wait; they see the latest completed step and can therefore be called even from the renderer. The calculation itself runs in the `Pip3DPhys` task on core 0.

## World and Bodies

```cpp
#include <Pip3D.hpp>
using namespace pip3D;

PhysicsWorld world;

Body floor(Static, Vector3(0, -0.5f, 0));   // floor: static 40×1×40 box, top at height 0
floor.setBox(40, 1, 40);
world.add(&floor);

Body crate(Dynamic, Vector3(0, 5, 0));       // 1×1×1 crate, 2 kg
crate.setBox(1, 1, 1);
crate.setMass(2);
crate.bind(new MeshInstance(new Box(1, 1, 1)));        // mesh follows the body automatically
world.add(&crate);

// every frame
world.update(dt);
```

You create bodies, joints, and ropes; the world does not own them. A deleted body (`delete`) removes itself from the world. There is no body-count limit because memory is allocated as objects are added.

### PhysicsWorld

| Call | Description |
| --- | --- |
| `add(body)`, `remove(body)` | Add a body to the world or remove it. Joints (`Joint *`) and ropes (`Rope *`) are added in the same way |
| `add(&boxes)` | Make a `StaticBoxes` set part of the solid level: bodies and ropes rest on it, and raycasts detect it |
| `update(dt)` | Advance the world by the frame time. Bound meshes are placed, and events are delivered |
| `setGravity(g)`, `gravity()` | Gravity; `(0, -9.81, 0)` by default |
| `setRate(hz, substeps = 4)` | Step frequency (60 by default) and substeps: higher values improve chains and stacks but cost more |
| `render(r)` | Add body visuals (`Body::bind(mesh, ...)`) and rope links to the frame as one copy source |
| `raycast(ray, hit, maxDistance = 100, mask)` | Nearest body along a ray: `hit.point`, `hit.normal`, `hit.distance`, `hit.body` (`nullptr` if the ray hits `StaticBoxes`) |
| `overlap(center, radius, out, max, mask)` | Bodies touched by a sphere; returns their count |
| `pushOut(center, radius, mask)` | How far to move a sphere so it no longer intersects bodies (for characters and cameras) |
| `pushOut(bottom, radius, height, mask)` | Same for a vertical capsule extending upward from `bottom` by `height` (this keeps the entire `Character` outside walls) |
| `onHit(fn)` | Collision between two bodies: `fn(const Hit &)` receives the bodies, point, normal, and impact speed. Useful for impact sounds |
| `onTrigger(fn)` | Entering and leaving a trigger zone: `fn(trigger, other, enter)` |
| `bodyCount()`, `body(i)`, `stats()` | World bodies and statistics (`PhysicsStats`): step time `stepUs` (including `collideUs` for collisions and `solveUs` for the solver with ropes), steps per frame `steps`, pairs `pairs`, contact points `contacts`, and awake bodies `awake` |
| `draw()` | Draw shapes, contacts, joints, and ropes as debug primitives |

`PhysicsWorld` inherits from `RayCaster` (`Math/Shapes.hpp`). The renderer (`setPhysicsWorld`), particles (`particles.update(dt, &world)`), and `spatialAudio.bindPhysics` accept any `const RayCaster *`, so they do not need the physics engine itself. A custom ray source (for example, a height map) can be implemented by deriving from it and providing one `raycast` method.

## Shapes and Bodies

`Body(BodyType, position)` creates one of three body types: `Static` (floors and walls; does not move), `Kinematic` (moved by your code, such as lifts, platforms, and motorised doors; pushes other bodies but is not pushed), or `Dynamic` (an ordinary physical body). By default, it creates a dynamic 1×1×1 box with a mass of 1 kg.

| Shape | Description |
| --- | --- |
| `setBox(x, y, z)` | Box with the specified dimensions |
| `setSphere(r)` | Sphere |
| `setCapsule(r, height)` | Capsule along the Y axis; `height` is the total height (as for the `Capsule` mesh) |
| `setCylinder(r, height)` | Cylinder along Y (as for the `Cylinder` mesh) |
| `setHull(&hull)` | A convex hull |

Build a hull for `setHull` in one of three ways.

- `Hull hull(points, count)` builds it from points.
- `Hull hull(mesh, scale)` builds it from mesh vertices, simplifying to at most 32.
- `cylinderHull(r, height, sides = 16)` returns a shared cylinder hull.

Several bodies can share one hull. Use `valid()`, `vertexCount()`, `vertex(i)` and `volume()` to inspect it. The solver computes the centre of mass and inertia from the shape. The body rotates around its centre of mass, and `position()` still returns the shape’s origin.

| Call | Description |
| --- | --- |
| `setPosition(p)`, `position()`, `setRotation(q)`, `setEuler(pitch, yaw, roll)`, `rotation()` | Position and rotation (teleport) |
| `moveTo(p)`, `moveTo(p, q)` | For `Kinematic`: move here by the next step, pushing everything in the way. Call every frame to drive lifts and moving platforms. It does not wait for the physics step on core 0; the target is applied during the next `world.update()` |
| `setVelocity(v)`, `velocity()`, `setSpin(w)`, `spin()`, `pointVelocity(p)` | Velocity, rotation (rad/s), and velocity at a point on the body |
| `applyForce(f)`, `applyForce(f, point)`, `applyTorque(t)` | Apply a force for this frame |
| `applyImpulse(i)`, `applyImpulse(i, point)` | Apply an instantaneous impulse |
| `setType(t)`, `type()`, `setMass(kg)`, `mass()`, `lockRotation()` | Body type, mass, and locking rotation (characters, lifts) |
| `setFriction(f)`, `setBounce(b)`, `setDamping(lin, ang)`, `setGravityScale(s)` | Friction (0.6), elasticity 0..1, damping, custom gravity scale |
| `setLayer(0..31)`, `setMask(bits)` | Layers: two bodies collide if each body's layer is included in the other body's mask. Layer 0 also applies to `StaticBoxes` |
| `setTrigger(true)` | Non-colliding trigger region; reports entry and exit through `onTrigger` |
| `setSleep(false)`, `sleeping()`, `wake()` | Sleep: groups of stopped bodies go to sleep and cost almost nothing |
| `bind(MeshInstance *)`, `pose(p, q)` | Attach an object to the body; smoothed pose for custom rendering (sprites, lights) |
| `bind(mesh, color, scale)` | Lightweight visual: a mesh copy (~50 bytes instead of a `MeshInstance`), placed in the frame by `world.render(r)`. Poses are captured in `update()`, so rendering does not wait for the physics step |
| `setUser(ptr)`, `user()` | Your user data attached to the body |
| `shape()`, `size()`, `radius()`, `friction()`, `bounce()`, `layer()`, `mask()`, `trigger()`, `mesh()`, `bounds()`, `world()` | Read body settings; `bounds()` is its enclosing `AABB` |

## Joints

A joint connects two bodies. Its pivot and axis are specified in world coordinates when it is created, so place the bodies first. Use `nullptr` instead of a body to attach it to the world. The two bodies connected by a joint do not collide with each other unless `setCollide(true)` enables it.

```cpp
Body door(Dynamic, Vector3(0.6f, 1.05f, 0));   // 5 cm clearance above the floor, or the door will rub against it
door.setBox(1.2f, 2, 0.08f);
world.add(&door);
HingeJoint hinge(nullptr, &door, Vector3(0, 1.05f, 0), Vector3(0, 1, 0));   // hinge at the edge, axis upward
hinge.setLimits(-100, 100);                    // degrees
hinge.setSpring(0.6f, 1.0f);                   // closer: shuts by itself without overshooting
world.add(&hinge);

SliderJoint rail(nullptr, &lift, Vector3(0, 1, 0));   // lift on a rail
rail.setLimits(0, 3);
rail.setMotor(1.0f, 5000);                      // 1 m/s upward, force up to 5000 N
```

| Joint | Description |
| --- | --- |
| `BallJoint(a, b, pivot)` | Ball joint: pivots coincide, rotation is free. Chains, pendulums, ragdolls |
| `HingeJoint(a, b, pivot, axis)` | Hinge: rotation only around the axis. `setLimits(minDeg, maxDeg)`, `setMotor(speedDeg, maxTorque)`, `setSpring(hz, damping)`, `clear()`, `angle()`, `speed()` |
| `SliderJoint(a, b, axis)` | Slider: movement only along the axis, without rotation. `setLimits(min, max)`, `setMotor(speed, maxForce)`, `setSpring(hz, damping)`, `clear()`, `offset()`, `speed()` |
| `FixedJoint(a, b)` | Weld: the bodies stay together as one |
| `DistanceJoint(a, b, pivotA, pivotB)` | Distance between points: a rigid rod; `setLength(min, max)` creates a slack cable, `length()` returns the current distance; `setSpring(hz, damping)` creates a spring |
| Common | `setBreakForce(N)` and `broken()` - joint breaks under excessive load; `force()` - current force; `bodyA()`, `bodyB()` |

## Ropes and Chains

A rope is a chain of nodes that sags, swings, wraps around pulleys and any bodies, and pulls or supports bodies attached to its nodes. You choose its appearance: `bind()` places copies of any mesh along it (capsules for a rope, links for a chain), `world.update()` moves them, and `world.render(r)` adds them to the frame together with body visuals. There is no need for a `MeshInstance` per link: each link uses 28 bytes.

```cpp
Rope rope(Vector3(0, 4, 0), Vector3(0, 1, 0), 16);      // 16 links, 4 cm thick
rope.attach(0, nullptr);                                 // top attached to the world
rope.attach(rope.count() - 1, &crate);                   // bottom attached to the crate
world.add(&rope);

rope.bind(new Capsule(0.02f, 0.2f), 16, rgb(200, 150, 90));   // any number of copies, not necessarily one per node
// every frame, alongside scene rendering (bodies and ropes together):
world.render(r);
```

| Call | Description |
| --- | --- |
| `Rope(from, to, segments, thickness = 0.04)` | Straight rope |
| `Rope(path, points, segments, thickness)` | Rope along a polyline; for example, a chain from a winch through pulleys to a load |
| `attach(node, body)`, `detach(node)` | Attach a node to a body (at its current position) or to the world (`nullptr`) |
| `move(node, p)` | Move a node; a node attached to the world becomes anchored at this position |
| `reel(meters)`, `setLength(m)`, `length()` | Winch: reel in (`-`) or release (`+`) rope from node 0 |
| `bind(mesh, count, color = WHITE, chain = false)` | `count` copies of a mesh, placed along the rope by `world.update()` (the mesh's Y axis runs along the rope); `chain` rotates alternating links by 90° |
| `count()`, `point(i)`, `frame(i)` | Nodes, their positions, and the rotation frame of link `i` (Y axis along the rope), for custom rendering |
| `setThickness(t)`, `setMass(kg)`, `setFriction(f)`, `setDamping(d)`, `setStiffness(0..1)`, `setMask(bits)` | Thickness (for collisions), mass, friction against bodies, damping, bending stiffness, collision mask |
| `tension()` | Tension at node 0, in N |

Like bodies, a rope goes to sleep when it and everything hanging from it have settled. It wakes when touched, pulled, or reeled in.

## Destructible Objects

Glass, crates, and stone break into pieces after a strong impact. The pieces are not physics bodies: each falls, rotates, and bounces off the world using one ray per frame, without colliding with one another. They then lie on the ground and fade away, like gibs in old shooters. Each piece uses 72 bytes and is rendered as a lightweight mesh copy without a `MeshInstance`.

```cpp
Debris debris(32);                                       // up to 32 pieces at once
debris.setWorld(&world);
debris.add(windowPane, Glass, rgb(170, 215, 235), 3.0f);   // breaks on impacts faster than 3 m/s
debris.add(crate, Wood, rgb(170, 120, 70), 8.0f);
world.onHit([](const Hit &h) { debris.hit(h); });        // impacts from the world

// every frame
world.update(dt);
debris.update(dt);
// while rendering the scene
debris.render(r);
```

| Call | Description |
| --- | --- |
| `Debris(capacity = 48)` | Debris pool; when full, new pieces replace the oldest ones |
| `setWorld(world)` | World whose bodies and `StaticBoxes` the pieces bounce off |
| `add(body, material, color, speed = 4)` | Make a box body destructible: it breaks on an impact faster than `speed` m/s |
| `hit(h)` | Pass an impact from `world.onHit`; the actual breakup happens in `update()` |
| `shatter(body, at, push)` | Break immediately: the body is removed from the world (you remain responsible for its memory), and pieces fly away from `at` at `push` m/s |
| `burst(center, size, rotation, material, color, at, push)` | Pieces from a box that is not part of physics (a piece of wall, a decorative window) |
| `update(dt)`, `render(r)` | Flight and bouncing; add the pieces to the frame |
| `count()`, `clear()` | Number of flying or resting pieces; remove all pieces and forget all destructible bodies (for restarting the scene) |

| `Material` | Pieces |
| --- | --- |
| `Glass` | Triangular shards following the glass grid; live for 3.5 s |
| `Wood` | Boards along the long sides and splinters; 6 s |
| `Stone` | Irregular 2×2×2 chunks and small fragments; 6 s |

## Performance and Memory

**Performance.** Physics runs on the second core while the first renders, so it has little impact on FPS. One step at 60 Hz takes:

- 30 awake bodies - 4.6 ms
- 12 bodies - 2 ms, or 0.1 ms when asleep
- A pyramid of 21 crates - 5.8 ms
- A 20-link chain with a load - 1.1 ms
- A 32-node rope over a pulley - 1 ms

A ray query in a world with 30 bodies takes 14 μs.

A body uses 312 bytes, a contact between two bodies uses about 300 bytes, and a rope uses 28 bytes per node. Multiple bodies share a single copy of a `Hull`.

---
