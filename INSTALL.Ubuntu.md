# libMantids Install Guide for Debian and Ubuntu

Simple instructions for building this library in Ubuntu 20.04/22.04

## Building Debian packages

Install the packaging tools and build dependencies:

```bash
sudo apt update
sudo apt install build-essential debhelper cmake pkg-config \
    libboost-dev libboost-regex-dev libssl-dev libjsoncpp-dev \
    libsqlite3-dev libpq-dev libmariadb-dev
```

From the project root, build unsigned binary packages:

```bash
dpkg-buildpackage -us -uc -b
```

Debhelper compatibility level 13 is required. The build produces packages in
the parent directory:

- `libmantids2`: shared libraries and SQLite3, PostgreSQL and MariaDB backends.
- `libmantids-dev`: headers, linker symlinks and multiarch pkg-config metadata.
- `libmantids2-dbgsym`: debug symbols, when enabled by the packaging tools.

The libraries remain C++11. CMake uses `build-deb` by default; set
`DEB_BUILD_DIR` to an external build directory when needed. Binary packaging
does not require an upstream source archive. Source packaging uses the
`3.0 (quilt)` format and requires a matching `libmantids_2.8.37.orig.tar.gz`
in the parent directory. Keep `SVERSION`, `rpm/build.spec` and
`debian/changelog` synchronized when releasing a new version.

***

## Installing dependencies

Log as root and install the required programs/libraries...

### Install build essentials (gcc, g++, etc) and cmake:

*These are the compiler and other build tools*

```
apt update
apt install build-essential cmake
```

### Install required devel libraries:

*These are the required (mandatory) libraries*

```
apt -y install libboost-all-dev libssl-dev libjsoncpp-dev
```

### Install Optional devel libraries:

*These are the optional libraries for database compatibility*

```
apt -y install libsqlite3-dev libpq-dev libmariadb-dev
```

## Building Static+Dynamic Libs (in /opt):

This is the default build for the library:

```
PREFIXPATH=/opt/osslibs

prjdir=$(pwd)
cmake . -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_PREFIX:PATH=${PREFIXPATH} -B~/builds/libMantids-Build-Shared
cd ~/builds/libMantids-Build-Shared
make clean
make -j12 install
cd "$prjdir"
cmake . -DCMAKE_INSTALL_PREFIX:PATH=${PREFIXPATH} -B~/builds/libMantids-Build-Static
cd ~/builds/libMantids-Build-Static
make clean
make -j12 install
cd "$prjdir"
```






