--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operand right after a postfix increment is named before a stray : past it
--FILE--
<?php
foreach ([
    '$y = $x -- $x : 1;',
    'while ( $x -- $x : echo ) ;',
    'if ( $x -- $x : 1 ) {}',
    '$y = $x ++ $x ++ : 1;',
    '$y = $x ++ - 1 : 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = 1;
$y = $x++ + 1;
echo $x, $y, "\n";
--EXPECT--
"$y = $x -- $x : 1;": syntax error, unexpected variable "$x" @1
"while ( $x -- $x : echo ) ;": syntax error, unexpected variable "$x" @1
"if ( $x -- $x : 1 ) {}": syntax error, unexpected variable "$x" @1
"$y = $x ++ $x ++ : 1;": syntax error, unexpected variable "$x" @1
"$y = $x ++ - 1 : 2;": syntax error, unexpected token ":" @1
22
