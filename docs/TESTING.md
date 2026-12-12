# CedarDB Test Strategy

## Test executables

### `cedardb_tests`

Covers core CRUD, sorted scan, stats, sync, persistence after reopen and writable recovery from a torn final WAL suffix.

### `cedardb_feature_tests`

Covers sequential batches, existence/count, conditional insert, compare-exchange, prefix/reverse/page scans, range delete, backup, logical snapshot export/restore, compaction, WAL verification, cross-process advisory locking, primitive codec, typed row codec, byte utilities and database analysis.

### `cedardb_matrix_tests`

Runs 160 independent binary-key persistence scenarios. Each case creates a separate WAL, writes a binary value, reads it back, verifies WAL/index agreement, closes and reopens the database, reads again, deletes the key, checks the live count and removes its file.

## Configurations

Debug:

```sh
cmake --preset debug
cmake --build --preset debug -j
ctest --preset debug --output-on-failure
```

Release:

```sh
cmake --preset release
cmake --build --preset release -j
ctest --test-dir build/release --output-on-failure
```

ASan + UBSan:

```sh
cmake --preset asan
cmake --build --preset asan -j
ctest --preset asan --output-on-failure
```

The test suite does not yet include fuzzing, systematic power-loss simulation, fault-injected allocator failures, concurrent thread stress, cross-platform Windows runs or a performance benchmark suite.
