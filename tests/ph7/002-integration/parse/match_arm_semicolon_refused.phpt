--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` inside a match arm is php's parse error, after what stands before it
--FILE--
<?php
foreach ([
    '$x = match ( $y ) { ; 1 , 2 => "a" , default => "b" } ;',
    '$x = match ( $y ) { 1 , ; 2 => "a" , default => "b" } ;',
    '$x = match (1) { 1 => "a" ; };',
    '$x = match (1) { 1 => ; };',
    '$x = match (1) { 1 ; => "a" };',
    '$x = match (1) { 1 => "a", ; };',
    '$x = match (1) { 1 2 ; };',
    '$x = match (1) { 1 + ; };',
    '$x = match (1) { 1 , 2 3 };',
    'echo match (1) { 1, 2 => (function () { return "f"; })(), default => "b", }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $y ) { ; 1 , 2 => \"a\" , default => \"b\" } ;": syntax error, unexpected token ";", expecting "}" @1
"$x = match ( $y ) { 1 , ; 2 => \"a\" , default => \"b\" } ;": syntax error, unexpected token ";", expecting "=>" @1
"$x = match (1) { 1 => \"a\" ; };": syntax error, unexpected token ";", expecting "}" @1
"$x = match (1) { 1 => ; };": syntax error, unexpected token ";" @1
"$x = match (1) { 1 ; => \"a\" };": syntax error, unexpected token ";", expecting "=>" @1
"$x = match (1) { 1 => \"a\", ; };": syntax error, unexpected token ";", expecting "}" @1
"$x = match (1) { 1 2 ; };": syntax error, unexpected integer "2", expecting "=>" @1
"$x = match (1) { 1 + ; };": syntax error, unexpected token ";" @1
"$x = match (1) { 1 , 2 3 };": syntax error, unexpected integer "3", expecting "=>" @1
f
