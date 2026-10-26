--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match subject the ; cuts short is read before the ; is named
--FILE--
<?php
foreach ([
    '$x = match ( $y { 1 , 2 => "a" , default => "b" } ;',
    '$x = match ( $y { };',
    '$x = match ( $y 1 ;',
    '$x = match ( $a, $b ;',
    '$x = match ( $y + ;',
    '$x = match ( function () { return 1; } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo match (2) { 1 => "a", 2 => "b" }, "\n";
--EXPECT--
"$x = match ( $y { 1 , 2 => \"a\" , default => \"b\" } ;": syntax error, unexpected token "{" @1
"$x = match ( $y { };": syntax error, unexpected token "{" @1
"$x = match ( $y 1 ;": syntax error, unexpected integer "1" @1
"$x = match ( $a, $b ;": syntax error, unexpected token "," @1
"$x = match ( $y + ;": syntax error, unexpected token ";" @1
"$x = match ( function () { return 1; } ;": syntax error, unexpected token ";" @1
b
