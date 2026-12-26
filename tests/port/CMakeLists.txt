add_executable(test_sim test_sim.cpp)
target_link_libraries(test_sim PRIVATE pc2_sim GTest::gtest_main)
gtest_discover_tests(test_sim)

# compare_<part>.cpp runs original and native functions with the same inputs (compare.h); skipped unless PC2_GAME_DIR names an
# installation. Each part is a program of its own.
add_library(pc2_compare STATIC compare.cpp)
target_include_directories(pc2_compare PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/game)
target_link_libraries(pc2_compare PUBLIC pc2_original GTest::gtest)
file(GLOB compare_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/compare_*.cpp)
foreach(source ${compare_sources})
    get_filename_component(name ${source} NAME_WE)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE pc2_compare)
    # Every test has its own process, folder and copies of the game, so all can run together. The clock, the sound output and the live tests
    # measure real time: when one of them fails on a busy computer, it has to be repeated alone.
    gtest_discover_tests(${name} PROPERTIES TIMEOUT 600 LABELS "live")
endforeach()
