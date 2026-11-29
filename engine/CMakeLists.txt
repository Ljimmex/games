find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
find_package(VulkanHeaders CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(fastgltf CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(MINIAUDIO_INCLUDE_DIRS "miniaudio.h" REQUIRED)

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
        ski::sim
        SDL3::SDL3
        Vulkan::Headers
        Vulkan::Vulkan
        GPUOpen::VulkanMemoryAllocator
    PRIVATE
        fastgltf::fastgltf
        imgui::imgui
)

ski_apply_project_options(ski_engine)
