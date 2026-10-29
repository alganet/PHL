--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment after a binary or prefix operator binds the operand right before it, so a missing value is the error, not the operator
--FILE--
<?php
foreach ([
    '$w = $a + $b = ;',
    '$w = $a ** - $b =',
    '$w = $a . $o->p = ;',
    '$w = -$a ** $b = ;',
    '$w = $a ? $b : $c += ;',
    '$w = $a + 1 = ;',
    '$w = $a instanceof $b = ;',
    '$w = $a++ = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1;
$w = $a + $b = 2;
echo $w, " ", $b, "\n";
--EXPECT--
"$w = $a + $b = ;": syntax error, unexpected token ";" @1
"$w = $a ** - $b =": syntax error, unexpected end of file @1
"$w = $a . $o->p = ;": syntax error, unexpected token ";" @1
"$w = -$a ** $b = ;": syntax error, unexpected token ";" @1
"$w = $a ? $b : $c += ;": syntax error, unexpected token ";" @1
"$w = $a + 1 = ;": syntax error, unexpected token "=" @1
"$w = $a instanceof $b = ;": syntax error, unexpected token "=" @1
"$w = $a++ = ;": syntax error, unexpected token "=" @1
3 2
