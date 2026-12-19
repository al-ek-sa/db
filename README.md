# CedarDB 0.8.0

CedarDB — учебно-исследовательская embedded СУБД на C11/C++17. В основе — собственный append-only WAL, CRC32, восстановление индекса, бинарный key/value API и нативный SQL-поднабор, который хранит каталог и строки непосредственно через CedarDB WAL. SQLite не используется.

## Demo

[▶ Watch CedarDB Demo](./демонстрация.webm)

## Быстрый запуск (Ubuntu)

```bash
sudo apt update
sudo apt install build-essential cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/cedar sql university.cdb
```

Пример в консоли:

```sql
CREATE TABLE students (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  age INTEGER
);
INSERT INTO students VALUES (1, 'Alexandra', 19);
INSERT INTO students VALUES (2, 'Anna', 20);
SELECT * FROM students ORDER BY age DESC;
UPDATE students SET age = 20 WHERE id = 1;
DELETE FROM students WHERE id = 2;
```

Команды оболочки: `.help`, `.tables`, `.schema TABLE`, `.headers on|off`, `.quit`.

## Реализовано

- C11 embedded key/value engine: CRUD, binary keys/values, sorted in-memory index, WAL append/replay, CRC32, sequence numbers.
- Read-only mode, advisory file locks, batch helpers, range/prefix/reverse/page scans.
- WAL verification, backup, snapshot, compaction/checkpoint, diagnostics.
- C API, KV CLI, codecs, typed record serialization, byte utilities and hash.
- Native SQL lexer/tokenizer and parser for the documented subset.
- SQL catalog and row records persist in the CedarDB WAL; no SQLite dependency.
- CREATE/DROP TABLE and CREATE/DROP INDEX, INSERT VALUES, SELECT projection and `*`, comparison predicates joined by AND in WHERE, ORDER BY, LIMIT, UPDATE, DELETE.
- Column-level PRIMARY KEY, NOT NULL and UNIQUE constraints.
- B+Tree secondary indexes persisted as WAL keyspace entries and reconstructed on database open.
- Rule-based physical planner for sequential scans, equality index scans, nested-loop joins and index nested-loop joins.
- `EXPLAIN SELECT ...` to inspect the chosen access path and operators.

## SQL scope and limitations

This is not a full PostgreSQL implementation. The SQL layer supports single-table queries, INNER JOIN and LEFT JOIN with equality predicates, COUNT/SUM/AVG/MIN/MAX, and GROUP BY. Still not implemented: subqueries, a general expression AST, HAVING, DISTINCT, OR predicate trees, full SQL NULL three-valued logic, foreign keys, range-index scans, a cost-based optimizer with statistics and join reordering, atomic multi-statement transactions and rollback, MVCC, concurrent sessions, TCP server, PostgreSQL wire protocol, users/roles/permissions, triggers, views, and stored procedures. The SQL secondary indexes still use the 0.7.0 WAL-entry + in-memory-tree path. Version 0.8.0 adds a separate experimental page-oriented B+Tree and buffer-pool storage component (`src/storage.*`); it is tested independently and is not yet wired into SQL `CREATE INDEX` or the query executor. The page store currently supports equality lookup and insertion, not deletion/range scans, and does not yet provide WAL/atomic page updates, checksums, concurrent latching, or crash-safe root publication. Type coercion and SQL semantics are intentionally limited. Do not use this educational build for valuable production data.

See [docs/SQL.md](docs/SQL.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/API.md](docs/API.md), and [docs/TESTING.md](docs/TESTING.md).

## Legacy KV CLI

```bash
./build/cedar put ./kv.cdb hello world
./build/cedar get ./kv.cdb hello
./build/cedar stats ./kv.cdb
./build/cedar check ./kv.cdb
```

SQL files and KV files both use the CedarDB WAL-backed format, but the keyspaces are reserved and should not be manipulated through the raw KV CLI while SQL tables are in use.
