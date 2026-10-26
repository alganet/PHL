--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma after an operator with no operand, in a statement head left open, is named there
--FILE--
<?php
foreach ([
    'for ( ; ; $i ( ++ , $j -- ) { }',
    'while ( $a ( ! , 1 ) { }',
    'for ( ; ; f ( 1 + , 2 ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
for ( $i = 0 , $j = 3 ; $i < $j ; $i++ , $j-- ) { }
echo $i, $j, "\n";
--EXPECT--
"for ( ; ; $i ( ++ , $j -- ) { }": syntax error, unexpected token "," @1
"while ( $a ( ! , 1 ) { }": syntax error, unexpected token "," @1
"for ( ; ; f ( 1 + , 2 ) { }": syntax error, unexpected token "," @1
21
