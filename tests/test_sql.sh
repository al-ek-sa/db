#!/usr/bin/env bash
set -euo pipefail
CEDAR="$1"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
DB="$TMP/native.cdb"
OUT="$(printf '%s\n' \
  'CREATE TABLE people(id INTEGER PRIMARY KEY, name TEXT NOT NULL, age INTEGER);' \
  "INSERT INTO people VALUES (1, 'Ada', 36);" \
  "INSERT INTO people VALUES (2, 'Grace', 40);" \
  'SELECT name, age FROM people WHERE age >= 36 AND id > 0 ORDER BY age DESC;' \
  'UPDATE people SET age = 37 WHERE id = 1;' \
  'DELETE FROM people WHERE id = 2;' \
  '.tables' \
  '.quit' | "$CEDAR" sql "$DB")"
grep -q 'Ada' <<<"$OUT"
grep -q 'Grace' <<<"$OUT"
grep -q 'UPDATE 1' <<<"$OUT"
grep -q 'DELETE 1' <<<"$OUT"
grep -q 'people' <<<"$OUT"
STAROUT="$(printf '%s\n' 'SELECT * FROM people;' 'SELECT people.* FROM people;' '.quit' | "$CEDAR" sql "$DB")"
grep -q 'people.id | people.name | people.age' <<<"$STAROUT"
grep -q 'Ada | 37' <<<"$STAROUT"
OUT2="$(printf '%s\n' 'SELECT name, age FROM people;' '.quit' | "$CEDAR" sql "$DB")"
grep -q 'Ada' <<<"$OUT2"
grep -q '37' <<<"$OUT2"
if grep -q 'Grace' <<<"$OUT2"; then echo 'deleted row unexpectedly persisted' >&2; exit 1; fi
RELDB="$TMP/relational.cdb"
RELOUT="$(printf '%s\n' \
  'CREATE TABLE departments(id INTEGER PRIMARY KEY, title TEXT);' \
  "INSERT INTO departments VALUES (1, 'Engineering');" \
  "INSERT INTO departments VALUES (2, 'Math');" \
  'CREATE TABLE employees(id INTEGER PRIMARY KEY, name TEXT, dept_id INTEGER, salary INTEGER);' \
  "INSERT INTO employees VALUES (1, 'Ada', 1, 100);" \
  "INSERT INTO employees VALUES (2, 'Grace', 1, 150);" \
  "INSERT INTO employees VALUES (3, 'Alan', 2, 200);" \
  "INSERT INTO employees VALUES (4, 'Linus', 99, 50);" \
  'SELECT employees.name, departments.title FROM employees INNER JOIN departments ON employees.dept_id = departments.id;' \
  'SELECT COUNT(*), SUM(salary), AVG(salary), MIN(salary), MAX(salary) FROM employees;' \
  'SELECT departments.title, COUNT(*), AVG(employees.salary) FROM employees LEFT JOIN departments ON employees.dept_id = departments.id GROUP BY departments.title;' \
  '.quit' | "$CEDAR" sql "$RELDB")"
grep -q 'Ada | Engineering' <<<"$RELOUT"
grep -q 'Grace | Engineering' <<<"$RELOUT"
grep -q 'Alan | Math' <<<"$RELOUT"
grep -q '4 | 500 | 125 | 50 | 200' <<<"$RELOUT"
grep -q 'Engineering | 2 | 125' <<<"$RELOUT"
grep -q 'Math | 1 | 200' <<<"$RELOUT"
grep -q 'NULL | 1 | 50' <<<"$RELOUT"
echo 'Native SQL shell smoke test: OK' 
IDXDB="$TMP/indexed.cdb"
IDXOUT="$(printf '%s\n' \
  'CREATE TABLE inventory(id INTEGER PRIMARY KEY, sku TEXT, qty INTEGER);' \
  "INSERT INTO inventory VALUES (1, 'A-1', 10);" \
  "INSERT INTO inventory VALUES (2, 'B-2', 20);" \
  "INSERT INTO inventory VALUES (3, 'C-3', 30);" \
  'CREATE INDEX inventory_sku_idx ON inventory(sku);' \
  'CREATE INDEX inventory_qty_idx ON inventory(qty);' \
  'SELECT id FROM inventory WHERE qty = 20.0;' \
  'EXPLAIN SELECT id FROM inventory WHERE sku = '\''B-2'\'';' \
  'SELECT id, qty FROM inventory WHERE sku = '\''B-2'\'';' \
  "UPDATE inventory SET sku = 'B-3' WHERE id = 2;" \
  'SELECT sku FROM inventory WHERE sku = '\''B-3'\'';' \
  "DELETE FROM inventory WHERE id = 1;" \
  '.quit' | "$CEDAR" sql "$IDXDB")"
