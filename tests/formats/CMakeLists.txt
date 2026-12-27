add_executable(formats_test archive_test.cpp image_test.cpp data_test.cpp game_data_test.cpp blocks_test.cpp)
target_link_libraries(formats_test PRIVATE pc2_formats GTest::gtest_main)
gtest_discover_tests(formats_test)
