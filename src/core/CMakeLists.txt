add_library(pc2_core STATIC log.cpp paths.cpp config.cpp atomic_file.cpp)
target_link_libraries(pc2_core PUBLIC Threads::Threads)
