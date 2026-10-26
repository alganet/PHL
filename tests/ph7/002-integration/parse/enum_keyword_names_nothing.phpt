--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
enum before a name is php's keyword, which names nothing
--FILE--
<?php
foreach ([
    'enum enum E {}',
    'class enum E {}',
    'class A extends enum B {}',
    'class B { use enum C; }',
    'echo enum E;',
    '$x = [enum E];',
    'f(enum E);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class enum {}
function enum() { return "f"; }
const enum = "c";
$enum = "v";
echo get_class(new enum), enum(), enum, $enum, "\n";
--EXPECT--
"enum enum E {}": syntax error, unexpected token "enum", expecting identifier @1
"class enum E {}": syntax error, unexpected token "enum", expecting identifier @1
"class A extends enum B {}": syntax error, unexpected token "enum" @1
"class B { use enum C; }": syntax error, unexpected token "enum" @1
"echo enum E;": syntax error, unexpected token "enum" @1
"$x = [enum E];": syntax error, unexpected token "enum", expecting "]" @1
"f(enum E);": syntax error, unexpected identifier "E", expecting ":" @1
enumfcv
