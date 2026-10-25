--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word no expression starts with, opening a match condition, wants the arm list's closer or arrow
--FILE--
<?php
foreach ([
    '$x = match ( $y ) { 1 , default => "a" , 2 => "b" } ;',
    'match(1) { 1, echo => 2 };',
    'match(1) { if => 2 };',
    'echo match(2) { 1 => "one", default => "other" }, match(1) { new stdClass, 1 => "obj" }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $y ) { 1 , default => \"a\" , 2 => \"b\" } ;": syntax error, unexpected token "default", expecting "=>" @1
"match(1) { 1, echo => 2 };": syntax error, unexpected token "echo", expecting "=>" @1
"match(1) { if => 2 };": syntax error, unexpected token "if", expecting "}" @1
otherobj
