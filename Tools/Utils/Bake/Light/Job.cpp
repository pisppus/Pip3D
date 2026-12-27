#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Console.hpp"
#include "Common/Tracer/Tracer.hpp"
namespace
{
    using namespace pip3D;
    using namespace pip3D::Bake;

    constexpr uint32_t kMagic = 0x43525450u;

    class Reader
    {
    public:
        explicit Reader(std::FILE *f) : f_(f) {}

        template <typename T>
        T one()
        {
            T v;
            many(&v, 1);
            return v;
        }

        template <typename T>
        void many(T *to, size_t n)
        {
            if (n && std::fread(to, sizeof(T), n, f_) != n)
                throw std::runtime_error("the job file is cut short");
        }

    private:
        std::FILE *f_;
    };

    void put(std::FILE *f, const void *data, size_t bytes)
    {
        if (bytes && std::fwrite(data, 1, bytes, f) != bytes)
            throw std::runtime_error("cannot write the result");
    }

    void put(std::FILE *f, const std::vector<Vector3> &colors)
    {
        for (const Vector3 &c : colors)
        {
            const float v[3] = {c.x, c.y, c.z};
            put(f, v, sizeof(v));
        }
    }

    Vector3 vec(const float *v) { return Vector3(v[0], v[1], v[2]); }

    TraceSettings settings(Reader &in)
    {
        TraceSettings s;
        s.surfaceSamples = in.one<uint32_t>();
        s.directSamples = in.one<uint32_t>();
        s.bounceSamples = in.one<uint32_t>();
        s.bounces = in.one<uint32_t>();
        s.denoisePasses = in.one<uint32_t>();
        s.clampIndirect = in.one<float>();
        return s;
    }

    TraceScene scene(Reader &in)
    {
        TraceScene s;
        const uint32_t images = in.one<uint32_t>(), materials = in.one<uint32_t>(), tris = in.one<uint32_t>(), lamps = in.one<uint32_t>();
        float sky[10];
        in.many(sky, 10);
        s.sky.top = Vector3(sky[0], sky[1], sky[2]);
        s.sky.horizon = Vector3(sky[3], sky[4], sky[5]);
        s.sky.ground = Vector3(sky[6], sky[7], sky[8]);
        s.sky.level = sky[9];
        s.images.resize(images);
        in.many(s.images.data(), images);
        s.materials.resize(materials);
        in.many(s.materials.data(), materials);
        s.lamps.resize(lamps);
        in.many(s.lamps.data(), lamps);
        s.tris.resize(tris);
        for (BakeTri &t : s.tris)
        {
            float row[24];
            in.many(row, 24);
            t.material = in.one<uint32_t>();
            t.set(vec(row), vec(row + 3), vec(row + 6));
            std::copy(row + 9, row + 15, t.uv);
            for (int k = 0; k < 3; ++k)
                if (const Vector3 n = vec(row + 15 + k * 3); n.lengthSquared() > 0.25f)
                    t.normal[k] = n;
        }
        return s;
    }

    std::vector<TracePoint> points(Reader &in)
    {
        std::vector<TracePoint> list(in.one<uint32_t>());
        for (TracePoint &p : list)
        {
            p.tri = in.one<uint32_t>();
            p.b1 = in.one<float>();
            p.b2 = in.one<float>();
            in.many(p.step, 4);
            p.x = in.one<uint16_t>();
            p.y = in.one<uint16_t>();
            p.layout = 0;
        }
        return list;
    }

    void rays(Reader &in, std::vector<Vector3> &from, std::vector<Vector3> &to)
    {
        const uint32_t n = in.one<uint32_t>();
        for (uint32_t i = 0; i < n; ++i)
        {
            float f[6];
            in.many(f, 6);
            from.push_back(vec(f));
            to.push_back(vec(f + 3));
        }
    }

    void bake(Reader &in, std::FILE *out, const TraceScene &s)
    {
        const TraceSettings set = settings(in);
        TraceLayout layout;
        layout.width = in.one<uint32_t>();
        layout.height = in.one<uint32_t>();
        layout.texelMeters = in.one<float>();
        const std::vector<TracePoint> list = points(in);
        const TraceResult r = Tracer(s).bake(list, {layout}, set);
        for (const std::vector<Vector3> *colors : {&r.direct, &r.indirect, &r.albedo, &r.emit, &r.normal})
            put(out, *colors);
        put(out, r.alpha.data(), r.alpha.size() * sizeof(float));
        put(out, r.buried.data(), r.buried.size());
    }

    void view(Reader &in, std::FILE *out, const TraceScene &s)
    {
        const TraceSettings set = settings(in);
        std::vector<Vector3> from, to;
        rays(in, from, to);
        put(out, Tracer(s).view(from, to, set));
    }

    void blocked(Reader &in, std::FILE *out, const TraceScene &s)
    {
        std::vector<Vector3> from, to;
        rays(in, from, to);
        const std::vector<uint8_t> hit = Tracer(s).blocked(from, to);
        put(out, hit.data(), hit.size());
    }

    void glossy(Reader &in, std::FILE *out, const TraceScene &s)
    {
        const TraceSettings set = settings(in);
        float eye[3];
        in.many(eye, 3);
        put(out, Tracer(s).glossy(points(in), vec(eye), set));
    }
}

extern "C" void app_main(void)
{
    Bake::restoreConsole();
    Bake::g_bakeResult = 1;
    const char *job = std::getenv("PIP3D_TRACE_JOB"), *result = std::getenv("PIP3D_TRACE_OUT");
    if (!job || !result)
    {
        Bake::complain("PIP3D_TRACE_JOB and PIP3D_TRACE_OUT are not set");
        return;
    }
    try
    {
        std::FILE *f = std::fopen(job, "rb");
        if (!f)
            throw std::runtime_error("cannot open the job file");
        Reader in(f);
        if (in.one<uint32_t>() != kMagic)
            throw std::runtime_error("not a trace job");
        const uint32_t command = in.one<uint32_t>();
        const TraceScene s = scene(in);
        std::FILE *out = std::fopen(result, "wb");
        if (!out)
            throw std::runtime_error("cannot write the result");
        constexpr void (*kRun[])(Reader &, std::FILE *, const TraceScene &) = {bake, view, blocked, glossy};
        if (command >= std::size(kRun))
            throw std::runtime_error("an unknown command");
        kRun[command](in, out, s);
        std::fclose(out);
        std::fclose(f);
        Bake::g_bakeResult = 0;
    }
    catch (const std::exception &e)
    {
        Bake::complain("%s", e.what());
    }
}
