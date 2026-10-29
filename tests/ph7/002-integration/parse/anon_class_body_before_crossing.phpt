--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class body is read before a bracket crossing it is named, as a named class's is
--FILE--
<?php
foreach ([
    '$o = new class ( 1 ) extends P { public function __construct ( public int $v ; { } } );',
    '$o ( new class ( 1 ) extends P { public function __construct = public int $v ) { } } ;',
    '$o = new class { public function f() { return [1 ); } };',
    'f(new class { function f() { ( ] } });',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class ( 1 ) extends P { public function __construct ( public int $v ; { } } );": syntax error, unexpected token ";", expecting ")" @1
"$o ( new class ( 1 ) extends P { public function __construct = public int $v ) { } } ;": syntax error, unexpected token "=", expecting "(" @1
"$o = new class { public function f() { return [1 ); } };": Unclosed '[' does not match ')' @1
"f(new class { function f() { ( ] } });": Unclosed '(' does not match ']' @1
