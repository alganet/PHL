--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A PDOStatement goes with its object, and with it its hold on the connection: a connection that ran a query is destroyed when its last holder goes, and query loops do not grow memory
--EXTENSIONS--
pdo_sqlite
--FILE--
<?php
class MyPDO extends PDO { function __destruct() { echo "connection gone\n"; } }
$db = new MyPDO('sqlite::memory:');
$st = $db->query('select 1');
$st->fetchAll();
echo "dropping\n";
unset($st, $db);
echo "after unset\n";
$db = new MyPDO('sqlite::memory:');
$db->prepare('select ?')->execute([1]);
unset($db);
echo "after second\n";
/* a statement goes with its object: query loops do not grow memory */
$db = new PDO('sqlite::memory:');
$db->exec('create table t(a)'); $db->exec('insert into t values (1),(2),(3)');
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
echo 'query: ', flat(function () use ($db) { $db->query('select a from t')->fetchAll(); }), "\n";
echo 'prepare+bind: ', flat(function () use ($db) { $s = $db->prepare('select ? as v'); $v = 1; $s->bindParam(1, $v); $s->execute(); $s->fetch(); }), "\n";
echo 'lazy row: ', flat(function () use ($db) { $s = $db->query('select a from t'); $r = $s->fetch(PDO::FETCH_LAZY); $r->a; }), "\n";
echo 'iterated: ', flat(function () use ($db) { foreach ($db->query('select a from t') as $row) {} }), "\n";
/* a lazy row keeps its statement */
$r = $db->query('select a from t')->fetch(PDO::FETCH_LAZY);
var_dump($r->a);
--EXPECT--
dropping
connection gone
after unset
connection gone
after second
query: flat
prepare+bind: flat
lazy row: flat
iterated: flat
int(1)
