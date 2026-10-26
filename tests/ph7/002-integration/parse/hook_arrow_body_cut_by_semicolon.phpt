--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside a bracket a property hook's arrow body left open is named there
--FILE--
<?php
foreach ([
    'class P1 { public int $x { get => ( 1 ; } }',
    'class P2 { public int $x { get => 1; set => $value * ( 2 ; } }',
    'class P3 { public int $x { get => [1 ; } }',
    'class P4 { public int $x { get => f(1 ; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Ok { public $x { get => (function () { return [7, 8][0]; })(); } }
echo (new Ok)->x, "\n";
--EXPECT--
"class P1 { public int $x { get => ( 1 ; } }": syntax error, unexpected token ";" @1
"class P2 { public int $x { get => 1; set => $value * ( 2 ; } }": syntax error, unexpected token ";" @1
"class P3 { public int $x { get => [1 ; } }": syntax error, unexpected token ";", expecting "]" @1
"class P4 { public int $x { get => f(1 ; } }": syntax error, unexpected token ";", expecting ")" @1
7
