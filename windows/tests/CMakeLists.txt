find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(tst_app tst_app.cpp)
target_link_libraries(tst_app PRIVATE appcore Qt6::Test)
target_compile_definitions(tst_app PRIVATE SUBITO_ROOT="${repo_root}" SUBITO_APP="$<TARGET_FILE:app>")
add_dependencies(tst_app app)
add_test(NAME tst_app COMMAND tst_app)

# The editor: model edits, autosave against the document vectors, and its text fields (offscreen widgets).
add_executable(tst_editor tst_editor.cpp)
target_link_libraries(tst_editor PRIVATE appcore Qt6::Test)
target_compile_definitions(tst_editor PRIVATE SUBITO_ROOT="${repo_root}")
add_test(NAME tst_editor COMMAND tst_editor)

# The key list, the cheat sheet, updates, the stress runner and the Claude command (offscreen clipboard).
add_executable(tst_polish tst_polish.cpp)
target_link_libraries(tst_polish PRIVATE appcore Qt6::Test)
add_test(NAME tst_polish COMMAND tst_polish)

add_executable(tst_vectors tst_vectors.cpp)
target_link_libraries(tst_vectors PRIVATE core Qt6::Test)
# Under Wine the zip's exe comes in SUBITO_EXE instead (wine.sh).
target_compile_definitions(tst_vectors PRIVATE SUBITO_VECTORS="${repo_root}/Tests/vectors" SUBITO_APP="$<TARGET_FILE:app>"
    SUBITO_APP_NAME="${APP_NAME}" SUBITO_APP_VERSION="${VERSION}")
add_test(NAME tst_vectors COMMAND tst_vectors)

add_executable(tst_paths tst_paths.cpp)
target_link_libraries(tst_paths PRIVATE core Qt6::Test)
add_test(NAME tst_paths COMMAND tst_paths)

add_executable(tst_core tst_core.cpp)
target_link_libraries(tst_core PRIVATE core Qt6::Test)
add_test(NAME tst_core COMMAND tst_core)

if(WIN32)
    # As the app: our C++ runtime linked in, so Qt's MinGW runtime DLLs serve only the Qt DLLs (make win-wine).
    target_link_options(tst_vectors PRIVATE -static)
    target_link_options(tst_paths PRIVATE -static)
    target_link_options(tst_core PRIVATE -static)
endif()

# Needs the clips of make samples; build.sh test makes them when they are missing.
add_executable(tst_engine tst_engine.cpp)
target_link_libraries(tst_engine PRIVATE engine Qt6::Test)
target_compile_definitions(tst_engine PRIVATE SUBITO_SAMPLES="${repo_root}/build/samples")
add_test(NAME tst_engine COMMAND tst_engine)

# Needs the clips of make samples, as tst_engine.
add_executable(tst_safety tst_safety.cpp)
target_link_libraries(tst_safety PRIVATE appcore Qt6::Test)
target_compile_definitions(tst_safety PRIVATE SUBITO_SAMPLES="${repo_root}/build/samples"
    SUBITO_TESTS="${CMAKE_CURRENT_SOURCE_DIR}" SUBITO_APP="$<TARGET_FILE:app>")
add_dependencies(tst_safety app)
add_test(NAME tst_safety COMMAND tst_safety)

# The control window on small and large-font screens, and its picture buttons (offscreen widgets).
add_executable(tst_window tst_window.cpp ../app/controlwindow.cpp)
target_link_libraries(tst_window PRIVATE appcore Qt6::Test)
add_test(NAME tst_window COMMAND tst_window)

add_executable(tst_options tst_options.cpp ../app/options.cpp)
target_link_libraries(tst_options PRIVATE engine Qt6::Test)
add_test(NAME tst_options COMMAND tst_options)
