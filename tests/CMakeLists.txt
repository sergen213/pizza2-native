find_package(GTest REQUIRED)
include(GoogleTest)
# Each module owns tests/<module>/CMakeLists.txt. Tests needing the user's game data must
# GTEST_SKIP() when PC2_GAME_DIR is unset, so the public suite runs without proprietary files.
foreach(module original core llm formats installer runtime renderer audio win32 game port widescreen mirror app launcher)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${module}/CMakeLists.txt)
        add_subdirectory(${module})
    endif()
endforeach()
