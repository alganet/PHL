--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A modifier run the body's `}` ends is php's parse error at the brace
--FILE--
<?php
foreach ([
    'class A1 { private } int $p; }',
    'class A2 { public static }',
    'trait T3 { protected }',
    'enum E4 { public }',
    'interface I5 { public }',
    'class A6 { readonly }',
    'class A7 { public $x = 1; } echo (new A7)->x, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { private } int $p; }": syntax error, unexpected token "}", expecting variable @1
"class A2 { public static }": syntax error, unexpected token "}", expecting variable @1
"trait T3 { protected }": syntax error, unexpected token "}", expecting variable @1
"enum E4 { public }": syntax error, unexpected token "}", expecting variable @1
"interface I5 { public }": syntax error, unexpected token "}", expecting variable @1
"class A6 { readonly }": syntax error, unexpected token "}", expecting variable @1
1
