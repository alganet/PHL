--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal's elements are read before the dereference a write wants of it
--FILE--
<?php
foreach ([
    '$r = & [ $a 0 ] ;',
    '$r = & [ $a , 1 + ] ;',
    '$r = & [ 1 => ] ;',
    '$r = & [ $a ] ;',
    '++[ $a 0 ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$r = & [ $a 0 ] ;": syntax error, unexpected integer "0", expecting "]" @1
"$r = & [ $a , 1 + ] ;": syntax error, unexpected token "]" @1
"$r = & [ 1 => ] ;": syntax error, unexpected token "]" @1
"$r = & [ $a ] ;": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
"++[ $a 0 ];": syntax error, unexpected integer "0", expecting "]" @1
