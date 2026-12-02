add_executable(scripts_regressions scripts_regressions.cpp)
set_target_properties(scripts_regressions PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_include_directories(scripts_regressions PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_SOURCE_DIR}/../../Helpers)
target_link_libraries(scripts_regressions mdz_scripts_jsonexpreval)

foreach(scripts_case compile recompile regex sides)
    add_test(NAME scripts_${scripts_case} COMMAND scripts_regressions ${scripts_case})
    set_tests_properties(scripts_${scripts_case} PROPERTIES TIMEOUT 20)
endforeach()
