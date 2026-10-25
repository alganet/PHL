--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side inside a bracket the statement leaves open are named before the end
--FILE--
<?php
foreach ([
    '$y = ($c ?: $d ?? $e $a;',
    '$y = ($a $b;',
    'f($a $b;',
    'f(1, $a $b;',
    'f(g($a) $b;',
    '$x[$a $b;',
    'f($a ? $b $c;',
    '$a $b ($c;',
    'f($a, $b;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = ($c ?: $d ?? $e $a;": syntax error, unexpected variable "$a" @1
"$y = ($a $b;": syntax error, unexpected variable "$b" @1
"f($a $b;": syntax error, unexpected variable "$b", expecting ")" @1
"f(1, $a $b;": syntax error, unexpected variable "$b", expecting ")" @1
"f(g($a) $b;": syntax error, unexpected variable "$b", expecting ")" @1
"$x[$a $b;": syntax error, unexpected variable "$b", expecting "]" @1
"f($a ? $b $c;": syntax error, unexpected variable "$c" @1
"$a $b ($c;": syntax error, unexpected variable "$b" @1
"f($a, $b;": syntax error, unexpected token ";", expecting ")" @1
