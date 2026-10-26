--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A : no ternary opened is named before a binary operator after it
--FILE--
<?php
foreach ([
    '$y = : ? $b : 1;',
    '$y = $a ? $b : ( $c : ? $d ?? $e ) ;',
    'f($c : ? 1);',
    '$y = $c : * 1;',
    '$y = $a ? 1 : ? 2;',
    'f(a: * 1);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = : ? $b : 1;": syntax error, unexpected token ":" @1
"$y = $a ? $b : ( $c : ? $d ?? $e ) ;": syntax error, unexpected token ":" @1
"f($c : ? 1);": syntax error, unexpected token ":", expecting ")" @1
"$y = $c : * 1;": syntax error, unexpected token ":" @1
"$y = $a ? 1 : ? 2;": syntax error, unexpected token "?" @1
"f(a: * 1);": syntax error, unexpected token "*" @1
