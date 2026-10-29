--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference entry a ; cuts short, in a literal left open, wants its dereference
--FILE--
<?php
foreach ([
    '$x = [ 1 => & $y ;',
    '$x = [ 1, & $y->p ;',
    '$x = array( & f() ;',
    '$x = [ & $y , 1 ;',
    '$x = [ 1 => $y ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ 1 => & $y ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$x = [ 1, & $y->p ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$x = array( & f() ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$x = [ & $y , 1 ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [ 1 => $y ;": syntax error, unexpected token ";", expecting "]" @1
