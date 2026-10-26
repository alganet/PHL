--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token after :: that names no member is refused before two operands side by side after it
--FILE--
<?php
foreach ([
    'Cls :: 1 sm ;',
    '$h = Cls :: "s" sm ( ... ) ;',
    'Cls :: + 1 ;',
    'Cls :: $a sm ;',
    '$o -> 1 sm ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class Cls { const K = 1; static $s = 2; }
echo Cls::K, Cls::$s, "\n";
--EXPECT--
"Cls :: 1 sm ;": syntax error, unexpected integer "1" @1
"$h = Cls :: \"s\" sm ( ... ) ;": syntax error, unexpected double-quoted string "s" @1
"Cls :: + 1 ;": syntax error, unexpected token "+" @1
"Cls :: $a sm ;": syntax error, unexpected identifier "sm" @1
"$o -> 1 sm ;": syntax error, unexpected integer "1", expecting identifier or variable or "{" or "$" @1
12
