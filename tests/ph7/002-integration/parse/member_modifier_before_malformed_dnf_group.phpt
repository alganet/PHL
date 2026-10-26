--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A malformed type group after a member modifier is named where its grammar refuses it
--FILE--
<?php
foreach ([
    'class Q1 { public ( set ) int $y = 0 ; }',
    'class Q2 { public ( ? int $p = null ; }',
    'class Q3 { abstract ( function z ( ) ; }',
    'class Q4 { public ( m function $x ) { } }',
    'class Q5 { final ( public const F = 2 ; }',
    'class Q6 { public ( A & B C ) $p; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
interface IA {} interface IB {}
class Ok { public (IA&IB)|null $p = null; public private(set) int $y = 3; }
$o = new Ok; var_dump($o->p, $o->y);
--EXPECT--
"class Q1 { public ( set ) int $y = 0 ; }": syntax error, unexpected token ")", expecting token "&" @1
"class Q2 { public ( ? int $p = null ; }": syntax error, unexpected token "?" @1
"class Q3 { abstract ( function z ( ) ; }": syntax error, unexpected token "function" @1
"class Q4 { public ( m function $x ) { } }": syntax error, unexpected token "function", expecting token "&" @1
"class Q5 { final ( public const F = 2 ; }": syntax error, unexpected token "public" @1
"class Q6 { public ( A & B C ) $p; }": syntax error, unexpected identifier "C", expecting token "&" or ")" @1
NULL
int(3)
