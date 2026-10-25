--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A fourth `for` clause is named ahead of an error in the body
--FILE--
<?php
foreach ([
    'for ( $i = 0 , $j = 1 ; $i < 10 ; ; ++ , $j -- ) { if ( $i ) continue $i }',
    'for (; ; $i++; ) { 1 2; }',
    'for (; ; 1 2; ) {}',
    'for ($i = 0; $i < 3; $i++) echo $i; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 , $j = 1 ; $i < 10 ; ; ++ , $j -- ) { if ( $i ) continue $i }": syntax error, unexpected token ";", expecting ")" @1
"for (; ; $i++; ) { 1 2; }": syntax error, unexpected token ";", expecting ")" @1
"for (; ; 1 2; ) {}": syntax error, unexpected integer "2", expecting ")" @1
012
