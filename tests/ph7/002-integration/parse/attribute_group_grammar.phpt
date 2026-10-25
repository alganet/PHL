--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group is held to php's grammar: names, argument lists, commas
--FILE--
<?php
foreach ([
    '#[] function f1() {}',
    '#[,] function f2() {}',
    '#[A, 1] function f3() {}',
    '#[A B] function f4() {}',
    "#[\nA\nB] function f5() {}",
    '#[1] function f6() {}',
    '#[A(] function f7() {}',
    '#[A\] function f8() {}',
    '#[A::B] function f9() {}',
    'class C1 { #[] public $x; }',
    'function f10(#[] $x) {}',
    '#[A(1), \B, namespace\C,] function f11() {} echo count((new ReflectionFunction("f11"))->getAttributes()), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"#[] function f1() {}": syntax error, unexpected token "]" @1
"#[,] function f2() {}": syntax error, unexpected token "," @1
"#[A, 1] function f3() {}": syntax error, unexpected integer "1", expecting "]" @1
"#[A B] function f4() {}": syntax error, unexpected identifier "B", expecting "]" @1
"#[\nA\nB] function f5() {}": syntax error, unexpected identifier "B", expecting "]" @3
"#[1] function f6() {}": syntax error, unexpected integer "1" @1
"#[A(] function f7() {}": Unclosed '(' does not match ']' @1
"#[A\\] function f8() {}": syntax error, unexpected token "\", expecting "]" @1
"#[A::B] function f9() {}": syntax error, unexpected token "::", expecting "]" @1
"class C1 { #[] public $x; }": syntax error, unexpected token "]" @1
"function f10(#[] $x) {}": syntax error, unexpected token "]" @1
3
