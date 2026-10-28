--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's arrow body a comma ends is read up to it first
--FILE--
<?php
foreach ([
    'class P1 { public int $x { get => $this -> , x ; } }',
    'class P2 { public int $x { get => 1 , 2 ; } }',
    'class P3 { public int $x { get => 1 + , 2 ; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class P { public int $x { get => [1, 2][1] ; } }
echo (new P)->x, "\n";
--EXPECT--
"class P1 { public int $x { get => $this -> , x ; } }": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"class P2 { public int $x { get => 1 , 2 ; } }": syntax error, unexpected token "," @1
"class P3 { public int $x { get => 1 + , 2 ; } }": syntax error, unexpected token "," @1
2
