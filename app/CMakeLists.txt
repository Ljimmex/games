find_package(imgui CONFIG REQUIRED)
find_package(Stb REQUIRED)
add_executable(skoki_app
    main.cpp
    jump_graphs.cpp
)

target_link_libraries(skoki_app
    PRIVATE
        ski::engine
        ski::render
        ski::platform
        ski::sim
        imgui::imgui
)

target_include_directories(skoki_app PRIVATE ${Stb_INCLUDE_DIR})
ski_apply_project_options(skoki_app)

foreach(hill test_hill training_hill zakopane)
    file(GENERATE OUTPUT "$<TARGET_FILE_DIR:skoki_app>/hills/${hill}.json"
        INPUT "${PROJECT_SOURCE_DIR}/data/hills/${hill}.json")
endforeach()
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:skoki_app>/hills/environments/zakopane-winter.json"
    INPUT "${PROJECT_SOURCE_DIR}/data/hills/environments/zakopane-winter.json")
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:skoki_app>/hills/environments/test-winter.json"
    INPUT "${PROJECT_SOURCE_DIR}/data/hills/environments/test-winter.json")
configure_file("${PROJECT_SOURCE_DIR}/data/hills/environments/zakopane-v14.glb"
               "${CMAKE_CURRENT_BINARY_DIR}/hills/environments/zakopane-v14.glb" COPYONLY)

configure_file("${PROJECT_SOURCE_DIR}/data/hills/environments/krokiew-dem.png"
               "${CMAKE_CURRENT_BINARY_DIR}/hills/environments/krokiew-dem.png" COPYONLY)

configure_file("${PROJECT_SOURCE_DIR}/data/models/jumper.glb" "${CMAKE_CURRENT_BINARY_DIR}/models/jumper.glb" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/data/assets/nordleap-logo.png" "${CMAKE_CURRENT_BINARY_DIR}/assets/nordleap-logo.png" COPYONLY)
