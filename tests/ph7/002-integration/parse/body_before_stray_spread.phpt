--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function read before a stray spread after it is php's error first
--FILE--
<?php
foreach ([
    '$g = fn ( ) : -> array => ] $x , ... $r [ ;',
    '$g = static fn ( int $x = 1 , string ... $r ) : -> array => ] $x , ... $r [ ;',
    'echo ... $a;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = fn ( ) : -> array => ] $x , ... $r [ ;": syntax error, unexpected token "->" @1
"$g = static fn ( int $x = 1 , string ... $r ) : -> array => ] $x , ... $r [ ;": syntax error, unexpected token "->" @1
"echo ... $a;": syntax error, unexpected token "..." @1
