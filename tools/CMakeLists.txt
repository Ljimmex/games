add_executable(ski_jump_cli
    jump_cli.cpp
)
target_link_libraries(ski_jump_cli PRIVATE ski::sim)
ski_apply_project_options(ski_jump_cli)
