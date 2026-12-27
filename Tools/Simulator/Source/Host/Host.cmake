include_guard(GLOBAL)
include(FetchContent)

get_filename_component(PIP3D_HOST_DIR "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(PIP3D_ROOT "${PIP3D_HOST_DIR}/../../../.." ABSOLUTE)
set(PIP3D_ENGINE_DIR "${PIP3D_ROOT}/Pip3D")
set(FETCHCONTENT_BASE_DIR "${PIP3D_ROOT}/Tools/Output/Deps")

set(PIP3D_SCREEN_WIDTH "480" CACHE STRING "Screen width")
set(PIP3D_SCREEN_HEIGHT "320" CACHE STRING "Screen height")
set(PIP3D_SCREEN_BAND_COUNT "8" CACHE STRING "Screen band count")

if(NOT EXISTS "${PIP3D_ENGINE_DIR}/Pip3D.hpp")
    message(FATAL_ERROR "Pip3D engine not found at ${PIP3D_ENGINE_DIR}")
endif()

if(EXISTS "${PIP3D_ROOT}/managed_components/pisppus__pipcore/Public/Platform.hpp")
    set(PIPCORE_DIR "${PIP3D_ROOT}/managed_components/pisppus__pipcore")
else()
    FetchContent_Declare(pipcore
        GIT_REPOSITORY https://github.com/pisppus/PipCore.git
        GIT_TAG v2.1.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(pipcore)
    set(PIPCORE_DIR "${pipcore_SOURCE_DIR}/PipCore")
endif()

file(GLOB_RECURSE PIP3D_ENGINE_SOURCES CONFIGURE_DEPENDS "${PIP3D_ENGINE_DIR}/*.cpp")
list(FILTER PIP3D_ENGINE_SOURCES EXCLUDE REGEX "/Core/Jobs\\.cpp$")

function(pip3d_host target app audio)
    get_filename_component(app_name "${app}" NAME_WE)
    get_filename_component(app_dir "${app}" DIRECTORY)
    target_sources(${target} PRIVATE ${PIP3D_ENGINE_SOURCES} "${app}" "${PIP3D_HOST_DIR}/Host.cpp" "${PIP3D_HOST_DIR}/Jobs.cpp")
    target_include_directories(${target} PRIVATE
        "${PIP3D_HOST_DIR}"
        "${PIPCORE_DIR}/Public"
        "${PIPCORE_DIR}"
        "${PIP3D_ENGINE_DIR}"
        "${PIP3D_ROOT}"
        "${PIP3D_ROOT}/main"
        "${app_dir}")
    target_compile_definitions(${target} PRIVATE
        PIP3D_TARGET_PC=1
        PIP3D_SCREEN_WIDTH=${PIP3D_SCREEN_WIDTH}
        PIP3D_SCREEN_HEIGHT=${PIP3D_SCREEN_HEIGHT}
        PIP3D_SCREEN_BAND_COUNT=${PIP3D_SCREEN_BAND_COUNT}
        PIP3D_APP_NAME="${app_name}"
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS)
    if(audio)
        target_sources(${target} PRIVATE "${PIPCORE_DIR}/Audio/Audio.cpp" "${PIPCORE_DIR}/Audio/Pac.cpp")
        target_compile_definitions(${target} PRIVATE PIPCORE_ENABLE_AUDIO=1)
    endif()
    set_target_properties(${target} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    find_package(Threads REQUIRED)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W3 /permissive- /Zc:preprocessor /Zc:__cplusplus
            /constexpr:steps2147483647 /constexpr:depth2048 $<$<CONFIG:Release>:/O2>)
        target_link_options(${target} PRIVATE "LINKER:/STACK:67108864")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target} PRIVATE -O2 -fconstexpr-steps=2147483647)
    else()
        target_compile_options(${target} PRIVATE -O3 -march=native -fconstexpr-ops-limit=2147483647)
    endif()
endfunction()
