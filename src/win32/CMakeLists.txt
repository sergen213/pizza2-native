add_library(pc2_win32 STATIC system.cpp files.cpp text.cpp window.cpp settings.cpp sound.cpp)
target_link_libraries(pc2_win32 PUBLIC pc2_runtime pc2_audio pc2_core)
