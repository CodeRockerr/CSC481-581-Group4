add_executable(midnight_city main.cpp Race.cpp RaceView.cpp)
target_link_libraries(midnight_city PRIVATE engine)

set(midnight_assets
    assets/button.png
    assets/car.png
    assets/circuit.png
    assets/title.png
)
add_custom_target(midnight_city_assets
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/midnight_city_assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${midnight_assets} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/midnight_city_assets"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_dependencies(midnight_city midnight_city_assets)
