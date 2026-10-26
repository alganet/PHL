--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute is not named by a bare reserved word
--FILE--
<?php
foreach ([
    '#[default] function g1() {}',
    '#[A, new] function g2() {}',
    '#[list(1)] function g3() {}',
    '#[__LINE__] function g4() {}',
    '#[readonly] function g5() {}',
    '#[A, callable, B] function g6() {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[\Default, Default\A, A\New]
function h() {}
$r = new ReflectionFunction('h');
foreach ($r->getAttributes() as $a) {
    echo $a->getName(), "\n";
}
--EXPECT--
"#[default] function g1() {}": syntax error, unexpected token "default" @1
"#[A, new] function g2() {}": syntax error, unexpected token "new", expecting "]" @1
"#[list(1)] function g3() {}": syntax error, unexpected token "list" @1
"#[__LINE__] function g4() {}": syntax error, unexpected token "__LINE__" @1
"#[readonly] function g5() {}": syntax error, unexpected token "readonly" @1
"#[A, callable, B] function g6() {}": syntax error, unexpected token "callable", expecting "]" @1
Default
Default\A
A\New
