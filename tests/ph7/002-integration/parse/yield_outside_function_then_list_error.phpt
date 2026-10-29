--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield outside a function loses to a syntax error in a later element of its list
--FILE--
<?php
foreach ([
    'echo yield 1 , 2 3 ;',
    '$a = [ yield 1 , 2 3 ];',
    'return [ yield 1 , 2 3 ];',
    'echo __LINE__ , yield __CLASS__ , __METHOD__ __METHOD__ ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo yield 1 , 2 3 ;": syntax error, unexpected integer "3", expecting "," or ";" @1
"$a = [ yield 1 , 2 3 ];": syntax error, unexpected integer "3", expecting "]" @1
"return [ yield 1 , 2 3 ];": syntax error, unexpected integer "3", expecting "]" @1
"echo __LINE__ , yield __CLASS__ , __METHOD__ __METHOD__ ;": syntax error, unexpected token "__METHOD__", expecting "," or ";" @1
