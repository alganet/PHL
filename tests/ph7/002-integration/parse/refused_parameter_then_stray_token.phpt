--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter php refuses compiling it loses to a stray token after its name
--FILE--
<?php
foreach ([
    'function f1(int $a, string $a $b) {}',
    'function f2($this $x) {}',
    'function f3(...$a, $b $c) {}',
    'function f4($a, $a) {} 1 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f1(int $a, string $a $b) {}": syntax error, unexpected variable "$b", expecting ")" @1
"function f2($this $x) {}": syntax error, unexpected variable "$x", expecting ")" @1
"function f3(...$a, $b $c) {}": syntax error, unexpected variable "$c", expecting ")" @1
"function f4($a, $a) {} 1 2;": syntax error, unexpected integer "2" @1
