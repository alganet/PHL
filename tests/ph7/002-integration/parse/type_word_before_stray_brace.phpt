--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A type word before a stray brace in an argument list wants the )
--FILE--
<?php
foreach ([
    'enum ( E : string { }',
    'f ( int { }',
    'f ( E : self { }',
    'g ( float { 1 }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function f(int $int) { return $int; }
echo f(int: 3), "\n";
--EXPECT--
"enum ( E : string { }": syntax error, unexpected token "{", expecting ")" @1
"f ( int { }": syntax error, unexpected token "{", expecting ")" @1
"f ( E : self { }": syntax error, unexpected token "{", expecting ")" @1
"g ( float { 1 }": syntax error, unexpected token "{", expecting ")" @1
3
