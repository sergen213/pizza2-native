add_executable(test_sim test_sim.cpp)
target_link_libraries(test_sim PRIVATE pc2_sim GTest::gtest_main)
gtest_discover_tests(test_sim)

# Runs original and native functions with the same inputs; skipped unless PC2_GAME_DIR names an installation.
add_executable(test_port test_port.cpp)
target_include_directories(test_port PRIVATE ${CMAKE_SOURCE_DIR}/tests/game)
target_link_libraries(test_port PRIVATE pc2_app GTest::gtest)
gtest_discover_tests(test_port PROPERTIES TIMEOUT 180 LABELS "live" RUN_SERIAL TRUE)
