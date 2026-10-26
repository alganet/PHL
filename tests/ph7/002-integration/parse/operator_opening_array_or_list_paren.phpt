--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A binary operator right after array( or list( wants the list's )
--FILE--
<?php
foreach ([
    '$x = array(* 1);',
    '$x = array(= $a);',
    '$x = array(=& $a);',
    'list(* $a) = $b;',
    'list(=& $a) = $b;',
    'f(* 1);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = array(* 1);": syntax error, unexpected token "*", expecting ")" @1
"$x = array(= $a);": syntax error, unexpected token "=", expecting ")" @1
"$x = array(=& $a);": syntax error, unexpected token "=", expecting ")" @1
"list(* $a) = $b;": syntax error, unexpected token "*", expecting ")" @1
"list(=& $a) = $b;": syntax error, unexpected token "=", expecting ")" @1
"f(* 1);": syntax error, unexpected token "*" @1
