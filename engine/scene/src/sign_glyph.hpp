#pragma once
#include <array>

namespace ski::scene::detail {
// 3 x 5 pixel glyphs used by the distance boards. Each row holds three bits,
// most significant bit on the left.
inline std::array<unsigned, 5> glyph(char c) {
    switch (c) {
    case '0': return {0b111, 0b101, 0b101, 0b101, 0b111};
    case '1': return {0b010, 0b110, 0b010, 0b010, 0b111};
    case '2': return {0b111, 0b001, 0b111, 0b100, 0b111};
    case '3': return {0b111, 0b001, 0b111, 0b001, 0b111};
    case '4': return {0b101, 0b101, 0b111, 0b001, 0b001};
    case '5': return {0b111, 0b100, 0b111, 0b001, 0b111};
    case '6': return {0b111, 0b100, 0b111, 0b101, 0b111};
    case '7': return {0b111, 0b001, 0b001, 0b001, 0b001};
    case '8': return {0b111, 0b101, 0b111, 0b101, 0b111};
    case '9': return {0b111, 0b101, 0b111, 0b001, 0b111};
    case 'K': return {0b101, 0b101, 0b110, 0b101, 0b101};
    case 'H': return {0b101, 0b101, 0b111, 0b101, 0b101};
    case 'S': return {0b011, 0b100, 0b010, 0b001, 0b110};
    case 'A': return {0b010, 0b101, 0b111, 0b101, 0b101};
    case 'E': return {0b111, 0b100, 0b110, 0b100, 0b111};
    case 'N': return {0b101, 0b111, 0b111, 0b101, 0b101};
    case 'O': return {0b111, 0b101, 0b101, 0b101, 0b111};
    case 'P': return {0b111, 0b101, 0b111, 0b100, 0b100};
    case 'T': return {0b111, 0b010, 0b010, 0b010, 0b010};
    case 'Z': return {0b111, 0b001, 0b010, 0b100, 0b111};
    default: return {0, 0, 0, 0, 0};
    }
}

} // namespace ski::scene::detail
