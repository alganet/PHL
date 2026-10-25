--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match condition opening on a token no expression starts with wants the body closer or the arrow
--FILE--
<?php
foreach ([
    'match(1) { < 2 => 1 };',
    'match(1) { & $a => 1 };',
    'match(1) { { 1 => 2 };',
    'match(1) { = 1 => 2 };',
    'match(1) { 1, * 2 => 1 };',
    'match(1) { 1, & $a => 1 };',
    'match(1) { 1, ?-> => 2 };',
    'match(1) { 1 => 1, < 2 => 3 };',
    'match(1) { default => 1, < 2 => 3 };',
    'echo match(7) { -1, +2, !0, ~1, (int)"5", [1], "a" => "no", 7 => "yes" }, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"match(1) { < 2 => 1 };": syntax error, unexpected token "<", expecting "}" @1
"match(1) { & $a => 1 };": syntax error, unexpected token "&", expecting "}" @1
"match(1) { { 1 => 2 };": syntax error, unexpected token "{", expecting "}" @1
"match(1) { = 1 => 2 };": syntax error, unexpected token "=", expecting "}" @1
"match(1) { 1, * 2 => 1 };": syntax error, unexpected token "*", expecting "=>" @1
"match(1) { 1, & $a => 1 };": syntax error, unexpected token "&", expecting "=>" @1
"match(1) { 1, ?-> => 2 };": syntax error, unexpected token "?->", expecting "=>" @1
"match(1) { 1 => 1, < 2 => 3 };": syntax error, unexpected token "<", expecting "}" @1
"match(1) { default => 1, < 2 => 3 };": syntax error, unexpected token "<", expecting "}" @1
yes
