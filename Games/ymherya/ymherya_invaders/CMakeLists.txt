# Space Invaders (Milestone 5). Uses the pooled GameObjectManager and the input chord.
add_executable(ymherya_invaders main.cpp)
target_link_libraries(ymherya_invaders PRIVATE engine)

if(BUILD_TESTING)
    add_executable(ymherya_invaders_test InvadersTest.cpp)
    target_link_libraries(ymherya_invaders_test PRIVATE engine)
    add_test(NAME ymherya_invaders_test COMMAND ymherya_invaders_test)
    set_tests_properties(ymherya_invaders_test PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software"
        TIMEOUT 15
    )
endif()