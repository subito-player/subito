add_library(core STATIC clock.cpp displayroles.cpp dropkind.cpp json.cpp keymap.cpp launcharguments.cpp models.cpp
    paths.cpp recovery.cpp screengeometry.cpp showdocument.cpp showloader.cpp showstate.cpp slots.cpp stress.cpp
    texttail.cpp)
target_include_directories(core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(core PUBLIC Qt6::Core)
