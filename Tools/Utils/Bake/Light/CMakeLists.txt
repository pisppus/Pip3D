cmake_minimum_required(VERSION 3.20)
set(ENV{VSLANG} "1033")
project(pip3d_bake_light CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../Common/Bake.cmake")

bake_add_tool(bake "${CMAKE_BINARY_DIR}"
    Core/Config.cpp
    Core/Run.cpp
    Encode/Header.cpp
    Encode/Pack.cpp
    Encode/Texture.cpp
    Geometry/Unwrap.cpp
    Bake/Paint.cpp
    Bake/Probes.cpp
)

target_compile_definitions(bake PRIVATE PIP3D_BAKE=1)
