--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment operator right after a by-reference source is named
--FILE--
<?php
foreach ([
    '$s = & $o = 1 ;',
    '$s =& $o += 1 ;',
    '$s = & $o -> p = ;',
    '$s = & $a [ 0 ] -> b ( ) -> c = 1 ;',
    '$s = & A :: $p = 1 ;',
    '$s = & A::f() -> p = 1 ;',
    '$s = & ${"a"} = 1 ;',
    'f( $s = & $o = 1 );',
    '$a = $b = & $c ; echo "ok";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s = & $o = 1 ;": syntax error, unexpected token "=" @1
"$s =& $o += 1 ;": syntax error, unexpected token "+=" @1
"$s = & $o -> p = ;": syntax error, unexpected token "=" @1
"$s = & $a [ 0 ] -> b ( ) -> c = 1 ;": syntax error, unexpected token "=" @1
"$s = & A :: $p = 1 ;": syntax error, unexpected token "=" @1
"$s = & A::f() -> p = 1 ;": syntax error, unexpected token "=" @1
"$s = & ${\"a\"} = 1 ;": syntax error, unexpected token "=" @1
"f( $s = & $o = 1 );": syntax error, unexpected token "=", expecting ")" @1
ok