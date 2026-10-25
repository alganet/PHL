--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside an unset() list is refused there, wanting what the list wanted
--FILE--
<?php
foreach ([
    'unset($a ; $b);',
    'unset ( ; $a , $b );',
    'unset ( ; $a );',
    'unset ( $a , ; $b );',
    'unset($a, ;',
    'unset( ;',
    '$a = 1; $b = 2; unset($a, $b,); var_dump(isset($a), isset($b));',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset($a ; $b);": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"unset ( ; $a , $b );": syntax error, unexpected token ";" @1
"unset ( ; $a );": syntax error, unexpected token ";" @1
"unset ( $a , ; $b );": syntax error, unexpected token ";", expecting ")" @1
"unset($a, ;": syntax error, unexpected token ";", expecting ")" @1
"unset( ;": syntax error, unexpected token ";" @1
bool(false)
bool(false)
