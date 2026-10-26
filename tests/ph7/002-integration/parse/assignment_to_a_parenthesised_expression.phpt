--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a parenthesised expression is refused at its operator
--FILE--
<?php
foreach ([
    '($a + $b) = 1;',
    '($a ?: $b) = 1;',
    '($a ? $b : $c) = 1;',
    '($a ?? $b) = 1;',
    '$a ? $b : ($c ?: $d) = 1;',
    '$a + ($b) = 1;',
    '($a ?: $b) += 1;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1 + $b = 2;
$q = true; $q && $c = 5;
echo $a, $b, $c, "\n";
--EXPECT--
"($a + $b) = 1;": syntax error, unexpected token "=" @1
"($a ?: $b) = 1;": syntax error, unexpected token "=" @1
"($a ? $b : $c) = 1;": syntax error, unexpected token "=" @1
"($a ?? $b) = 1;": syntax error, unexpected token "=" @1
"$a ? $b : ($c ?: $d) = 1;": syntax error, unexpected token "=" @1
"$a + ($b) = 1;": syntax error, unexpected token "=" @1
"($a ?: $b) += 1;": syntax error, unexpected token "+=" @1
325
