--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure use list the ; cuts short names what the list wanted there
--FILE--
<?php
foreach ([
    '$g = function () use ( ; & $y ) { return $y; };',
    '$g = function () use ( & ;',
    '$g = function () use ( $a, & ;',
    '$g = function () use ( $a , ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = function () use ( ; & $y ) { return $y; };": syntax error, unexpected token ";", expecting variable or "&" or token "&" @1
"$g = function () use ( & ;": syntax error, unexpected token ";", expecting variable @1
"$g = function () use ( $a, & ;": syntax error, unexpected token ";", expecting variable @1
"$g = function () use ( $a , ;": syntax error, unexpected token ";", expecting ")" @1
