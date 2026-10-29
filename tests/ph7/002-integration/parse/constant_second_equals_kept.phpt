--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant's initializer opening on a second = is read from it
--FILE--
<?php
foreach ([
    'interface I { const C = = function ; }',
    'const C = = function ;',
    'class A { const C = = function ; }',
    'class A { public $p = = function ; }',
    'const C = $a $b;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"interface I { const C = = function ; }": syntax error, unexpected token "=" @1
"const C = = function ;": syntax error, unexpected token "=" @1
"class A { const C = = function ; }": syntax error, unexpected token "=" @1
"class A { public $p = = function ; }": syntax error, unexpected token "=" @1
"const C = $a $b;": syntax error, unexpected variable "$b", expecting "," or ";" @1
