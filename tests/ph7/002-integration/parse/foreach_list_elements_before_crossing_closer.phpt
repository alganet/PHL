--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach destructuring target's elements are read before a closer crossing the head
--FILE--
<?php
foreach ([
    'foreach ( $a as [ $b , $c $c ] ] ) {}',
    'foreach ( $a as $k => [ $b , $c $c ] ] ) : endforeach;',
    'foreach ( $a as [ $b , $c ] ] ) {}',
    'foreach ( $a as [ $b [ 1 ) ] ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as [ $b , $c $c ] ] ) {}": syntax error, unexpected variable "$c", expecting "]" @1
"foreach ( $a as $k => [ $b , $c $c ] ] ) : endforeach;": syntax error, unexpected variable "$c", expecting "]" @1
"foreach ( $a as [ $b , $c ] ] ) {}": Unclosed '(' does not match ']' @1
"foreach ( $a as [ $b [ 1 ) ] ) {}": Unclosed '[' does not match ')' @1
