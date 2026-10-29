--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `&` before a variable inside a DNF type group is php's by-reference token, which no group takes
--FILE--
<?php
foreach ([
    'function h ( ( array & $a ) ) {}',
    'function h ( ( A & B & $a ) ) {}',
    'function h ( ( A & ...$a ) ) {}',
    'function h ( ) : (A & $a) {}',
    'class C { public (A & $a) $p; }',
    'function h ( (A&B)|null $a ) {} echo "ok\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function h ( ( array & $a ) ) {}": syntax error, unexpected token "&", expecting token "&" @1
"function h ( ( A & B & $a ) ) {}": syntax error, unexpected token "&", expecting token "&" or ")" @1
"function h ( ( A & ...$a ) ) {}": syntax error, unexpected token "&", expecting token "&" @1
"function h ( ) : (A & $a) {}": syntax error, unexpected token "&", expecting token "&" @1
"class C { public (A & $a) $p; }": syntax error, unexpected token "&", expecting token "&" @1
ok
