# The user's fastfood2.exe in memory, and its 32-bit code on the processor: only to compare native functions with it (original.h).
enable_language(ASM)
add_library(pc2_original STATIC switch.S code.cpp loader.cpp session.cpp timing.cpp kernel32.cpp files.cpp locale.cpp user32.cpp misc.cpp ddraw.cpp dsound.cpp)
target_include_directories(pc2_original PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pc2_original PUBLIC pc2_app)
# The switch between both kinds of code changes stacks, which a CET shadow stack would reject.
target_compile_options(pc2_original PRIVATE -fcf-protection=none)

add_executable(test_original test_original.cpp)
target_link_libraries(test_original PRIVATE pc2_original GTest::gtest_main)
gtest_discover_tests(test_original)
add_test(NAME only_native_code COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DGAME=$<TARGET_FILE:pizza2-native> -DTEST=$<TARGET_FILE:original_driver> -P ${CMAKE_CURRENT_SOURCE_DIR}/only_native.cmake)
