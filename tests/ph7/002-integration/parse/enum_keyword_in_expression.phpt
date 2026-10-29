--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`enum` before a name is the enum declaration's keyword, which no expression takes
--FILE--
<?php
foreach ([
    '$x = enum E;',
    '[ ENUM E ;',
    '[ enum E : int { case A = 1 ; }',
    'array( enum E',
    '$x = new enum E;',
    'f(1, enum E);',
    '[ enum extends ;',
    'define("enum", 7); echo enum, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = enum E;": syntax error, unexpected token "enum" @1
"[ ENUM E ;": syntax error, unexpected token "enum", expecting "]" @1
"[ enum E : int { case A = 1 ; }": syntax error, unexpected token "enum", expecting "]" @1
"array( enum E": syntax error, unexpected token "enum", expecting ")" @1
"$x = new enum E;": syntax error, unexpected token "enum", expecting "class" @1
"f(1, enum E);": syntax error, unexpected identifier "E", expecting ":" @1
"[ enum extends ;": syntax error, unexpected token "extends", expecting "]" @1
7
