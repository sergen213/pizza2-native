add_executable(pc2-assets main.cpp export.cpp)
target_link_libraries(pc2-assets PRIVATE pc2_formats Threads::Threads)
