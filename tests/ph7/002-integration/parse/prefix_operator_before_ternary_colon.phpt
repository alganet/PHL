--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A prefix operator with no operand before a ternary's colon is named at the colon
--FILE--
<?php
foreach ([
    '$y = $a ? - : 1 ;',
    '$y = $a ? ! : ( $c ? : $d ) ;',
    'f( $a ? (int) : 1 );',
    '$y = $a ? ++ : 1;',
    '$y = $a ? $b - : 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$a = 1; $b = 5;
echo $a ? $b++ : 0, " ", $b, "\n";
--EXPECT--
"$y = $a ? - : 1 ;": syntax error, unexpected token ":" @1
"$y = $a ? ! : ( $c ? : $d ) ;": syntax error, unexpected token ":" @1
"f( $a ? (int) : 1 );": syntax error, unexpected token ":" @1
"$y = $a ? ++ : 1;": syntax error, unexpected token ":" @1
"$y = $a ? $b - : 1;": syntax error, unexpected token ":" @1
5 6
