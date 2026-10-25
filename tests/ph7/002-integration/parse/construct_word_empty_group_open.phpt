--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A construct word over an empty group, in a list left open, names the group's ) -- clone() is a call
--FILE--
<?php
foreach ([
    'h(print();',
    'h(include();',
    'h(1, throw();',
    '$a = [print();',
    '$a = array(require_once();',
    'h(clone();',
    '$a = [clone();',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"h(print();": syntax error, unexpected token ")" @1
"h(include();": syntax error, unexpected token ")" @1
"h(1, throw();": syntax error, unexpected token ")" @1
"$a = [print();": syntax error, unexpected token ")" @1
"$a = array(require_once();": syntax error, unexpected token ")" @1
"h(clone();": syntax error, unexpected token ";", expecting ")" @1
"$a = [clone();": syntax error, unexpected token ";", expecting "]" @1
