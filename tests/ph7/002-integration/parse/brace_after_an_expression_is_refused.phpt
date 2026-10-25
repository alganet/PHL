--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `{` that follows an expression and names no member is refused before what it holds
--FILE--
<?php
foreach ([
    '( $a ) { case 1 : }',
    '($a) { echo 1; }',
    '$a { echo 1; }',
    'f() {} echo 1;',
    '$x = function() {} { };',
    '$x = { 1 };',
    'echo ( $a ) { case 1: }',
    'f($a { });',
    'return $a { };',
    '$x = [1, { }];',
    '$a{0};',
    '$o = new stdClass; $o->{"a b"} = 1; $n = "a b"; echo $o?->{$n}, "\n";',
    'class D { static function m() { return 2; } } $m = "m"; echo D::{$m}(), "\n";',
    'echo (function() { return 3; })(), match(1) { 1 => 4 }, "\n";',
    'echo { };',
    'return { };',
    'for (;;{) {}',
    '1 foreach ($a as $v) {}',
    'function m() { global $a, ${}; }',
    'function g() { global ${""}; ${""} = "g"; } g(); var_dump(${""});',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"( $a ) { case 1 : }": syntax error, unexpected token "{" @1
"($a) { echo 1; }": syntax error, unexpected token "{" @1
"$a { echo 1; }": syntax error, unexpected token "{" @1
"f() {} echo 1;": syntax error, unexpected token "{" @1
"$x = function() {} { };": syntax error, unexpected token "{" @1
"$x = { 1 };": syntax error, unexpected token "{" @1
"echo ( $a ) { case 1: }": syntax error, unexpected token "{", expecting "," or ";" @1
"f($a { });": syntax error, unexpected token "{", expecting ")" @1
"return $a { };": syntax error, unexpected token "{", expecting ";" @1
"$x = [1, { }];": syntax error, unexpected token "{", expecting "]" @1
"$a{0};": syntax error, unexpected token "{" @1
1
2
34
"echo { };": syntax error, unexpected token "{" @1
"return { };": syntax error, unexpected token "{", expecting ";" @1
"for (;;{) {}": syntax error, unexpected token "{", expecting ")" @1
"1 foreach ($a as $v) {}": syntax error, unexpected token "foreach" @1
"function m() { global $a, ${}; }": syntax error, unexpected token "}" @1
string(1) "g"
