--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word no element starts with, in a literal left open, is named wanting the closer
--FILE--
<?php
foreach ([
    '[ continue ;',
    '[1, if ;',
    '$a = array( echo ;',
    '$a = [1, [ break ;',
    '$a = [ class ;',
    '$a = [ new X ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ continue ;": syntax error, unexpected token "continue", expecting "]" @1
"[1, if ;": syntax error, unexpected token "if", expecting "]" @1
"$a = array( echo ;": syntax error, unexpected token "echo", expecting ")" @1
"$a = [1, [ break ;": syntax error, unexpected token "break", expecting "]" @1
"$a = [ class ;": syntax error, unexpected token "class", expecting "]" @1
"$a = [ new X ;": syntax error, unexpected token ";", expecting "]" @1
