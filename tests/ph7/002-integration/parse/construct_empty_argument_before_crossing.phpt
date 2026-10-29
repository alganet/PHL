--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An argument owed between two commas of isset, unset or empty is php's error ahead of a bracket crossed after it
--FILE--
<?php
foreach ([
    'isset ( $a , , $b [ 0 ) ;',
    'unset ( $a , , $b [ 0 ) ;',
    'empty ( $a , , $b [ 0 ) ;',
    'isset ( $a 1 , $b [ 0 ) ;',
    'isset ( $a , $b [ 0 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"isset ( $a , , $b [ 0 ) ;": syntax error, unexpected token ",", expecting ")"
"unset ( $a , , $b [ 0 ) ;": syntax error, unexpected token ",", expecting ")"
"empty ( $a , , $b [ 0 ) ;": syntax error, unexpected token ","
"isset ( $a 1 , $b [ 0 ) ;": syntax error, unexpected integer "1", expecting ")"
"isset ( $a , $b [ 0 ) ;": Unclosed '[' does not match ')'
