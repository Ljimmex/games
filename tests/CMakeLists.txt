find_package(Catch2 3 CONFIG REQUIRED)

add_executable(ski_sim_tests
    test_ski_sim.cpp
    test_hill_definition.cpp
    test_hill_profile.cpp
    test_hill_contact.cpp
    test_hill_mesh.cpp
    test_jump_sim.cpp
    test_jump_run.cpp
    test_joint_dynamics.cpp
    test_aerodynamics.cpp
)

target_link_libraries(ski_sim_tests
    PRIVATE
        ski::sim
        Catch2::Catch2WithMain
)

configure_file(${CMAKE_SOURCE_DIR}/data/hills/test_hill.json test_hill.json COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/data/hills/training_hill.json training_hill.json COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/data/hills/zakopane.json zakopane.json COPYONLY)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/environments)
configure_file(${CMAKE_SOURCE_DIR}/data/hills/environments/zakopane-winter.json environments/zakopane-winter.json COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/data/hills/environments/test-winter.json environments/test-winter.json COPYONLY)
target_compile_definitions(ski_sim_tests PRIVATE
    SKI_ZAKOPANE_HILL="${CMAKE_CURRENT_BINARY_DIR}/zakopane.json"
    SKI_TEST_HILL="${CMAKE_CURRENT_BINARY_DIR}/test_hill.json"
    SKI_TRAINING_HILL="${CMAKE_CURRENT_BINARY_DIR}/training_hill.json"
)

ski_apply_project_options(ski_sim_tests)

add_test(NAME ski_sim_tests COMMAND ski_sim_tests)
add_test(NAME ski_jump_cli_smoke COMMAND ski_jump_cli ${CMAKE_CURRENT_BINARY_DIR}/test_hill.json 144 18)

# Headless tests for render logic that needs only Vulkan *types* (no GPU, no
# loader, no SDL). Built only when the engine (and thus Vulkan headers) is on.
if(SKI_BUILD_ENGINE)
    find_package(VulkanHeaders CONFIG REQUIRED)
    find_package(glm CONFIG REQUIRED)

    add_executable(ski_render_tests
        test_swapchain.cpp
        test_frame_sync.cpp
        test_free_camera.cpp
        test_jump_controls.cpp
        test_hill_scene.cpp
        test_hill_environment.cpp
    )

    target_include_directories(ski_render_tests
        PRIVATE
            ${CMAKE_SOURCE_DIR}/app
            ${CMAKE_SOURCE_DIR}/engine/render/include
            ${CMAKE_SOURCE_DIR}/engine/scene/include
            ${CMAKE_SOURCE_DIR}/engine/platform/include
    )

    target_link_libraries(ski_render_tests
        PRIVATE
            ski::scene
            Vulkan::Headers
            glm::glm
            Catch2::Catch2WithMain
    )

    target_compile_definitions(ski_render_tests PRIVATE
        SKI_JUMPER_MODEL="${PROJECT_SOURCE_DIR}/data/models/jumper.glb"
        SKI_TEST_HILL="${CMAKE_CURRENT_BINARY_DIR}/test_hill.json"
        SKI_ZAKOPANE_HILL="${CMAKE_CURRENT_BINARY_DIR}/zakopane.json")
    ski_apply_project_options(ski_render_tests)

    add_test(NAME ski_render_tests COMMAND ski_render_tests)
endif()

configure_file(${CMAKE_SOURCE_DIR}/data/hills/environments/krokiew-dem.png environments/krokiew-dem.png COPYONLY)
configure_file(${CMAKE_SOURCE_DIR}/data/hills/environments/zakopane-v14.glb environments/zakopane-v14.glb COPYONLY)
