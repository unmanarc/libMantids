# December 2026 fix backports

Reviewed the local libMantids30 history through `89842f64` (December 16), including
the December 10–11 portability fixes and prerequisites needed by version 2.
Source: https://github.com/unmanarc/libMantids30

| Upstream commit | Version 2 change |
| --- | --- |
| `7f5481ba` | Add owned, null-terminated text to PTR; retain ownership in polymorphic copies and release it when switching to a different borrowed address. |
| `89842f64` | Clear SQL NULL output storage, retain PTR results in all three drivers, and fail iteration with a column diagnostic for malformed STRINGLIST results. |
| `cb245f78` | Return the actual Winsock initialization state and remove invalid instance access from static initialization. |
| `584db310` | Require successful process creation and a zero netsh exit code before accepting Windows interface changes. |
| `8c796d06` | Use OpenSSL secure memory cleansing for AES handshake data and allocated cipher blocks. Also fix the older version 2 cleanup byte count, which used sizeof(size_t) instead of the allocation size. |
| `cf45d03a` | Include Winsock before Windows headers in interface configuration and remove unnecessary Windows dependencies from logging. |
| `5c1a9c44` | Default to shared Boost libraries for shared Windows builds and select them explicitly in the MinGW RPM recipe. |

STRINGLIST also receives the upstream CSV parser and serializer prerequisite.
Empty CSV now represents an empty list; a single empty element serializes as `""`.
Fields containing commas or quotes are quoted, doubled quotes are decoded, and
unterminated quoted fields or suffixes after a closing quote are rejected.
Direct parsing preserves the previous value on failure; query result parsing
clears the list and terminates iteration. Embedded null bytes are preserved.

Version 2 uses `Var::TYPE_NULL` for NULL inputs and query column metadata for NULL
outputs. Its variables have no independent `isNull()` flag, so the newer typed
input flag checks have no counterpart. Existing TYPE_NULL bindings remain in use.
QueryInstance reports execution status; fetch errors are reported by `step()` and
`getLastSQLError()`.

Already present: Safe::Map teardown visibility (`c0e58424` → `fe216c00`),
OpenSSL subject-name portability (`1b7e4bf9` → `6c262f44`), and the MinGW64
packaging change (`a6f4ad65` → `8e5da07d`). Version 2 already uses an explicit
unistd.h include for access(), lowercase shlobj.h, compatible enum/log names and
the resolved path when checking executable extensions.

No counterpart: safe_cast_or identity conversion (`080b48a7`), WebSocket frame
endianness changes, renamed HTTP method/SQLite journal enums, JWT header fixes,
and fixes for stale m_-prefixed members introduced by the version 3 refactor.
The version 2 APIs and implementations differ in these areas. Boost.JSON package
requirements apply only to version 3; version 2 uses JsonCpp.

The implementation remains C++11. PTR and Query gain private state, so rebuild
applications and libraries that depend on their class layouts.
