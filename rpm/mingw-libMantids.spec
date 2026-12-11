%{?mingw_package_header}

%global upstream_name libMantids
%global mingw_build_win32 1
%global mingw_build_win64 0
%global mingw_build_ucrt64 0

Name:           mingw-libMantids
Version:        2.8.37
Release:        1%{?dist}
Summary:        MinGW Windows C++11 network and services toolkit
# Network/mdz_net_interfaces uses GPL-2.0-only code on Windows.
License:        LGPL-3.0-only AND GPL-2.0-only
URL:            https://github.com/unmanarc/libMantids
# Create this archive from the intended source revision; see INSTALL.Win32.md.
Source0:        %{upstream_name}-%{version}.tar.gz
BuildArch:      noarch

BuildRequires:  cmake >= 3.10
BuildRequires:  make
BuildRequires:  mingw32-filesystem >= 95
BuildRequires:  mingw32-gcc-c++
BuildRequires:  mingw32-boost
BuildRequires:  mingw32-jsoncpp
BuildRequires:  mingw32-openssl
BuildRequires:  mingw32-pkg-config
BuildRequires:  mingw32-postgresql
BuildRequires:  mingw32-sqlite

%description
libMantids provides networking, HTTP, authentication, database and service libraries.
This source package builds Windows libraries with Fedora's MinGW toolchain.

%package -n mingw32-libMantids
Summary:        Windows 32-bit libraries and development files for libMantids

%description -n mingw32-libMantids
DLLs, import libraries, headers and pkg-config metadata for cross-compiling
Windows 32-bit applications on Fedora. Includes PostgreSQL and SQLite3 backends.

%{?mingw_debug_package}

%prep
%autosetup -n %{upstream_name}-%{version}

%build
# Fedora's MinGW macros isolate target headers, libraries and pkg-config from
# the host. MariaDB is disabled because no Fedora MinGW connector is required.
%mingw_cmake \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DBUILD_SHARED_LIBS=ON \
    -DUSE_STD_REGEX=ON \
    -DLIBMANTIDS_BUILD_DB_MARIADB=OFF \
    -DLIBMANTIDS_BUILD_DB_POSTGRESQL=ON \
    -DLIBMANTIDS_BUILD_DB_SQLITE3=ON
%mingw_make %{?_smp_mflags}

%install
%mingw_make install DESTDIR=%{buildroot}

%files -n mingw32-libMantids
%license LICENSE
%doc README.md AUTHORS
%{mingw32_bindir}/libmdz_*.dll
%{mingw32_includedir}/mdz_*/
%{mingw32_libdir}/libmdz_*.dll.a
%{mingw32_datadir}/pkgconfig/mdz_*.pc

%changelog
* Fri Dec 11 2026 Aaron G. Mizrachi P. <aaron@unmanarc.com> - 2.8.37-1
- Add Fedora MinGW packaging for Windows 32-bit libraries.
