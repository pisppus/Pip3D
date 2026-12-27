cmake_minimum_required(VERSION 3.20)
project(pip3d_simulator C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include("${CMAKE_CURRENT_SOURCE_DIR}/Host/Host.cmake")

set(SIM_APP "" CACHE FILEPATH "The app to run: a .cpp with app_main; empty builds the library of apps")

find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.22
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL3)
endif()

FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(imgui)
set(SIM_UI_SOURCES Ui/Theme.cpp Ui/Widgets.cpp Common/Job.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)

if(SIM_APP)
    if(NOT EXISTS "${SIM_APP}")
        message(FATAL_ERROR "SIM_APP: '${SIM_APP}' is not a file")
    endif()
    get_filename_component(SIM_NAME "${SIM_APP}" NAME_WE)
    add_executable(simulator WIN32
        Player/Main.cpp Player/Screen.cpp Player/Input.cpp Player/Toolbar.cpp Player/Stats.cpp
        Player/Console.cpp Player/Log.cpp Player/Settings.cpp Player/Reload.cpp Player/Aa.cpp Player/Record.cpp
        ${SIM_UI_SOURCES})
    pip3d_host(simulator "${SIM_APP}" ON)
else()
    set(SIM_NAME "Pip3D")
    add_executable(simulator WIN32 Library/Library.cpp Library/Apps.cpp ${SIM_UI_SOURCES})
    set_target_properties(simulator PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
endif()

target_include_directories(simulator PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
function(sim_font define name url hash)
    set(file "${FETCHCONTENT_BASE_DIR}/${name}")
    if(NOT EXISTS "${file}")
        file(DOWNLOAD "${url}" "${file}.part" EXPECTED_HASH SHA256=${hash} STATUS status)
        list(GET status 0 code)
        if(code EQUAL 0)
            file(RENAME "${file}.part" "${file}")
        else()
            message(WARNING "${name} was not downloaded: the simulator shows the built-in font or text buttons")
        endif()
    endif()
    target_compile_definitions(simulator PRIVATE ${define}="${file}")
endfunction()

set(SIM_GEIST https://cdn.jsdelivr.net/npm/geist@1.10.0/dist/fonts)
sim_font(PIP3D_SIM_FONT Geist-Medium-1.10.0.ttf ${SIM_GEIST}/geist-sans/Geist-Medium.ttf
    a611cc6c46d5d4276a0a48eaa74515770ef05370ed532110a3e555e1840fdc05)
sim_font(PIP3D_SIM_BOLD Geist-Bold-1.10.0.ttf ${SIM_GEIST}/geist-sans/Geist-Bold.ttf
    f911b9088a14bbc90214a8c0c69fed11320f6976fb9445a90029b2196879b2f8)
sim_font(PIP3D_SIM_REGULAR Geist-Regular-1.10.0.ttf ${SIM_GEIST}/geist-sans/Geist-Regular.ttf
    bcfc822b25d278866568521de92385dc99b40bd2c3e99db954683d54bf600e70)
sim_font(PIP3D_SIM_ICONS lucide-0.544.0.ttf https://cdn.jsdelivr.net/npm/lucide-static@0.544.0/font/lucide.ttf
    2ec158fb3eb7c245c7d7c53b515b999c9e8aa0fddfbb4190a5e46787684061f8)
target_link_libraries(simulator PRIVATE SDL3::SDL3)
set_target_properties(simulator PROPERTIES
    OUTPUT_NAME "${SIM_NAME}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}")
if(WIN32 AND SDL3_FOUND)
    add_custom_command(TARGET simulator POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:simulator> $<TARGET_FILE_DIR:simulator>
        COMMAND_EXPAND_LISTS)
endif()
