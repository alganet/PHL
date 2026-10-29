--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's `use` list inside a literal left open is the closure's
--FILE--
<?php
foreach ([
    '$x = [function () use ($a): int { return 1; };',
    '$x = [function () use ($a) { return 1; };',
    '$x = [f() use ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [function () use ($a): int { return 1; };": syntax error, unexpected token ";", expecting "]" @1
"$x = [function () use ($a) { return 1; };": syntax error, unexpected token ";", expecting "]" @1
"$x = [f() use ;": syntax error, unexpected token "use", expecting "]" @1
