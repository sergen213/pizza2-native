if(NOT TARGET pc2_launcher) # PC2_BUILD_LAUNCHER=OFF
    return()
endif()
find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(test_launcher test_art.cpp test_saves.cpp test_ui.cpp)
find_package(nlohmann_json REQUIRED)
find_package(OpenSSL REQUIRED)
target_link_libraries(test_launcher PRIVATE pc2_launcher Qt6::Test GTest::gtest nlohmann_json::nlohmann_json OpenSSL::SSL)
# Offscreen, no sound card, no desktop scaling. Every test uses its own temporary XDG directories.
set(launcher_environment "QT_QPA_PLATFORM=offscreen;SDL_AUDIODRIVER=dummy;LC_ALL=C.UTF-8;QT_ACCESSIBILITY=0")
gtest_discover_tests(test_launcher PROPERTIES ENVIRONMENT "${launcher_environment}" TIMEOUT 60 DISCOVERY_MODE PRE_TEST)

# Renders every page and wizard state to PNG files; see the head of the file.
add_executable(launcher_capture capture.cpp)
target_link_libraries(launcher_capture PRIVATE pc2_launcher Qt6::Test OpenSSL::SSL)
