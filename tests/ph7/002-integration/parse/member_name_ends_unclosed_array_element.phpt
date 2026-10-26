--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved-word member name or a magic constant ends an element of an unclosed array literal
--FILE--
<?php
foreach ([
    '$a = [ A::class ;',
    '$a = [ $o->list ;',
    '$a = [ __LINE__ ;',
    '$a = array( A::class ;',
    '$a = [ 1, $o?->class ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ A::class ;": syntax error, unexpected token ";", expecting "]" @1
"$a = [ $o->list ;": syntax error, unexpected token ";", expecting "]" @1
"$a = [ __LINE__ ;": syntax error, unexpected token ";", expecting "]" @1
"$a = array( A::class ;": syntax error, unexpected token ";", expecting ")" @1
"$a = [ 1, $o?->class ;": syntax error, unexpected token ";", expecting "]" @1
