--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-ref array entry is a whole element: a `=>` after its variable is php's parse error
--FILE--
<?php
foreach ([
    '$a = [ & "k" => 2 ];',
    '$a = [ & $x => 2 ];',
    '$a = array( & f() => 2 );',
    '$a = [ & 1 => 2 ];',
    '$a = [ & $x + 1 => 2 ];',
    '$a = [ 1 => & $y => 3 ];',
    '$a = [ 1 => & -1 => 3 ];',
    '[ & $a => $b ] = $c;',
    'foreach ($a as [ 1 => $j, & $k => $v ]) ;',
    '$a = [ 1 => & $y, 2 => & $z ]; echo count($a), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ & \"k\" => 2 ];": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"$a = [ & $x => 2 ];": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"$a = array( & f() => 2 );": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"$a = [ & 1 => 2 ];": syntax error, unexpected integer "1" @1
"$a = [ & $x + 1 => 2 ];": syntax error, unexpected token "+", expecting "->" or "?->" or "[" @1
"$a = [ 1 => & $y => 3 ];": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"$a = [ 1 => & -1 => 3 ];": syntax error, unexpected token "-" @1
"[ & $a => $b ] = $c;": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"foreach ($a as [ 1 => $j, & $k => $v ]) ;": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
2
