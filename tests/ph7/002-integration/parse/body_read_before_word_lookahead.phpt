--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body collected before a reserved word is read before the token after the word is named
--FILE--
<?php
foreach ([
    'new class { use T } ( function __construct public int $v ) { ; } ;',
    'new class ( 1 ) extends P { use T } ( function f ) ;',
    '$f = function () { 1 2; } . ( function f );',
    '$m = match(1) { 1, } + ( function f );',
    '$x = ( function f );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"new class { use T } ( function __construct public int $v ) { ; } ;": syntax error, unexpected token "}", expecting "," or ";" or "{" @1
"new class ( 1 ) extends P { use T } ( function f ) ;": syntax error, unexpected token "}", expecting "," or ";" or "{" @1
"$f = function () { 1 2; } . ( function f );": syntax error, unexpected integer "2" @1
"$m = match(1) { 1, } + ( function f );": syntax error, unexpected token "}", expecting "=>" @1
"$x = ( function f );": syntax error, unexpected identifier "f", expecting "(" @1
