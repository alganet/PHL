--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure word after new static stands beside the class
--FILE--
<?php
foreach ([
    '$t = new static fn ;',
    'echo new static function;',
    'f(1, new static fn);',
    '$a = [1 => new static fn];',
    'return new static fn;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class A { static function m() { return new static; } }
$f = static fn() => get_class(A::m());
echo $f(), "\n";
--EXPECT--
"$t = new static fn ;": syntax error, unexpected token "fn" @1
"echo new static function;": syntax error, unexpected token "function", expecting "," or ";" @1
"f(1, new static fn);": syntax error, unexpected token "fn", expecting ")" @1
"$a = [1 => new static fn];": syntax error, unexpected token "fn", expecting "]" @1
"return new static fn;": syntax error, unexpected token "fn", expecting ";" @1
A
