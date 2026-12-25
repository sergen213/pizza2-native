add_executable(test_save_format test_save_format.cpp)
target_link_libraries(test_save_format PRIVATE pc2_game GTest::gtest_main)
gtest_discover_tests(test_save_format)
add_executable(test_time test_time.cpp)
target_link_libraries(test_time PRIVATE pc2_game GTest::gtest_main)
gtest_discover_tests(test_time)

# Runs the real game without a window; skipped unless PC2_GAME_DIR names an installation. One session per process.
add_executable(test_live_game test_live_game.cpp)
target_link_libraries(test_live_game PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_live_game PROPERTIES TIMEOUT 120 LABELS "live" RUN_SERIAL TRUE)

# Plays long games; long_play.py runs many of them.
add_executable(long_play long_play.cpp)
target_link_libraries(long_play PRIVATE pc2_app)
add_test(NAME LongPlay.FreeGame COMMAND long_play - --days 1 --every 8 --headquarters 6 --rivals 3 --seed 3)
add_test(NAME LongPlay.TwoMissions COMMAND long_play - --mission 0 --missions 2 --days 1 --user owner --every 12 --end win)
add_test(NAME LongPlay.LostMission COMMAND long_play - --mission 1 --days 1 --user none --end lose)
set_tests_properties(LongPlay.FreeGame LongPlay.TwoMissions LongPlay.LostMission PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS "live" RUN_SERIAL TRUE)

add_executable(test_without_program test_without_program.cpp)
target_link_libraries(test_without_program PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_without_program PROPERTIES TIMEOUT 400 LABELS "live" RUN_SERIAL TRUE)
