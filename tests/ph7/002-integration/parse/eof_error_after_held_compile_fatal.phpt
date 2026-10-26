--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A statement the input ends inside is php's parse error, ahead of a compile fatal from an earlier one
--FILE--
<?php
foreach ([
    'yield 1; $v = 2',
    'yield from g(); $v = yield $k => $v',
    'yield 1; echo 2',
    'break; $v = 2',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"yield 1; $v = 2": syntax error, unexpected end of file @1
"yield from g(); $v = yield $k => $v": syntax error, unexpected end of file @1
"yield 1; echo 2": syntax error, unexpected end of file, expecting "," or ";" @1
"break; $v = 2": syntax error, unexpected end of file @1
