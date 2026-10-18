--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getColumnMeta() reports php's sqlite error state, and false for a statement not executed or closed
--SKIPIF--
<?php if (!extension_loaded("pdo_sqlite")) echo "skip needs pdo_sqlite"; ?>
--FILE--
<?php
// getColumnMeta() past the last column reports what sqlite3_errcode() holds in
// php's driver: 100 while its cursor sits on a row, nothing once its fetch met
// the end (the statement was reset), 25 after a column read on a reset one --
// and a statement not executed, or closed by closeCursor(), answers false.
$db = new PDO('sqlite::memory:');
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);
$db->exec('CREATE TABLE t (a INT)'); $db->exec('INSERT INTO t VALUES (1),(2)');
$m = function ($s, $l, $i = 3) {
    try { $r = $s->getColumnMeta($i); echo "$l: ", $r === false ? 'false' : $r['name'], ' ', $s->errorCode(), "\n"; }
    catch (Throwable $e) { echo "$l: ", get_class($e), ' ', $e->getMessage(), "\n"; }
};
$s = $db->query('SELECT a FROM t'); $m($s, 'fresh');
$s->fetch(); $m($s, 'one');
$s->fetch(); $m($s, 'two');
$s->fetch(); $m($s, 'done');
$m($s, 'meta on done', 0); $m($s, 'after meta');
$s = $db->query('SELECT a FROM t'); $s->fetchAll(); $m($s, 'all');
$s = $db->query('SELECT a FROM t'); $s->closeCursor(); $m($s, 'closed', 0); var_dump($s->columnCount());
$s = $db->prepare('SELECT a FROM t'); $m($s, 'prepared', 0); var_dump($s->columnCount());
$s->execute(); $m($s, 'executed', 0);
try { $s->getColumnMeta(-1); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
fresh: PDOException SQLSTATE[HY000]: General error: 100 another row available
one: PDOException SQLSTATE[HY000]: General error: 100 another row available
two: PDOException SQLSTATE[HY000]: General error: 100 another row available
done: false 00000
meta on done: a 00000
after meta: PDOException SQLSTATE[HY000]: General error: 25 column index out of range
all: false 00000
closed: false 00000
int(1)
prepared: false 00000
int(0)
executed: a 00000
PDOStatement::getColumnMeta(): Argument #1 ($column) must be greater than or equal to 0
