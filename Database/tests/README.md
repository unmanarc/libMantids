# Database regression tests

The tests use C++11 and cover query ownership, lock timeouts, parameter translation,
row iteration, null metadata, empty values, binary data, numeric widths, insert identifiers,
reconnections, connector shutdown, transactions, savepoints, UTF-8 text, large binary
values, clearing NULL output storage, owned PTR result lifetimes, CSV parsing failures
and SQL errors. Dialect cases include PostgreSQL escape strings and MariaDB
quoted identifiers ending in a backslash.
SQLite runs in memory. PostgreSQL and MariaDB tests require disposable databases named
`mantids_tests` on localhost. They create and drop tables prefixed with
`mantids_database_` inside those databases.

```sh
cmake -S . -B /home/user/Devel/builds/libMantids/database-review \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_PREFIX_PATH=/home/user/Devel/ROOT \
    -DCMAKE_INSTALL_PREFIX=/home/user/Devel/ROOT \
    -DLIBMANTIDS_BUILD_DATABASE_TESTS=ON
cmake --build /home/user/Devel/builds/libMantids/database-review --target database_regressions -j4
ctest --test-dir /home/user/Devel/builds/libMantids/database-review -R '^database_' --output-on-failure
```

To include server integration tests, set `MANTIDS_TEST_PGSQL_PORT` and/or
`MANTIDS_TEST_MARIADB_PORT` to the disposable servers' ports before invoking CTest.
The PostgreSQL test connects as `mantids`; the MariaDB test connects as `root`.
Both use an empty password. Without the corresponding variable, CTest skips that
server test. Tests for unavailable optional drivers are not registered.

For memory checks, configure a separate build with
`-DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer'`.
