--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group with no declaration after it is php's parse error at what follows
--FILE--
<?php
foreach ([
    '#[X] echo 1;',
    '#[X] $a = 1;',
    'if (1) { #[X] }',
    'class A1 { function f() { #[X] } }',
    'class A2 { #[X] }',
    'class A3 { public $a; #[X] #[Y] }',
    'interface I4 { #[X] }',
    'enum E5 { #[X] }',
    '#[X]',
    'if (1) { #[X] function g() {} } class A6 { #[X] public $a; } echo "ok\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"#[X] echo 1;": syntax error, unexpected token "echo" @1
"#[X] $a = 1;": syntax error, unexpected variable "$a" @1
"if (1) { #[X] }": syntax error, unexpected token "}" @1
"class A1 { function f() { #[X] } }": syntax error, unexpected token "}" @1
"class A2 { #[X] }": syntax error, unexpected token "}", expecting "function" @1
"class A3 { public $a; #[X] #[Y] }": syntax error, unexpected token "}", expecting "function" @1
"interface I4 { #[X] }": syntax error, unexpected token "}", expecting "function" @1
"enum E5 { #[X] }": syntax error, unexpected token "}", expecting "function" @1
"#[X]": syntax error, unexpected end of file @1
ok
