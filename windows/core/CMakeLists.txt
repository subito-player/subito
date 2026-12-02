add_library(core STATIC cheatsheet.cpp checkcommand.cpp checkreport.cpp claudesetup.cpp clock.cpp conversion.cpp
    displayroles.cpp dropkind.cpp json.cpp keymap.cpp launcharguments.cpp mcpserver.cpp mcptools.cpp models.cpp
    paths.cpp preflight.cpp recovery.cpp screengeometry.cpp showdocument.cpp showloader.cpp showstate.cpp slots.cpp
    stress.cpp texttail.cpp update.cpp)
target_include_directories(core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(core PUBLIC Qt6::Core)
