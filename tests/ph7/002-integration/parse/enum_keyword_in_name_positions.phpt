--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`enum` before a name is php's enum keyword where a function, use, const or goto name belongs; alone it is still a name
--FILE--
<?php
foreach ([
    'function enum E { }',
    'use enum E;',
    'const enum E = 1;',
    'goto enum E;',
    'class C1 { const enum E = 1; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
function enum() { return "a function named enum"; }
class C2 { const enum = "a constant named enum"; }
echo enum(), "\n", C2::enum, "\n";
?>
--EXPECT--
"function enum E { }": syntax error, unexpected token "enum", expecting "("
"use enum E;": syntax error, unexpected token "enum"
"const enum E = 1;": syntax error, unexpected token "enum", expecting identifier
"goto enum E;": syntax error, unexpected token "enum", expecting identifier
"class C1 { const enum E = 1; }": syntax error, unexpected identifier "E", expecting "="
a function named enum
a constant named enum
