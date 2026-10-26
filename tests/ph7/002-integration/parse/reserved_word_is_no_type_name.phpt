--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A word php reserves is not a type name
--FILE--
<?php
foreach ([
    'function f1( int|readonly $x ) {}',
    'function f2( ?readonly $x ) {}',
    'function f3( (A&readonly)|null $x ) {}',
    'function f4(): readonly {}',
    'class A1 { public int|readonly $x; }',
    'class A2 { function __construct( public ( readonly int $x ) ) {} }',
    'function f5( int|new $x ) {}',
    'function f6(): clone {}',
    'function f7( A&instanceof $x ) {}',
    'class A3 { public ?xor $x; }',
    'function f8( __halt_compiler $x ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class P { function __construct( public readonly int $x ) {} }
function g( X\readonly|int $x, callable $c ) { return $c($x); }
echo (new P(3))->x, g(4, 'strval'), "\n";
--EXPECT--
"function f1( int|readonly $x ) {}": syntax error, unexpected token "readonly" @1
"function f2( ?readonly $x ) {}": syntax error, unexpected token "readonly" @1
"function f3( (A&readonly)|null $x ) {}": syntax error, unexpected token "readonly" @1
"function f4(): readonly {}": syntax error, unexpected token "readonly" @1
"class A1 { public int|readonly $x; }": syntax error, unexpected token "readonly" @1
"class A2 { function __construct( public ( readonly int $x ) ) {} }": syntax error, unexpected token "readonly" @1
"function f5( int|new $x ) {}": syntax error, unexpected token "new" @1
"function f6(): clone {}": syntax error, unexpected token "clone" @1
"function f7( A&instanceof $x ) {}": syntax error, unexpected token "instanceof" @1
"class A3 { public ?xor $x; }": syntax error, unexpected token "xor" @1
"function f8( __halt_compiler $x ) {}": syntax error, unexpected token "__halt_compiler", expecting variable @1
34
