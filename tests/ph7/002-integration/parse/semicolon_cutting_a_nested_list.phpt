--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; cutting a closure parameter list or a call argument short names what that list wanted
--FILE--
<?php
foreach ([
    '[fn (;',
    'f(fn (;',
    'f(fn ($a, ;',
    'f(fn ($a ;',
    '[fn (int $a = 1 ;',
    '[function &(;',
    '[f( continue ;',
    '[f(1, list ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[fn (;": syntax error, unexpected token ";", expecting variable @1
"f(fn (;": syntax error, unexpected token ";", expecting variable @1
"f(fn ($a, ;": syntax error, unexpected token ";", expecting variable @1
"f(fn ($a ;": syntax error, unexpected token ";", expecting ")" @1
"[fn (int $a = 1 ;": syntax error, unexpected token ";", expecting ")" @1
"[function &(;": syntax error, unexpected token ";", expecting variable @1
"[f( continue ;": syntax error, unexpected token ";", expecting ":" @1
"[f(1, list ;": syntax error, unexpected token ";", expecting ":" @1
