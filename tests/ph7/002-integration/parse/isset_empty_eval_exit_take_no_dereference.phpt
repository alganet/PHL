--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset(), empty(), eval() and exit() take no dereference after their `)`
--FILE--
<?php
foreach ([
    'isset($c)->d;',
    'isset ( $c ) -> d ) ;',
    'isset($c)?->d;',
    'isset($c)::d;',
    'isset($c)();',
    'empty($c)[0];',
    'eval("")->d;',
    'exit()->d;',
    'die(1)[0];',
    'f(isset($c)->d);',
    '$x = [1, isset($c)->d];',
    '$a[1 + isset($c)[0]];',
    'return isset($c)->d;',
    'echo 1, isset($c)->d;',
    'echo (isset($c))[0] ?? "n", "\n";',
    'echo isset($c) ? "s" : "u", empty($c) + 1, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"isset($c)->d;": syntax error, unexpected token "->" @1
"isset ( $c ) -> d ) ;": syntax error, unexpected token "->" @1
"isset($c)?->d;": syntax error, unexpected token "?->" @1
"isset($c)::d;": syntax error, unexpected token "::" @1
"isset($c)();": syntax error, unexpected token "(" @1
"empty($c)[0];": syntax error, unexpected token "[" @1
"eval(\"\")->d;": syntax error, unexpected token "->" @1
"exit()->d;": syntax error, unexpected token "->" @1
"die(1)[0];": syntax error, unexpected token "[" @1
"f(isset($c)->d);": syntax error, unexpected token "->", expecting ")" @1
"$x = [1, isset($c)->d];": syntax error, unexpected token "->", expecting "]" @1
"$a[1 + isset($c)[0]];": syntax error, unexpected token "[", expecting "]" @1
"return isset($c)->d;": syntax error, unexpected token "->", expecting ";" @1
"echo 1, isset($c)->d;": syntax error, unexpected token "->", expecting "," or ";" @1
n
u2
