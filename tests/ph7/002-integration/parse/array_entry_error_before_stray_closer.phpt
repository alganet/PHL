--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array entry php refuses is named before a stray closer or operand after the literal
--FILE--
<?php
foreach ([
    '$x = [ 1 , => 2 , 3 ] ];',
    '$x = [ 1 , $d 2 , 3 ] ];',
    'f([1 2]) );',
    '$x = array(1 2) );',
    '$x = [1 2] $y;',
    '$x = [1, 2] ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ 1 , => 2 , 3 ] ];": syntax error, unexpected token "=>", expecting "]" @1
"$x = [ 1 , $d 2 , 3 ] ];": syntax error, unexpected integer "2", expecting "]" @1
"f([1 2]) );": syntax error, unexpected integer "2", expecting "]" @1
"$x = array(1 2) );": syntax error, unexpected integer "2", expecting ")" @1
"$x = [1 2] $y;": syntax error, unexpected integer "2", expecting "]" @1
"$x = [1, 2] ];": Unmatched ']' @1
