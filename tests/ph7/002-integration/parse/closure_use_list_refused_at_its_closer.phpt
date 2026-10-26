--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty closure use list, or one ending on &, is refused at its ) before what follows
--FILE--
<?php
foreach ([
    '$f = function () use ( & ) $y {};',
    '$f = function () use ( ) $y {};',
    '$f = function () use ( & ) {};',
    '$f = function () use ( $a , ) $y {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1;
$f = function () use ( &$a , ) { return $a; };
echo $f(), "\n";
--EXPECT--
"$f = function () use ( & ) $y {};": syntax error, unexpected token ")", expecting variable @1
"$f = function () use ( ) $y {};": syntax error, unexpected token ")", expecting variable or "&" or token "&" @1
"$f = function () use ( & ) {};": syntax error, unexpected token ")", expecting variable @1
"$f = function () use ( $a , ) $y {};": syntax error, unexpected variable "$y", expecting "{" @1
1
