set(srcs
    "Core/Jobs.cpp"
    "Core/Logging.cpp"
    "Debug/Gizmos.cpp"

    "Geometry/Mesh.cpp"
    "Geometry/Builder.cpp"
    "Scene/Graph/Nodes.cpp"
    "Scene/Skeleton/Skeleton.cpp"
    "Scene/Skeleton/Skin.cpp"
    "Scene/Skeleton/Rig.cpp"
    "Scene/Character/Character.cpp"
    "Scene/Character/Ragdoll.cpp"

    "Physics/Body/Body.cpp"
    "Physics/Body/Hull.cpp"
    "Physics/Collision/Collide.cpp"
    "Physics/Collision/Sat.cpp"
    "Physics/Collision/Query.cpp"
    "Physics/Debris/Debris.cpp"
    "Physics/Rope/Rope.cpp"
    "Physics/Solver/Solver.cpp"
    "Physics/Solver/Step.cpp"
    "Physics/World.cpp"

    "Rendering/Renderer.cpp"
    "Rendering/Band.cpp"
    "Rendering/Queue.cpp"
    "Rendering/Sprites/Sprites.cpp"
    "Rendering/Decals/Decals.cpp"
    "Rendering/Decals/Paint.cpp"
    "Rendering/Decals/Maps.cpp"

    "Rendering/Mesh/Draw.cpp"
    "Rendering/Mesh/Chunk/Pool.cpp"
    "Rendering/Mesh/Chunk/Prepare.cpp"
    "Rendering/Mesh/Lit/Cache.cpp"
    "Rendering/Mesh/Lit/Eval.cpp"
    "Rendering/Mesh/Face/Fast.cpp"
    "Rendering/Mesh/Face/Reflect.cpp"
    "Rendering/Mesh/Face/Full.cpp"

    "Rendering/Rasterizer/Disc.cpp"
    "Rendering/Rasterizer/Solid.cpp"
    "Rendering/Rasterizer/Gouraud.cpp"
    "Rendering/Rasterizer/Phong.cpp"
    "Rendering/Rasterizer/Textured/Fill.cpp"
    "Rendering/Rasterizer/Textured/Persp.cpp"
    "Rendering/Rasterizer/Textured/FillEnv.cpp"

    "Rendering/Lighting/Shading/Shading.cpp"
    "Rendering/Lighting/Lamps/Setup.cpp"
    "Rendering/Lighting/Lamps/Rows.cpp"
    "Rendering/Lighting/Lamps/Grid.cpp"
    "Rendering/Lighting/Lamps/Api.cpp"
    "Rendering/Lighting/Gloss/Gloss.cpp"
    "Rendering/Lighting/Gloss/Rows.cpp"
    "Rendering/Lighting/Shafts/Setup.cpp"
    "Rendering/Lighting/Shafts/Grid.cpp"
    "Rendering/Lighting/Shafts/Api.cpp"
    "Rendering/Lighting/Shadow/Blob.cpp"
    "Rendering/Lighting/Shadow/Shadow.cpp"
    "Rendering/Lighting/Shadow/Build.cpp"
    "Rendering/Lighting/Shadow/Api.cpp"
    "Rendering/Lighting/Shadow/Rows.cpp"

    "Rendering/Environment/Sky.cpp"
    "Rendering/Environment/EnvMap.cpp"
    "Rendering/Environment/TimeOfDay.cpp"
    "Rendering/Environment/Weather.cpp"
    "Rendering/Environment/Water/Water.cpp"
    "Rendering/Environment/Water/Rows.cpp"
    "Rendering/Environment/Water/Underwater.cpp"
    "Rendering/Environment/Water/Splash.cpp"

    "Rendering/Effects/FX/Glow/Glow.cpp"
    "Rendering/Effects/FX/Glow/Lamps.cpp"
    "Rendering/Effects/FX/LensFlare.cpp"
    "Rendering/Effects/FX/Particles/Simulation.cpp"
    "Rendering/Effects/FX/Particles/Draw.cpp"

    "Rendering/Effects/Post/Exposure.cpp"
    "Rendering/Effects/Post/MLAA/MLAA.cpp"
    "Rendering/Effects/Post/MLAA/Horizontal.cpp"
    "Rendering/Effects/Post/MLAA/Vertical.cpp"
    "Rendering/Effects/Post/Bloom/Bloom.cpp"
    "Rendering/Effects/Post/Bloom/Passes.cpp"
    "Rendering/Effects/Post/ColorGrade.cpp"
    "Rendering/Effects/Post/Post.cpp"
    "Rendering/Effects/Post/Aberration.cpp"
    "Rendering/Effects/Post/Vignette.cpp"

    "Rendering/UI/Hud.cpp"
    "Rendering/UI/Text.cpp"

)

