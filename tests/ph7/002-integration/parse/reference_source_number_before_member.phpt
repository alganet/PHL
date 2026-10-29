--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A number after =& is named before a member operator after it
--FILE--
<?php
foreach ([
    '$s = & 0 -> p ;',
    '$s = & 1.5 [ 0 ] ;',
    '$s =& 0x1 :: $x ;',
    'f( $s = & 0 -> p );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s = & 0 -> p ;": syntax error, unexpected integer "0" @1
"$s = & 1.5 [ 0 ] ;": syntax error, unexpected floating-point number "1.5" @1
"$s =& 0x1 :: $x ;": syntax error, unexpected integer "0x1" @1
"f( $s = & 0 -> p );": syntax error, unexpected integer "0" @1
