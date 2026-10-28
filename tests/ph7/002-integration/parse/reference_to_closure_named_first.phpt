--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure where a reference wants a variable is named at its word, before its own grammar
--FILE--
<?php
foreach ([
    '$g = & function ( ) use ( static $y ) { } ;',
    '$g = & function ( ;',
    '$g =& function ( ;',
    '$a = [ & function ( ) use ( static $y ) { } ];',
    '$a = [ 1 => & function ( ) use ( static $y ) { } ];',
    '$a & function ( ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$f = function &() { static $v = 1; return $v; };
echo $f(), "\n";
--EXPECT--
"$g = & function ( ) use ( static $y ) { } ;": syntax error, unexpected token "function" @1
"$g = & function ( ;": syntax error, unexpected token "function" @1
"$g =& function ( ;": syntax error, unexpected token "function" @1
"$a = [ & function ( ) use ( static $y ) { } ];": syntax error, unexpected token "function" @1
"$a = [ 1 => & function ( ) use ( static $y ) { } ];": syntax error, unexpected token "function" @1
"$a & function ( ;": syntax error, unexpected token ";", expecting variable @1
1
