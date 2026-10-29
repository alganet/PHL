--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A compile fatal held in one match arm loses to a syntax error in a later arm
--FILE--
<?php
foreach ([
    'function f ( ) { return match ( $this ) { self :: A => "a" , self B => "b" } ; }',
    'function f ( ) { return match ( 1 ) { self :: A => "a" , self B => "b" } ; } public',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f ( ) { return match ( $this ) { self :: A => \"a\" , self B => \"b\" } ; }": syntax error, unexpected identifier "B", expecting "=>" @1
"function f ( ) { return match ( 1 ) { self :: A => \"a\" , self B => \"b\" } ; } public": syntax error, unexpected identifier "B", expecting "=>" @1
