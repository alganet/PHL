--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `:` before a reserved word is named before the word's own refusal
--FILE--
<?php
foreach ([
    'f() : function {',
    '\Generator & refgen ( ) : function { yield 1; }',
    '$a : fn {',
    'f(1 : function {',
    '$x = $a ? 1 : fn {',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 0;
$f = $a ? 1 : static fn() => 2;
echo $f(), "\n";
--EXPECT--
"f() : function {": syntax error, unexpected token ":" @1
"\\Generator & refgen ( ) : function { yield 1; }": syntax error, unexpected token ":" @1
"$a : fn {": syntax error, unexpected token ":" @1
"f(1 : function {": syntax error, unexpected token ":", expecting ")" @1
"$x = $a ? 1 : fn {": syntax error, unexpected token "{", expecting "(" @1
2
