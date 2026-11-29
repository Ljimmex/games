find_package(Catch2 3 CONFIG REQUIRED)

add_executable(ski_sim_tests
    test_ski_sim.cpp
)

target_link_libraries(ski_sim_tests
    PRIVATE
        ski::sim
        Catch2::Catch2WithMain
)

ski_apply_project_options(ski_sim_tests)

add_test(NAME ski_sim_tests COMMAND ski_sim_tests)
