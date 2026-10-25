--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A case label that runs into the switch body's } names it
--FILE--
<?php
foreach ([
    'switch (1) { case 1 }',
    'switch (1) { case 1 + }',
    'switch (1) { case }',
    'switch (1) { case 1: case 2 }',
    'switch (1) { case f() }',
    'switch (1) { case match(1) { 1 => 1 }: echo "m\n"; }',
    'switch (1) { case (function () { return 1; })(): echo "c\n"; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch (1) { case 1 }": syntax error, unexpected token "}" @1
"switch (1) { case 1 + }": syntax error, unexpected token "}" @1
"switch (1) { case }": syntax error, unexpected token "}" @1
"switch (1) { case 1: case 2 }": syntax error, unexpected token "}" @1
"switch (1) { case f() }": syntax error, unexpected token "}" @1
m
c
