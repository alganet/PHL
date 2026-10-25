--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class whose argument list runs into its header names the header word
--FILE--
<?php
foreach ([
    '$o = new class ( 1 extends P {};',
    '$o = new class ( ( 1 ) extends P {};',
    '$o = new class ( 1 implements I {};',
    '$o = new class ( $a {};',
    '$o = new class ( 1, extends P {};',
    '$o = new class ( extends {};',
    '$o = new class (2) { public function __construct(public int $v) {} }; echo $o->v, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class ( 1 extends P {};": syntax error, unexpected token "extends", expecting ")" @1
"$o = new class ( ( 1 ) extends P {};": syntax error, unexpected token "extends", expecting ")" @1
"$o = new class ( 1 implements I {};": syntax error, unexpected token "implements", expecting ")" @1
"$o = new class ( $a {};": syntax error, unexpected token "{", expecting ")" @1
"$o = new class ( 1, extends P {};": syntax error, unexpected identifier "P", expecting ":" @1
"$o = new class ( extends {};": syntax error, unexpected token "{", expecting ":" @1
2
