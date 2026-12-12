# Contributing to CedarDB

## Development workflow

1. Create a feature branch for each logical change.
2. Keep commits focused and describe the behavior changed.
3. Build with CMake and run the test suite before opening a pull request.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

## Code guidelines

- Keep public API declarations in `include/cedar/`.
- Keep implementation in `src/` and tests in `tests/`.
- Document externally visible behavior and storage-format changes.
- Do not commit build directories, database files, or generated binaries.
