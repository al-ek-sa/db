# CedarDB architecture 0.8.0

```text
SQL REPL (C++17)
  -> lexer / parser
  -> catalog and name resolution
  -> rule-based physical planner
       |-> sequential scan
       |-> B+Tree equality index scan
       |-> nested-loop join / index nested-loop join
       |-> filter / aggregate / sort / limit
  -> relational executor
  -> CedarDB C API
  -> sorted KV index + append-only WAL + CRC32
```

The native SQL implementation is in `src/native_sql.cpp`; the B+Tree implementation is in `src/btree.hpp`. It does not depend on SQLite. Catalog records use reserved keys beginning with byte `0x01`; table rows use `0x02R`, table name, a zero separator, and an 8-byte big-endian row identifier. Secondary index metadata uses `0x01I`; index entries use `0x03I`. Both table rows and secondary index entries are persisted through the CedarDB WAL. On open, the SQL layer reads the persisted index entries and reconstructs the in-memory B+Tree.

The planner currently recognizes equality predicates on indexed columns and can select a B+Tree index scan for a single-table query. For joins, it can select an index nested-loop join when the right-side join column is indexed; otherwise it uses a nested-loop join. `EXPLAIN SELECT` reports the selected access path and operators. The planner is rule-based, not cost-based: there are no table statistics, selectivity estimates, join reordering, general expression AST, or alternative-plan search yet.

The B+Tree is currently an in-memory node structure with leaf splits and duplicate-key row-id lists. Its leaf entries are persisted as WAL keyspace records and used to rebuild the tree. It is not yet a page-oriented on-disk B+Tree; page allocation, node serialization, buffer pool, range scans, merge/rebalance on deletion, and crash-atomic index maintenance remain future work.

The underlying generic KV engine remains an independent public C API. Its own primary in-memory key index is a sorted vector, so lookup is logarithmic but insert/delete may shift O(n) entries. This is separate from the SQL secondary B+Tree indexes. WAL records are append-only and protected with CRC32; recovery replays the journal into the KV index.


## 0.8.0 page storage milestone

`src/storage.hpp` and `src/storage.cpp` introduce an experimental physical page subsystem separate from the SQL index path:

- `PageFile` stores fixed-size 4096-byte pages in a dedicated file. Page 0 contains the file magic and root page identifier; page identifiers are allocated by appending pages.
- `BufferPool` manages a bounded frame array, pin counts, dirty flags and an LRU-style replacement clock. Dirty unpinned pages are written back on eviction or `flush_all()`.
- `DiskBPlusTree` serializes leaf/internal nodes into pages, splits nodes on insertion, stores duplicate row-id lists and reloads the root from page 0 after reopening the file.
- The storage integration test inserts 1800 keys, forces multiple levels/splits, checks duplicate keys, closes the tree and verifies all keys after reopening with a smaller buffer pool.

This is a distinct storage-engine prototype, not yet the backing implementation for SQL secondary indexes. SQL `CREATE INDEX` continues to use the WAL keyspace plus the older in-memory `BPlusTree`. The page file currently has no WAL, page checksums, free-page reuse, delete/rebalance, range scan, concurrent page latches, crash-atomic root update or recovery protocol. `flush()` is a process-level flush, not a guarantee of durable fsync semantics on every filesystem. The next integration step is to make the page file part of database lifecycle and replace the SQL index's rebuild-on-open path only after recovery and atomicity are implemented.
