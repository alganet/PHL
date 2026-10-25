--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match, closure or anonymous class body is judged before a second operand after it
--FILE--
<?php
foreach ([
    'match(1) { 1, } 2 => 3 };',
    'match(1) { $a } 1 => 2 };',
    'f(match(1) { 1, } 2);',
    '$a = [match(1) { , } 2];',
    '$f = function () { 1 2; } 3;',
    '$o = new class { public $x = ; } 1;',
    '$o = new class { } 1;',
    'echo match(1) { 1 => 2 } 3;',
    'echo match(2) { 1 => "a", 2 => (function () { return "b"; })() }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"match(1) { 1, } 2 => 3 };": syntax error, unexpected token "}", expecting "=>" @1
"match(1) { $a } 1 => 2 };": syntax error, unexpected token "}", expecting "=>" @1
"f(match(1) { 1, } 2);": syntax error, unexpected token "}", expecting "=>" @1
"$a = [match(1) { , } 2];": syntax error, unexpected token ",", expecting "}" @1
"$f = function () { 1 2; } 3;": syntax error, unexpected integer "2" @1
"$o = new class { public $x = ; } 1;": syntax error, unexpected token ";" @1
"$o = new class { } 1;": syntax error, unexpected integer "1" @1
"echo match(1) { 1 => 2 } 3;": syntax error, unexpected integer "3", expecting "," or ";" @1
b
