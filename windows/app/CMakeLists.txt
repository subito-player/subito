configure_file(appinfo.h.in appinfo.h @ONLY)

find_package(Qt6 REQUIRED COMPONENTS OpenGL OpenGLWidgets)

# Engine and platform seam, shared by the app and tst_engine.
if(WIN32)
    set(platform_source platform/platform_win.cpp)
else()
    set(platform_source platform/platform_mac.cpp)
endif()
add_library(engine STATIC
    engine/compositor.cpp
    engine/engine.cpp
    engine/mpvplayer.cpp
    engine/outputwindow.cpp
    engine/player.cpp
    engine/previewwidget.cpp
    engine/renderhub.cpp
    engine/restartmatcher.cpp
    log.cpp
    ${platform_source}
)
target_include_directories(engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}" "${MPV_INCLUDE_DIR}")
target_link_libraries(engine PUBLIC core Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets "${MPV_LIBRARY}")
if(WIN32)
    target_link_libraries(engine PUBLIC dwmapi ole32)
endif()

# The show model and what it reads (keys, settings, displays, strings) and the editor, shared by the app and tests.
add_library(appcore STATIC appmodel.cpp displays.cpp keyinput.cpp settings.cpp strings.cpp
    editmode.cpp editlist.cpp editorpanel.cpp inspector.cpp)
target_link_libraries(appcore PUBLIC engine)

add_executable(app WIN32 main.cpp controlwindow.cpp drill.cpp drillwindow.cpp options.cpp)
set_target_properties(app PROPERTIES OUTPUT_NAME "${APP_NAME}")
target_link_libraries(app PRIVATE appcore)

if(WIN32)
    configure_file(app.rc.in app.rc @ONLY)
    target_sources(app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    # Our C++ runtime is linked in, so the bundled MinGW runtime DLLs serve only the Qt DLLs they were built with.
    target_link_options(app PRIVATE -static -s)
endif()