grep -q 'B+Tree Index Scan using inventory_sku_idx' <<<"$IDXOUT"
grep -q '^2$' <<<"$IDXOUT"
grep -q '2 | 20' <<<"$IDXOUT"
grep -q 'B-3' <<<"$IDXOUT"
IDXREOPEN="$(printf '%s\n' \
  'EXPLAIN SELECT id FROM inventory WHERE sku = '\''B-3'\'';' \
  'SELECT id FROM inventory WHERE sku = '\''B-3'\'';' \
  'SELECT id FROM inventory WHERE sku = '\''A-1'\'';' \
  '.quit' | "$CEDAR" sql "$IDXDB")"
grep -q 'B+Tree Index Scan using inventory_sku_idx' <<<"$IDXREOPEN"
grep -q '^2$' <<<"$IDXREOPEN"
if grep -q '^1$' <<<"$IDXREOPEN"; then echo 'deleted indexed row unexpectedly returned' >&2; exit 1; fi
JOINDB="$TMP/index_join.cdb"
JOINOUT="$(printf '%s\n' \
  'CREATE TABLE teams(id INTEGER PRIMARY KEY, title TEXT);' \
  "INSERT INTO teams VALUES (1, 'Core');" \
  "INSERT INTO teams VALUES (2, 'Infra');" \
  'CREATE TABLE members(id INTEGER PRIMARY KEY, team_id INTEGER, name TEXT);' \
  "INSERT INTO members VALUES (1, 1, 'Ada');" \
  "INSERT INTO members VALUES (2, 1, 'Grace');" \
  "INSERT INTO members VALUES (3, 2, 'Linus');" \
  'CREATE INDEX members_team_idx ON members(team_id);' \
  'EXPLAIN SELECT members.name, teams.title FROM teams JOIN members ON teams.id = members.team_id;' \
  'SELECT members.name, teams.title FROM teams JOIN members ON teams.id = members.team_id;' \
  '.quit' | "$CEDAR" sql "$JOINDB")"
grep -q 'Index Nested Loop Join' <<<"$JOINOUT"
grep -q 'Ada | Core' <<<"$JOINOUT"
grep -q 'Grace | Core' <<<"$JOINOUT"
grep -q 'Linus | Infra' <<<"$JOINOUT"
JOINSTAR="$(printf '%s\n' 'SELECT * FROM teams JOIN members ON teams.id = members.team_id;' '.quit' | "$CEDAR" sql "$JOINDB")"
grep -q 'teams.id | teams.title | members.id | members.team_id | members.name' <<<"$JOINSTAR"
grep -q '1 | Core | 1 | 1 | Ada' <<<"$JOINSTAR"
DROPDB="$TMP/drop_safety.cdb"
DROPOUT="$(printf '%s\n' \
  'CREATE TABLE alpha(id INTEGER PRIMARY KEY, code TEXT);' \
  'INSERT INTO alpha VALUES (1, '\''a'\'');' \
  'CREATE TABLE beta(id INTEGER PRIMARY KEY, label TEXT);' \
  'INSERT INTO beta VALUES (7, '\''survives'\'');' \
  'CREATE INDEX alpha_code_idx ON alpha(code);' \
  'DROP INDEX alpha_code_idx;' \
  'CREATE INDEX alpha_code_idx2 ON alpha(code);' \
  'DROP TABLE alpha;' \
  'SELECT label FROM beta;' \
  '.quit' | "$CEDAR" sql "$DROPDB")"
grep -q 'survives' <<<"$DROPOUT"
DROPVERIFY="$(printf '%s\n' 'SELECT label FROM beta;' '.quit' | "$CEDAR" sql "$DROPDB")"
grep -q 'survives' <<<"$DROPVERIFY"
