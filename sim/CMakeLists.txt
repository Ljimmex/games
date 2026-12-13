find_package(glm CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

add_library(ski_sim STATIC
    src/sim_info.cpp
    hill/hill_definition.cpp
    hill/hill_profile.cpp
    hill/hill_contact.cpp
    hill/mesh_data.cpp
    physics/aerodynamics.cpp
    physics/ski_rig.cpp
    physics/jump_sim.cpp
    physics/wind.cpp
    physics/jump_run.cpp
    physics/replay.cpp
    physics/physics_profile.cpp
    physics/telemetry.cpp
)

add_library(ski::sim ALIAS ski_sim)

target_include_directories(ski_sim
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/hill/include
    ${CMAKE_CURRENT_SOURCE_DIR}/physics/include
)

target_link_libraries(ski_sim
    PUBLIC
        glm::glm
        nlohmann_json::nlohmann_json
        unofficial::sqlite3::sqlite3
)

ski_apply_project_options(ski_sim)
