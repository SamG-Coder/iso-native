# Each of them compares ported code with what the JavaScript version made, see tools/export.mjs.
add_executable(test_land test_land.cpp)
target_link_libraries(test_land PRIVATE land iso)
add_test(NAME land COMMAND test_land)
