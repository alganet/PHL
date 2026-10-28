--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator right after new and a class with no argument list is named itself
--FILE--
<?php
foreach ([
    '$v = new E ?-> "x" ;',
    'f( new E ?-> "x" );',
    '$v = [ new E -> 1 ];',
    'echo new E ?-> "x", 1;',
    '$v = new E() -> 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$v = new E ?-> \"x\" ;": syntax error, unexpected token "?->" @1
"f( new E ?-> \"x\" );": syntax error, unexpected token "?->", expecting ")" @1
"$v = [ new E -> 1 ];": syntax error, unexpected token "->", expecting "]" @1
"echo new E ?-> \"x\", 1;": syntax error, unexpected token "?->", expecting "," or ";" @1
"$v = new E() -> 1 ;": syntax error, unexpected integer "1", expecting identifier or variable or "{" or "$" @1
