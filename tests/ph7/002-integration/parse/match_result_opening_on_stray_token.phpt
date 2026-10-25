--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match arm's result opening on a stray token wants nothing php can list
--FILE--
<?php
foreach ([
    '$x = match ( $y ) { 1 , => => "a" , default 2 "b" } ;',
    '$x = match (1) { 1 => => 2 };',
    '$x = match (1) { 1 => { };',
    '$x = match (1) { 1 => 2 => 3 };',
    'echo match (1) { 1 => "m" }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $y ) { 1 , => => \"a\" , default 2 \"b\" } ;": syntax error, unexpected token "=>" @1
"$x = match (1) { 1 => => 2 };": syntax error, unexpected token "=>" @1
"$x = match (1) { 1 => { };": syntax error, unexpected token "{" @1
"$x = match (1) { 1 => 2 => 3 };": syntax error, unexpected token "=>", expecting "}" @1
m
