--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`static` inside a literal left open reaches a value only through `::`
--FILE--
<?php
foreach ([
    'switch ( [ static $x ) : case 1 ; echo 1 ; endswitch ;',
    '$a = [ static $x ;',
    '$a = [ static::$x ;',
    '$a = [ static fn() => 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch ( [ static $x ) : case 1 ; echo 1 ; endswitch ;": syntax error, unexpected variable "$x", expecting "::" @1
"$a = [ static $x ;": syntax error, unexpected variable "$x", expecting "::" @1
"$a = [ static::$x ;": syntax error, unexpected token ";", expecting "]" @1
"$a = [ static fn() => 1 ;": syntax error, unexpected token ";", expecting "]" @1
