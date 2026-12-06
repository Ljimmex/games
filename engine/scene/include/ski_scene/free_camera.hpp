#pragma once

#include "ski_platform/input.hpp"
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace ski::scene {
class FreeCamera {
public:
    FreeCamera() = default;
    FreeCamera(glm::vec3 position, glm::vec3 target) : position_(position) {
        const auto delta = target - position;
        yaw_ = std::atan2(delta.x, -delta.z);
        pitch_ = std::atan2(delta.y, std::hypot(delta.x, delta.z));
    }

    void update(const platform::InputState& input, float dt) {
        if (input.mouse_right) {
            yaw_ += input.mouse_dx * 0.0025f;
            pitch_ = std::clamp(pitch_ - input.mouse_dy * 0.0025f, -1.55f, 1.55f);
        }
        const auto front = forward();
        const auto right = glm::normalize(glm::cross(front, up_));
        const auto motion = front * float(input.key_w - input.key_s)
                          + right * float(input.key_d - input.key_a)
                          + up_ * float(input.key_space - input.key_ctrl);
        if (glm::dot(motion, motion) > 0.f)
            position_ += glm::normalize(motion) * (20.f * dt);
    }

    [[nodiscard]] glm::mat4 view() const {
        return glm::lookAtRH(position_, position_ + forward(), up_);
    }

private:
    [[nodiscard]] glm::vec3 forward() const {
        return {std::sin(yaw_) * std::cos(pitch_), std::sin(pitch_),
                -std::cos(yaw_) * std::cos(pitch_)};
    }
    const glm::vec3 up_{0, 1, 0};
    glm::vec3 position_{0, 0, 5};
    float yaw_ = 0.f;
    float pitch_ = 0.f;
};
} // namespace ski::scene
