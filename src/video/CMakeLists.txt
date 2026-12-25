find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
add_library(pc2_video STATIC decoder.cpp film.cpp)
target_link_libraries(pc2_video PUBLIC pc2_core pc2_audio PRIVATE PkgConfig::FFMPEG)
