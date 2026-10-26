--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
static is no property type, nor a member of a parameter's intersection group
--FILE--
<?php
foreach ([
    'class A1 { public A|static $x; }',
    'class A2 { public ?static $x; }',
    'class A3 { public (A&static) $x; }',
    'function f1( (A&static) $x ) {}',
    'class A4 { function __construct(public (A&static)|null $x) {} }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class B {
    public static ?int $n = 3;
    public function me(): static|null { return $this; }
}
echo B::$n, get_class((new B)->me()), "\n";
--EXPECT--
"class A1 { public A|static $x; }": syntax error, unexpected token "static" @1
"class A2 { public ?static $x; }": syntax error, unexpected token "static" @1
"class A3 { public (A&static) $x; }": syntax error, unexpected token "static" @1
"function f1( (A&static) $x ) {}": syntax error, unexpected token "static" @1
"class A4 { function __construct(public (A&static)|null $x) {} }": syntax error, unexpected token "static" @1
3B
