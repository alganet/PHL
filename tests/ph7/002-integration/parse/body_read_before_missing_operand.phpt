--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body before an operator whose right operand the input never gave is read first
--FILE--
<?php
foreach ([
    '$x = match ( 1 ) { 1 , 2 ; } >',
    '$x = function() { 1 2; } +',
    '$x = match ( 1 ) { 1 => 2 } >',
    '$x = 1 +',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( 1 ) { 1 , 2 ; } >": syntax error, unexpected token ";", expecting "=>" @1
"$x = function() { 1 2; } +": syntax error, unexpected integer "2" @1
"$x = match ( 1 ) { 1 => 2 } >": syntax error, unexpected end of file @1
"$x = 1 +": syntax error, unexpected end of file @1
