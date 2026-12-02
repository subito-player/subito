add_library(core STATIC json.cpp keymap.cpp models.cpp paths.cpp showloader.cpp showstate.cpp slots.cpp)
target_include_directories(core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(core PUBLIC Qt6::Core)
