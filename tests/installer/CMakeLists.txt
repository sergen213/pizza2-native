add_executable(pc2_installer_tests art_test.cpp installer_test.cpp)
target_link_libraries(pc2_installer_tests PRIVATE pc2_installer GTest::gtest_main)
target_compile_definitions(pc2_installer_tests PRIVATE FAKE_INNOEXTRACT="${CMAKE_CURRENT_SOURCE_DIR}/fake_innoextract.sh")
gtest_discover_tests(pc2_installer_tests TEST_PREFIX installer. PROPERTIES TIMEOUT 120)
