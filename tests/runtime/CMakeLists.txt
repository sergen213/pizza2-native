add_executable(test_runtime test_runtime.cpp)
target_link_libraries(test_runtime PRIVATE pc2_runtime GTest::gtest_main)
gtest_discover_tests(test_runtime)
