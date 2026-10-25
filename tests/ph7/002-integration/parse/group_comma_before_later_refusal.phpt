--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in a grouping paren is named when it is read, ahead of a later refusal
--FILE--
<?php
foreach ([
    '$y = $a ? $b : ( $c , ? : $d ?? $e );',
    'echo $a ? ( $b , 1 ) : 2;',
    'f(a: ($b, 1));',
    '$x = [1 => ($a, 2)];',
    'echo (1 < 2 > 3, 4);',
    'exit(1, * 2);',
    'echo (function ($a, $b) { return $a + $b; })(1, 2), (fn($x, $y) => $x * $y)(3, 4), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b : ( $c , ? : $d ?? $e );": syntax error, unexpected token "," @1
"echo $a ? ( $b , 1 ) : 2;": syntax error, unexpected token "," @1
"f(a: ($b, 1));": syntax error, unexpected token "," @1
"$x = [1 => ($a, 2)];": syntax error, unexpected token "," @1
"echo (1 < 2 > 3, 4);": syntax error, unexpected token ">" @1
"exit(1, * 2);": syntax error, unexpected token "*", expecting ")" @1
312
