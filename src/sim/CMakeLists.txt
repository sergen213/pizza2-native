# The game itself as native code. Depends on nothing: not on the runtime, not on addresses of the original program.
add_library(pc2_sim STATIC clock.cpp random.cpp)
