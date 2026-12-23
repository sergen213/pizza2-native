add_executable(mirror_test art_test.cpp raster_test.cpp replay_test.cpp)
target_link_libraries(mirror_test PRIVATE pc2_mirror GTest::gtest_main)
gtest_discover_tests(mirror_test)
