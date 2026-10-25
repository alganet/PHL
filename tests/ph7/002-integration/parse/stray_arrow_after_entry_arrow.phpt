--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray => right after an entry's => is named with nothing expected
--FILE--
<?php
foreach ([
    '$a = ["k" => => 4];',
    '$a = array("k" => => 4);',
    'foreach ($a as $k => => $v) {}',
    'function g() { yield 1 => => 2; }',
    'echo match(1) { 1 => => 2 };',
    'f("k" => => 4);',
    '$a = [1 => 2 => 3];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [\"k\" => => 4];": syntax error, unexpected token "=>" @1
"$a = array(\"k\" => => 4);": syntax error, unexpected token "=>" @1
"foreach ($a as $k => => $v) {}": syntax error, unexpected token "=>" @1
"function g() { yield 1 => => 2; }": syntax error, unexpected token "=>" @1
"echo match(1) { 1 => => 2 };": syntax error, unexpected token "=>" @1
"f(\"k\" => => 4);": syntax error, unexpected token "=>", expecting ")" @1
"$a = [1 => 2 => 3];": syntax error, unexpected token "=>", expecting "]" @1
