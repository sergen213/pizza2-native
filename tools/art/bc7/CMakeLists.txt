# Makes the pack for a release out of the PNG pack. Only for whoever has the art, so it is not built by default; the game does not need the encoder.
option(PC2_BUILD_ART_TOOL "Build pc2-art-bc7 (downloads Convection Texture Tools)" OFF)
if(NOT PC2_BUILD_ART_TOOL)
    return()
endif()
include(FetchContent)
FetchContent_Declare(convection SYSTEM
    URL https://codeload.github.com/elasota/ConvectionKernels/tar.gz/350416daa4e98f1c17ffc273b134d0120a2ef230
    URL_HASH SHA256=955df000fff2480962509bfbea767bb1c53b5b29883aba94ad832ad42f075803
    DOWNLOAD_NAME convection.tar.gz)
FetchContent_MakeAvailable(convection)
add_library(convection STATIC ${convection_SOURCE_DIR}/ConvectionKernels_API.cpp ${convection_SOURCE_DIR}/ConvectionKernels_BC67.cpp
    ${convection_SOURCE_DIR}/ConvectionKernels_BC6H_IO.cpp ${convection_SOURCE_DIR}/ConvectionKernels_BC7_PrioData.cpp
    ${convection_SOURCE_DIR}/ConvectionKernels_BCCommon.cpp ${convection_SOURCE_DIR}/ConvectionKernels_ETC.cpp
    ${convection_SOURCE_DIR}/ConvectionKernels_IndexSelector.cpp ${convection_SOURCE_DIR}/ConvectionKernels_S3TC.cpp
    ${convection_SOURCE_DIR}/ConvectionKernels_Util.cpp)
target_compile_options(convection PRIVATE -O3 -w)
target_include_directories(convection SYSTEM INTERFACE ${convection_SOURCE_DIR})
add_library(pc2_art_bc7 STATIC encode.cpp)
target_include_directories(pc2_art_bc7 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pc2_art_bc7 PUBLIC pc2_formats PRIVATE convection)
add_executable(pc2-art-bc7 main.cpp)
find_package(nlohmann_json 3.9 REQUIRED)
target_link_libraries(pc2-art-bc7 PRIVATE pc2_art_bc7 pc2_mirror nlohmann_json::nlohmann_json Threads::Threads)
if(PC2_BUILD_TESTS)
    find_package(GTest REQUIRED)
    include(GoogleTest)
    add_executable(art_bc7_test encode_test.cpp)
    target_link_libraries(art_bc7_test PRIVATE pc2_art_bc7 GTest::gtest_main)
    gtest_discover_tests(art_bc7_test)
endif()
