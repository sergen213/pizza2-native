file(GLOB port_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(pc2_port STATIC ${port_sources})
target_link_libraries(pc2_port PUBLIC pc2_sim pc2_game pc2_video)
