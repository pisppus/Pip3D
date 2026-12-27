#include "Player/Player.hpp"
#include "Common/Job.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <system_error>

namespace sim
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr uint64_t kPollMs = 1000;
        constexpr uint64_t kSettleMs = 400;
        constexpr std::array kGenerated{"Models", "Textures", "Sounds", "Fonts", "Lighting", "Reflections", "Decals"};

        std::string g_python, g_script, g_app, g_root;
        std::atomic<uint64_t> g_seen{0};
        uint64_t g_base = 0;
        uint64_t g_changedAt = 0;
        Job g_job;
        bool g_building = false;

        bool source(const fs::path &p)
        {
            const std::string e = p.extension().string();
            return e == ".cpp" || e == ".hpp" || e == ".h" || e == ".c";
        }

        void mix(uint64_t &h, const fs::path &p, std::error_code &ec)
        {
            const auto t = fs::last_write_time(p, ec);
            if (ec)
                return;
            const std::string s = p.string();
            for (unsigned char c : s)
                h = (h ^ c) * 1099511628211ull;
            h = (h ^ static_cast<uint64_t>(t.time_since_epoch().count())) * 1099511628211ull;
        }

        void tree(uint64_t &h, const fs::path &dir, bool all, bool skipGenerated)
        {
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            {
                if (it->is_directory(ec))
                {
                    const std::string name = it->path().filename().string();
                    if ((skipGenerated && it.depth() == 0 &&
                         std::find(kGenerated.begin(), kGenerated.end(), name) != kGenerated.end()) ||
                        (!name.empty() && name[0] == '.'))
                        it.disable_recursion_pending();
                    continue;
                }
                if (all || source(it->path()))
                    mix(h, it->path(), ec);
                ec.clear();
            }
        }

        uint64_t signature()
        {
            uint64_t h = 1469598103934665603ull;
            std::error_code ec;
            const fs::path root(g_root);
            mix(h, g_app, ec);
            ec.clear();
            const fs::path home = fs::path(g_app).parent_path();
            for (auto it = fs::recursive_directory_iterator(home, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            {
                const std::string name = it->path().filename().string();
                if (it->is_directory(ec) && (name == "Build" || (!name.empty() && name[0] == '.')))
                    it.disable_recursion_pending();
                else if (source(it->path()))
                    mix(h, it->path(), ec);
                ec.clear();
            }
            ec.clear();
            tree(h, root / "Pip3D", false, false);
            tree(h, root / "main", false, true);
            tree(h, root / "Tools" / "Source", true, false);
            return h;
        }

        int SDLCALL watch(void *)
        {
            for (;;)
            {
                g_seen = signature();
                SDL_Delay(kPollMs);
            }
        }
    }

    bool reloadEnabled()
    {
        return !g_script.empty();
    }

    void reloadStart()
    {
        auto env = [](const char *name) {
            const char *v = SDL_getenv(name);
            return std::string(v ? v : "");
        };
        g_python = env("PIP3D_SIM_PYTHON");
        g_script = env("PIP3D_SIM_SCRIPT");
        g_app = env("PIP3D_SIM_APP");
        g_root = env("PIP3D_ROOT");
        if (g_python.empty() || g_script.empty() || g_app.empty() || g_root.empty())
        {
            g_script.clear();
            return;
        }
        g_base = signature();
        g_seen = g_base;
        SDL_DetachThread(SDL_CreateThread(watch, "watch", nullptr));
    }

    void rebuild()
    {
        if (!reloadEnabled() || g_job.busy())
            return;
        logAdd("[Pip3D] rebuilding " + std::string(PIP3D_APP_NAME), LineKind::System);
        if (!g_job.start({g_python, g_script, g_app, "--no-run", "--progress"}))
        {
            notify("Rebuild failed to start");
            return;
        }
        g_building = true;
        g_base = g_seen;
    }

    void reloadPoll()
    {
        State &g = state();
        std::vector<JobLine> lines;
        g_job.take(lines);
        for (const JobLine &l : lines)
            logAdd(l.text, l.severity == Severity::Error     ? LineKind::Error
                           : l.severity == Severity::Warning ? LineKind::Warning
                                                             : LineKind::System);
        int code;
        if (g_job.finished(code))
        {
            g_building = false;
            if (code == 0)
            {
                logAdd("[Pip3D] rebuilt, restarting", LineKind::System);
                restart();
            }
            else
            {
                g.set.console = true;
                notify("Build failed, see the console");
            }
        }
        if (!reloadEnabled() || g_building || !g.set.autoBuild)
            return;
        const uint64_t seen = g_seen;
        if (seen == g_base)
        {
            g_changedAt = 0;
            return;
        }
        const uint64_t now = SDL_GetTicks();
        if (!g_changedAt)
            g_changedAt = now;
        else if (now - g_changedAt >= kSettleMs)
        {
            g_changedAt = 0;
            rebuild();
        }
    }

    bool rebuilding()
    {
        return g_building;
    }

    float rebuildProgress()
    {
        return g_job.progress();
    }
}
