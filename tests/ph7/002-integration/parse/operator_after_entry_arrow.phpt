--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator no value opens with, right after an entry's => in a literal left open, is named
--FILE--
<?php
foreach ([
    '[ $a , [ $b , $c ] => = [ 1 ] ;',
    'list ( $a => = 1 ;',
    '$x = [ 1 => += 2 ;',
    '$x = [ 1 => * 2 ;',
    '$x = [ 1 => ?? 2 ;',
    '$x = [ 1 => - 2 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ $a , [ $b , $c ] => = [ 1 ] ;": syntax error, unexpected token "=" @1
"list ( $a => = 1 ;": syntax error, unexpected token "=" @1
"$x = [ 1 => += 2 ;": syntax error, unexpected token "+=" @1
"$x = [ 1 => * 2 ;": syntax error, unexpected token "*" @1
"$x = [ 1 => ?? 2 ;": syntax error, unexpected token "??" @1
"$x = [ 1 => - 2 ;": syntax error, unexpected token ";", expecting "]" @1
