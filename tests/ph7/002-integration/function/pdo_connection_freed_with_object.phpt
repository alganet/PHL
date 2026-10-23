--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A PDO connection's record goes with the object, so opening and dropping connections does not grow memory, and a statement keeps its connection alive and working
--EXTENSIONS--
pdo_sqlite
sqlite3
--FILE--
<?php
/* A PDO connection's record goes with the object: opening and dropping connections does not grow memory. */
function flat($fn) {
    for ($i = 0; $i < 200; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
echo 'PDO: ', flat(function () { $d = new PDO('sqlite::memory:'); }), "\n";
/* a statement made from a connection keeps it alive and working */
$st = (new PDO('sqlite::memory:'))->prepare('select 40 + 2');
$st->execute();
var_dump($st->fetchColumn());
$s3 = (new SQLite3(':memory:'))->prepare('select 6 * 7');
var_dump($s3->execute()->fetchArray(SQLITE3_NUM)[0]);
--EXPECT--
PDO: flat
int(42)
int(42)
