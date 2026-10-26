--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function's body cannot open on &
--FILE--
<?php
foreach ([
    '$f = fn ( $x ) => & * 2 ;',
    '$f = fn ( $x ) => & $x ;',
    '$f = fn(): int => & $x;',
    'echo fn() => & f() ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$y = 1;
$f = fn &() => $y;
$g = fn() => [ 1 => & $y ];
echo $f(), count($g()), "\n";
--EXPECT--
"$f = fn ( $x ) => & * 2 ;": syntax error, unexpected token "&" @1
"$f = fn ( $x ) => & $x ;": syntax error, unexpected token "&" @1
"$f = fn(): int => & $x;": syntax error, unexpected token "&" @1
"echo fn() => & f() ;": syntax error, unexpected token "&" @1
11
