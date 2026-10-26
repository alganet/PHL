--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter list a crossing closer cuts is read to that closer, and php's scanner names it
--FILE--
<?php
foreach ([
    'class A { function __construct ( public } $v ) { } }',
    'readonly class RO { public function __construct ( public readonly } int $x ) { } }',
    'class A { function __construct ( public int } $v ) {} }',
    'class A { function a ( } : static ; }',
    'class A { function __construct ( public ; }',
    'function f(public } $v) {}',
    'function f($a = [1 }) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class P { function __construct(public $v, $w = [1, (2)]) {} }
echo (new P(3))->v, "\n";
--EXPECT--
"class A { function __construct ( public } $v ) { } }": Unclosed '(' does not match '}' @1
"readonly class RO { public function __construct ( public readonly } int $x ) { } }": Unclosed '(' does not match '}' @1
"class A { function __construct ( public int } $v ) {} }": Unclosed '(' does not match '}' @1
"class A { function a ( } : static ; }": Unclosed '(' does not match '}' @1
"class A { function __construct ( public ; }": syntax error, unexpected token ";", expecting variable @1
"function f(public } $v) {}": Unclosed '(' does not match '}' @1
"function f($a = [1 }) {}": Unclosed '[' does not match '}' @1
3
