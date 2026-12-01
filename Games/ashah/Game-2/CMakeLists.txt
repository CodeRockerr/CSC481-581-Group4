add_executable(midnight_city main.cpp Race.cpp RaceView.cpp RaceNetwork.cpp)
target_link_libraries(midnight_city PRIVATE engine)

set(midnight_assets
    assets/button.png
    assets/car.png
    assets/circuit.png
    assets/road_barricade.png
    assets/service_van.png
    assets/street_sweeper.png
    assets/title.png
)
add_custom_target(midnight_city_assets
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/midnight_city_assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${midnight_assets} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/midnight_city_assets"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_dependencies(midnight_city midnight_city_assets)

add_executable(midnight_city_server server.cpp RaceNetwork.cpp ${PROJECT_SOURCE_DIR}/Engine/src/Server.cpp)
target_link_libraries(midnight_city_server PRIVATE engine)
