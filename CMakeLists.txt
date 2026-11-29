cmake_minimum_required(VERSION 3.25)

project(skoki_narciarskie
    VERSION 0.1.0
    DESCRIPTION "Independent ski jumping simulator (season 2026/2027)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SKI_BUILD_ENGINE "Build SDL3/Vulkan 3D engine and desktop application" ON)
option(SKI_BUILD_TESTS "Build Catch2 unit and integration tests" ON)
option(SKI_ENABLE_SANITIZERS "Enable ASan/UBSan on supported compilers in Debug" OFF)

function(ski_apply_project_options target_name)
    target_compile_features(${target_name} PUBLIC cxx_std_20)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(SKI_ENABLE_SANITIZERS AND CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT MSVC)
        target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

# Headless simulation library (never links Vulkan or SDL)
add_subdirectory(sim)

if(SKI_BUILD_ENGINE)
    include(cmake/SkiShaders.cmake)
    add_subdirectory(engine)
    add_subdirectory(app)
    add_subdirectory(tools)
endif()

if(SKI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
