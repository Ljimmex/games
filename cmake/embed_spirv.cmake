if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT OR NOT DEFINED SYMBOL)
    message(FATAL_ERROR "embed_spirv: INPUT, OUTPUT and SYMBOL are required")
endif()

file(READ "${INPUT}" hex HEX)
string(LENGTH "${hex}" hex_length)

if(hex_length EQUAL 0)
    message(FATAL_ERROR "embed_spirv: '${INPUT}' is empty")
endif()

math(EXPR byte_count "${hex_length} / 2")
math(EXPR remainder "${byte_count} % 4")
if(NOT remainder EQUAL 0)
    message(FATAL_ERROR "embed_spirv: '${INPUT}' is not a whole number of 32-bit words")
endif()

# glslc/glslang emit little-endian SPIR-V. Store native uint32_t words for Vulkan.
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1u, " words "${hex}")
file(WRITE "${OUTPUT}"
    "#pragma once\n#include <cstdint>\nnamespace ski::render::shaders {\n"
    "inline constexpr std::uint32_t ${SYMBOL}[] = {${words}};\n}\n")
