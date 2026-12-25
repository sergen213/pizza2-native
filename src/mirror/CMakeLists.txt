find_package(PNG REQUIRED)
find_package(nlohmann_json 3.9 REQUIRED)
add_library(pc2_mirror STATIC art.cpp raster.cpp recorder.cpp replay.cpp player.cpp)
target_link_libraries(pc2_mirror PUBLIC pc2_sim pc2_runtime pc2_formats pc2_core PRIVATE PNG::PNG nlohmann_json::nlohmann_json)
