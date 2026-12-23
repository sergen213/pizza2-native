add_executable(app_test layout_test.cpp)
target_include_directories(app_test PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(app_test PRIVATE GTest::gtest_main)
gtest_discover_tests(app_test)
