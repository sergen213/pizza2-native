add_library(pc2_audio STATIC mixer.cpp)
target_link_libraries(pc2_audio PUBLIC pc2_core SDL3::SDL3)
