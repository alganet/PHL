--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unclosed call or subscript on a closure literal is named at its opener
--FILE--
<?php
foreach ([
    '$g = function () {} ( ;',
    '$g = static function () {} ( ;',
    '$g = function () {} [ ;',
    'echo match(1) { default => 2 } ( ;',
    'echo __LINE__ ( ;',
    "echo <<<X\na\nX ( ;",
    'echo "a" ( ;',
    '$a[function () {} ( ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo (function () { return 1; })(), (fn() => 2)(), "\n";
--EXPECT--
"$g = function () {} ( ;": syntax error, unexpected token "(" @1
"$g = static function () {} ( ;": syntax error, unexpected token "(" @1
"$g = function () {} [ ;": syntax error, unexpected token "[" @1
"echo match(1) { default => 2 } ( ;": syntax error, unexpected token "(", expecting "," or ";" @1
"echo __LINE__ ( ;": syntax error, unexpected token "(", expecting "," or ";" @1
"echo <<<X\na\nX ( ;": syntax error, unexpected token "(", expecting "," or ";" @3
"echo \"a\" ( ;": syntax error, unexpected token ";" @1
"$a[function () {} ( ;": syntax error, unexpected token "(", expecting "]" @1
12
