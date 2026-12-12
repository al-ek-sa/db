# CedarDB 0.8.0 — Project Status

This document distinguishes implemented code from planned architecture.

## Implemented and exercised

- [x] C11 library and CMake build.
- [x] Binary key/value API with explicit lengths.
- [x] Append-only WAL with little-endian records, sequence numbers and CRC32.
- [x] WAL replay and writable torn-tail truncation.
- [x] Sorted in-memory index and binary-search lookup.
- [x] Prepared PUT mutations to allocate index memory before WAL commit.
- [x] Read-only mode and POSIX advisory locks (WAL + persistent sidecar lock file).
- [x] CRUD, conditional insert, compare-exchange and range delete.
- [x] Sequential batch helpers with completed-operation count (not atomic).
- [x] Range, prefix, reverse and paginated scans.
- [x] Count and analysis APIs.
- [x] WAL verification with independent replay/index comparison.
- [x] WAL backup, logical snapshot export/restore, compaction and checkpoint.
- [x] Primitive binary codec, typed row codec, byte utilities and FNV-1a hash.
- [x] CLI for text and hex CRUD plus diagnostics/maintenance commands.
- [x] Interactive SQL REPL (`cedar` / `cedar sql FILE`).
- [x] Native SQL subset: CREATE/DROP TABLE, INSERT, SELECT, UPDATE, DELETE.
- [x] Catalog and row persistence through the CedarDB WAL engine; persistence smoke test.
- [x] Core, feature, 160-case binary persistence, SQL shell, B+Tree split/lookup and index-maintenance integration test suites.
- [x] B+Tree secondary indexes with WAL-persisted index entries and startup reconstruction.
- [x] `CREATE INDEX`, `DROP INDEX`, equality index scans, index nested-loop joins and `EXPLAIN SELECT`.

## Not implemented

- [x] Native CedarDB SQL lexer, parser and basic executor for the documented subset.
- [ ] General expression AST, semantic binder and cost-based optimizer with statistics and join reordering.
- [x] Initial rule-based physical planner for Seq Scan, B+Tree Index Scan and index-assisted nested-loop joins.
- [x] Relational catalog and persistent table schemas inside the CedarDB KV/WAL format.
- [ ] Heap files, slotted pages, page manager or buffer pool.
- [x] WAL-persisted secondary-index entries backed by an in-memory B+Tree rebuilt at startup.
- [x] Experimental fixed-size page file, bounded buffer pool and page-oriented B+Tree insert/equality lookup.
- [ ] Integrate page-backed B+Tree into SQL secondary indexes and database lifecycle.
- [ ] WAL/recovery, page checksums, atomic root publication, free-page reuse, delete/rebalance and range scans.
- [ ] Native atomic SQL transactions and rollback.
- [ ] MVCC, isolation levels, row locks or thread-safe handles.
- [ ] Foreign keys, secondary indexes, views, triggers and stored procedures.
- [ ] Authentication, authorization, roles, grants or DCL enforcement.
- [ ] TCP server, PostgreSQL wire protocol or remote clients.
- [ ] Physical partitioning, distributed sharding or replication.
- [ ] WAL shipping, PITR, automated vacuum or background workers.

## Verification

The project has been configured, built and tested in Debug, Release and ASan/UBSan configurations. The test assertions remain enabled in Release builds (`-UNDEBUG`). The tests cover the listed implemented features; they do not prove production-grade crash safety, concurrency correctness or performance at large scale.

## SQL shell boundary

The SQL REPL parses and executes a documented subset natively. Catalog and rows are stored through CedarDB WAL. Unsupported features are listed in docs/SQL.md; this is not PostgreSQL-compatible or production-ready.


## 0.7.0 B+Tree and query-planning milestone

Implemented native `INNER JOIN` and `LEFT JOIN`, aggregates and GROUP BY, WAL-persisted secondary index entries, an in-memory B+Tree, equality index scans, index nested-loop joins and EXPLAIN output. The planner is rule-based and only chooses a limited set of access paths; it is not yet a general cost-based SQL planner. B+Tree node pages are not yet stored directly on disk.


## 0.8.0 physical storage milestone

Added a standalone page-oriented storage prototype: 4 KiB page file, page 0 root metadata, append-only page allocation, bounded buffer pool with pin/unpin/dirty tracking and LRU-style eviction, and a serialized disk B+Tree supporting insert/equality lookup and duplicate row ids. Reopen tests validate persistence across process-object lifetimes and multiple tree levels. This is not yet used by SQL indexes; the existing SQL index path remains WAL-backed entries reconstructed into an in-memory tree. The page subsystem is not crash-safe or concurrent and currently lacks delete, range scans, free-page reuse and page-level WAL.
