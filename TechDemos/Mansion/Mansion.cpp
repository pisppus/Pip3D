// Mansion - a Pip3D tech demo
//
// A pre-lit house of four rooms seen through the eyes of a visitor with a revolver, drawn by an ESP32-S3 without a GPU
// and without external memory.
//
//   Lighting      moon, lamps, candles and fires path traced ahead of time into the textures
//   Reflections   parquet mirrored through the depth buffer, completed by cube maps taken in advance
//   Atmosphere    volumetric shafts from the windows with dust inside them, fire, smoke, bloom
//   Visibility    a room behind a doorway is drawn only while its door is open and only inside the doorway
//   Physics       hinged doors, a chandelier on a chain of links, crates, bottles and their debris
//   Interaction   bullet marks on any drawn surface, chips and dust in the colour of the spot that was hit

#include "Pip3D.hpp"

#include "Source/Input.hpp"
#include "Source/Player.hpp"
#include "Source/House.hpp"
#include "Source/Effects.hpp"
#include "Source/Weapon.hpp"
#include "Source/Tour.hpp"

using namespace pip3D;
using namespace mansion;

namespace
{
    constexpr float kIdle = 45.0f;
    const char *const kNames[kZones] = {"Grand hall", "Library", "Dining room", "Wine cellar"};

    struct Game
    {
        House house;
        Effects effects;
        Weapon weapon;
        Player player;
        Tour tour;
        Input input;
        Serial serial;
        float idle = 0.0f, title = 0.0f, hold = 3.0f, hint = 0.0f, jolt = 0.0f, since = 0.0f;
        const Door *door = nullptr;
        Zone named = kHall;
    };
    Game *g = nullptr;

    void onHit(const Hit &h)
    {
        if (g->house.chandelier.strike(h))
        {
            g->effects.crash(h.point);
            g->house.debris.burst(h.point + Vector3(0.0f, 0.15f, 0.0f), Vector3(1.4f, 0.2f, 1.4f), Quaternion(), Glass, rgb(96, 88, 76), h.point,
                                  Vector3(0.0f, 2.4f, 0.0f));
            const float d = (h.point - renderer().getCamera().eye).length();
            g->jolt = clamp(1.0f - d * 0.07f, 0.1f, 0.8f);
            g->since = 0.0f;
        }
        g->house.debris.hit(h);
    }

    void shoot(Renderer &r)
    {
        if (!g->weapon.fire())
            return;
        Camera &cam = r.getCamera();
        const Vector3 dir = cam.forward();
        const Ray ray(cam.eye, dir);
        g->effects.flash(r, g->weapon.muzzle(), dir);
        House &house = g->house;
        if (house.seen(kHall) && house.chandelier.shootChain(ray))
            house.chandelier.cut();
        RaycastHit hit;
        const bool struck = house.world.raycast(ray, hit, 60.0f, kWorldMask);
        g->effects.snuff(ray, struck ? hit.distance : 60.0f);
        Particles &air = g->effects.air;
        if (!struck || !hit.body)
        {
            g->effects.aim(struck ? &hit : nullptr, house.zone() == kCellar);
            return;
        }
        if (hit.body == house.chandelier.body())
        {
            house.chandelier.hit(hit.point, dir);
            air.burst(sparks(), hit.point, hit.normal, 16);
            return;
        }
        for (Door &d : house.doors)
            if (d.body() == hit.body)
            {
                d.push(dir * 30.0f, hit.point);
                g->effects.strike(hit.point, hit.normal, false, &d.transform());
                return;
            }
        if (house.breakable(hit.body))
            house.debris.shatter(hit.body, hit.point, dir * 5.0f);
        else
            hit.body->applyImpulse(dir * 6.0f, hit.point);
    }

    Door *nearDoor()
    {
        if (g->player.feet.y > 1.0f || g->player.feet.y < -0.5f)
            return nullptr;
        Door *best = nullptr;
        float near = 5.8f;
        for (Door &d : g->house.doors)
        {
            const float l = (d.at() - Vector3(g->player.feet.x, d.at().y, g->player.feet.z)).lengthSquared();
            if (l < near)
            {
                near = l;
                best = &d;
            }
        }
        return best;
    }

    void use()
    {
        if (Door *d = nearDoor())
            d->use(g->player.feet);
    }

    void command(const char *s)
    {
        switch (s[0])
        {
        case 'T':
        case 't':
            g->tour.running() ? g->tour.stop() : g->tour.start(g->player.eye(), g->player.yaw, g->player.pitch);
            break;
        case 'K':
        case 'k':
            g->house.chandelier.hang();
            break;
        }
    }

