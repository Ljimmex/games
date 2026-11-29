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

# --- full engine (Vulkan + all rendering deps, built on top of platform) ---
add_library(ski_engine STATIC
    src/engine_stub.cpp
)
add_library(ski::engine ALIAS ski_engine)

target_include_directories(ski_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${Stb_INCLUDE_DIR}
        ${MINIAUDIO_INCLUDE_DIRS}
)
target_link_libraries(ski_engine
    PUBLIC
        ski::platform
        Vulkan::Headers
        Vulkan::Vulkan
        GPUOpen::VulkanMemoryAllocator
    PRIVATE
        fastgltf::fastgltf
        imgui::imgui
)
ski_apply_project_options(ski_engine)
