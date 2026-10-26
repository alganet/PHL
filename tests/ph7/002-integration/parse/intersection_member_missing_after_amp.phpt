--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An intersection & before anything but a variable wants its member
--FILE--
<?php
foreach ([
    'function f1(): int & {}',
    '$f = fn(): int & => 1;',
    'function f2(A & ) {}',
    'interface I { function f(): A & ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g(int & $x, int & ...$rest) { $x++; }
$v = 1;
g($v);
echo $v, "\n";
--EXPECT--
"function f1(): int & {}": syntax error, unexpected token "{" @1
"$f = fn(): int & => 1;": syntax error, unexpected token "=>" @1
"function f2(A & ) {}": syntax error, unexpected token ")" @1
"interface I { function f(): A & ; }": syntax error, unexpected token ";" @1
2
