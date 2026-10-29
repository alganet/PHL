--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` inside a foreach target list nothing closes is the parser's error, ahead of the scanner's refusal of the head's `)`
--FILE--
<?php
foreach ([
    'foreach ( $a as [ $b ; ) { }',
    'foreach ( $a as $k => [ $b , $c ; ) : endforeach;',
    'foreach ( $a as [ $b , [ $c ; ) { }',
    'foreach ( $a as [ $b ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"foreach ( $a as [ $b ; ) { }": syntax error, unexpected token ";", expecting "]"
"foreach ( $a as $k => [ $b , $c ; ) : endforeach;": syntax error, unexpected token ";", expecting "]"
"foreach ( $a as [ $b , [ $c ; ) { }": syntax error, unexpected token ";", expecting "]"
"foreach ( $a as [ $b ) { }": Unclosed '[' does not match ')'
