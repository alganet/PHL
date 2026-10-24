--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A SQLite3 connection's record goes with its object -- after every statement and result that holds it -- so opening and dropping databases does not grow memory, a result still reads after the variable is gone, and a finalized one answers php's Error
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 200; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 2000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'opened and dropped: ', flat(function () { $d = new SQLite3(':memory:'); }), "\n";
echo 'a query result dropped last: ', flat(function () { $d = new SQLite3(':memory:'); $r = $d->query('select 1'); $r->fetchArray(); }), "\n";
echo 'a statement and its result: ', flat(function () { $d = new SQLite3(':memory:'); $s = $d->prepare('select ?'); $s->bindValue(1, 2); $s->execute()->fetchArray(); }), "\n";
echo 'with a function and a blob: ', flat(function () {
    $d = new SQLite3(':memory:');
    $d->createFunction('f', fn($x) => $x);
    $d->exec('create table t(b blob)');
    $d->exec("insert into t values(x'00')");
    $b = $d->openBlob('t', 'b', 1);
    fclose($b);
    return $d->querySingle('select f(7)');
}), "\n";
/* a result keeps its database open after the variable is gone */
$d = new SQLite3(':memory:');
$d->exec('create table t(a)');
$d->exec('insert into t values (1), (2)');
$r = $d->query('select a from t order by a');
unset($d);
var_dump($r->fetchArray(SQLITE3_NUM)[0], $r->fetchArray(SQLITE3_NUM)[0]);
/* a finalized result outlives the database, and answers php's Error */
$d = new SQLite3(':memory:');
$r = $d->query('select 1');
$r->finalize();
unset($d);
try { var_dump($r->fetchArray()); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
--EXPECT--
opened and dropped: flat
a query result dropped last: flat
a statement and its result: flat
with a function and a blob: flat
int(1)
int(2)
Error: The SQLite3Result object has not been correctly initialised or is already closed
