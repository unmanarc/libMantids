# HTTP regression tests

These optional tests use C++11 and do not install or replace any libraries.
They cover fragmented HTTP messages, framing errors, chunk limits and trailers,
bodyless responses, POST forms, cookies, authentication, dates, file mapping,
write failures, and a real client/server socket exchange.

```sh
cmake -S . -B /home/user/Devel/builds/libMantids/http-review \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/home/user/Devel/ROOT \
  -DCMAKE_INSTALL_PREFIX=/home/user/Devel/ROOT \
  -DLIBMANTIDS_BUILD_HTTP_TESTS=ON
cmake --build /home/user/Devel/builds/libMantids/http-review --target http_regressions -j4
ctest --test-dir /home/user/Devel/builds/libMantids/http-review --output-on-failure
```

The executable accepts an optional substring to select a test, for example
`http_regressions "POST"`. The socket test needs permission to use local sockets.

For AddressSanitizer and UndefinedBehaviorSanitizer, configure a separate build
with `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"`,
`-DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"`, and
`-DCMAKE_SHARED_LINKER_FLAGS="-fsanitize=address,undefined"`.

If the environment preloads a tracing library before ASan, keep that library
enabled and add `verify_asan_link_order=0` to `ASAN_OPTIONS`.
