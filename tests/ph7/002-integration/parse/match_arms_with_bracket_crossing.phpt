--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match arm list a bracket crossing cuts short is read to the crossing, as php's scanner meets it
--FILE--
<?php
foreach ([
    'function f() { return match(1) { 1 => ) 2 }; }',
    'class C { function f() { return match(1) { 1 => ) 2 }; } }',
    'function f() { $x = match(1) { 1 => 2 ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f() { return match(1) { 1 => ) 2 }; }": Unclosed '{' does not match ')' @1
"class C { function f() { return match(1) { 1 => ) 2 }; } }": Unclosed '{' does not match ')' @1
"function f() { $x = match(1) { 1 => 2 ; }": syntax error, unexpected token ";", expecting "}" @1
