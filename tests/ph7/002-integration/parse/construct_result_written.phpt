--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write to isset(), empty() or eval() is named at the operator
--FILE--
<?php
foreach ([
    'isset ( $a ) = 1 ;',
    'empty ( $a ) += 1 ;',
    'eval("") = 1 ;',
    'f( isset ( $a ) = 1 );',
    '$x = [ empty($a) = 1 ];',
    'isset ( $a , $b [ 0 ] ) = ;',
    '--isset($a);',
    'unset(isset($a));',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"isset ( $a ) = 1 ;": syntax error, unexpected token "=" @1
"empty ( $a ) += 1 ;": syntax error, unexpected token "+=" @1
"eval(\"\") = 1 ;": syntax error, unexpected token "=" @1
"f( isset ( $a ) = 1 );": syntax error, unexpected token "=", expecting ")" @1
"$x = [ empty($a) = 1 ];": syntax error, unexpected token "=", expecting "]" @1
"isset ( $a , $b [ 0 ] ) = ;": syntax error, unexpected token "=" @1
"--isset($a);": syntax error, unexpected token "isset" @1
"unset(isset($a));": syntax error, unexpected token "isset" @1
