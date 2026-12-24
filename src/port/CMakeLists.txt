add_library(pc2_port STATIC clock.cpp random.cpp)
target_link_libraries(pc2_port PUBLIC pc2_sim pc2_game)
