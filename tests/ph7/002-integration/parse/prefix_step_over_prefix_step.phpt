--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix step over a prefix step is named wanting nothing
--FILE--
<?php
foreach ([
    'echo ++ ++ $a;',
    'return -- -- $a;',
    'f( ++ ++ $a );',
    'f( ++ $j -- );',
    'echo ++ $j --;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo ++ ++ $a;": syntax error, unexpected token "++" @1
"return -- -- $a;": syntax error, unexpected token "--" @1
"f( ++ ++ $a );": syntax error, unexpected token "++" @1
"f( ++ $j -- );": syntax error, unexpected token "--", expecting ")" @1
"echo ++ $j --;": syntax error, unexpected token "--", expecting "," or ";" @1
