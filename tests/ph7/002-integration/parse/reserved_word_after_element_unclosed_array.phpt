--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word after an element of an unclosed array literal is named before the end
--FILE--
<?php
foreach ([
    'static $a = [ 1 , 2 global , $b ; ] $c ;',
    'const A = [ 2 global ;',
    '$a = [ f() fn ;',
    '$a = [ $x static ;',
    '$a = [ $b instanceof C ;',
    '$a = [ 2 and 3 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"static $a = [ 1 , 2 global , $b ; ] $c ;": syntax error, unexpected token "global", expecting "]" @1
"const A = [ 2 global ;": syntax error, unexpected token "global", expecting "]" @1
"$a = [ f() fn ;": syntax error, unexpected token "fn", expecting "]" @1
"$a = [ $x static ;": syntax error, unexpected token "static", expecting "]" @1
"$a = [ $b instanceof C ;": syntax error, unexpected token ";", expecting "]" @1
"$a = [ 2 and 3 ;": syntax error, unexpected token ";", expecting "]" @1
