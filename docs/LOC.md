# Source inventory

Line counts are measured from the delivered source tree and intentionally exclude generated build directories.

- `src/*.c` and `src/*.cpp`: see the source count generated with `find src -type f` and `wc -l`.
- `include/`: public C API and helper headers.
- `tests/`: C storage tests plus native SQL integration smoke test.

The native SQL layer is implemented in `src/native_sql.cpp`; the persistent storage engine remains in the C11 modules.
