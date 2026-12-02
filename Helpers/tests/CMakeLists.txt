add_executable(helpers_regressions helpers_regressions.cpp)
set_target_properties(helpers_regressions PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_include_directories(helpers_regressions PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(helpers_regressions mdz_hlp_functions)

foreach(helpers_case containers encoders files random memory json crypto os process)
    add_test(NAME helpers_${helpers_case} COMMAND helpers_regressions ${helpers_case})
    set_tests_properties(helpers_${helpers_case} PROPERTIES TIMEOUT 30)
endforeach()
