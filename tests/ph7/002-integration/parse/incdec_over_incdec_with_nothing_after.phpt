--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `++`/`--` right after a prefix one, with no variable after either, is named itself
--FILE--
<?php
foreach ([
    '[-- ++, 1];',
    'f(-- ++);',
    '$a = -- ++;',
    '[1, ++ --];',
    '! ++;',
    '$i++ ++;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[-- ++, 1];": syntax error, unexpected token "++" @1
"f(-- ++);": syntax error, unexpected token "++" @1
"$a = -- ++;": syntax error, unexpected token "++" @1
"[1, ++ --];": syntax error, unexpected token "--" @1
"! ++;": syntax error, unexpected token ";" @1
"$i++ ++;": syntax error, unexpected token "++" @1
