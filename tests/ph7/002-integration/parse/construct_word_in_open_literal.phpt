--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A construct's word without its ( in a literal left open is named wanting it
--FILE--
<?php
foreach ([
    '[ readonly class R {}',
    '[ readonly ;',
    '[ 1, readonly $x ;',
    '[ isset 1 ;',
    '[ match {',
    '[ 1 + list 1 ;',
    '[ array ;',
    '$x = [ new readonly class {}, 1 ;',
    '[ function (array $a) : array {}, 1 ;',
    'f( 1, match 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ readonly class R {}": syntax error, unexpected token "class", expecting "(" @1
"[ readonly ;": syntax error, unexpected token ";", expecting "(" @1
"[ 1, readonly $x ;": syntax error, unexpected variable "$x", expecting "(" @1
"[ isset 1 ;": syntax error, unexpected integer "1", expecting "(" @1
"[ match {": syntax error, unexpected token "{", expecting "(" @1
"[ 1 + list 1 ;": syntax error, unexpected integer "1", expecting "(" @1
"[ array ;": syntax error, unexpected token ";", expecting "(" @1
"$x = [ new readonly class {}, 1 ;": syntax error, unexpected token ";", expecting "]" @1
"[ function (array $a) : array {}, 1 ;": syntax error, unexpected token ";", expecting "]" @1
"f( 1, match 1 ;": syntax error, unexpected integer "1", expecting ":" @1
