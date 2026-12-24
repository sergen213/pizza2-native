# The game itself as native code. Depends on nothing: not on the runtime, not on addresses of the original program.
file(GLOB sim_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_library(pc2_sim STATIC ${sim_sources})
# Objects are still shared with original code, which knows no C++ types: see object.h.
target_compile_options(pc2_sim PUBLIC -fno-strict-aliasing)
