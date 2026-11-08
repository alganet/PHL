--TEST--
SQLite3::backup() reports a busy or locked source the way php words it
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE t (a); INSERT INTO t VALUES (1)');
$db2 = new SQLite3(':memory:');
var_dump($db->backup($db2), $db2->querySingle('SELECT a FROM t'));
$db3 = new SQLite3(':memory:');
var_dump($db->exec('BEGIN EXCLUSIVE'));
var_dump($db->backup($db3), $db->lastErrorCode(), $db->lastErrorMsg());
$db->enableExceptions(true);
try { $db->backup($db3); } catch (Exception $e) { echo get_class($e), ' ', $e->getCode(), ': ', $e->getMessage(), "\n"; }
--EXPECTF--
bool(true)
int(1)
bool(true)

Warning: SQLite3::backup(): Backup failed: source database is busy in %s on line 8
bool(false)
int(0)
string(12) "not an error"
SQLite3Exception 5: Backup failed: source database is busy
