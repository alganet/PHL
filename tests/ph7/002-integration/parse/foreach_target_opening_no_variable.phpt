--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach target opening on a word or an operator that starts no variable is php's parse error at it
--FILE--
<?php
foreach ([
    'foreach ( $a as $k => match [ $b , $c ] ) : endforeach ;',
    'foreach ( $a as match [ ) ;',
    'foreach ( $a as $k => function [ ) ;',
    'foreach ( $a as $k => clone $v ) ;',
    'foreach ( $a as -$v ) ;',
    'foreach ( $a as ++$v ) ;',
    'foreach ( $a as (int) $v ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as $k => match [ $b , $c ] ) : endforeach ;": syntax error, unexpected token "match" @1
"foreach ( $a as match [ ) ;": syntax error, unexpected token "match" @1
"foreach ( $a as $k => function [ ) ;": syntax error, unexpected token "function" @1
"foreach ( $a as $k => clone $v ) ;": syntax error, unexpected token "clone" @1
"foreach ( $a as -$v ) ;": syntax error, unexpected token "-" @1
"foreach ( $a as ++$v ) ;": syntax error, unexpected token "++" @1
"foreach ( $a as (int) $v ) ;": syntax error, unexpected token "(int)" @1
