--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray colon in a call the statement does not close is named before what follows it
--FILE--
<?php
foreach ([
    'if ($a( : elseif ) $b) {}',
    'f( : echo );',
    'f(1 : echo);',
    'f(a: 1, : echo);',
    'f(a: : echo);',
    'f(a: 1 : 2;',
    'f(a: 1, b: 2 : echo);',
    'f(1: 2;',
    'f(a: $x ? 1 : 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ($a( : elseif ) $b) {}": syntax error, unexpected token ":" @1
"f( : echo );": syntax error, unexpected token ":" @1
"f(1 : echo);": syntax error, unexpected token ":", expecting ")" @1
"f(a: 1, : echo);": syntax error, unexpected token ":", expecting ")" @1
"f(a: : echo);": syntax error, unexpected token ":" @1
"f(a: 1 : 2;": syntax error, unexpected token ":", expecting ")" @1
"f(a: 1, b: 2 : echo);": syntax error, unexpected token ":", expecting ")" @1
"f(1: 2;": syntax error, unexpected token ":", expecting ")" @1
"f(a: $x ? 1 : 2;": syntax error, unexpected token ";", expecting ")" @1
