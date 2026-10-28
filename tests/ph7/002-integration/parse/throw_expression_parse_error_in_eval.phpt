--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A syntax error in a throw expression's operand is eval()'s catchable ParseError
--FILE--
<?php
foreach ([
    '$v = throw 1 2;',
    '$v = c ?? throw 1 2;',
    'f(throw 1 2);',
    '$v = ( c ?? throw new E -> x ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo "after\n";
--EXPECT--
"$v = throw 1 2;": syntax error, unexpected integer "2" @1
"$v = c ?? throw 1 2;": syntax error, unexpected integer "2" @1
"f(throw 1 2);": syntax error, unexpected integer "2", expecting ")" @1
"$v = ( c ?? throw new E -> x ) ;": syntax error, unexpected token "->" @1
after
