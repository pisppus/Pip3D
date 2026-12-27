get_filename_component(BAKE_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(BAKE_DIR "${BAKE_COMMON_DIR}/.." ABSOLUTE)
include("${BAKE_DIR}/../../Simulator/Source/Host/Host.cmake")

set(BAKE_APP "" CACHE FILEPATH "The app the baker compiles: a .cpp with app_main that builds the scene and calls the baker")
if(NOT EXISTS "${BAKE_APP}")
    message(FATAL_ERROR "BAKE_APP: '${BAKE_APP}' is not a file")
endif()
get_filename_component(BAKE_APP_NAME "${BAKE_APP}" NAME_WE)

set(BAKE_SHARED_SOURCES
    ${BAKE_COMMON_DIR}/Entry.cpp
    ${BAKE_COMMON_DIR}/Image.cpp
    ${BAKE_COMMON_DIR}/Bvh.cpp
    ${BAKE_COMMON_DIR}/Scene/Collect.cpp
    ${BAKE_COMMON_DIR}/Tracer/Gpu.cpp
    ${BAKE_COMMON_DIR}/Tracer/Tracer.cpp
)

function(bake_add_tool tool outDir)
    add_executable(${tool})
    pip3d_host(${tool} "${BAKE_APP}" OFF)
    target_sources(${tool} PRIVATE ${BAKE_SHARED_SOURCES} ${ARGN})
    target_compile_definitions(${tool} PRIVATE PIP3D_BAKE_APP_NAME="${BAKE_APP_NAME}")
    target_include_directories(${tool} PRIVATE "${BAKE_DIR}" "${BAKE_DIR}/external/vulkan/include")
    target_link_libraries(${tool} PRIVATE ${CMAKE_DL_LIBS})
    set_target_properties(${tool} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${outDir}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${outDir}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${outDir}"
    )
    if(WIN32)
        target_link_libraries(${tool} PRIVATE kernel32 user32)
    endif()
endfunction()
