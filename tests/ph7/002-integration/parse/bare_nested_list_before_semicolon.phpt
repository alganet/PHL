--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested list word a ; cuts short wants its (, in a list the statement left open
--FILE--
<?php
foreach ([
    'list ( $a , list ; , $b ) ) = $arr ;',
    'list ( $a , list ; ) = $arr ;',
    'list ( list ;',
    'list ( $x->list ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( $a , list ; , $b ) ) = $arr ;": syntax error, unexpected token ";", expecting "(" @1
"list ( $a , list ; ) = $arr ;": syntax error, unexpected token ";", expecting "(" @1
"list ( list ;": syntax error, unexpected token ";", expecting "(" @1
"list ( $x->list ;": syntax error, unexpected token ";", expecting ")" @1
