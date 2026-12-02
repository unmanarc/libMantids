ADD_SUBDIRECTORY(mdz_thr_mutex)
ADD_SUBDIRECTORY(mdz_thr_safecontainers)
ADD_SUBDIRECTORY(mdz_thr_threads)

option(LIBMANTIDS_BUILD_THREADS_TESTS "Build threads regression tests" OFF)
if (LIBMANTIDS_BUILD_THREADS_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()
