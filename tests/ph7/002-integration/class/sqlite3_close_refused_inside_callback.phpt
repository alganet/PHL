--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SQLite3::close() is refused from inside a callback
--FILE--
<?php
// sqlite is still running the statement while it calls back into the
// script, so php refuses SQLite3::close() from inside any of its callbacks.
function tryClose(SQLite3 $db, string $where): void {
    try {
        var_dump($db->close());
    } catch (Error $e) {
        echo "$where: ", $e->getMessage(), "\n";
    }
}
$db = new SQLite3(':memory:');
$db->exec('CREATE TABLE t (v TEXT); INSERT INTO t VALUES (\'b\'), (\'a\')');

$db->createFunction('shout', function ($v) use ($db) { tryClose($db, 'function'); return strtoupper($v); });
var_dump($db->querySingle('SELECT shout(v) FROM t ORDER BY v'));

$db->createAggregate('total', function ($ctx, $n, $v) use ($db) { tryClose($db, 'aggregate step'); return $ctx . $v; },
    function ($ctx) use ($db) { tryClose($db, 'aggregate final'); return $ctx; });
var_dump($db->querySingle('SELECT total(v) FROM (SELECT v FROM t ORDER BY v)'));

$db->createCollation('rev', function ($a, $b) use ($db) { tryClose($db, 'collation'); return strcmp($b, $a); });
$rows = [];
$res = $db->query('SELECT v FROM t ORDER BY v COLLATE rev');
while ($r = $res->fetchArray(SQLITE3_NUM)) { $rows[] = $r[0]; }
echo implode(',', $rows), "\n";
$res->finalize();

$db->setAuthorizer(function () use ($db) { tryClose($db, 'authorizer'); return SQLite3::OK; });
var_dump($db->querySingle('SELECT count(*) FROM t'));
$db->setAuthorizer(null);

// outside every callback the close goes ahead
var_dump($db->close());
--EXPECT--
function: Cannot close SQLite3 database while inside a callback
function: Cannot close SQLite3 database while inside a callback
string(1) "A"
aggregate step: Cannot close SQLite3 database while inside a callback
aggregate step: Cannot close SQLite3 database while inside a callback
aggregate final: Cannot close SQLite3 database while inside a callback
string(2) "ab"
collation: Cannot close SQLite3 database while inside a callback
collation: Cannot close SQLite3 database while inside a callback
b,a
authorizer: Cannot close SQLite3 database while inside a callback
authorizer: Cannot close SQLite3 database while inside a callback
authorizer: Cannot close SQLite3 database while inside a callback
int(2)
bool(true)
