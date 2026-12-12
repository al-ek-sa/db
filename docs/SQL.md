# CedarDB Native SQL 0.8.0

The SQL shell is implemented in C++17 and stores catalog entries and rows in the CedarDB C11 WAL engine. It does not link SQLite and does not create SQLite-format files.

## Build and run

```sh
sudo apt install build-essential cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
./build/cedar sql university.cdb
```

## Supported statements

```sql
CREATE TABLE students (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,
  age INTEGER
);
INSERT INTO students VALUES (1, 'Alexandra', 19);
INSERT INTO students (id, name) VALUES (2, 'Anna');
SELECT * FROM students;
SELECT name, age FROM students WHERE age >= 18 ORDER BY age DESC LIMIT 10;
UPDATE students SET age = 20 WHERE id = 1;
DELETE FROM students WHERE id = 2;
DROP TABLE students;
CREATE INDEX students_age_idx ON students(age);
EXPLAIN SELECT name FROM students WHERE age = 20;
DROP INDEX students_age_idx;
```

Supported DDL/DML in this release: `CREATE TABLE [IF NOT EXISTS]`, `DROP TABLE [IF EXISTS]`, `CREATE INDEX`, `DROP INDEX`, `INSERT ... VALUES`, `SELECT` from one table with projection, `*`, comparison predicates joined by `AND` in `WHERE`, `ORDER BY`, `LIMIT`, `UPDATE` and `DELETE`. Column constraints: `PRIMARY KEY`, `NOT NULL`, and `UNIQUE` (single-column). Types are stored as text values with basic numeric-aware comparison; type coercion is not PostgreSQL-compatible.

Shell commands: `.help`, `.tables`, `.schema TABLE`, `.headers on|off`, `.quit`.

## Storage format

Catalog schemas are stored under a reserved binary key prefix. Rows are encoded as length-prefixed typed-neutral field values under a separate table/row key prefix. All records are persisted using the CedarDB WAL and recovered by the existing WAL replay implementation. SQL data therefore uses CedarDB's own `.cdb` format.

## Explicit limitations

This is a native educational SQL subset, not a PostgreSQL replacement. Implemented relational extensions include `INNER JOIN` and `LEFT JOIN` with equality predicates, `COUNT`, `SUM`, `AVG`, `MIN`, `MAX`, and `GROUP BY`. The physical planner can select a sequential scan or a B+Tree equality index scan for a single-table predicate, and an index nested-loop join when the joined-side key has an index. `EXPLAIN SELECT ...` displays the selected access path and operators. Secondary index entries are persisted in the CedarDB WAL keyspace; the in-memory B+Tree is reconstructed from those entries when the database opens. The current planner is rule-based and intentionally small: it does not yet build a general-purpose expression AST, estimate selectivity from table statistics, reorder joins, or compare alternative plans by cost. Not yet implemented: subqueries, `HAVING`, `DISTINCT`, OR predicates, full SQL NULL three-valued logic, foreign keys, range-index scans, transactions/rollback, MVCC, concurrent sessions, TCP server, PostgreSQL wire protocol, roles/permissions, triggers, views, and crash-atomic multi-row statements. `BEGIN`, `COMMIT`, and `ROLLBACK` return an explicit unsupported-feature error. Do not use this version as a production database for valuable data.


## Joins and aggregates

Supported examples:

```sql
SELECT employees.name, departments.title
FROM employees INNER JOIN departments
  ON employees.dept_id = departments.id;

SELECT departments.title, COUNT(*), AVG(employees.salary)
FROM employees LEFT JOIN departments
  ON employees.dept_id = departments.id
GROUP BY departments.title;

SELECT COUNT(*), SUM(salary), AVG(salary), MIN(salary), MAX(salary)
FROM employees;
```

Column references may be qualified as `table.column`. Qualify names when multiple joined tables contain the same column name. Only equality join predicates are supported. `GROUP BY` supports a list of columns; non-aggregated projected columns are not yet checked for SQL-standard grouping validity.


## Secondary indexes and query plans

```sql
CREATE INDEX students_age_idx ON students(age);
EXPLAIN SELECT name FROM students WHERE age = 20;
SELECT name FROM students WHERE age = 20;
DROP INDEX students_age_idx;
```

Indexes currently support equality lookups. Index keys are normalized for the basic numeric types so values such as `20` and `20.0` can address the same indexed value. `INSERT`, `UPDATE`, and `DELETE` maintain the index keyspace. `EXPLAIN` reports `Seq Scan`, `B+Tree Index Scan`, `Nested Loop Join`, or `Index Nested Loop Join`, plus aggregate, sort, and limit operators when present. The B+Tree is an in-memory search structure; its leaf entries are persisted in the WAL-backed keyspace and used to rebuild the tree on reopen. The SQL index path is still not wired to the new page-oriented B+Tree; version 0.8.0 contains that storage subsystem as an independently tested prototype in `src/storage.*`.
