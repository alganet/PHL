--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A $ right after an operand is named itself, not what failed to follow it
--FILE--
<?php
foreach ([
    '$x$ = 1;',
    '1 $ = 2;',
    '$a = $x$ + 1;',
    'f($x$);',
    '$a = [$x $];',
    '$a = $ + 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x$ = 1;": syntax error, unexpected token "$" @1
"1 $ = 2;": syntax error, unexpected token "$" @1
"$a = $x$ + 1;": syntax error, unexpected token "$" @1
"f($x$);": syntax error, unexpected token "$", expecting ")" @1
"$a = [$x $];": syntax error, unexpected token "$", expecting "]" @1
"$a = $ + 1;": syntax error, unexpected token "+", expecting variable or "{" or "$" @1
