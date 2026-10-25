--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match or closure body is judged before a stray token or a statement comma after it
--FILE--
<?php
foreach ([
    '$x = match ( $y ) { 1 , 2 => "a" ; default => "b" } ,',
    '$x = match ( $y ) { 1 , 2 => "a" , ; => "b" } default',
    '$x = match ( $y ) { 1 , 2 => "a" , default } => "b" } ;',
    '$x = function () { 1 2; } , 1;',
    '$x = function () { 1 2; } default;',
    'return match(1) { , } , 2;',
    '$x = match(1) { default => 1 }, 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $y ) { 1 , 2 => \"a\" ; default => \"b\" } ,": syntax error, unexpected token ";", expecting "}" @1
"$x = match ( $y ) { 1 , 2 => \"a\" , ; => \"b\" } default": syntax error, unexpected token ";", expecting "}" @1
"$x = match ( $y ) { 1 , 2 => \"a\" , default } => \"b\" } ;": syntax error, unexpected token "}", expecting "=>" @1
"$x = function () { 1 2; } , 1;": syntax error, unexpected integer "2" @1
"$x = function () { 1 2; } default;": syntax error, unexpected integer "2" @1
"return match(1) { , } , 2;": syntax error, unexpected token ",", expecting "}" @1
"$x = match(1) { default => 1 }, 2;": syntax error, unexpected token "," @1
