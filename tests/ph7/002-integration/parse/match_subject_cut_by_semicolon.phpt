--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; cutting a match subject short is named there, not as the end of the file
--FILE--
<?php
foreach ([
    '$x = match ( ; ) { 1 => 2 };',
    '$x = match ( $y ; ) {};',
    '$x = match ( f(1) ; ) {};',
    '$x = match ( f(1 ; ) {};',
    '$x = match ( [1 ; ) {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo match (2) { 1 => "a", 2 => "b" }, "\n";
--EXPECT--
"$x = match ( ; ) { 1 => 2 };": syntax error, unexpected token ";" @1
"$x = match ( $y ; ) {};": syntax error, unexpected token ";" @1
"$x = match ( f(1) ; ) {};": syntax error, unexpected token ";" @1
"$x = match ( f(1 ; ) {};": syntax error, unexpected token ";", expecting ")" @1
"$x = match ( [1 ; ) {};": syntax error, unexpected token ";", expecting "]" @1
b
