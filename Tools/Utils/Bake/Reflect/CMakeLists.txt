cmake_minimum_required(VERSION 3.20)
set(ENV{VSLANG} "1033")
project(pip3d_bake_reflect CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/../Common/Bake.cmake")

bake_add_tool(reflect "${CMAKE_BINARY_DIR}"
    Capture.cpp
    Export.cpp
    Plan.cpp
    Run.cpp
    Trace.cpp
)

target_compile_definitions(reflect PRIVATE PIP3D_REFLECT=1)
