#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace sim
{
    enum class Severity : uint8_t
    {
        Note,
        Warning,
        Error
    };

    struct JobLine
    {
        std::string text;
        Severity severity;
    };

    [[nodiscard]] Severity severityOf(const std::string &raw);

    class Job
    {
    public:
        Job() = default;
        Job(const Job &) = delete;
        Job &operator=(const Job &) = delete;
        ~Job();

        bool start(const std::vector<std::string> &args);
        [[nodiscard]] bool busy() const { return process_.load() != nullptr; }
        [[nodiscard]] float progress() const { return progress_; }
        bool finished(int &code);
        void take(std::vector<JobLine> &out);
        [[nodiscard]] std::string step();
        void kill();

    private:
        static int SDLCALL read(void *self);
        void line(const std::string &raw);

        std::atomic<SDL_Process *> process_{nullptr};
        SDL_Thread *thread_ = nullptr;
        std::mutex lock_;
        std::vector<JobLine> lines_;
        std::string step_;
        std::atomic<float> progress_{0.0f};
        std::atomic<bool> done_{false};
        int code_ = -1;
    };
}
