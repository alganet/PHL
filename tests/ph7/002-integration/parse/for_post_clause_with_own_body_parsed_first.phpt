--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A for() third clause's parse error wins over the body's when the clause holds a closure, match or class body
--DESCRIPTION--
php parses the whole third clause where it is written, a closure, match or
anonymous class body inside it included, before the loop body it runs after.
--FILE--
<?php
foreach ([
    'for (;;$i = (function () { return 1 2; })()) { $x = ; }',
    'for (;;$i = match(1) { 1 => 2 3 }) { $x = ; }',
    'for (;;$i = new class { public $x = 1 2; }) { $x = ; }',
    'for (;;$i = fn() => 1 2) { $x = ; }',
    'for (;;$i = (function () { $a = 1; return $a 2; })()) { $x = ; }',
    'for ($i = 0; $i < 2; $i = (function () use ($i) { return $i + 1; })()) { echo $i; }',
    'for ($i = 0; $i < 2; $i = match($i) { 0 => 1, default => 9 }) { echo $i; }',
    'for ($i = 0, $o = []; $i < 2; $i++, $o[] = new class { public $v = 1; }) {} echo count($o), get_class($o[0]) === get_class($o[1]) ? "same" : "diff";',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"for (;;$i = (function () { return 1 2; })()) { $x = ; }": syntax error, unexpected integer "2", expecting ";"
"for (;;$i = match(1) { 1 => 2 3 }) { $x = ; }": syntax error, unexpected integer "3", expecting "}"
"for (;;$i = new class { public $x = 1 2; }) { $x = ; }": syntax error, unexpected integer "2", expecting "," or ";"
"for (;;$i = fn() => 1 2) { $x = ; }": syntax error, unexpected integer "2", expecting ")"
"for (;;$i = (function () { $a = 1; return $a 2; })()) { $x = ; }": syntax error, unexpected integer "2", expecting ";"
01"for ($i = 0; $i < 2; $i = (function () use ($i) { return $i + 1; })()) { echo $i; }": ran
01"for ($i = 0; $i < 2; $i = match($i) { 0 => 1, default => 9 }) { echo $i; }": ran
2same"for ($i = 0, $o = []; $i < 2; $i++, $o[] = new class { public $v = 1; }) {} echo count($o), get_class($o[0]) === get_class($o[1]) ? \"same\" : \"diff\";": ran
