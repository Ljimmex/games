add_executable(skoki_app
    main.cpp
)

target_link_libraries(skoki_app
    PRIVATE
        ski::engine
        ski::render
        ski::platform
        ski::sim
)

ski_apply_project_options(skoki_app)
