ADD_SUBDIRECTORY(mdz_scripts_jsonexpreval)

option(LIBMANTIDS_BUILD_SCRIPTS_TESTS "Build script regression tests" OFF)
if (LIBMANTIDS_BUILD_SCRIPTS_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()
