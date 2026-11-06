--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SQLite3::querySingle() with its result dropped runs every statement
--FILE--
<?php
// querySingle() asks whether its answer is used, as query() does: thrown
// away, the string runs through sqlite3_exec() -- every statement in it --
// and a failure is sqlite's bare message.
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE t (v INT)');
$db->querySingle('INSERT INTO t VALUES (1); INSERT INTO t VALUES (2)');
var_dump($db->querySingle('SELECT count(*) FROM t'));
$kept = $db->querySingle('INSERT INTO t VALUES (3); INSERT INTO t VALUES (4)');
var_dump($kept, $db->querySingle('SELECT count(*) FROM t'));
$db->enableExceptions(true);
try {
    $db->querySingle('SELECT * FROM nowhere');
} catch (SQLite3Exception $e) {
    echo 'dropped: ', $e->getMessage(), "\n";
}
try {
    $kept = $db->querySingle('SELECT * FROM nowhere');
} catch (SQLite3Exception $e) {
    echo 'kept: ', $e->getMessage(), "\n";
}
--EXPECT--
int(2)
NULL
int(3)
dropped: no such table: nowhere
kept: Unable to prepare statement: no such table: nowhere
