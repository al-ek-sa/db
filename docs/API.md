# CedarDB Public API Reference

The canonical declarations are in `include/cedar/`. This file summarizes contracts; the headers remain authoritative.

## Core API (`cedar.h`)

### Lifecycle

- `cedar_options_init(cedar_options *)`
- `cedar_open(path, options, &db)`
- `cedar_close(db)`
- `cedar_sync(db)`

The database handle owns its WAL stream, path copy and in-memory index. Do not copy the opaque handle.

### Mutations

- `cedar_put`: insert or replace a binary key/value.
- `cedar_delete`: append a tombstone for an existing key.
- `cedar_put_if_absent`: fail with `CEDAR_ALREADY_EXISTS` if key exists.
- `cedar_compare_exchange`: update only if the existing value equals expected bytes; mismatch returns `CEDAR_CONFLICT`.
- `cedar_delete_range`: remove keys in `[lower, upper)`; empty bounds are unbounded.
- `cedar_put_many` / `cedar_delete_many`: sequential helpers, not atomic transactions.

### Reads and scans

- `cedar_get`: caller-provided output buffer.
- `cedar_get_alloc`: allocated output buffer; release with `cedar_free`.
- `cedar_exists`, `cedar_count`, `cedar_count_range`, `cedar_count_prefix`.
- `cedar_scan`, `cedar_scan_reverse`, `cedar_scan_prefix`, `cedar_scan_page`.

Scan callbacks receive borrowed slices. Returning non-zero stops the scan.

### Diagnostics and maintenance

- `cedar_get_stats`, `cedar_get_info`, `cedar_analyze`.
- `cedar_verify`: checks WAL structure/checksums/sequences and compares a replayed index to the active index.
- `cedar_backup`: copies WAL to another path.
- `cedar_snapshot_export` / `cedar_snapshot_restore`.
- `cedar_compact`: rewrite WAL to the current live set.
- `cedar_checkpoint`: snapshot then compact.

## Binary codec (`codec.h`)

Encoder functions append primitive values to a bounded dynamic buffer. Decoder functions advance a cursor only when the requested value is available. `cedar_decoder_remaining` reports unread bytes. `cedar_decode_bytes` returns a borrowed slice.

## Typed rows (`record.h`)

`cedar_row_encode` writes a versioned typed record. `cedar_row_decode` allocates the field array; call `cedar_row_free` for the array. Variable-length data slices refer to the decoder input and are not independently allocated. `cedar_row_validate` checks a complete encoded row, `cedar_row_field_at` returns one borrowed field, `cedar_row_project` serializes a selected field subset, and `cedar_row_compare` compares rows field-by-field.

## Byte utilities (`bytes.h`)

- Hex encode/decode.
- Binary equality and lexicographic comparison.
- Prefix successor for deriving a finite exclusive upper bound when one exists.
- Strict decimal u64/i64 parsing and formatting.

## Hash (`hash.h`)

`cedar_hash64` and `cedar_hash64_seeded` implement FNV-1a 64-bit. They are deterministic utility hashes, not cryptographic primitives.

## Status semantics

All public functions return a `cedar_status` unless their declaration explicitly returns another type. `cedar_status_string` provides a stable human-readable description. Callers should branch on enum values rather than parsing the text.
