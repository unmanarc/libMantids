ADD_SUBDIRECTORY(mdz_mem_vars)

option(LIBMANTIDS_BUILD_MEMORY_TESTS "Build memory regression tests" OFF)
if (LIBMANTIDS_BUILD_MEMORY_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()
