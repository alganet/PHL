--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in a `for` clause names what the clause wanted
--FILE--
<?php
foreach ([
    'for ( $i { = 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }',
    'for ($i = 0; $i { ; ) {}',
    'for (;; $i {) {}',
    'for ($i = 0 =>; ; ) {}',
    'for ($i = 0; $i < 2; $i++) echo $i; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i { = 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }": syntax error, unexpected token "{", expecting ";" @1
"for ($i = 0; $i { ; ) {}": syntax error, unexpected token "{", expecting ";" @1
"for (;; $i {) {}": syntax error, unexpected token "{", expecting ")" @1
"for ($i = 0 =>; ; ) {}": syntax error, unexpected token "=>", expecting ";" @1
01
