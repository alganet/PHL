--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in an anonymous class's constructor arguments wants the list's )
--FILE--
<?php
foreach ([
    '$o = new class ( 1 1 ) {};',
    '$o = new readonly class ( 1 1 ) {};',
    '$o = new class ( 1 => ) {};',
    '$o = new class ( 1, * ) {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$o = new class ( 1, 2, ) { public function __construct(public $a, public $b) {} };
echo $o->a + $o->b, "\n";
--EXPECT--
"$o = new class ( 1 1 ) {};": syntax error, unexpected integer "1", expecting ")" @1
"$o = new readonly class ( 1 1 ) {};": syntax error, unexpected integer "1", expecting ")" @1
"$o = new class ( 1 => ) {};": syntax error, unexpected token "=>", expecting ")" @1
"$o = new class ( 1, * ) {};": syntax error, unexpected token "*", expecting ")" @1
3
