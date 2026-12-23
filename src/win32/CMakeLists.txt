add_library(pc2_win32 STATIC kernel32.cpp files.cpp locale.cpp user32.cpp misc.cpp ddraw.cpp dsound.cpp)
target_link_libraries(pc2_win32 PUBLIC pc2_runtime pc2_audio pc2_mirror pc2_core)
