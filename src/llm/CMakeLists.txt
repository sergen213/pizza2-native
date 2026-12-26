# A language model that plays computer players: the only place with a network, other programs and JSON for it.
find_package(CURL 7.87 REQUIRED)
find_package(nlohmann_json REQUIRED)
add_library(pc2_llm STATIC config.cpp http.cpp moves.cpp prompt.cpp talk.cpp server.cpp process.cpp program.cpp llm_mind.cpp check.cpp)
target_link_libraries(pc2_llm PUBLIC pc2_core PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)
