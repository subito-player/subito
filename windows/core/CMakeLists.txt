# Note: becomes STATIC with the first ported file (W2); CMake refuses a STATIC library without sources.
add_library(core INTERFACE)
target_link_libraries(core INTERFACE Qt6::Core)
