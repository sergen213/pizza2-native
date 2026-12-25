add_executable(widescreen_test layout_test.cpp)
target_link_libraries(widescreen_test PRIVATE pc2_game GTest::gtest_main)
gtest_discover_tests(widescreen_test TEST_PREFIX widescreen.)

# Plays the user's own game without a window; skipped unless PC2_GAME_DIR is set. The complete matrix (all widths and
# cities, long random sessions) is started by hand: live.py --help
add_executable(widescreen_driver driver.cpp)
target_link_libraries(widescreen_driver PRIVATE pc2_app)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME widescreen.live COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live.py --driver $<TARGET_FILE:widescreen_driver> --widths 1066 --only layout,windows,campaign,cities)
    add_test(NAME widescreen.without_program COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live.py --driver $<TARGET_FILE:widescreen_driver> --widths 1066 --only layout,pizza,windows,campaign,rooms --without-program)
    set_tests_properties(widescreen.live widescreen.without_program PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    if(CMAKE_CXX_FLAGS MATCHES "-fsanitize")    # plays for about ten minutes, or longer: sanitize.py --help
        add_test(NAME widescreen.sanitized COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sanitize.py --driver $<TARGET_FILE:widescreen_driver> --out ${CMAKE_CURRENT_BINARY_DIR}/sanitized --minutes 2)
        set_tests_properties(widescreen.sanitized PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 3600 RUN_SERIAL TRUE)
    endif()
endif()
