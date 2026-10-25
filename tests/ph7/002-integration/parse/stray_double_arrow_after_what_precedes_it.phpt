--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `=>` is named only once what stands before it has been judged
--FILE--
<?php
foreach ([
    '$a $b => 1;',
    'return $a $b => 1;',
    '[$a $b => 1];',
    '1 + 2 3 => 4;',
    'return 1 + { };',
    '$a = 1 + { };',
    'return { };',
    'function g() { yield 1 => 2; yield 3; } foreach (g() as $k => $v) echo $k, $v; echo "\n";',
    'echo match(2) { 1, 2 => "m" }, (fn() => [1 => "a"])()[1], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a $b => 1;": syntax error, unexpected variable "$b" @1
"return $a $b => 1;": syntax error, unexpected variable "$b", expecting ";" @1
"[$a $b => 1];": syntax error, unexpected variable "$b", expecting "]" @1
"1 + 2 3 => 4;": syntax error, unexpected integer "3" @1
"return 1 + { };": syntax error, unexpected token "{" @1
"$a = 1 + { };": syntax error, unexpected token "{" @1
"return { };": syntax error, unexpected token "{", expecting ";" @1
1223
ma
