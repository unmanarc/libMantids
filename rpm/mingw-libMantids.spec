%{?mingw_package_header}

%global upstream_name libMantids
# Build only the 64-bit Windows target with Fedora's MinGW toolchain.
%global mingw_build_win32 0
%global mingw_build_win64 1
%global mingw_build_ucrt64 0

Name:           mingw-libMantids
Version:        2.8.37
Release:        1%{?dist}
Summary:        MinGW Windows C++11 network and services toolkit
# Network/mdz_net_interfaces uses GPL-2.0-only code on Windows.
License:        LGPL-3.0-only AND GPL-2.0-only
URL:            https://github.com/unmanarc/libMantids
# Create this archive from the intended source revision; see INSTALL.Win64.md.
Source0:        %{upstream_name}-%{version}.tar.gz
BuildArch:      noarch

BuildRequires:  cmake >= 3.10
BuildRequires:  make
BuildRequires:  mingw64-filesystem >= 95
BuildRequires:  mingw64-gcc-c++
BuildRequires:  mingw64-boost
BuildRequires:  mingw64-jsoncpp
BuildRequires:  mingw64-openssl
BuildRequires:  mingw64-pkg-config
BuildRequires:  mingw64-postgresql
BuildRequires:  mingw64-sqlite

%description
libMantids provides networking, HTTP, authentication, database and service libraries.
This source package builds Windows 64-bit libraries with Fedora's MinGW64 toolchain.

%package -n mingw64-libMantids
Summary:        Windows 64-bit libraries and development files for libMantids

%description -n mingw64-libMantids
DLLs, import libraries, headers and pkg-config metadata for cross-compiling
Windows 64-bit applications on Fedora. Includes PostgreSQL and SQLite3 backends.

%{?mingw_debug_package}

%prep
%autosetup -n %{upstream_name}-%{version}

%build
# Fedora's MinGW macros isolate target headers, libraries and pkg-config from
# the host. MariaDB is disabled because no Fedora MinGW connector is required.
%mingw_cmake \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DBUILD_SHARED_LIBS=ON \
    -DBoost_USE_STATIC_LIBS=OFF \
    -DUSE_STD_REGEX=ON \
    -DLIBMANTIDS_BUILD_DB_MARIADB=OFF \
    -DLIBMANTIDS_BUILD_DB_POSTGRESQL=ON \
    -DLIBMANTIDS_BUILD_DB_SQLITE3=ON
%mingw_make %{?_smp_mflags}

%install
%mingw_make install DESTDIR=%{buildroot}

%files -n mingw64-libMantids
%license LICENSE
%doc README.md AUTHORS
%{mingw64_bindir}/libmdz_*.dll
%{mingw64_includedir}/mdz_*/
%{mingw64_libdir}/libmdz_*.dll.a
%{mingw64_datadir}/pkgconfig/mdz_*.pc

%changelog
* Fri Dec 11 2026 Aaron G. Mizrachi P. <aaron@unmanarc.com> - 2.8.37-1
- Add Fedora MinGW64 packaging for Windows 64-bit libraries.
