--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Pdo\Sqlite callbacks may declare by-reference parameters as php allows
--EXTENSIONS--
pdo_sqlite
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$db = new Pdo\Sqlite('sqlite::memory:');
$db->exec("CREATE TABLE tag (t)");
$db->exec("INSERT INTO tag VALUES ('red'), ('blue')");

// an aggregate's context is passed by reference, without a word
$db->createAggregate(
    'joined',
    function (&$context, $row, $value) { $context .= ($context === null ? '' : ',') . $value; return $context; },
    function (&$context, $rows) { return "$context ($rows)"; }
);
var_dump($db->query("SELECT joined(t) FROM tag")->fetchColumn());

// what a step RETURNS is the context, whatever it wrote
$db->createAggregate('lost', function (&$context, $row, $value) { $context = 'kept?'; }, fn(&$c) => var_export($c, true));
var_dump($db->query("SELECT lost(t) FROM tag")->fetchColumn());

// a scalar function's by-reference parameter is php's warning and a copy
$db->createFunction('bump', function (&$n) { $n++; return $n; });
var_dump($db->query("SELECT bump(41)")->fetchColumn());
?>
--EXPECTF--
string(12) "red,blue (3)"
string(4) "NULL"

Warning: {closure:%s:19}(): Argument #1 ($n) must be passed by reference, value given in %s on line 20
int(42)
