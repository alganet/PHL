--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray : before static is named ahead of static's missing ::
--FILE--
<?php
foreach ([
    'function f1( $b = null : static ) {}',
    'interface I { function f( $b = null : static ; }',
    '$x = [ 1 : static ];',
    'f( a: static );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f1( $b = null : static ) {}": syntax error, unexpected token ":", expecting ")" @1
"interface I { function f( $b = null : static ; }": syntax error, unexpected token ":", expecting ")" @1
"$x = [ 1 : static ];": syntax error, unexpected token ":", expecting "]" @1
"f( a: static );": syntax error, unexpected token ")", expecting "::" @1
