--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function's body before a stray closer wants what its context wanted
--FILE--
<?php
foreach ([
    'echo static fn ( int ... $n ) : int => array_sum $n ) ;',
    'return fn() => a $n );',
    'echo f( fn() => a $n ) );',
    'echo $a[ fn() => a $n ] );',
    'echo ( fn() => a $n ) );',
    'echo function() { 1 1; } );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo static fn ( int ... $n ) : int => array_sum $n ) ;": syntax error, unexpected variable "$n", expecting "," or ";" @1
"return fn() => a $n );": syntax error, unexpected variable "$n", expecting ";" @1
"echo f( fn() => a $n ) );": syntax error, unexpected variable "$n", expecting ")" @1
"echo $a[ fn() => a $n ] );": syntax error, unexpected variable "$n", expecting "]" @1
"echo ( fn() => a $n ) );": syntax error, unexpected variable "$n" @1
"echo function() { 1 1; } );": syntax error, unexpected integer "1" @1
