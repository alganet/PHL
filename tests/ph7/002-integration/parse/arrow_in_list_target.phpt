--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A => in a destructuring target with no value before it, or after a by-reference element, is named as php names it
--FILE--
<?php
foreach ([
    'list ( "k" => => $d ) = $x ;',
    '[ "k" => => $d ] = $x ;',
    'list ( "k" => & => $d ) = $x ;',
    'list ( "k" => $d => $e ) = $x ;',
    'list ( &$d => $e ) = $x ;',
    '[ "k" => &$d[1] => $e ] = $x ;',
    'list ( & "a" => $e ) = $x ;',
    'list ( & 1 => $e ) = $x ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = ["k" => [1]];
[ "k" => &$d ] = $x;
echo $d[0], "\n";
--EXPECT--
"list ( \"k\" => => $d ) = $x ;": syntax error, unexpected token "=>" @1
"[ \"k\" => => $d ] = $x ;": syntax error, unexpected token "=>" @1
"list ( \"k\" => & => $d ) = $x ;": syntax error, unexpected token "=>" @1
"list ( \"k\" => $d => $e ) = $x ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( &$d => $e ) = $x ;": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"[ \"k\" => &$d[1] => $e ] = $x ;": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"list ( & \"a\" => $e ) = $x ;": syntax error, unexpected token "=>", expecting "->" or "?->" or "[" @1
"list ( & 1 => $e ) = $x ;": syntax error, unexpected integer "1" @1
1