    void hint(Renderer &r, float dt)
    {
        const Camera &cam = r.getCamera();
        const Door *d = nearDoor();
        bool on = false;
        if (d)
        {
            Vector3 to = d->handle(cam.eye) - cam.eye;
            to.normalize();
            on = to.dot(cam.forward()) > 0.72f;
            if (on)
                g->door = d;
        }
        g->hint = clamp(g->hint + (on ? dt : -dt) * 5.0f, 0.0f, 1.0f);
        if (g->hint <= 0.0f || !g->door)
            return;
        const Vector3 p = r.project(g->door->handle(cam.eye));
        if (p.z <= 0.0f)
            return;
        const ui::Font &font = r.font();
        const int cap = font.cap, key = cap + 10;
        const int x = clamp(static_cast<int>(p.x) + 14, 8, SCREEN_WIDTH - 80), y = clamp(static_cast<int>(p.y) - key / 2, 8, SCREEN_HEIGHT - 40);
        const float a = smooth01(g->hint);
        const uint8_t ink = static_cast<uint8_t>(255.0f * a);
        const Color pale = rgb(236, 220, 184);
        const int line = y + (key - cap) / 2;
        r.drawRect(static_cast<int16_t>(x + 1), static_cast<int16_t>(y), static_cast<int16_t>(key - 2), static_cast<int16_t>(key), pale, ink);
        r.drawRect(static_cast<int16_t>(x), static_cast<int16_t>(y + 1), 1, static_cast<int16_t>(key - 2), pale, ink);
        r.drawRect(static_cast<int16_t>(x + key - 1), static_cast<int16_t>(y + 1), 1, static_cast<int16_t>(key - 2), pale, ink);
        r.drawText(static_cast<int16_t>(x + key / 2), static_cast<int16_t>(line), "E", rgb(24, 18, 12), Center, ink);
        const char *what = g->door->opened() ? "Close" : "Open";
        r.drawText(static_cast<int16_t>(x + key + 7), static_cast<int16_t>(line + 1), what, BLACK, Left, ink);
        r.drawText(static_cast<int16_t>(x + key + 6), static_cast<int16_t>(line), what, pale, Left, ink);
    }

    void hud(Renderer &r, float dt)
    {
        const Zone z = g->house.zone();
        const bool on = z == g->named && g->hold > 0.0f;
        g->title = clamp(g->title + (on ? dt : -dt) * 1.4f, 0.0f, 1.0f);
        if (g->title >= 1.0f)
            g->hold -= dt;
        if (g->title <= 0.0f && z != g->named)
        {
            g->named = z;
            g->hold = 2.6f;
        }
        if (g->title > 0.0f)
        {
            const uint8_t a = static_cast<uint8_t>(255.0f * smooth01(g->title));
            r.drawText(SCREEN_WIDTH / 2 + 1, SCREEN_HEIGHT - 25, kNames[g->named], BLACK, Center, a);
            r.drawText(SCREEN_WIDTH / 2, SCREEN_HEIGHT - 26, kNames[g->named], rgb(244, 226, 184), Center, a);
        }
        if (g->tour.running())
            return;
        hint(r, dt);
        r.drawRect(SCREEN_WIDTH / 2 - 1, SCREEN_HEIGHT / 2 - 1, 2, 2, rgb(255, 230, 190), 170);
    }
}

extern "C" void app_main(void)
{
    sleepMs(100);
    linkOpen(1024, 1024);
    Renderer &r = begin3D();
    if (!r.isInitialized())
        return;
    r.setSky(false);
    r.setClearColor(BLACK);
    r.setShadows(false);
    r.setMipmaps(true);
    r.setMipmapBias(0.4f);
    r.setShadingMode(SHADING_FLAT);
    r.setMainDirectionalLight(Vector3(0.35f, -0.85f, -0.4f), rgb(255, 206, 150), 0.55f);
    r.setLight(1, directionalLight(Vector3(-0.35f, -0.3f, 0.9f), rgb(255, 190, 130), 0.4f));
    r.setAmbientScale(0.8f);
    r.bandReorder(false);
    r.bandBuffers(2);
    Camera &cam = r.getCamera();
    cam.setFrustum(62.0f, 0.06f, 60.0f);
    r.setDepthKnee(2.2f);

    g = new Game();
    g->house.build();
    g->house.world.onHit(onHit);
    g->effects.build(r, g->house);
    g->weapon.build();
    const level::Mark &at = level::kSpawn[0];
    g->player.spawn(g->house.world, Vector3(at.x, at.y, at.z));

    FrameClock clock;
    Vector3 eye = g->player.eye();
    float yaw = 180.0f, pitch = 0.0f;
    while (true)
    {
        const float dt = clock.tick();
        Input &in = g->input;
        in.next();
        g->serial.poll(dt, in, command);
        if (in.any)
        {
            g->idle = 0.0f;
            if (g->tour.running())
            {
                g->tour.stop();
                g->player.teleport(eye - Vector3(0.0f, 1.5f, 0.0f));
                g->player.yaw = yaw;
                g->player.pitch = pitch;
            }
        }
        else if ((g->idle += dt) > kIdle && !g->tour.running())
            g->tour.start(eye, yaw, pitch);

        if (g->tour.running())
            g->tour.update(dt, g->house, eye, yaw, pitch);
        else
        {
            g->player.update(in, dt);
            g->house.walk(g->player, dt);
            eye = g->player.eye();
            yaw = g->player.yaw;
            pitch = g->player.pitch;
        }
        g->since += dt;
        const float nod = g->since < 1.6f ? g->jolt * fastPow2(-4.0f * g->since) * fastSin(g->since * 2.0f * kPi * 1.9f) : 0.0f;
        cam.place(eye - Vector3(0.0f, 0.03f * nod, 0.0f), yaw, pitch - 1.1f * nod);
        if (in.use)
            use();
        if (in.reload)
            g->weapon.startReload();

        g->house.update(dt, eye);
        float blocked = 0.0f;
        RaycastHit wall;
        if (!g->tour.running() && g->house.world.raycast(Ray(eye, cam.forward()), wall, 0.95f, kWorldMask))
            blocked = clamp((0.95f - wall.distance) * 1.7f, 0.0f, 1.0f);
        g->weapon.update(dt, blocked);
        g->weapon.place(cam, g->player);
        if (in.fire)
            g->weapon.pull();
        shoot(r);
        g->effects.update(r, dt);

        r.drawFrame(
            [&](Renderer &r) {
                g->house.draw(r);
                if (!g->tour.running())
                    g->weapon.draw(r);
                g->effects.submit(r);
                hud(r, dt);
            },
            [](Renderer &r, int) {
                g->effects.draw(r);
            });
        g->effects.land();
    }
}
