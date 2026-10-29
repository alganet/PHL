--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference closure in a literal left open is no empty group
--FILE--
<?php
foreach ([
    '$x = [ function &() {} ;',
    '$x = [ fn &() => 1 ;',
    '$x = [ static function &() {}, 1 ;',
    'echo [ & ( ), 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ function &() {} ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [ fn &() => 1 ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [ static function &() {}, 1 ;": syntax error, unexpected token ";", expecting "]" @1
"echo [ & ( ), 1 ;": syntax error, unexpected token ")" @1
