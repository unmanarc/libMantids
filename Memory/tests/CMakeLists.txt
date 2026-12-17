add_executable(memory_regressions memory_regressions.cpp)
set_target_properties(memory_regressions PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_include_directories(memory_regressions PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_SOURCE_DIR}/Helpers ${CMAKE_SOURCE_DIR}/Threads)
target_link_libraries(memory_regressions mdz_mem_vars)

foreach(memory_case search reference chunks mapped binary varchar streams files process helpers abstract model ownedptr csv)
    add_test(NAME memory_${memory_case} COMMAND memory_regressions ${memory_case})
    set_tests_properties(memory_${memory_case} PROPERTIES TIMEOUT 30)
endforeach()
