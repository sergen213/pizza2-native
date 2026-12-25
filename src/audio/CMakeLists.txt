add_library(pc2_audio STATIC mixer.cpp player.cpp wave.cpp)
target_link_libraries(pc2_audio PUBLIC pc2_core pc2_formats pc2_sim SDL3::SDL3)
