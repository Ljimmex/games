find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(VulkanHeaders CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(fastgltf CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIRS "miniaudio.h" REQUIRED)

# --- platform sub-library (SDL3, no Vulkan linkage yet) ---
add_library(ski_platform STATIC
    platform/src/window.cpp
    platform/src/app_loop.cpp
)
add_library(ski::platform ALIAS ski_platform)

target_include_directories(ski_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/include
)
target_link_libraries(ski_platform
    PUBLIC
        SDL3::SDL3
        ski::sim
)
ski_apply_project_options(ski_platform)

# --- render sub-library (Vulkan + VMA) ---
add_library(ski_render STATIC
    render/src/vk_context.cpp
    render/src/swapchain.cpp
    render/src/renderer.cpp
    render/src/shadow.cpp
    render/src/pipeline.cpp
    render/src/render_mesh.cpp
    render/src/vma.cpp
)
add_library(ski::render ALIAS ski_render)

# SPIR-V headers generated at build time by cmake/SkiShaders.cmake
add_dependencies(ski_render ski_shaders)

target_include_directories(ski_render
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/render/include
    PRIVATE
        ${Stb_INCLUDE_DIR}
        ${SKI_SHADER_INCLUDE_DIR}
)
target_link_libraries(ski_render
    PUBLIC
        ski::platform
        Vulkan::Vulkan
        Vulkan::Headers
        GPUOpen::VulkanMemoryAllocator
    PRIVATE
        fastgltf::fastgltf
        imgui::imgui
)
ski_apply_project_options(ski_render)

add_library(ski_scene STATIC
    scene/src/hill_scene.cpp
    scene/src/hill_props.cpp
    scene/src/winter_venue.cpp
    scene/src/gate_terrace.cpp
    scene/src/jumper.cpp
    scene/src/jumper_asset.cpp
    scene/src/hill_lines.cpp
    scene/src/landscape.cpp
    scene/src/hill_environment.cpp
)
add_library(ski::scene ALIAS ski_scene)
target_include_directories(ski_scene PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/scene/include
    ${CMAKE_CURRENT_SOURCE_DIR}/render/include
)
target_include_directories(ski_scene PRIVATE ${Stb_INCLUDE_DIR})
target_link_libraries(ski_scene PUBLIC ski::sim PRIVATE fastgltf::fastgltf)
ski_apply_project_options(ski_scene)

# --- full engine (aggregates platform + render + audio) ---
add_library(ski_engine STATIC
    src/engine_stub.cpp
)
add_library(ski::engine ALIAS ski_engine)

target_include_directories(ski_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${MINIAUDIO_INCLUDE_DIRS}
)
target_link_libraries(ski_engine
    PUBLIC
        ski::render
        ski::scene
)
ski_apply_project_options(ski_engine)
