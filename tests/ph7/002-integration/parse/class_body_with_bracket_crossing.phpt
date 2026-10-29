--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class-like body a bracket crossing leaves unclosed is read to the crossing, as php's scanner meets it
--FILE--
<?php
foreach ([
    'class R { function f ( $b ] ) { }',
    'class R { 1 ( $b ] ) { }',
    'interface I { function f ( $b ] ) ; ',
    'trait T { function f ( $b ] ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class R { function f ( $b ] ) { }": Unclosed '(' does not match ']' @1
"class R { 1 ( $b ] ) { }": syntax error, unexpected integer "1", expecting "function" @1
"interface I { function f ( $b ] ) ; ": Unclosed '(' does not match ']' @1
"trait T { function f ( $b ] ) { }": Unclosed '(' does not match ']' @1
