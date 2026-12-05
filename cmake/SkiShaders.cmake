# Compiles GLSL shaders to SPIR-V and embeds them as C++ headers (VK-04).
#
# Defines:
#   ski_shaders             custom target producing every generated header
#   SKI_SHADER_INCLUDE_DIR  include dir containing the generated headers
#
# Prefers glslc (Vulkan SDK); falls back to glslangValidator (glslang-tools).

find_program(SKI_GLSLC
    NAMES glslc glslc.exe
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/bin64"
)

find_program(SKI_GLSLANG_VALIDATOR
    NAMES glslangValidator glslangValidator.exe
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/bin64"
)

if(SKI_GLSLC)
    set(SKI_SHADER_COMPILER "${SKI_GLSLC}")
    set(SKI_SHADER_COMPILER_FLAGS --target-env=vulkan1.3 -O)
    message(STATUS "Shaders: using glslc (${SKI_GLSLC})")
elseif(SKI_GLSLANG_VALIDATOR)
    set(SKI_SHADER_COMPILER "${SKI_GLSLANG_VALIDATOR}")
    set(SKI_SHADER_COMPILER_FLAGS -V --target-env vulkan1.3)
    message(STATUS "Shaders: using glslangValidator (${SKI_GLSLANG_VALIDATOR})")
else()
    message(FATAL_ERROR
        "No GLSL compiler found (VULKAN_SDK=$ENV{VULKAN_SDK}). Install the Vulkan SDK "
        "or the 'glslc' / 'glslang-tools' package so VK-04 shaders can be built.")
endif()

set(SKI_SHADER_INCLUDE_DIR "${CMAKE_BINARY_DIR}/shaders"
    CACHE INTERNAL "Directory with generated SPIR-V headers")
file(MAKE_DIRECTORY "${SKI_SHADER_INCLUDE_DIR}")

set(SKI_SHADER_SOURCES
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/athlete.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/athlete_shadow.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/hill.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/hill.frag"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/instance.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/shadow.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/shadow_instance.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/sky.vert"
    "${CMAKE_SOURCE_DIR}/engine/render/shaders/sky.frag"
)

set(ski_shader_headers "")

foreach(shader IN LISTS SKI_SHADER_SOURCES)
    get_filename_component(shader_name "${shader}" NAME)
    string(REPLACE "." "_" shader_symbol "${shader_name}")
    set(symbol "k_${shader_symbol}_spv")

    set(spv "${SKI_SHADER_INCLUDE_DIR}/${shader_name}.spv")
    set(header "${SKI_SHADER_INCLUDE_DIR}/${shader_name}.spv.hpp")

    add_custom_command(
        OUTPUT "${spv}"
        COMMAND "${SKI_SHADER_COMPILER}" ${SKI_SHADER_COMPILER_FLAGS} "${shader}" -o "${spv}"
        DEPENDS "${shader}" "${CMAKE_SOURCE_DIR}/engine/render/shaders/frame.glsl"
                "${CMAKE_SOURCE_DIR}/engine/render/shaders/athlete_skin.glsl"
        COMMENT "Compiling ${shader_name} -> SPIR-V"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${header}"
        COMMAND ${CMAKE_COMMAND}
            "-DINPUT=${spv}"
            "-DOUTPUT=${header}"
            "-DSYMBOL=${symbol}"
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_spirv.cmake"
        DEPENDS "${spv}" "${CMAKE_SOURCE_DIR}/cmake/embed_spirv.cmake"
        COMMENT "Embedding ${shader_name}.spv as ${symbol}"
        VERBATIM
    )

    list(APPEND ski_shader_headers "${header}")
endforeach()

add_custom_target(ski_shaders DEPENDS ${ski_shader_headers})
