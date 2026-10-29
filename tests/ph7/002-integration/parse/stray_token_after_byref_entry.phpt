--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token after a by-reference array entry wants its dereference, not the closer
--FILE--
<?php
foreach ([
    '[ & refgen ( ) : 1 ] ;',
    '[ & $a 1 ] ;',
    '[ 1 => & $a : 1 ] ;',
    'array( & $a->b : 1 );',
    '[ $a : 1 ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1;
$x = [ &$a, 2 ];
$x[0] = 5;
echo $a, "\n";
--EXPECT--
"[ & refgen ( ) : 1 ] ;": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
"[ & $a 1 ] ;": syntax error, unexpected integer "1", expecting "->" or "?->" or "[" @1
"[ 1 => & $a : 1 ] ;": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
"array( & $a->b : 1 );": syntax error, unexpected token ":", expecting "->" or "?->" or "[" @1
"[ $a : 1 ] ;": syntax error, unexpected token ":", expecting "]" @1
5
