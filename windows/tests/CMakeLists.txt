find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(tst_app tst_app.cpp)
target_link_libraries(tst_app PRIVATE Qt6::Test)
target_compile_definitions(tst_app PRIVATE SUBITO_ROOT="${repo_root}" SUBITO_APP="$<TARGET_FILE:app>")
add_dependencies(tst_app app)
add_test(NAME tst_app COMMAND tst_app)
