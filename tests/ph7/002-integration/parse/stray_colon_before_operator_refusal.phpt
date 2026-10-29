--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray `:` is named before a later operator with no left operand or a write to a constant
--FILE--
<?php
foreach ([
    '$y : $a ? $b : ( $c ? = $d ) ;',
    '$y : ( 1 = 2 ) ;',
    '$y : * 2;',
    '$y : P = 1;',
    'f(a: * 2);',
    '$x = $a ? * 2 : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y : $a ? $b : ( $c ? = $d ) ;": syntax error, unexpected token ":" @1
"$y : ( 1 = 2 ) ;": syntax error, unexpected token ":" @1
"$y : * 2;": syntax error, unexpected token ":" @1
"$y : P = 1;": syntax error, unexpected token ":" @1
"f(a: * 2);": syntax error, unexpected token "*" @1
"$x = $a ? * 2 : 1;": syntax error, unexpected token "*" @1
