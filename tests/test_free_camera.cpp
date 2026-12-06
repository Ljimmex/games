#include "ski_scene/free_camera.hpp"
#include <catch2/catch_test_macros.hpp>
#include <glm/geometric.hpp>
#include <glm/ext/matrix_transform.hpp>

using ski::scene::FreeCamera;
using ski::platform::InputState;

TEST_CASE("Free flight has constant speed on diagonals", "[scene]") {
    FreeCamera camera;
    InputState input;
    input.key_w = input.key_d = true;
    camera.update(input, 0.25f);

    const glm::vec3 origin_in_view = camera.view() * glm::vec4(0, 0, 0, 1);
    REQUIRE(origin_in_view.x < 0.f);
    REQUIRE(origin_in_view.z > -5.f);
    REQUIRE(std::abs(glm::distance(origin_in_view, glm::vec3(0, 0, -5)) - 5.f) < 1e-5f);
}

TEST_CASE("Mouse look consumes displacement once and keeps the pitch finite", "[scene]") {
    FreeCamera camera;
    const auto initial = camera.view();
    InputState input;
    input.mouse_dx = 100;
    input.mouse_dy = 100000;
    camera.update(input, 0.f);
    REQUIRE(camera.view() == initial);

    input.mouse_right = true;
    camera.update(input, 0.f);
    const auto rotated = camera.view();
    REQUIRE(rotated != initial);
    REQUIRE(std::abs(glm::determinant(rotated) - 1.f) < 1e-5f);

    camera.update({}, 0.1f);
    REQUIRE(camera.view() == rotated);
}
