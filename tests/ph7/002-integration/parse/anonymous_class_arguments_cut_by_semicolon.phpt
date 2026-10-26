--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; cutting an anonymous class's constructor arguments short names what the list wanted
--FILE--
<?php
foreach ([
    '$o = new class ( 1 ; ) {};',
    '$o = new class ( 1, ; ) {};',
    '$o = new class ( f(1 ; ) {};',
    '$o = new class ( (1 ; ) {};',
    '$o = new class ( [1 ; ) {};',
    '$o = new class ( 1 + ; ) {};',
    '$o = new class ( ; ) {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class ( 1 ; ) {};": syntax error, unexpected token ";", expecting ")" @1
"$o = new class ( 1, ; ) {};": syntax error, unexpected token ";", expecting ")" @1
"$o = new class ( f(1 ; ) {};": syntax error, unexpected token ";", expecting ")" @1
"$o = new class ( (1 ; ) {};": syntax error, unexpected token ";" @1
"$o = new class ( [1 ; ) {};": syntax error, unexpected token ";", expecting "]" @1
"$o = new class ( 1 + ; ) {};": syntax error, unexpected token ";" @1
"$o = new class ( ; ) {};": syntax error, unexpected token ";" @1
