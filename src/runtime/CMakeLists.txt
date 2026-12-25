add_library(pc2_runtime STATIC switch.S thread.cpp memory.cpp heap_check.cpp loader.cpp hook.cpp native.cpp sync.cpp)
target_link_libraries(pc2_runtime PUBLIC pc2_core)
# Guest transitions switch stacks, which a CET shadow stack would reject.
target_compile_options(pc2_runtime PRIVATE -fcf-protection=none)
