--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; cutting a member name in braces short wants nothing of the statement's
--FILE--
<?php
foreach ([
    'function f() { return $this -> { value ; } }',
    'return $a -> { b ;',
    'echo $a ?-> { b ;',
    'echo A::{ b ;',
    'return $a -> { 1 + ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f() { return $this -> { value ; } }": syntax error, unexpected token ";" @1
"return $a -> { b ;": syntax error, unexpected token ";" @1
"echo $a ?-> { b ;": syntax error, unexpected token ";" @1
"echo A::{ b ;": syntax error, unexpected token ";" @1
"return $a -> { 1 + ;": syntax error, unexpected token ";" @1
