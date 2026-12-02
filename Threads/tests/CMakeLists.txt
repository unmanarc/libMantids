find_package(Threads REQUIRED)

add_executable(threads_regressions threads_regressions.cpp)
set_target_properties(threads_regressions PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_include_directories(threads_regressions PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(threads_regressions mdz_thr_threads mdz_thr_safecontainers mdz_thr_mutex Threads::Threads)

foreach(threads_case lifecycle pool shutdown timeouts queue map mutex)
    add_test(NAME threads_${threads_case} COMMAND threads_regressions ${threads_case})
    set_tests_properties(threads_${threads_case} PROPERTIES TIMEOUT 20)
endforeach()
