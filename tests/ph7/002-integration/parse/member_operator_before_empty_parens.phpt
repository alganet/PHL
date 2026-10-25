--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Empty parentheses after a member operator are named where the member's name belongs
--FILE--
<?php
foreach ([
    'echo $a ?-> b ?-> ( ) , $d :: E ;',
    '$a->();',
    'A::();',
    '$a->(1);',
    '();',
    '$o = new stdClass; $o->p = 2; $n = "p"; echo $o->$n, $o->{"p"}, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo $a ?-> b ?-> ( ) , $d :: E ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$a->();": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"A::();": syntax error, unexpected token "(" @1
"$a->(1);": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"();": syntax error, unexpected token ")" @1
22
