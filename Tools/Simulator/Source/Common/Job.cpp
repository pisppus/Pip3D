#include "Common/Job.hpp"

#include <cstdio>
#include <cstring>

namespace sim
{
    namespace
    {
        std::string clean(const std::string &s)
        {
            std::string out;
            for (size_t i = 0; i < s.size(); ++i)
                if (s[i] == '\x1b')
                {
                    while (i < s.size() && !(s[i] >= '@' && s[i] <= '~' && s[i] != '['))
                        ++i;
                }
                else if (s[i] != '\r')
                    out += s[i];
            return out;
        }
    }

    Severity severityOf(const std::string &raw)
    {
        auto has = [&](const char *part) { return raw.find(part) != std::string::npos; };
        if (has("\x1b[91m") || has("\x1b[31m") || has("error"))
            return Severity::Error;
        if (has("\x1b[33m") || has("warning"))
            return Severity::Warning;
        return Severity::Note;
    }

    Job::~Job()
    {
        kill();
        if (thread_)
            SDL_WaitThread(thread_, nullptr);
    }

    bool Job::start(const std::vector<std::string> &args)
    {
        if (busy())
            return false;
        if (thread_)
            SDL_WaitThread(thread_, nullptr);
        thread_ = nullptr;
        std::vector<const char *> argv;
        for (const std::string &a : args)
            argv.push_back(a.c_str());
        argv.push_back(nullptr);
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
        SDL_Process *p = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        if (!p)
            return false;
        process_ = p;
        progress_ = 0.0f;
        {
            std::lock_guard<std::mutex> hold(lock_);
            step_.clear();
        }
        done_ = false;
        code_ = -1;
        thread_ = SDL_CreateThread(read, "job", this);
        return true;
    }

    int SDLCALL Job::read(void *self)
    {
        Job &job = *static_cast<Job *>(self);
        SDL_Process *process = job.process_;
        SDL_IOStream *out = static_cast<SDL_IOStream *>(
            SDL_GetPointerProperty(SDL_GetProcessProperties(process), SDL_PROP_PROCESS_STDOUT_POINTER, nullptr));
        std::string partial;
        char buf[4096];
        while (out)
        {
            const size_t n = SDL_ReadIO(out, buf, sizeof(buf));
            if (n == 0)
            {
                if (SDL_GetIOStatus(out) == SDL_IO_STATUS_NOT_READY)
                {
                    SDL_Delay(10);
                    continue;
                }
                break;
            }
            partial.append(buf, n);
            size_t at;
            while ((at = partial.find('\n')) != std::string::npos)
            {
                job.line(partial.substr(0, at));
                partial.erase(0, at + 1);
            }
        }
        if (!partial.empty())
            job.line(partial);
        int code = -1;
        SDL_WaitProcess(process, true, &code);
        job.code_ = code;
        job.done_ = true;
        job.process_ = nullptr;
        SDL_DestroyProcess(process);
        return 0;
    }

    void Job::line(const std::string &raw)
    {
        const std::string text = clean(raw);
        int n, m;
        if (text.size() > 2 && text[0] == '[' && std::sscanf(text.c_str(), "[%d/%d]", &n, &m) == 2 && m > 0)
        {
            progress_ = static_cast<float>(n) / static_cast<float>(m);
            std::string last = text.substr(text.find_last_of("/\\ ") + 1);
            for (const char *tail : {".o", ".obj"})
                if (last.size() > std::strlen(tail) && last.compare(last.size() - std::strlen(tail), std::string::npos, tail) == 0)
                    last.resize(last.size() - std::strlen(tail));
            std::lock_guard<std::mutex> hold(lock_);
            step_ = std::move(last);
            return;
        }
        if (text.find("configuring") != std::string::npos)
            progress_ = 0.02f;
        std::lock_guard<std::mutex> hold(lock_);
        lines_.push_back({text, severityOf(raw)});
    }

    void Job::take(std::vector<JobLine> &out)
    {
        std::lock_guard<std::mutex> hold(lock_);
        for (JobLine &l : lines_)
            out.push_back(std::move(l));
        lines_.clear();
    }

    std::string Job::step()
    {
        std::lock_guard<std::mutex> hold(lock_);
        return step_;
    }

    bool Job::finished(int &code)
    {
        if (!done_.exchange(false))
            return false;
        code = code_;
        return true;
    }

    void Job::kill()
    {
        if (SDL_Process *p = process_.load())
#if defined(_WIN32)
            SDL_KillProcess(p, true);
#else
            SDL_KillProcess(p, false);
#endif
    }
}
