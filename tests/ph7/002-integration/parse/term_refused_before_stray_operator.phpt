--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A term refused before an operator no operand opens is named first
--FILE--
<?php
foreach ([
    '$a = 1 -> $b = = 2 ;',
    'f( 1 -> b , * 2 );',
    'echo 1 -> b * * 2;',
    '[ 1 :: b * * 2 ];',
    'f( $s = & 1 * * 2 );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = 1 -> $b = = 2 ;": syntax error, unexpected token "->" @1
"f( 1 -> b , * 2 );": syntax error, unexpected token "->", expecting ")" @1
"echo 1 -> b * * 2;": syntax error, unexpected token "->", expecting "," or ";" @1
"[ 1 :: b * * 2 ];": syntax error, unexpected token "::", expecting "]" @1
"f( $s = & 1 * * 2 );": syntax error, unexpected integer "1" @1
