--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word opening an argument of a string callee is a named argument's label
--FILE--
<?php
foreach ([
    'enum S : string { case H = "h" ( const D = 1 ) ; }',
    'class A { const X = "h" ( const D ) ; }',
    '$x = "h" ( const D ) ;',
    '$x = "h" ( , 1 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo "strlen" ( "ab" ), "\n";
--EXPECT--
"enum S : string { case H = \"h\" ( const D = 1 ) ; }": syntax error, unexpected identifier "D", expecting ":" @1
"class A { const X = \"h\" ( const D ) ; }": syntax error, unexpected identifier "D", expecting ":" @1
"$x = \"h\" ( const D ) ;": syntax error, unexpected identifier "D", expecting ":" @1
"$x = \"h\" ( , 1 ) ;": syntax error, unexpected token "," @1
2
