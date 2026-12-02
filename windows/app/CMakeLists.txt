configure_file(appinfo.h.in appinfo.h @ONLY)

add_executable(app WIN32 main.cpp controlwindow.cpp)
set_target_properties(app PROPERTIES OUTPUT_NAME "${APP_NAME}")
target_include_directories(app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${MPV_INCLUDE_DIR}")
target_link_libraries(app PRIVATE core Qt6::Widgets "${MPV_LIBRARY}")

if(WIN32)
    configure_file(app.rc.in app.rc @ONLY)
    target_sources(app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    # Our C++ runtime is linked in, so the bundled MinGW runtime DLLs serve only the Qt DLLs they were built with.
    target_link_options(app PRIVATE -static -s)
endif()
