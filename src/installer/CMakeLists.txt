find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(nlohmann_json 3.9 REQUIRED)

add_library(pc2_installer STATIC art_pack.cpp cli.cpp child.cpp detect.cpp import.cpp installation.cpp known.cpp manifest.cpp program_content.cpp setup.cpp staging.cpp util.cpp)
target_link_libraries(pc2_installer PUBLIC pc2_core PRIVATE OpenSSL::Crypto nlohmann_json::nlohmann_json)
