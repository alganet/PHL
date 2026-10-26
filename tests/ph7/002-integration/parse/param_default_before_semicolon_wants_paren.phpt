--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default cut short by a ; wants the list's ) at a stray token in it
--FILE--
<?php
foreach ([
    'function f ( $a = 1 : int ;',
    'function f ( $a , $b = 1 : int ;',
    'function f ( $a = 1 2 ;',
    'function f ( $a = 1 + ;',
    'function f ( $a = [1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f ( $a = 1 : int ;": syntax error, unexpected token ":", expecting ")" @1
"function f ( $a , $b = 1 : int ;": syntax error, unexpected token ":", expecting ")" @1
"function f ( $a = 1 2 ;": syntax error, unexpected integer "2", expecting ")" @1
"function f ( $a = 1 + ;": syntax error, unexpected token ";" @1
"function f ( $a = [1 ;": syntax error, unexpected token ";", expecting "]" @1
