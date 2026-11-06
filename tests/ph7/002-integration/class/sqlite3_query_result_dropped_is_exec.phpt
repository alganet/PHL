--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SQLite3::query() with its result dropped runs every statement
--FILE--
<?php
// SQLite3::query() whose result the statement throws away is sqlite3_exec()
// in php: every statement of the string runs, a failure is sqlite's bare
// message, and the answer is false. Kept, the result is a prepared FIRST
// statement, as before.
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE t (v INT)');
$db->query('INSERT INTO t VALUES (1); INSERT INTO t VALUES (2)');
var_dump($db->querySingle('SELECT count(*) FROM t'));
$kept = $db->query('INSERT INTO t VALUES (3); INSERT INTO t VALUES (4)');
var_dump($kept instanceof SQLite3Result, $db->querySingle('SELECT count(*) FROM t'));
$db->enableExceptions(true);
foreach (['dropped' => function () use ($db) { $db->query('SELECT * FROM missing'); }, 'kept' => function () use ($db) { $r = $db->query('SELECT * FROM missing'); return $r; }] as $how => $f) {
    try {
        $f();
    } catch (Exception $e) {
        echo "$how: ", $e->getMessage(), "\n";
    }
}
--EXPECT--
int(2)
bool(true)
int(3)
dropped: no such table: missing
kept: Unable to prepare statement: no such table: missing
