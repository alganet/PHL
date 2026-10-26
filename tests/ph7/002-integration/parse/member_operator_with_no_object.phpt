--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator with no object before it is named as it is read
--FILE--
<?php
foreach ([
    'return -> $this value ;',
    'isset ( -> $c d ) ;',
    '$g = ( -> method $obj ... ) ;',
    'f( 1, :: x y );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class K { const X = 1; public $p = 2; }
$k = new K;
$class = $k;
$o = new stdClass;
$o->list = $k;
echo K::X, $k->p, $k?->p, (new K)->p, $class->p, $o->list->p, "\n";
--EXPECT--
"return -> $this value ;": syntax error, unexpected token "->", expecting ";" @1
"isset ( -> $c d ) ;": syntax error, unexpected token "->" @1
"$g = ( -> method $obj ... ) ;": syntax error, unexpected token "->" @1
"f( 1, :: x y );": syntax error, unexpected token "::", expecting ")" @1
122222
