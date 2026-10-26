--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match's arms crossed by a ) beside a comma are named as the crossing
--FILE--
<?php
foreach ([
    '$x = match ( $y ) { 1 , 2 ) => "a" , default => "b" } ;',
    '$x = match ( $y ) { 1 ) , 2 => "a" };',
    '$x = match ( $y ) { 1 , 2 => "a" ) , default => "b" } ;',
    'f(match ( $y ) { 1 ) , 2 => 3 });',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $y ) { 1 , 2 ) => \"a\" , default => \"b\" } ;": Unclosed '{' does not match ')' @1
"$x = match ( $y ) { 1 ) , 2 => \"a\" };": Unclosed '{' does not match ')' @1
"$x = match ( $y ) { 1 , 2 => \"a\" ) , default => \"b\" } ;": Unclosed '{' does not match ')' @1
"f(match ( $y ) { 1 ) , 2 => 3 });": Unclosed '{' does not match ')' @1
