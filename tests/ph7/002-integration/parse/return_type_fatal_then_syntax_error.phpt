--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return type's compile fatal loses to a syntax error after it
--FILE--
<?php
foreach ([
    'class C { function f() : ?void {} [ }',
    'trait T { abstract public function f ( ) : ? void ; public static function g ( ) { } [ }',
    'function f() : ?void { 1 2; }',
    'class C { function f() : ?void { return 1 2; } }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C { function f() : ?void {} [ }": syntax error, unexpected token "[", expecting "function" @1
"trait T { abstract public function f ( ) : ? void ; public static function g ( ) { } [ }": syntax error, unexpected token "[", expecting "function" @1
"function f() : ?void { 1 2; }": syntax error, unexpected integer "2" @1
"class C { function f() : ?void { return 1 2; } }": syntax error, unexpected integer "2", expecting ";" @1
