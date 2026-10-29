--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator no operand opens, right after a binary one in a literal left open, is named
--FILE--
<?php
foreach ([
    'if ( [ $i < < 3 ) goto a ;',
    '[ $i . . 3 ;',
    '[ $i < = 3 )',
    '[ $a ?? ?? 1 ;',
    '[ $a and < 1 ;',
    '[ $a & & $b ]',
    '[ $a == & $b ;',
    '[ $a = & $b ;',
    '[ $a ?: 1 ;',
    '[ $a ++ < 1 ;',
    '[ 1, & $b ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ( [ $i < < 3 ) goto a ;": syntax error, unexpected token "<" @1
"[ $i . . 3 ;": syntax error, unexpected token "." @1
"[ $i < = 3 )": syntax error, unexpected token "=" @1
"[ $a ?? ?? 1 ;": syntax error, unexpected token "??" @1
"[ $a and < 1 ;": syntax error, unexpected token "<" @1
"[ $a & & $b ]": syntax error, unexpected token "&" @1
"[ $a == & $b ;": syntax error, unexpected token "&" @1
"[ $a = & $b ;": syntax error, unexpected token ";", expecting "]" @1
"[ $a ?: 1 ;": syntax error, unexpected token ";", expecting "]" @1
"[ $a ++ < 1 ;": syntax error, unexpected token ";", expecting "]" @1
"[ 1, & $b ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
