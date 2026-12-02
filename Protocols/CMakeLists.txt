ADD_SUBDIRECTORY(mdz_proto_linerecv)
ADD_SUBDIRECTORY(mdz_proto_mime)
ADD_SUBDIRECTORY(mdz_proto_http)

option(LIBMANTIDS_BUILD_HTTP_TESTS "Build HTTP regression tests" OFF)
if (LIBMANTIDS_BUILD_HTTP_TESTS)
    enable_testing()
    ADD_SUBDIRECTORY(tests)
endif()
