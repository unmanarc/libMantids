ADD_SUBDIRECTORY(mdz_hlp_functions)

option(LIBMANTIDS_BUILD_HELPERS_TESTS "Build helper regression tests" OFF)
if (LIBMANTIDS_BUILD_HELPERS_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()

