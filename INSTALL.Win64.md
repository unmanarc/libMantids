# libMantids Install Guide for Windows 64-bit via MSYS

Simple instructions for building this library in Windows 64-bit via MSYS with g++

## Fedora: cross-compile Windows 64-bit RPMs

The separate `rpm/mingw-libMantids.spec` builds only `mingw64-libMantids` using
Fedora's x86_64 MinGW64 toolchain. The RPM installs DLLs, import libraries, headers
and pkg-config metadata in Fedora's MinGW64 sysroot for building Windows
applications. The DLLs target Windows 64-bit; the RPM's `noarch` label refers
to the Fedora host package.

Install the RPM build tools and the spec's dependencies:

```bash
sudo dnf install rpm-build dnf5-plugins
sudo dnf builddep rpm/mingw-libMantids.spec
```

With DNF4, install `dnf-plugins-core` instead of `dnf5-plugins`.

From a committed source checkout, create an archive and build the RPMs:

```bash
package_version=2.8.37
package_build_root=/home/user/Devel/builds/libMantids-mingw64-rpm
mkdir -p "$package_build_root/SOURCES"
git archive --format=tar.gz --prefix="libMantids-${package_version}/" \
    --output="$package_build_root/SOURCES/libMantids-${package_version}.tar.gz" HEAD
rpmbuild -ba --define "_topdir $package_build_root" rpm/mingw-libMantids.spec
```

Commit the packaging changes before using `git archive`; it includes only the
selected revision. Binary RPMs are written to `$package_build_root/RPMS/noarch/`
and source RPMs to `$package_build_root/SRPMS/`. Keep `SVERSION`, both specs in
`rpm/` and `debian/changelog` synchronized when releasing a new version.

This recipe keeps C++11 and uses `std::regex`. It includes SQLite3 and
PostgreSQL, and explicitly disables MariaDB. Native Linux builds keep all
database backends enabled by default. Windows tests are disabled by default
because their executables cannot run directly on the Fedora host.

The Windows network interface implementation includes GPLv2 code, so this RPM
declares both LGPLv3 and GPLv2 licensing. The existing `rpm/build.spec` remains
the native Linux package definition.

References: [Fedora MinGW packaging guidelines](https://docs.fedoraproject.org/en-US/packaging-guidelines/MinGW/)
and [Fedora MinGW tutorial](https://fedoraproject.org/wiki/MinGW/Tutorial).

***

## Installing dependencies

Log into MSYS console and and  install the required mingw64 libraries and mingw64 compiler using __pacman__

### Install build essentials (gcc, g++, etc) and cmake:

Log into MSYS console and and  install the required mingw64 libraries and mingw64 compiler using __pacman__
Please install all the building environment with g++/gcc/cmake (mingw64)

### Install required devel libraries:

*These are the required (mandatory) libraries*:

```
boost development
openssl development
jsoncpp development
```

### Install Optional devel libraries:

*These are the optional libraries for database compatibility*

```
sqlite3 development
postgresql development
mariadb development
```

## Building Static+Dynamic Libs (in /opt):

You can build the application using this command:

```
cmake . -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_PREFIX:PATH=$HOME/ROOT -DCMAKE_INSTALL_LIBDIR=lib -B../libMantids-BuildWin64 -DCMAKE_C_COMPILER=/mingw64/bin/gcc.exe -DCMAKE_CXX_COMPILER=/mingw64/bin/g++.exe -G "MinGW Makefiles"
cd ../libMantids-BuildWin64
mingw32-make.exe -j12 install
```

and if you are using a recent MSYS that does not comes with boost::regex, you can do as follow:

```
cmake . -DUSE_STD_REGEX=ON -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_PREFIX:PATH=$HOME/ROOT -DCMAKE_INSTALL_LIBDIR=lib -B../libMantids-BuildWin64 -DCMAKE_C_COMPILER=/mingw64/bin/gcc.exe -DCMAKE_CXX_COMPILER=/mingw64/bin/g++.exe -G "MinGW Makefiles"
cd ../libMantids-BuildWin64
mingw32-make.exe -j12 install
```



Note: please replace `$HOME/ROOT` prefix installation for your own target dir.


