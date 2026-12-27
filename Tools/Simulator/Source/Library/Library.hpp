#pragma once

#include "Common/Job.hpp"
#include "Ui/Ui.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace sim::library
{
    struct App
    {
        std::string name, path, desc, cover;
        int folder = 0;
        SDL_Texture *texture = nullptr;
        std::filesystem::file_time_type stamp{};
        std::filesystem::file_time_type played = std::filesystem::file_time_type::min();
    };

    struct Folder
    {
        std::string path, label;
    };

    enum class Phase
    {
        Browse,
        Building,
        Running,
        Failed
    };

    struct Model
    {
        SDL_Window *window = nullptr;
        SDL_Renderer *renderer = nullptr;
        std::string root, python, script, list;
        std::vector<Folder> folders;
        std::vector<App> apps;
        Job job;
        Phase phase = Phase::Browse;
        std::string current, currentPath;
        bool cancelled = false, crashed = false;
        std::vector<JobLine> log;
        std::mutex picked;
        std::vector<std::string> pending;
    };

    Model &model();

    std::filesystem::path absolute(const std::string &path);
    void loadFolders();
    void scan();
    void addPicked();
    void pickFolder();
    void removeFolder(int index);
    void launch(const App &app);
    void poll();
}
