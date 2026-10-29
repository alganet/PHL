--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A refused parameter default lets the body be read on to an unclosed brace
--FILE--
<?php
foreach ([
    'readonly class R { public function __construct ( public int $a , protected string $b = null ) { { } }',
    'class R { public function f ( string $b = null ) { { } }',
    'function f ( string $b = null ) { { }',
    'class R { public function __construct ( protected int $b = "x" ) { { } }',
    'function f ( string $b = null, $c $d ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"readonly class R { public function __construct ( public int $a , protected string $b = null ) { { } }": Unclosed '{' @1
"class R { public function f ( string $b = null ) { { } }": Unclosed '{' @1
"function f ( string $b = null ) { { }": Unclosed '{' @1
"class R { public function __construct ( protected int $b = \"x\" ) { { } }": Unclosed '{' @1
"function f ( string $b = null, $c $d ) { }": syntax error, unexpected variable "$d", expecting ")" @1
