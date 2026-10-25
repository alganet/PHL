--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bracket right after a member operator, in a statement left open, is named in the name's place
--FILE--
<?php
foreach ([
    '$this -> ( value ;',
    '$a->( 1 ;',
    '$a::( 1 ;',
    '$a?->[ 1 ;',
    '$a::[1 ;',
    'f($a->( 1;',
    '$a[1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$this -> ( value ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$a->( 1 ;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$a::( 1 ;": syntax error, unexpected token "(" @1
"$a?->[ 1 ;": syntax error, unexpected token "[", expecting identifier or variable or "{" or "$" @1
"$a::[1 ;": syntax error, unexpected token "[" @1
"f($a->( 1;": syntax error, unexpected token "(", expecting identifier or variable or "{" or "$" @1
"$a[1 ;": syntax error, unexpected token ";", expecting "]" @1
