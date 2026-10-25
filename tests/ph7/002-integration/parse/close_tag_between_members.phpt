--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ?> between class members reads as a stray ;, wanting a member
--FILE--
<?php
foreach ([
    'class A1 { public $x; ?> x <?php }',
    'class A2 { ?> <?php }',
    'class A3 { function f() {} ?>x<?php }',
    'interface I4 { const X = 1; ?> <?php }',
    'trait T5 { ?> <?php }',
    'enum E6 { case A; ?> <?php }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A1 { public $x; ?> x <?php }": syntax error, unexpected token ";", expecting "function" @1
"class A2 { ?> <?php }": syntax error, unexpected token ";", expecting "function" @1
"class A3 { function f() {} ?>x<?php }": syntax error, unexpected token ";", expecting "function" @1
"interface I4 { const X = 1; ?> <?php }": syntax error, unexpected token ";", expecting "function" @1
"trait T5 { ?> <?php }": syntax error, unexpected token ";", expecting "function" @1
"enum E6 { case A; ?> <?php }": syntax error, unexpected token ";", expecting "function" @1
