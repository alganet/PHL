--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class body read before a bracket the statement leaves open is refused first
--FILE--
<?php
foreach ([
    '$o = new class { function } ( ;',
    '$o = new class { public } ( ;',
    '$o = new class { public function f } ( ;',
    '$o = new class { } ( ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$o = new class { function } ( ;": syntax error, unexpected token "}" @1
"$o = new class { public } ( ;": syntax error, unexpected token "}", expecting variable @1
"$o = new class { public function f } ( ;": syntax error, unexpected token "}", expecting "(" @1
"$o = new class { } ( ;": syntax error, unexpected token ";" @1
