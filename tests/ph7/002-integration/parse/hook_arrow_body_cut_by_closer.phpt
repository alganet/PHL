--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's arrow body a closer cuts short is read before the closer is named
--FILE--
<?php
foreach ([
    'class P1 { public int $x { get => $this -> } ; }',
    'class P2 { public int $x { get => $this -> { x ; } }',
    'class P3 { public int $x { get => $this -> x ; set => $value * { 2 ; } }',
    'class P4 { public int $x { get => 1 1 } }',
    'class P5 { public int $x { get => 1 } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Q { public int $x { get => 7; } }
echo (new Q)->x, "\n";
--EXPECT--
"class P1 { public int $x { get => $this -> } ; }": syntax error, unexpected token "}", expecting identifier or variable or "{" or "$" @1
"class P2 { public int $x { get => $this -> { x ; } }": syntax error, unexpected token ";" @1
"class P3 { public int $x { get => $this -> x ; set => $value * { 2 ; } }": syntax error, unexpected token "{" @1
"class P4 { public int $x { get => 1 1 } }": syntax error, unexpected integer "1" @1
"class P5 { public int $x { get => 1 } }": syntax error, unexpected token "}" @1
7
