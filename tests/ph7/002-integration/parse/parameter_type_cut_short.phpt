--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter type the list's ) or the end of the input cuts short is named there
--FILE--
<?php
foreach ([
    'function f ( ? ) {}',
    'function f ( int| ) {}',
    'function f ( A& ) {}',
    'function f ( $a, ? ) {}',
    '$f = fn ( ? ) => 1;',
    'interface I { function f ( ? ); }',
    'function f ( ?',
    'function f ( int| ',
    'class A { function f ( $a, ?',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g(?int $a, int|string $b) { return $b; }
echo g(null, "ok"), "\n";
--EXPECT--
"function f ( ? ) {}": syntax error, unexpected token ")" @1
"function f ( int| ) {}": syntax error, unexpected token ")" @1
"function f ( A& ) {}": syntax error, unexpected token ")" @1
"function f ( $a, ? ) {}": syntax error, unexpected token ")" @1
"$f = fn ( ? ) => 1;": syntax error, unexpected token ")" @1
"interface I { function f ( ? ); }": syntax error, unexpected token ")" @1
"function f ( ?": Unclosed '(' @1
"function f ( int| ": Unclosed '(' @1
"class A { function f ( $a, ?": Unclosed '(' @1
ok
