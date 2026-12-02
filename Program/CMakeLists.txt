ADD_SUBDIRECTORY(mdz_prg_logs)
ADD_SUBDIRECTORY(mdz_prg_service)

option(LIBMANTIDS_BUILD_PROGRAM_TESTS "Build program regression tests" OFF)
if (LIBMANTIDS_BUILD_PROGRAM_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()
