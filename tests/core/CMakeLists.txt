add_executable(pc2_core_tests core_test.cpp)
target_link_libraries(pc2_core_tests PRIVATE pc2_core GTest::gtest_main)
gtest_discover_tests(pc2_core_tests TEST_PREFIX core.)
