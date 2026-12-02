find_package(Threads REQUIRED)

add_executable(rpc_regressions rpc_regressions.cpp)
set_target_properties(rpc_regressions PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
target_include_directories(rpc_regressions PRIVATE ${CMAKE_SOURCE_DIR}/RPC ${CMAKE_SOURCE_DIR}/Auth ${CMAKE_SOURCE_DIR}/Network ${CMAKE_SOURCE_DIR}/Memory ${CMAKE_SOURCE_DIR}/Threads ${CMAKE_SOURCE_DIR}/Helpers ${CMAKE_SOURCE_DIR}/Protocols ${CMAKE_SOURCE_DIR}/Program ${CMAKE_SOURCE_DIR}/Database)
target_link_libraries(rpc_regressions mdz_xrpc_fast mdz_xrpc_common mdz_xrpc_webserver mdz_xrpc_templates mdz_auth_db Threads::Threads)

foreach(rpc_case credentials stream sessions fast queue deadline disconnect callbacks templates web)
    add_test(NAME rpc_${rpc_case} COMMAND rpc_regressions ${rpc_case})
    set_tests_properties(rpc_${rpc_case} PROPERTIES TIMEOUT 20)
endforeach()
