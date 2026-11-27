add_executable(skaveti_game main.cpp)
target_link_libraries(skaveti_game PRIVATE engine)

add_executable(skaveti_server server.cpp ${CMAKE_SOURCE_DIR}/Engine/src/Server.cpp)
target_include_directories(skaveti_server PRIVATE ${CMAKE_SOURCE_DIR}/Engine/include)
target_link_libraries(skaveti_server PRIVATE engine)

# --- Milestone 5: two more games on the same engine, both using the pooled object manager ---
add_executable(skaveti_invaders SpaceInvaders/main.cpp)
target_include_directories(skaveti_invaders PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(skaveti_invaders PRIVATE engine)

add_executable(skaveti_breaker BrickBreaker/main.cpp)
target_include_directories(skaveti_breaker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(skaveti_breaker PRIVATE engine)

if(BUILD_TESTING)
    # Scripted full playthroughs: play, finish, restart, lose, restart. No window needed.
    add_test(NAME skaveti_invaders_test COMMAND skaveti_invaders --verify)
    add_test(NAME skaveti_breaker_test COMMAND skaveti_breaker --verify)
    set_tests_properties(skaveti_invaders_test skaveti_breaker_test PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
        TIMEOUT 120
    )
endif()
