--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class's arguments are read before its header is judged
--FILE--
<?php
foreach ([
    '$o = new class ( extends ) 1 P {};',
    '$o = new class ( $a $b ) 1 {};',
    '$o = new class ( 1 ) 1 {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new class ( a: 1, class: 2 ) { function __construct($a, $class) { echo $a + $class, "\n"; } };
--EXPECT--
"$o = new class ( extends ) 1 P {};": syntax error, unexpected token ")", expecting ":" @1
"$o = new class ( $a $b ) 1 {};": syntax error, unexpected variable "$b", expecting ")" @1
"$o = new class ( 1 ) 1 {};": syntax error, unexpected integer "1", expecting "{" @1
3
