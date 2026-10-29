--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A binary operator still owed its operand before a ternary's `:` is named at the colon, before what follows
--FILE--
<?php
foreach ([
    '$y = $a ? $b & : ( $c ? $d ?? $e ) ;',
    '$y = $a ? $b & : 1 ;',
    '$y = $a ? $b ?? : 1;',
    '$a = 0; $y = $a ?: 1; echo "elvis $y\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b & : ( $c ? $d ?? $e ) ;": syntax error, unexpected token ":" @1
"$y = $a ? $b & : 1 ;": syntax error, unexpected token ":" @1
"$y = $a ? $b ?? : 1;": syntax error, unexpected token ":" @1
elvis 1
