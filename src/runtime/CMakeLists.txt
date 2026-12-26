add_library(pc2_runtime STATIC functions.cpp thread.cpp memory.cpp heap_check.cpp sync.cpp)
target_link_libraries(pc2_runtime PUBLIC pc2_core)
