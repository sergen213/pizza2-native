file(GLOB game_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(pc2_game STATIC ${game_sources})
target_link_libraries(pc2_game PUBLIC pc2_win32 pc2_sim)
