add_executable(test_save_format test_save_format.cpp)
target_link_libraries(test_save_format PRIVATE pc2_game GTest::gtest_main)
gtest_discover_tests(test_save_format)
add_executable(test_system test_system.cpp)
target_link_libraries(test_system PRIVATE pc2_app GTest::gtest_main)
gtest_discover_tests(test_system)

# Runs the real game without a window; skipped unless PC2_GAME_DIR names an installation. One session per process.
add_executable(test_live_game test_live_game.cpp)
target_link_libraries(test_live_game PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_live_game PROPERTIES TIMEOUT 300 LABELS "live")

# Plays long games; long_play.py runs many of them.
add_executable(long_play long_play.cpp)
target_link_libraries(long_play PRIVATE pc2_original pc2_llm)
add_test(NAME LongPlay.FreeGame COMMAND long_play - --days 1 --every 8 --headquarters 6 --rivals 3 --seed 3)
add_test(NAME LongPlay.TwoMissions COMMAND long_play - --mission 0 --missions 2 --days 1 --user owner --every 12 --end win)
add_test(NAME LongPlay.LostMission COMMAND long_play - --mission 1 --days 1 --user none --end lose)
set_tests_properties(LongPlay.FreeGame LongPlay.TwoMissions LongPlay.LostMission PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS "live")

# The same game for two builds: see there.
add_executable(frozen_play frozen_play.cpp)
target_link_libraries(frozen_play PRIVATE pc2_app)

add_executable(test_without_program test_without_program.cpp)
target_link_libraries(test_without_program PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_without_program PROPERTIES TIMEOUT 600 LABELS "live")

add_executable(test_pages_of_the_gone test_pages_of_the_gone.cpp)
target_link_libraries(test_pages_of_the_gone PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_pages_of_the_gone PROPERTIES TIMEOUT 1200 LABELS "live")
# Somebody who plays instead of a computer player.
add_executable(test_rival_mind test_rival_mind.cpp)
target_link_libraries(test_rival_mind PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_rival_mind PROPERTIES TIMEOUT 900 LABELS "live")

# Whole games with the client for language models and a server without a model.
find_package(nlohmann_json REQUIRED)
add_executable(test_llm_game test_llm_game.cpp)
target_link_libraries(test_llm_game PRIVATE pc2_app nlohmann_json::nlohmann_json GTest::gtest)
gtest_discover_tests(test_llm_game PROPERTIES TIMEOUT 900 LABELS "live")
