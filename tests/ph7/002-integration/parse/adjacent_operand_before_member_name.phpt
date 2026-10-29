--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two operands side by side ahead of a member operator missing its name are named first, a call's empty `( )` included
--FILE--
<?php
foreach ([
    '$v = $a ?-> b ( ) c ?-> ?? throw new E ( "x" ) ;',
    '$v = f() c ?-> ;',
    '$v = $a->b() c -> ;',
    '$v = $x ? f() c : 1;',
    '$v = () f;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$v = $a ?-> b ( ) c ?-> ?? throw new E ( \"x\" ) ;": syntax error, unexpected identifier "c" @1
"$v = f() c ?-> ;": syntax error, unexpected identifier "c" @1
"$v = $a->b() c -> ;": syntax error, unexpected identifier "c" @1
"$v = $x ? f() c : 1;": syntax error, unexpected identifier "c" @1
"$v = () f;": syntax error, unexpected token ")" @1
