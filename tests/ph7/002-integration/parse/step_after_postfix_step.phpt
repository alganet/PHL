--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `++` or `--` right after a postfix one is php's error at it
--FILE--
<?php
foreach ([
    'a : $i ++ ++ 3 ;',
    'f( $i ++ ++ 3 );',
    '$x = $i ++ ++ $j :',
    '$x = $i -- -- $j ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"a : $i ++ ++ 3 ;": syntax error, unexpected token "++" @1
"f( $i ++ ++ 3 );": syntax error, unexpected token "++", expecting ")" @1
"$x = $i ++ ++ $j :": syntax error, unexpected token "++" @1
"$x = $i -- -- $j ;": syntax error, unexpected token "--" @1
