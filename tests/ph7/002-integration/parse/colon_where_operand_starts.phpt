--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A colon where an operand was to start names no closer unless the position may close at once
--FILE--
<?php
foreach ([
    'enum E { case A = : 1; }',
    'class C { const A = : 1; }',
    'function f($a = : 1) {}',
    'echo 1, : 2;',
    'const A = -: 1;',
    'return :;',
    'const A = [1, : 2];',
    'echo $a++ : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"enum E { case A = : 1; }": syntax error, unexpected token ":" @1
"class C { const A = : 1; }": syntax error, unexpected token ":" @1
"function f($a = : 1) {}": syntax error, unexpected token ":" @1
"echo 1, : 2;": syntax error, unexpected token ":" @1
"const A = -: 1;": syntax error, unexpected token ":" @1
"return :;": syntax error, unexpected token ":", expecting ";" @1
"const A = [1, : 2];": syntax error, unexpected token ":", expecting "]" @1
"echo $a++ : 1;": syntax error, unexpected token ":", expecting "," or ";" @1
