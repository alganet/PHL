--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's parameter list nothing closes is read for its parameters before the crossing brace is named
--FILE--
<?php
foreach ([
    'class P1 { public int $x { set ( => $value * 2 ; } }',
    'class P2 { public int $x { set ( $v => 1; } }',
    'class P3 { public int $x { set ( $v ; } }',
    'class P4 { public int $x { set ( $v , $w ; } }',
    'class P5 { public int $x { set ( } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Q { public int $x { set ( int $v ) { $this->x = $v * 2; } } }
$q = new Q;
$q->x = 4;
echo $q->x, "\n";
--EXPECT--
"class P1 { public int $x { set ( => $value * 2 ; } }": syntax error, unexpected token "=>", expecting variable @1
"class P2 { public int $x { set ( $v => 1; } }": syntax error, unexpected token "=>", expecting ")" @1
"class P3 { public int $x { set ( $v ; } }": syntax error, unexpected token ";", expecting ")" @1
"class P4 { public int $x { set ( $v , $w ; } }": syntax error, unexpected token ";", expecting ")" @1
"class P5 { public int $x { set ( } }": Unclosed '(' does not match '}' @1
8
