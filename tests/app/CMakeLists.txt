 add_executable(app_test layout_test.cpp frame_clock_test.cpp)
 target_link_libraries(app_test PRIVATE pc2_app GTest::gtest_main)
gtest_discover_tests(app_test)