idf_build_get_property(PIP3D_TARGET_ARCH IDF_TARGET_ARCH)
if(NOT PIP3D_TARGET_ARCH)
    if(IDF_TARGET STREQUAL "esp32" OR
       IDF_TARGET STREQUAL "esp32s2" OR
       IDF_TARGET STREQUAL "esp32s3")
        set(PIP3D_TARGET_ARCH "xtensa")
    else()
        set(PIP3D_TARGET_ARCH "riscv")
    endif()
endif()

if(PIP3D_TARGET_ARCH STREQUAL "xtensa")
    list(APPEND srcs
        "Rendering/Simd/Common/Blob.S"
        "Rendering/Simd/Common/Disc.S"
        "Rendering/Simd/Common/Pixels.S"
        "Rendering/Simd/Effects/Bloom.S"
        "Rendering/Simd/Effects/Glyph.S"
        "Rendering/Simd/Effects/MLAA.S"
        "Rendering/Simd/Effects/Post.S"
        "Rendering/Simd/Environment/Clouds.S"
        "Rendering/Simd/Environment/Water.S"
        "Rendering/Simd/Lighting/Gloss.S"
        "Rendering/Simd/Lighting/Lamps.S"
        "Rendering/Simd/Lighting/Shafts.S"
        "Rendering/Simd/Mesh/Light.S"
        "Rendering/Simd/Mesh/Project.S"
        "Rendering/Simd/Rasterizer/Decal.S"
        "Rendering/Simd/Rasterizer/Gouraud.S"
        "Rendering/Simd/Rasterizer/Persp.S"
        "Rendering/Simd/Rasterizer/Phong.S"
        "Rendering/Simd/Rasterizer/Solid.S"
        "Rendering/Simd/Rasterizer/Sprite.S"
        "Rendering/Simd/Rasterizer/Texture.S"
        "Rendering/Simd/Rasterizer/TextureCut.S"
        "Rendering/Simd/Rasterizer/TextureLit.S"
        "Rendering/Simd/Rasterizer/Triangle.S"
        "Rendering/Simd/Rasterizer/TriangleCut.S"
    )
    message(STATUS "Pip3D: enabling Xtensa SIMD backend for ${IDF_TARGET}")
else()
    message(STATUS "Pip3D: Xtensa SIMD backend disabled for ${IDF_TARGET} (${PIP3D_TARGET_ARCH})")
endif()

idf_component_register(
    SRCS "${srcs}"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_timer
        esp_hw_support
        esp_rom
        freertos
        vfs
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -O3
    -funroll-loops
    -fno-math-errno
    -fno-trapping-math
    -ffp-contract=fast
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++2b>
)

if(PIP3D_TARGET_ARCH STREQUAL "xtensa")
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -mtext-section-literals
    )
endif()

set(PIP3D_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
if(EXISTS "${PIP3D_PROJECT_ROOT}/Tools/Utils/Prebuild.py")
    set(_pip3d_python "${PYTHON}")
    if(NOT _pip3d_python)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(_pip3d_python "${Python3_EXECUTABLE}")
    endif()
    add_custom_target(pip3d_assets
        COMMAND ${_pip3d_python} "${PIP3D_PROJECT_ROOT}/Tools/Utils/Prebuild.py"
        WORKING_DIRECTORY "${PIP3D_PROJECT_ROOT}"
        COMMENT "Pip3D: converting changed assets"
        VERBATIM
    )
    add_dependencies(${COMPONENT_LIB} pip3d_assets)
endif()
