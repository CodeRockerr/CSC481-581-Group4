add_library(cape_clash_rules Match.cpp)
target_link_libraries(cape_clash_rules PUBLIC engine)
target_include_directories(cape_clash_rules PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cape_clash main.cpp View.cpp Online.cpp)
target_link_libraries(cape_clash PRIVATE cape_clash_rules)

add_executable(cape_clash_server server.cpp Host.cpp Online.cpp ${PROJECT_SOURCE_DIR}/Engine/src/Server.cpp)
target_link_libraries(cape_clash_server PRIVATE cape_clash_rules)

file(GLOB cape_assets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
add_custom_target(cape_clash_assets
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/cape_clash_assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${cape_assets} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/cape_clash_assets")
add_dependencies(cape_clash cape_clash_assets)

if(BUILD_TESTING)
    add_executable(cape_clash_test
        CapeTest.cpp View.cpp Online.cpp Host.cpp ${PROJECT_SOURCE_DIR}/Engine/src/Server.cpp)
    target_link_libraries(cape_clash_test PRIVATE cape_clash_rules)
    add_dependencies(cape_clash_test cape_clash_assets)
    add_test(NAME cape_clash_solo_test COMMAND cape_clash_test solo)
    add_test(NAME cape_clash_network_test COMMAND cape_clash_test network)
    set_tests_properties(cape_clash_solo_test cape_clash_network_test PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
        TIMEOUT 30)
    set_tests_properties(cape_clash_network_test PROPERTIES RUN_SERIAL TRUE)
endif()
