--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list word right after an operand in a destructuring target is named as the stray token
--FILE--
<?php
foreach ([
    '[ $a , [ $b list $c ] ] = [ 1 , [ 2 , 3 ] ] ;',
    'list($a list) = $b;',
    '[$a list] = $b;',
    'list(1 list) = $b;',
    'list($a, list) = $b;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ $a , [ $b list $c ] ] = [ 1 , [ 2 , 3 ] ] ;": syntax error, unexpected token "list", expecting "]" @1
"list($a list) = $b;": syntax error, unexpected token "list", expecting ")" @1
"[$a list] = $b;": syntax error, unexpected token "list", expecting "]" @1
"list(1 list) = $b;": syntax error, unexpected token "list", expecting ")" @1
"list($a, list) = $b;": syntax error, unexpected token ")", expecting "(" @1
