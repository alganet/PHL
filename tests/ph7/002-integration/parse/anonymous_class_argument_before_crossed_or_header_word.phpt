--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class argument php refuses is named before a crossed closer or a header word cutting the list
--FILE--
<?php
foreach ([
    '$o = new class ( ( ) extends P { } ;',
    '$o = new class ( { ) extends P { } ;',
    '$o = new class ( 1 int extends P { } ;',
    '$o = new class ( 1 public extends P { ) } ;',
    '$o = new class ( 1 { ) {} ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new class (1, 2) { function __construct($a, $b) { echo $a + $b, "\n"; } };
--EXPECT--
"$o = new class ( ( ) extends P { } ;": syntax error, unexpected token ")" @1
"$o = new class ( { ) extends P { } ;": syntax error, unexpected token "{" @1
"$o = new class ( 1 int extends P { } ;": syntax error, unexpected identifier "int", expecting ")" @1
"$o = new class ( 1 public extends P { ) } ;": syntax error, unexpected token "public", expecting ")" @1
"$o = new class ( 1 { ) {} ;": syntax error, unexpected token "{", expecting ")" @1
3
