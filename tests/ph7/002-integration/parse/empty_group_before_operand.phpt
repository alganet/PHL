--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty grouping paren is named at its ) before an operand after it
--FILE--
<?php
foreach ([
    '( ) f;',
    '$x = () $y;',
    'echo () 1, 2;',
    '$x = [() 1];',
    'f(() 1);',
    '$a $b ();',
    'f() g;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"( ) f;": syntax error, unexpected token ")" @1
"$x = () $y;": syntax error, unexpected token ")" @1
"echo () 1, 2;": syntax error, unexpected token ")" @1
"$x = [() 1];": syntax error, unexpected token ")" @1
"f(() 1);": syntax error, unexpected token ")" @1
"$a $b ();": syntax error, unexpected variable "$b" @1
"f() g;": syntax error, unexpected identifier "g" @1
