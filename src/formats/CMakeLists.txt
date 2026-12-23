find_package(ZLIB REQUIRED)
add_library(pc2_formats STATIC archive.cpp sprite.cpp animation.cpp picture.cpp font.cpp data.cpp png.cpp)
target_link_libraries(pc2_formats PUBLIC pc2_core PRIVATE ZLIB::ZLIB)
