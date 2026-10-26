--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside an attribute's arguments is refused there
--FILE--
<?php
foreach ([
    '#[A(1 ; 2)] function f1() {}',
    '#[A( ; )] function f2() {}',
    '#[A(1, ; 2)] function f3() {}',
    '#[A(1 + ; 2)] function f4() {}',
    '#[A(1 2 ; 3)] function f5() {}',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[Attribute] class A { function __construct(public $a = 0, public $b = 0) {} }
#[A(1, 2)] function ok() {}
$at = (new ReflectionFunction('ok'))->getAttributes()[0]->newInstance();
echo $at->a + $at->b, "\n";
--EXPECT--
"#[A(1 ; 2)] function f1() {}": syntax error, unexpected token ";", expecting ")" @1
"#[A( ; )] function f2() {}": syntax error, unexpected token ";" @1
"#[A(1, ; 2)] function f3() {}": syntax error, unexpected token ";", expecting ")" @1
"#[A(1 + ; 2)] function f4() {}": syntax error, unexpected token ";" @1
"#[A(1 2 ; 3)] function f5() {}": syntax error, unexpected integer "2", expecting ")" @1
3
