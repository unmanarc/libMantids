cmake_minimum_required(VERSION 3.10)

##############################################################################################################################
# Vars and Versions:
set(SVERSION 2.8.39)

set(PROJECT_HOMEPAGE_URL "https://github.com/unmanarc/libMantids")
set(PROJECT_CONTACT "Aaron G. Mizrachi P. <aaron@unmanarc.com>")
##############################################################################################################################

##############################################################################################################################
# C++ Global Options Settings:
# Require C++11 consistently for all targets and regex backends.
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS YES CACHE BOOL "Export all symbols")

# TODO: check using CLANG:
#set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wextra -pedantic -Weverything -Wno-c++98-compat -Wno-switch-default -Wno-padded -Wno-documentation -Wno-unused-macros -Wno-undef -Wno-unused-parameters -Wno-sign-conversion -Wno-unsafe-buffer-usage -Wdeprecated -Wconversion -Wshadow")

option(BUILD_SHARED_LIBS "Enable building the library as a shared library instead of a static one." ON)
# Both regex backends are available in C++11.
option(USE_STD_REGEX "Use std::regex instead of Boost regex" OFF)

##############################################################################################################################

##############################################################################################################################
# Project Settings:
project(libMantids)
project(${PROJECT_NAME} VERSION ${SVERSION} DESCRIPTION "Mini-Advanced Network Toolkit for Internet Services Development")
##############################################################################################################################

##############################################################################################################################
# Other CMake Global settings:
include(GNUInstallDirs)

# Shared MinGW builds need Boost DLL import libraries unless explicitly overridden.
if (WIN32 AND BUILD_SHARED_LIBS AND NOT DEFINED Boost_USE_STATIC_LIBS)
    set(Boost_USE_STATIC_LIBS OFF)
endif()
##############################################################################################################################

#############################################################################################################################
# Subprojects:l
ADD_SUBDIRECTORY(Helpers)
ADD_SUBDIRECTORY(Scripts)
ADD_SUBDIRECTORY(Threads)
ADD_SUBDIRECTORY(Filesystem)
ADD_SUBDIRECTORY(Memory)
ADD_SUBDIRECTORY(Database)
ADD_SUBDIRECTORY(Network)
ADD_SUBDIRECTORY(Protocols)
if (LIBMANTIDS_BUILD_HTTP_TESTS OR LIBMANTIDS_BUILD_MEMORY_TESTS OR LIBMANTIDS_BUILD_DATABASE_TESTS OR LIBMANTIDS_BUILD_THREADS_TESTS OR LIBMANTIDS_BUILD_RPC_TESTS OR LIBMANTIDS_BUILD_HELPERS_TESTS OR LIBMANTIDS_BUILD_PROGRAM_TESTS OR LIBMANTIDS_BUILD_SCRIPTS_TESTS)
    enable_testing()
endif()
ADD_SUBDIRECTORY(Auth)
ADD_SUBDIRECTORY(Program)
ADD_SUBDIRECTORY(RPC)
#ADD_SUBDIRECTORY(devel)
ADD_SUBDIRECTORY(extras)
if (LIBMANTIDS_BUILD_DATABASE_TESTS)
    ADD_SUBDIRECTORY(Database/tests)
endif()
#############################################################################################################################

# Packaging versions are maintained in rpm/*.spec and debian/changelog.
# Configuration must leave the source tree unchanged for distribution builds.
