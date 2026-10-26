--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference to new with arguments wants a dereference
--FILE--
<?php
foreach ([
    '$s = & new (getClass())(1,2);',
    '$s = & new $c(1) ;',
    '$s = & new class {};',
    '$s = & new A(1) + 1;',
    'f($s = & new A(1));',
    '$s = & new (f());',
    '$s = & new A + 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class A { public $p = [1]; }
$o = new A(1);
$s = & $o->p;
echo count($s), "\n";
--EXPECT--
"$s = & new (getClass())(1,2);": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$s = & new $c(1) ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$s = & new class {};": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"$s = & new A(1) + 1;": syntax error, unexpected token "+", expecting "->" or "?->" or "[" @1
"f($s = & new A(1));": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"$s = & new (f());": syntax error, unexpected token ";", expecting "(" @1
"$s = & new A + 1;": syntax error, unexpected token "+", expecting "(" @1
1
