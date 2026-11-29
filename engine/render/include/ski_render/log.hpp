#pragma once

// Minimal render-layer logger (VK-03). Keeps a single "[VK]" prefix scheme so
// frame/sync messages are easy to grep in CLI evidence.

#include <iostream>
#include <string>

namespace ski::render::log {

inline void info(const std::string& message) {
    std::cout << "[VK] " << message << '\n';
}

inline void warn(const std::string& message) {
    std::cerr << "[VK WARN] " << message << '\n';
}

inline void error(const std::string& message) {
    std::cerr << "[VK ERROR] " << message << '\n';
}

} // namespace ski::render::log
