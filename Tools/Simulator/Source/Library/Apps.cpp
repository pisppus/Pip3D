#include "Library/Library.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace sim::library
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr size_t kLogLines = 400;
        constexpr size_t kDescription = 200;

        void relabel()
        {
            Model &m = model();
            for (Folder &f : m.folders)
            {
                const fs::path p = absolute(f.path).lexically_normal();
                f.label = p.filename().string();
                if (f.label.empty())
                    f.label = p.parent_path().filename().string();
            }
            for (Folder &a : m.folders)
                for (Folder &b : m.folders)
                    if (&a != &b && a.label == b.label)
                        a.label = absolute(a.path).lexically_normal().parent_path().filename().string() + "/" + a.label;
        }

        void saveFolders()
        {
            Model &m = model();
            std::error_code ec;
            fs::create_directories(fs::path(m.list).parent_path(), ec);
            std::ofstream out(m.list);
            for (const Folder &f : m.folders)
                out << f.path << '\n';
        }

        std::string describe(const fs::path &p)
        {
            std::ifstream in(p);
            std::string line, text;
            while (std::getline(in, line))
            {
                const size_t at = line.find_first_not_of(" \t\r");
                if (at == std::string::npos || line.compare(at, 2, "//") != 0)
                    break;
                std::string part = line.substr(at + 2);
                part.erase(0, part.find_first_not_of(' '));
                while (!part.empty() && (part.back() == '\r' || part.back() == ' '))
                    part.pop_back();
                if (part.empty())
                    break;
                if (!text.empty())
                    text += ' ';
                text += part;
            }
            const size_t end = text.find(". ");
            if (end != std::string::npos)
                text.resize(end + 1);
            if (text.size() > kDescription)
                text.resize(kDescription);
            return text;
        }

        bool isApp(const fs::path &p)
        {
            std::ifstream in(p);
            const std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            return s.find("app_main") != std::string::npos && s.find("PIP3D_DEMO_FILE") == std::string::npos;
        }

        void refreshCover(App &a)
        {
            std::error_code ec;
            const auto t = fs::last_write_time(a.cover, ec);
            a.played = ec ? fs::file_time_type::min() : t;
            if (ec || t == a.stamp)
                return;
            if (a.texture)
                SDL_DestroyTexture(a.texture);
            a.texture = nullptr;
            if (SDL_Surface *s = SDL_LoadPNG(a.cover.c_str()))
            {
                a.texture = SDL_CreateTextureFromSurface(model().renderer, s);
                SDL_SetTextureScaleMode(a.texture, SDL_SCALEMODE_LINEAR);
                SDL_DestroySurface(s);
                a.stamp = t;
            }
        }

        void SDLCALL folderPicked(void *, const char *const *files, int)
        {
            if (!files || !files[0])
                return;
            Model &m = model();
            std::lock_guard<std::mutex> hold(m.picked);
            m.pending.emplace_back(files[0]);
        }
    }

    fs::path absolute(const std::string &path)
    {
        const fs::path p(path);
        return p.is_absolute() ? p : fs::path(model().root) / p;
    }

    void loadFolders()
    {
        Model &m = model();
        m.folders.clear();
        std::ifstream in(m.list);
        const bool any = in.good();
        std::string line;
        while (std::getline(in, line))
        {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (!line.empty())
                m.folders.push_back({line, ""});
        }
        if (!any)
            m.folders.push_back({"main", ""});
        relabel();
    }

    void scan()
    {
        Model &m = model();
        std::vector<App> found;
        std::error_code ec;
        for (int i = 0; i < static_cast<int>(m.folders.size()); ++i)
        {
            for (const auto &e : fs::directory_iterator(absolute(m.folders[i].path), ec))
            {
                if (e.path().extension() != ".cpp" || !isApp(e.path()))
                    continue;
                App a;
                a.name = e.path().stem().string();
                a.folder = i;
                a.path = e.path().string();
                a.desc = describe(e.path());
                a.cover = (fs::path(m.root) / "Tools" / "Output" / "Simulator" / a.name / "Cover.png").string();
                for (App &old : m.apps)
                    if (old.path == a.path)
                    {
                        a.texture = old.texture;
                        a.stamp = old.stamp;
                        old.texture = nullptr;
                    }
                found.push_back(std::move(a));
            }
            ec.clear();
        }
        for (App &old : m.apps)
            if (old.texture)
                SDL_DestroyTexture(old.texture);
        m.apps = std::move(found);
        for (App &a : m.apps)
            refreshCover(a);
        std::sort(m.apps.begin(), m.apps.end(), [](const App &a, const App &b) {
            if (a.played != b.played)
                return a.played > b.played;
            return SDL_strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
        });
    }

    void pickFolder()
    {
        Model &m = model();
        SDL_ShowOpenFolderDialog(folderPicked, nullptr, m.window, m.root.c_str(), false);
    }

    void addPicked()
    {
        Model &m = model();
        std::vector<std::string> picked;
        {
            std::lock_guard<std::mutex> hold(m.picked);
            picked.swap(m.pending);
        }
        if (picked.empty())
            return;
        for (const std::string &p : picked)
        {
            std::error_code ec;
            const fs::path rel = fs::relative(fs::path(p), fs::path(m.root), ec);
            const bool inside = !ec && !rel.empty() && rel.string().rfind("..", 0) != 0;
            const std::string stored = inside ? rel.generic_string() : fs::path(p).generic_string();
            if (std::none_of(m.folders.begin(), m.folders.end(), [&](const Folder &f) { return f.path == stored; }))
                m.folders.push_back({stored, ""});
        }
        relabel();
        saveFolders();
        scan();
    }

    void removeFolder(int index)
    {
        Model &m = model();
        m.folders.erase(m.folders.begin() + index);
        relabel();
        saveFolders();
        scan();
    }

    void launch(const App &app)
    {
        Model &m = model();
        if (m.phase == Phase::Building || m.phase == Phase::Running)
            return;
        m.log.clear();
        m.cancelled = m.crashed = false;
        m.current = app.name;
        m.currentPath = app.path;
        if (!m.job.start({m.python, m.script, app.path, "--progress"}))
        {
            m.log.push_back({"[Pip3D] could not start " + m.script, Severity::Error});
            m.phase = Phase::Failed;
            return;
        }
        m.phase = Phase::Building;
    }

    void poll()
    {
        Model &m = model();
        std::vector<JobLine> lines;
        m.job.take(lines);
        for (JobLine &l : lines)
        {
            if (m.phase == Phase::Building && l.text.find("running " + m.current) != std::string::npos)
            {
                m.phase = Phase::Running;
                SDL_HideWindow(m.window);
            }
            m.log.push_back(std::move(l));
        }
        if (m.log.size() > kLogLines)
            m.log.erase(m.log.begin(), m.log.end() - static_cast<std::ptrdiff_t>(kLogLines));
        int code;
        if (!m.job.finished(code))
            return;
        const bool ran = m.phase == Phase::Running;
        SDL_ShowWindow(m.window);
        SDL_RaiseWindow(m.window);
        m.crashed = ran && code != 0;
        m.phase = m.cancelled || code == 0 ? Phase::Browse : Phase::Failed;
        scan();
    }
}
